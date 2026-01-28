// SPDX-License-Identifier: MIT
// SENTRIX - Frame Assembler (TCP Stream → Frames)

#pragma once

#include <sentrix/core/error.hpp>
#include <sentrix/framing/frame.hpp>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace sentrix::framing {

// ============================================================================
// FrameAssembler: Assembles ASTERIX frames from a TCP byte stream
//
// TCP delivers data as a byte stream, potentially:
// - Splitting frames across multiple read() calls
// - Concatenating multiple frames in a single read()
//
// This class handles reassembly by maintaining internal buffer state.
// ============================================================================

class FrameAssembler {
public:
    // Callback for complete frames
    using FrameCallback = std::function<void(DataBlock)>;

    explicit FrameAssembler(size_t initial_buffer_capacity = 16384);

    // ========================================================================
    // Main interface
    // ========================================================================

    // Feed new data from socket read
    // Returns number of complete frames assembled
    size_t feed(std::span<const uint8_t> data);

    // Set callback for completed frames
    void setFrameCallback(FrameCallback callback) {
        callback_ = std::move(callback);
    }

    // Get completed frames (alternative to callback)
    [[nodiscard]] std::vector<DataBlock> takeFrames();

    // Check if there are complete frames waiting
    [[nodiscard]] bool hasFrames() const noexcept {
        return !completed_frames_.empty();
    }

    // ========================================================================
    // State management
    // ========================================================================

    // Reset assembler state (e.g., after connection reset)
    void reset();

    // Get current buffer size (bytes waiting for more data)
    [[nodiscard]] size_t pendingBytes() const noexcept {
        return buffer_.size();
    }

    // Get number of complete frames waiting
    [[nodiscard]] size_t frameCount() const noexcept {
        return completed_frames_.size();
    }

    // ========================================================================
    // Statistics
    // ========================================================================

    struct Stats {
        uint64_t bytes_received = 0;
        uint64_t frames_assembled = 0;
        uint64_t parse_errors = 0;
        uint64_t bytes_discarded = 0;
    };

    [[nodiscard]] const Stats& stats() const noexcept { return stats_; }
    void resetStats() { stats_ = {}; }

    // ========================================================================
    // Error handling
    // ========================================================================

    // What to do on parse error
    enum class ErrorAction {
        DiscardByte,    // Discard one byte and resync
        DiscardFrame,   // Discard bytes until valid frame start
        Abort           // Stop processing (connection should be reset)
    };

    void setErrorAction(ErrorAction action) { error_action_ = action; }

    // ========================================================================
    // Category validation
    // ========================================================================

    // By default, category 0 is rejected as it is often used as a sentinel value.
    // However, the ASTERIX standard does not explicitly reserve category 0.
    // Call setAllowCategoryZero(true) if your application needs to accept it.
    void setAllowCategoryZero(bool allow) { allow_category_zero_ = allow; }
    [[nodiscard]] bool allowsCategoryZero() const noexcept { return allow_category_zero_; }

private:
    // Try to extract a complete frame from buffer
    // Returns true if a frame was extracted
    bool tryExtractFrame();

    // Attempt to resync after error
    void resync();

    // Validate frame header
    [[nodiscard]] Result<size_t> validateFrameHeader() const;

    std::vector<uint8_t> buffer_;
    std::vector<DataBlock> completed_frames_;
    FrameCallback callback_;
    ErrorAction error_action_ = ErrorAction::DiscardByte;
    bool allow_category_zero_ = false;
    Stats stats_;
};

} // namespace sentrix::framing
