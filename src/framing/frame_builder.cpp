// SPDX-License-Identifier: MIT
// SENTRIX - Frame Builder Implementation

#include <sentrix/framing/frame_builder.hpp>
#include <sentrix/utils/endian.hpp>
#include <sentrix/logging/logger.hpp>

namespace sentrix::framing {

namespace {
    logging::CategoryLogger log("framing");
}

// ============================================================================
// FrameBuilder Implementation
// ============================================================================

FrameBuilder::FrameBuilder(Category category)
    : category_(category) {
    records_data_.reserve(1024);  // Initial capacity
}

Result<void> FrameBuilder::addRecord(std::span<const uint8_t> record_data) {
    if (record_data.empty()) {
        return std::unexpected(Error(ErrorCode::InvalidArgument,
            "Cannot add empty record"));
    }

    // Check if adding this record would exceed max frame size
    size_t new_size = kRecordsOffset + records_data_.size() + record_data.size();
    if (new_size > kMaxFrameSize) {
        return std::unexpected(Error(ErrorCode::FrameTooLong,
            std::format("Adding record would exceed max frame size: {} > {}",
                        new_size, kMaxFrameSize)));
    }

    // Append record data
    records_data_.insert(records_data_.end(), record_data.begin(), record_data.end());
    record_count_++;

    log.tracef("Added record {} to CAT{:03d} builder, total size now {}",
               record_count_, value(category_), currentSize());

    return {};
}

Result<void> FrameBuilder::addRecords(std::span<const Record> records) {
    for (const auto& record : records) {
        auto result = addRecord(record.data);
        if (!result) {
            return result;
        }
    }
    return {};
}

Result<DataBlock> FrameBuilder::build() {
    auto bytes = buildBytes();
    if (!bytes) {
        return std::unexpected(bytes.error());
    }

    auto block = DataBlock::fromBytes(*bytes);
    if (!block) {
        return std::unexpected(Error(ErrorCode::InternalError,
            "Failed to create DataBlock from built bytes"));
    }

    return std::move(*block);
}

Result<std::vector<uint8_t>> FrameBuilder::buildBytes() {
    size_t total_size = currentSize();

    if (total_size < kMinFrameSize) {
        total_size = kMinFrameSize;  // Minimum valid frame
    }

    if (total_size > kMaxFrameSize) {
        return std::unexpected(Error(ErrorCode::FrameTooLong,
            std::format("Frame size {} exceeds maximum {}", total_size, kMaxFrameSize)));
    }

    std::vector<uint8_t> frame;
    frame.reserve(total_size);

    // Write header
    // CAT (1 byte)
    frame.push_back(value(category_));

    // LEN (2 bytes, big-endian)
    frame.push_back(static_cast<uint8_t>(total_size >> 8));
    frame.push_back(static_cast<uint8_t>(total_size & 0xFF));

    // Append records
    frame.insert(frame.end(), records_data_.begin(), records_data_.end());

    log.debugf("Built CAT{:03d} frame: {} bytes, {} records",
               value(category_), frame.size(), record_count_);

    return frame;
}

void FrameBuilder::reset() {
    records_data_.clear();
    record_count_ = 0;
}

void FrameBuilder::reset(Category new_category) {
    category_ = new_category;
    reset();
}

// ============================================================================
// MultiFrameBuilder Implementation
// ============================================================================

MultiFrameBuilder::MultiFrameBuilder(Category category, size_t max_frame_size)
    : category_(category)
    , max_frame_size_(max_frame_size)
    , current_builder_(category) {
    if (max_frame_size_ > kMaxFrameSize) {
        max_frame_size_ = kMaxFrameSize;
    }
    if (max_frame_size_ < kMinFrameSize + 1) {
        max_frame_size_ = kMinFrameSize + 1;  // At least header + 1 byte
    }
}

Result<void> MultiFrameBuilder::addRecord(std::span<const uint8_t> record_data) {
    if (record_data.empty()) {
        return std::unexpected(Error(ErrorCode::InvalidArgument,
            "Cannot add empty record"));
    }

    // Check if single record exceeds max frame size
    size_t record_frame_size = kRecordsOffset + record_data.size();
    if (record_frame_size > max_frame_size_) {
        return std::unexpected(Error(ErrorCode::FrameTooLong,
            std::format("Single record ({} bytes) would exceed max frame size {}",
                        record_data.size(), max_frame_size_)));
    }

    // Check if adding to current frame would exceed limit
    if (current_builder_.currentSize() + record_data.size() > max_frame_size_) {
        // Finalize current frame and start new one
        finalizeCurrentFrame();
    }

    return current_builder_.addRecord(record_data);
}

std::vector<DataBlock> MultiFrameBuilder::build() {
    // Finalize any pending data
    if (current_builder_.recordCount() > 0) {
        finalizeCurrentFrame();
    }

    return std::move(completed_frames_);
}

std::vector<DataBlock> MultiFrameBuilder::takeCompletedFrames() {
    return std::move(completed_frames_);
}

void MultiFrameBuilder::reset() {
    current_builder_.reset(category_);
    completed_frames_.clear();
}

void MultiFrameBuilder::finalizeCurrentFrame() {
    if (current_builder_.recordCount() == 0) {
        return;  // Nothing to finalize
    }

    auto result = current_builder_.build();
    if (result) {
        completed_frames_.push_back(std::move(*result));
        log.debugf("Finalized frame {} with {} bytes",
                   completed_frames_.size(), completed_frames_.back().length());
    } else {
        log.warnf("Failed to finalize frame: {}", result.error().message());
    }

    current_builder_.reset();
}

} // namespace sentrix::framing
