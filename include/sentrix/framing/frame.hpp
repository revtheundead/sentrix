// SPDX-License-Identifier: MIT
// SENTRIX - Frame Structures

#pragma once

#include <sentrix/core/types.hpp>
#include <cstdint>
#include <span>
#include <vector>

namespace sentrix::framing {

// ============================================================================
// ASTERIX Frame Constants
// ============================================================================

constexpr size_t kMinFrameSize = 3;      // CAT(1) + LEN(2)
constexpr size_t kMaxFrameSize = 65535;  // LEN field is 16-bit
constexpr size_t kCategoryOffset = 0;
constexpr size_t kLengthOffset = 1;
constexpr size_t kRecordsOffset = 3;

// Compile-time validation of frame constants
static_assert(kMaxFrameSize > kRecordsOffset, "kMaxFrameSize must be greater than kRecordsOffset");
static_assert(kMinFrameSize >= kRecordsOffset, "kMinFrameSize must be at least kRecordsOffset");

// ============================================================================
// DataBlock: Represents a single ASTERIX data block
//
// Structure:
// +-------+-------+-------+------------------+
// |  CAT  |     LEN       |    Records...    |
// | 1 byte|    2 bytes    |   (LEN-3) bytes  |
// +-------+-------+-------+------------------+
// ============================================================================

class DataBlock {
public:
    DataBlock() = default;

    // Construct from raw bytes (validates structure)
    static std::optional<DataBlock> fromBytes(std::span<const uint8_t> data);

    // Create from category and records data (validates size)
    // Returns nullopt if records_data would exceed maximum frame size
    // This is the preferred method for creating DataBlocks as it follows
    // the library's error handling pattern (no exceptions).
    static std::optional<DataBlock> create(Category cat, std::vector<uint8_t> records_data);

    // Construct from category and records data
    // THROWS: std::length_error if records_data would exceed maximum frame size
    // Prefer using create() for error handling without exceptions
    DataBlock(Category cat, std::vector<uint8_t> records_data);

    // Accessors
    [[nodiscard]] Category category() const noexcept { return category_; }
    [[nodiscard]] size_t length() const noexcept { return data_.size(); }
    [[nodiscard]] size_t recordsLength() const noexcept {
        return data_.size() > kRecordsOffset ? data_.size() - kRecordsOffset : 0;
    }

    // Get raw bytes (CAT + LEN + Records)
    [[nodiscard]] std::span<const uint8_t> data() const noexcept { return data_; }

    // Get records portion only
    [[nodiscard]] std::span<const uint8_t> records() const noexcept {
        if (data_.size() <= kRecordsOffset) return {};
        return std::span(data_).subspan(kRecordsOffset);
    }

    // Check validity
    [[nodiscard]] bool isValid() const noexcept { return !data_.empty(); }

    // Move semantics for efficiency
    [[nodiscard]] std::vector<uint8_t> takeData() { return std::move(data_); }

private:
    Category category_{};
    std::vector<uint8_t> data_;
};

// ============================================================================
// Record: Represents a single ASTERIX record within a data block
// ============================================================================

struct Record {
    Category category;
    std::vector<uint8_t> data;  // FSPEC + data items

    [[nodiscard]] std::span<const uint8_t> bytes() const noexcept { return data; }
    [[nodiscard]] size_t size() const noexcept { return data.size(); }
    [[nodiscard]] bool isEmpty() const noexcept { return data.empty(); }
};

// ============================================================================
// FrameInfo: Metadata about a parsed frame
// ============================================================================

struct FrameInfo {
    Category category;
    uint16_t length;
    size_t record_count;
    Timestamp receive_time;
};

} // namespace sentrix::framing
