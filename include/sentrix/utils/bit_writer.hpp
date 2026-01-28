// SPDX-License-Identifier: MIT
// SENTRIX - Bit-level Writer

#pragma once

#include <sentrix/utils/endian.hpp>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace sentrix::utils {

// ============================================================================
// BitWriter: Efficient bit-level encoding for ASTERIX data items
//
// Builds data in big-endian bit order (ASTERIX standard)
// ============================================================================

class BitWriter {
public:
    explicit BitWriter(size_t initial_capacity = 256)
        : bit_pos_(0), overflow_(false) {
        data_.reserve(initial_capacity);
    }

    // Write to existing buffer (must have sufficient capacity)
    // Check hasOverflowed() after writing to detect if buffer was too small
    explicit BitWriter(std::span<uint8_t> buffer)
        : external_buffer_(buffer), bit_pos_(0), use_external_(true), overflow_(false) {}

    // ========================================================================
    // Bit-level writing
    // ========================================================================

    // Write a single bit
    // For external buffers, sets overflow flag if buffer is full
    void writeBit(bool bit) {
        if (use_external_) {
            size_t byte_idx = currentByteIndex();
            if (byte_idx >= external_buffer_.size()) {
                overflow_ = true;
                return;  // Don't advance bit_pos_ on overflow
            }

            if (bit_pos_ % 8 == 0) {
                external_buffer_[byte_idx] = 0;
            }

            if (bit) {
                size_t bit_in_byte = 7 - (bit_pos_ % 8);
                external_buffer_[byte_idx] |= static_cast<uint8_t>(1U << bit_in_byte);
            }
        } else {
            ensureCapacity(1);

            if (bit_pos_ % 8 == 0) {
                data_.push_back(0);
            }

            if (bit) {
                size_t byte_idx = currentByteIndex();
                size_t bit_in_byte = 7 - (bit_pos_ % 8);
                data_[byte_idx] |= static_cast<uint8_t>(1U << bit_in_byte);
            }
        }
        bit_pos_++;
    }

    // Write up to 64 bits from value (MSB first)
    void writeBits(uint64_t value, size_t count) {
        if (count == 0 || count > 64) return;

        for (size_t i = count; i > 0; --i) {
            writeBit((value >> (i - 1)) & 1);
            if (overflow_) return;  // Stop on overflow (Bug #5 fix)
        }
    }

    // Write signed value (two's complement)
    void writeSignedBits(int64_t value, size_t count) {
        writeBits(static_cast<uint64_t>(value), count);
    }

    // ========================================================================
    // Byte-level writing
    // ========================================================================

    // Pad to next byte boundary with zeros
    void alignToByte() {
        while (bit_pos_ % 8 != 0) {
            writeBit(false);
        }
    }

    // Check alignment
    [[nodiscard]] bool isByteAligned() const noexcept {
        return bit_pos_ % 8 == 0;
    }

    // Write single byte
    // For external buffers, sets overflow flag if buffer is full
    void writeU8(uint8_t value) {
        alignToByte();
        if (use_external_) {
            size_t byte_idx = currentByteIndex();
            if (byte_idx >= external_buffer_.size()) {
                overflow_ = true;
                return;  // Don't advance bit_pos_ on overflow
            }
            external_buffer_[byte_idx] = value;
        } else {
            data_.push_back(value);
        }
        bit_pos_ += 8;
    }

    // Write 2 bytes big-endian
    void writeU16(uint16_t value) {
        writeU8(static_cast<uint8_t>(value >> 8));
        writeU8(static_cast<uint8_t>(value));
    }

    // Write 3 bytes big-endian (24-bit)
    void writeU24(uint32_t value) {
        writeU8(static_cast<uint8_t>(value >> 16));
        writeU8(static_cast<uint8_t>(value >> 8));
        writeU8(static_cast<uint8_t>(value));
    }

    // Write 4 bytes big-endian
    void writeU32(uint32_t value) {
        writeU8(static_cast<uint8_t>(value >> 24));
        writeU8(static_cast<uint8_t>(value >> 16));
        writeU8(static_cast<uint8_t>(value >> 8));
        writeU8(static_cast<uint8_t>(value));
    }

    // Write 6 bytes big-endian (48-bit)
    void writeU48(uint64_t value) {
        writeU8(static_cast<uint8_t>(value >> 40));
        writeU8(static_cast<uint8_t>(value >> 32));
        writeU8(static_cast<uint8_t>(value >> 24));
        writeU8(static_cast<uint8_t>(value >> 16));
        writeU8(static_cast<uint8_t>(value >> 8));
        writeU8(static_cast<uint8_t>(value));
    }

    // Write 8 bytes big-endian
    void writeU64(uint64_t value) {
        writeU8(static_cast<uint8_t>(value >> 56));
        writeU8(static_cast<uint8_t>(value >> 48));
        writeU8(static_cast<uint8_t>(value >> 40));
        writeU8(static_cast<uint8_t>(value >> 32));
        writeU8(static_cast<uint8_t>(value >> 24));
        writeU8(static_cast<uint8_t>(value >> 16));
        writeU8(static_cast<uint8_t>(value >> 8));
        writeU8(static_cast<uint8_t>(value));
    }

    // Signed variants
    void writeI8(int8_t value) { writeU8(static_cast<uint8_t>(value)); }
    void writeI16(int16_t value) { writeU16(static_cast<uint16_t>(value)); }
    void writeI24(int32_t value) { writeU24(static_cast<uint32_t>(value)); }
    void writeI32(int32_t value) { writeU32(static_cast<uint32_t>(value)); }

    // ========================================================================
    // Bulk writing
    // ========================================================================

    // Write raw bytes
    void writeBytes(std::span<const uint8_t> bytes) {
        alignToByte();
        for (uint8_t b : bytes) {
            writeU8(b);
        }
    }

    // Write a byte multiple times
    void writeRepeated(uint8_t value, size_t count) {
        alignToByte();
        for (size_t i = 0; i < count; ++i) {
            writeU8(value);
        }
    }

    // ========================================================================
    // ASTERIX-specific helpers
    // ========================================================================

    // Write IA5 string (6-bit per character)
    void writeIA5String(std::string_view str, size_t padded_length = 0) {
        size_t len = padded_length > 0 ? padded_length : str.size();
        for (size_t i = 0; i < len; ++i) {
            char ch = i < str.size() ? str[i] : ' ';
            // IA5: subtract 32 to get 6-bit value
            uint8_t val = static_cast<uint8_t>(ch >= 32 ? ch - 32 : 0);
            writeBits(val & 0x3F, 6);
        }
    }

    // Write ICAO 24-bit address
    void writeICAOAddress(uint32_t address) {
        writeU24(address);
    }

    // Write Mode 3/A code (12 bits)
    void writeMode3A(uint16_t code) {
        writeBits(code, 12);
    }

    // ========================================================================
    // Output
    // ========================================================================

    // Get written data (finalizes by aligning to byte)
    [[nodiscard]] std::vector<uint8_t> finalize() {
        alignToByte();
        return std::move(data_);
    }

    // Get current data without finalizing
    [[nodiscard]] std::span<const uint8_t> data() const noexcept {
        if (use_external_) {
            return external_buffer_.subspan(0, currentByteIndex());
        }
        return data_;
    }

    // Get written size in bytes (rounds up for partial byte)
    [[nodiscard]] size_t sizeBytes() const noexcept {
        return (bit_pos_ + 7) / 8;
    }

    // Get written size in bits
    [[nodiscard]] size_t sizeBits() const noexcept {
        return bit_pos_;
    }

    // Check if external buffer overflowed (writes were truncated)
    [[nodiscard]] bool hasOverflowed() const noexcept {
        return overflow_;
    }

    // Clear and reset
    void clear() {
        if (!use_external_) {
            data_.clear();
        }
        bit_pos_ = 0;
        overflow_ = false;
    }

    // Reserve capacity
    void reserve(size_t bytes) {
        if (!use_external_) {
            data_.reserve(bytes);
        }
    }

private:
    [[nodiscard]] size_t currentByteIndex() const noexcept {
        return bit_pos_ / 8;
    }

    void ensureCapacity(size_t additional_bits) {
        if (!use_external_) {
            size_t needed_bytes = (bit_pos_ + additional_bits + 7) / 8;
            if (data_.capacity() < needed_bytes) {
                data_.reserve(std::max(needed_bytes, data_.capacity() * 2));
            }
        }
    }

    std::vector<uint8_t> data_;
    std::span<uint8_t> external_buffer_;
    size_t bit_pos_;
    bool use_external_ = false;
    bool overflow_ = false;  // Set when external buffer write fails due to insufficient space
};

} // namespace sentrix::utils
