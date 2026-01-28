// SPDX-License-Identifier: MIT
// SENTRIX - Bit-level Reader

#pragma once

#include <sentrix/utils/endian.hpp>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>

namespace sentrix::utils {

// ============================================================================
// BitReader: Efficient bit-level parsing for ASTERIX data items
//
// ASTERIX uses big-endian bit ordering:
// - Bit 8 (MSB) is the first bit of each octet
// - Bit 1 (LSB) is the last bit of each octet
// ============================================================================

class BitReader {
public:
    explicit BitReader(std::span<const uint8_t> data) noexcept
        : data_(data), byte_pos_(0), bit_pos_(0) {}

    // Reset to beginning
    void reset() noexcept {
        byte_pos_ = 0;
        bit_pos_ = 0;
    }

    // Current position
    [[nodiscard]] size_t bytePosition() const noexcept { return byte_pos_; }
    [[nodiscard]] size_t bitPosition() const noexcept { return bit_pos_; }
    [[nodiscard]] size_t totalBitPosition() const noexcept {
        return byte_pos_ * 8 + bit_pos_;
    }

    // Remaining data
    [[nodiscard]] size_t remainingBytes() const noexcept {
        if (byte_pos_ >= data_.size()) return 0;
        return data_.size() - byte_pos_ - (bit_pos_ > 0 ? 1 : 0);
    }

    [[nodiscard]] size_t remainingBits() const noexcept {
        if (byte_pos_ >= data_.size()) return 0;
        return (data_.size() - byte_pos_) * 8 - bit_pos_;
    }

    [[nodiscard]] bool hasRemaining(size_t bytes) const noexcept {
        return remainingBytes() >= bytes;
    }

    [[nodiscard]] bool hasBitsRemaining(size_t bits) const noexcept {
        return remainingBits() >= bits;
    }

    [[nodiscard]] bool atEnd() const noexcept {
        return byte_pos_ >= data_.size();
    }

    // ========================================================================
    // Bit-level reading
    // ========================================================================

    // Read a single bit (returns 0 or 1)
    [[nodiscard]] std::optional<uint8_t> readBit() noexcept {
        if (byte_pos_ >= data_.size()) return std::nullopt;

        uint8_t bit = (data_[byte_pos_] >> (7 - bit_pos_)) & 0x01;
        advance(1);
        return bit;
    }

    // Read up to 64 bits as unsigned
    [[nodiscard]] std::optional<uint64_t> readBits(size_t count) noexcept {
        if (count == 0) return 0;
        if (count > 64) return std::nullopt;
        if (!hasBitsRemaining(count)) return std::nullopt;

        uint64_t result = 0;
        size_t remaining = count;

        while (remaining > 0) {
            size_t bits_in_byte = 8 - bit_pos_;
            size_t bits_to_read = std::min(remaining, bits_in_byte);

            // Handle bits_to_read == 8 to avoid shift overflow (1U << 8 is UB for 8-bit result)
            uint8_t mask = (bits_to_read >= 8) ? 0xFF
                           : static_cast<uint8_t>((1U << bits_to_read) - 1);
            uint8_t shift = static_cast<uint8_t>(bits_in_byte - bits_to_read);
            uint8_t bits = (data_[byte_pos_] >> shift) & mask;

            result = (result << bits_to_read) | bits;
            remaining -= bits_to_read;
            advance(bits_to_read);
        }

        return result;
    }

    // Read bits as signed (two's complement)
    [[nodiscard]] std::optional<int64_t> readSignedBits(size_t count) noexcept {
        if (count == 0) return 0;

        auto val = readBits(count);
        if (!val) return std::nullopt;

        // For 64 bits, the value already represents the full int64_t range
        if (count >= 64) {
            return static_cast<int64_t>(*val);
        }

        // Sign extend: check if sign bit (MSB of the count-bit value) is set
        uint64_t sign_bit = 1ULL << (count - 1);
        if (*val & sign_bit) {
            // Set all bits above 'count' to 1 for negative values
            uint64_t extension_mask = ~((1ULL << count) - 1);
            *val |= extension_mask;
        }
        return static_cast<int64_t>(*val);
    }

    // ========================================================================
    // Byte-level reading (must be byte-aligned or will align first)
    // ========================================================================

    // Skip to next byte boundary
    void alignToByte() noexcept {
        if (bit_pos_ > 0) {
            byte_pos_++;
            bit_pos_ = 0;
        }
    }

    // Check if currently byte-aligned
    [[nodiscard]] bool isByteAligned() const noexcept {
        return bit_pos_ == 0;
    }

    // Read single byte (auto-aligns)
    [[nodiscard]] std::optional<uint8_t> readU8() noexcept {
        alignToByte();
        if (byte_pos_ >= data_.size()) return std::nullopt;
        return data_[byte_pos_++];
    }

    // Read 2 bytes big-endian
    [[nodiscard]] std::optional<uint16_t> readU16() noexcept {
        alignToByte();
        if (byte_pos_ + 2 > data_.size()) return std::nullopt;
        uint16_t val = utils::readU16BE(data_, byte_pos_);
        byte_pos_ += 2;
        return val;
    }

    // Read 3 bytes big-endian (24-bit)
    [[nodiscard]] std::optional<uint32_t> readU24() noexcept {
        alignToByte();
        if (byte_pos_ + 3 > data_.size()) return std::nullopt;
        uint32_t val = utils::readU24BE(data_, byte_pos_);
        byte_pos_ += 3;
        return val;
    }

    // Read 4 bytes big-endian
    [[nodiscard]] std::optional<uint32_t> readU32() noexcept {
        alignToByte();
        if (byte_pos_ + 4 > data_.size()) return std::nullopt;
        uint32_t val = utils::readU32BE(data_, byte_pos_);
        byte_pos_ += 4;
        return val;
    }

    // Read 6 bytes big-endian (48-bit)
    [[nodiscard]] std::optional<uint64_t> readU48() noexcept {
        alignToByte();
        if (byte_pos_ + 6 > data_.size()) return std::nullopt;
        uint64_t val = utils::readU48BE(data_, byte_pos_);
        byte_pos_ += 6;
        return val;
    }

    // Signed variants
    [[nodiscard]] std::optional<int8_t> readI8() noexcept {
        auto val = readU8();
        if (!val) return std::nullopt;
        return static_cast<int8_t>(*val);
    }

    [[nodiscard]] std::optional<int16_t> readI16() noexcept {
        auto val = readU16();
        if (!val) return std::nullopt;
        return static_cast<int16_t>(*val);
    }

    [[nodiscard]] std::optional<int32_t> readI24() noexcept {
        alignToByte();
        if (byte_pos_ + 3 > data_.size()) return std::nullopt;
        int32_t val = utils::readI24BE(data_, byte_pos_);
        byte_pos_ += 3;
        return val;
    }

    [[nodiscard]] std::optional<int32_t> readI32() noexcept {
        auto val = readU32();
        if (!val) return std::nullopt;
        return static_cast<int32_t>(*val);
    }

    // ========================================================================
    // Span/slice reading
    // ========================================================================

    // Read N bytes as a span (zero-copy)
    [[nodiscard]] std::optional<std::span<const uint8_t>> readBytes(size_t count) noexcept {
        alignToByte();
        if (byte_pos_ + count > data_.size()) return std::nullopt;
        auto result = data_.subspan(byte_pos_, count);
        byte_pos_ += count;
        return result;
    }

    // Peek at next byte without consuming
    [[nodiscard]] std::optional<uint8_t> peekU8() const noexcept {
        size_t pos = byte_pos_ + (bit_pos_ > 0 ? 1 : 0);
        if (pos >= data_.size()) return std::nullopt;
        return data_[pos];
    }

    // Get remaining data as span
    [[nodiscard]] std::span<const uint8_t> remainingData() const noexcept {
        size_t pos = byte_pos_ + (bit_pos_ > 0 ? 1 : 0);
        if (pos >= data_.size()) return {};
        return data_.subspan(pos);
    }

    // ========================================================================
    // ASTERIX-specific helpers
    // ========================================================================

    // Read ASTERIX "IA5" string (6-bit characters)
    [[nodiscard]] std::optional<std::string> readIA5String(size_t char_count) noexcept {
        std::string result;
        result.reserve(char_count);

        for (size_t i = 0; i < char_count; ++i) {
            auto ch = readBits(6);
            if (!ch) return std::nullopt;

            // IA5 encoding: 0-31 -> ' ' to '?', 32-63 -> '@' to '_'
            // Simplified: add 32 to get ASCII
            result.push_back(static_cast<char>(*ch + 32));
        }
        return result;
    }

    // Read ICAO 24-bit aircraft address
    [[nodiscard]] std::optional<uint32_t> readICAOAddress() noexcept {
        return readU24();
    }

    // Read Mode 3/A code (octal, 12 bits)
    [[nodiscard]] std::optional<uint16_t> readMode3A() noexcept {
        auto val = readBits(12);
        if (!val) return std::nullopt;
        return static_cast<uint16_t>(*val);
    }

    // Skip bits
    void skipBits(size_t count) noexcept {
        advance(count);
    }

    // Skip bytes
    void skipBytes(size_t count) noexcept {
        alignToByte();
        byte_pos_ += count;
        if (byte_pos_ > data_.size()) {
            byte_pos_ = data_.size();
        }
    }

private:
    void advance(size_t bits) noexcept {
        bit_pos_ += bits;
        byte_pos_ += bit_pos_ / 8;
        bit_pos_ %= 8;
    }

    std::span<const uint8_t> data_;
    size_t byte_pos_;
    size_t bit_pos_;  // 0-7, bit within current byte (0 = MSB)
};

} // namespace sentrix::utils
