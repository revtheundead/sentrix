// SPDX-License-Identifier: MIT
// SENTRIX - Frame Builder (Records → Frames)

#pragma once

#include <sentrix/core/error.hpp>
#include <sentrix/framing/frame.hpp>
#include <cstdint>
#include <span>
#include <vector>

namespace sentrix::framing {

// ============================================================================
// FrameBuilder: Builds ASTERIX data blocks from records
//
// Usage:
//   FrameBuilder builder(Category{48});
//   builder.addRecord(record1_bytes);
//   builder.addRecord(record2_bytes);
//   auto frame = builder.build();
// ============================================================================

class FrameBuilder {
public:
    explicit FrameBuilder(Category category);

    // ========================================================================
    // Record addition
    // ========================================================================

    // Add a raw record (FSPEC + data items)
    Result<void> addRecord(std::span<const uint8_t> record_data);

    // Add multiple records
    Result<void> addRecords(std::span<const Record> records);

    // ========================================================================
    // Building
    // ========================================================================

    // Build the complete data block
    [[nodiscard]] Result<DataBlock> build();

    // Build and get raw bytes
    [[nodiscard]] Result<std::vector<uint8_t>> buildBytes();

    // ========================================================================
    // State queries
    // ========================================================================

    [[nodiscard]] Category category() const noexcept { return category_; }
    [[nodiscard]] size_t recordCount() const noexcept { return record_count_; }
    [[nodiscard]] size_t currentSize() const noexcept {
        return kRecordsOffset + records_data_.size();
    }

    // Check if adding more data would exceed max frame size
    [[nodiscard]] bool wouldExceedMaxSize(size_t additional_bytes) const noexcept {
        return currentSize() + additional_bytes > kMaxFrameSize;
    }

    // ========================================================================
    // Management
    // ========================================================================

    // Reset builder for new frame (keeps category)
    void reset();

    // Clear and change category
    void reset(Category new_category);

private:
    Category category_;
    std::vector<uint8_t> records_data_;
    size_t record_count_ = 0;
};

// ============================================================================
// MultiFrameBuilder: Builds multiple frames when records exceed frame limit
//
// Automatically splits records across multiple frames when size limit reached.
// ============================================================================

class MultiFrameBuilder {
public:
    explicit MultiFrameBuilder(Category category,
                               size_t max_frame_size = kMaxFrameSize);

    // Add a record (may trigger frame completion)
    Result<void> addRecord(std::span<const uint8_t> record_data);

    // Finalize and get all frames
    [[nodiscard]] std::vector<DataBlock> build();

    // Get completed frames without finalizing
    [[nodiscard]] std::vector<DataBlock> takeCompletedFrames();

    // Check if there are completed frames
    [[nodiscard]] bool hasCompletedFrames() const noexcept {
        return !completed_frames_.empty();
    }

    // Reset for new session
    void reset();

private:
    void finalizeCurrentFrame();

    Category category_;
    size_t max_frame_size_;
    FrameBuilder current_builder_;
    std::vector<DataBlock> completed_frames_;
};

} // namespace sentrix::framing
