// SPDX-License-Identifier: MIT
// SENTRIX - Frame Assembler Implementation

#include <sentrix/framing/frame_assembler.hpp>
#include <sentrix/logging/logger.hpp>
#include <sentrix/utils/endian.hpp>
#include <cassert>
#include <stdexcept>
#include <utility>

namespace sentrix::framing {

namespace {
    logging::CategoryLogger log("framing");
}

// ============================================================================
// FrameAssembler
// ============================================================================

FrameAssembler::FrameAssembler(size_t initial_buffer_capacity) {
    buffer_.reserve(initial_buffer_capacity);
}

size_t FrameAssembler::feed(std::span<const uint8_t> data) {
    if (data.empty()) return 0;

    // Append new data to buffer
    buffer_.insert(buffer_.end(), data.begin(), data.end());
    stats_.bytes_received += data.size();

    // Try to extract complete frames
    size_t frames_extracted = 0;
    while (tryExtractFrame()) {
        ++frames_extracted;
    }

    return frames_extracted;
}

bool FrameAssembler::tryExtractFrame() {
    // Loop until we extract a frame, need more data, or abort
    // This ensures we only return true when an actual frame is delivered
    while (true) {
        // Need at least header (CAT + LEN)
        if (buffer_.size() < kMinFrameSize) {
            return false;
        }

        // Validate and get frame length
        auto length_result = validateFrameHeader();
        if (!length_result) {
            log.warnf("Frame header validation failed: {}", length_result.error().message());
            stats_.parse_errors++;

            switch (error_action_) {
                case ErrorAction::DiscardByte:
                    buffer_.erase(buffer_.begin());
                    stats_.bytes_discarded++;
                    continue;  // Try again from the top of the loop

                case ErrorAction::DiscardFrame:
                    resync();
                    continue;  // Try again from the top of the loop

                case ErrorAction::Abort:
                    return false;
            }
            // Unreachable - all enum values handled above, but required for compiler
            std::unreachable();
        }

        size_t frame_length = *length_result;

        // Check if we have the complete frame
        if (buffer_.size() < frame_length) {
            return false;  // Wait for more data
        }

        // Extract the frame
        std::vector<uint8_t> frame_data(buffer_.begin(), buffer_.begin() + frame_length);

        // Create DataBlock
        auto block = DataBlock::fromBytes(frame_data);
        if (!block) {
            log.warn("Failed to create DataBlock from extracted frame");
            stats_.parse_errors++;
            buffer_.erase(buffer_.begin(), buffer_.begin() + frame_length);
            continue;  // Try to extract next frame
        }

        // Remove frame from buffer
        buffer_.erase(buffer_.begin(), buffer_.begin() + frame_length);

        // Deliver frame
        stats_.frames_assembled++;

        if (callback_) {
            callback_(std::move(*block));
        } else {
            completed_frames_.push_back(std::move(*block));
        }

        return true;  // Only return true when a frame is actually delivered
    }
}

Result<size_t> FrameAssembler::validateFrameHeader() const {
    if (buffer_.size() < kMinFrameSize) {
        return std::unexpected(Error(ErrorCode::FrameTooShort,
            "Insufficient data for frame header"));
    }

    // Validate category
    // By default, category 0 is rejected as it's often used as a sentinel.
    // Use setAllowCategoryZero(true) to accept category 0 frames.
    uint8_t category = buffer_[0];
    if (category == 0 && !allow_category_zero_) {
        return std::unexpected(Error(ErrorCode::InvalidCategory,
            "Invalid ASTERIX category: 0 (use setAllowCategoryZero(true) to accept)"));
    }

    // Read length (2 bytes, big-endian)
    uint16_t length = utils::readU16BE(
        std::span<const uint8_t>(buffer_.data() + kLengthOffset, 2));

    // Validate length
    if (length < kMinFrameSize) {
        return std::unexpected(Error(ErrorCode::InvalidFrameLength,
            std::format("Frame length {} is less than minimum {}", length, kMinFrameSize)));
    }

    if (length > kMaxFrameSize) {
        return std::unexpected(Error(ErrorCode::InvalidFrameLength,
            std::format("Frame length {} exceeds maximum {}", length, kMaxFrameSize)));
    }

    return static_cast<size_t>(length);
}

void FrameAssembler::resync() {
    // Try to find a valid frame start
    // Look for a valid category byte followed by valid length

    for (size_t i = 1; i < buffer_.size(); ++i) {
        // Calculate remaining bytes safely (loop guarantees i < buffer_.size())
        size_t remaining = buffer_.size() - i;

        // Need at least kMinFrameSize bytes remaining to read a potential header
        // kMinFrameSize = 3 (1 byte CAT + 2 bytes LEN), and we need 2 bytes at offset 1
        if (remaining < kMinFrameSize) {
            // Not enough data left to read a valid header
            buffer_.erase(buffer_.begin(), buffer_.begin() + i);
            stats_.bytes_discarded += i;
            return;
        }

        // Check if category byte is valid
        // By default, category 0 is skipped during resync (use setAllowCategoryZero to change)
        uint8_t potential_category = buffer_[i];
        if (potential_category == 0 && !allow_category_zero_) {
            continue;  // Category 0 is not allowed, skip this position
        }

        // Check if length field is valid
        // Safety: We've verified remaining >= 3 above, so i + kLengthOffset + 2 <= buffer_.size()
        // kLengthOffset = 1, so we need i + 3 <= buffer_.size(), which is guaranteed by remaining >= 3
        uint16_t potential_length = utils::readU16BE(
            std::span<const uint8_t>(buffer_.data() + i + kLengthOffset, 2));

        if (potential_length >= kMinFrameSize && potential_length <= kMaxFrameSize) {
            // Looks valid, discard everything before
            buffer_.erase(buffer_.begin(), buffer_.begin() + i);
            stats_.bytes_discarded += i;
            log.debugf("Resynced after discarding {} bytes", i);
            return;
        }
    }

    // Couldn't find valid header, discard all but last 2 bytes
    size_t discard = buffer_.size() > 2 ? buffer_.size() - 2 : buffer_.size();
    buffer_.erase(buffer_.begin(), buffer_.begin() + discard);
    stats_.bytes_discarded += discard;
}

std::vector<DataBlock> FrameAssembler::takeFrames() {
    return std::move(completed_frames_);
}

void FrameAssembler::reset() {
    buffer_.clear();
    completed_frames_.clear();
}

// ============================================================================
// DataBlock
// ============================================================================

std::optional<DataBlock> DataBlock::fromBytes(std::span<const uint8_t> data) {
    if (data.size() < kMinFrameSize) {
        return std::nullopt;
    }

    uint16_t length = utils::readU16BE(data.subspan(kLengthOffset, 2));

    if (length < kMinFrameSize || length > kMaxFrameSize || length > data.size()) {
        return std::nullopt;
    }

    DataBlock block;
    block.category_ = static_cast<Category>(data[0]);
    block.data_.assign(data.begin(), data.begin() + length);

    return block;
}

std::optional<DataBlock> DataBlock::create(Category cat, std::vector<uint8_t> records_data) {
    // Validate frame size doesn't exceed maximum (16-bit length field)
    size_t total_length = kRecordsOffset + records_data.size();
    if (total_length > kMaxFrameSize) {
        log.errorf("DataBlock size {} exceeds maximum {} - refusing to create",
                   total_length, kMaxFrameSize);
        return std::nullopt;
    }

    DataBlock block;
    block.category_ = cat;
    block.data_.resize(total_length);
    block.data_[0] = value(cat);
    utils::writeU16BE(std::span<uint8_t>(block.data_).subspan(1, 2),
                      static_cast<uint16_t>(total_length));

    std::copy(records_data.begin(), records_data.end(),
              block.data_.begin() + kRecordsOffset);

    return block;
}

DataBlock::DataBlock(Category cat, std::vector<uint8_t> records_data) {
    category_ = cat;

    // Build complete frame: CAT + LEN + Records
    size_t total_length = kRecordsOffset + records_data.size();

    // Validate frame size doesn't exceed maximum (16-bit length field)
    if (total_length > kMaxFrameSize) {
        log.errorf("DataBlock size {} exceeds maximum {} - throwing exception",
                   total_length, kMaxFrameSize);
        throw std::length_error(
            "DataBlock size " + std::to_string(total_length) +
            " exceeds maximum " + std::to_string(kMaxFrameSize));
    }

    data_.resize(total_length);
    data_[0] = value(cat);
    utils::writeU16BE(std::span<uint8_t>(data_).subspan(1, 2),
                      static_cast<uint16_t>(total_length));

    std::copy(records_data.begin(), records_data.end(),
              data_.begin() + kRecordsOffset);
}

} // namespace sentrix::framing
