// SPDX-License-Identifier: MIT
// SENTRIX - Endian Utilities

#pragma once

#include <bit>
#include <cassert>
#include <concepts>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <span>

namespace sentrix::utils {

// ============================================================================
// Byte Order Detection
// ============================================================================

[[nodiscard]] constexpr bool isLittleEndian() noexcept {
    return std::endian::native == std::endian::little;
}

[[nodiscard]] constexpr bool isBigEndian() noexcept {
    return std::endian::native == std::endian::big;
}

// ============================================================================
// Byte Swap Operations
// ============================================================================

[[nodiscard]] constexpr uint16_t byteSwap(uint16_t value) noexcept {
    return static_cast<uint16_t>((value << 8) | (value >> 8));
}

[[nodiscard]] constexpr uint32_t byteSwap(uint32_t value) noexcept {
    return ((value & 0x000000FFU) << 24) |
           ((value & 0x0000FF00U) << 8)  |
           ((value & 0x00FF0000U) >> 8)  |
           ((value & 0xFF000000U) >> 24);
}

[[nodiscard]] constexpr uint64_t byteSwap(uint64_t value) noexcept {
    return ((value & 0x00000000000000FFULL) << 56) |
           ((value & 0x000000000000FF00ULL) << 40) |
           ((value & 0x0000000000FF0000ULL) << 24) |
           ((value & 0x00000000FF000000ULL) << 8)  |
           ((value & 0x000000FF00000000ULL) >> 8)  |
           ((value & 0x0000FF0000000000ULL) >> 24) |
           ((value & 0x00FF000000000000ULL) >> 40) |
           ((value & 0xFF00000000000000ULL) >> 56);
}

// ============================================================================
// Network Byte Order (Big Endian) Conversions
// ============================================================================

template<std::unsigned_integral T>
[[nodiscard]] constexpr T hostToNetwork(T value) noexcept {
    if constexpr (std::endian::native == std::endian::little) {
        return byteSwap(value);
    } else {
        return value;
    }
}

template<std::unsigned_integral T>
[[nodiscard]] constexpr T networkToHost(T value) noexcept {
    return hostToNetwork(value); // Symmetric operation
}

// ============================================================================
// Read/Write from byte buffers (Big Endian / Network Order)
// ASTERIX uses big-endian (network byte order)
//
// NOTE: These "fast" read functions check bounds and abort on violation.
// For checked access that returns std::optional, use tryReadU8, tryReadU16BE, etc.
// ============================================================================

namespace detail {
    // Bounds check that works in both debug and release builds
    // Calls std::abort() on failure to avoid undefined behavior
    inline void checkBounds(bool condition, [[maybe_unused]] const char* msg) {
        assert(condition && msg);
        if (!condition) {
            std::abort();
        }
    }
}

[[nodiscard]] inline uint8_t readU8(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    detail::checkBounds(offset < data.size(), "readU8: offset out of bounds");
    return data[offset];
}

[[nodiscard]] inline uint16_t readU16BE(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    detail::checkBounds(offset + 2 <= data.size(), "readU16BE: offset out of bounds");
    return static_cast<uint16_t>(
        (static_cast<uint16_t>(data[offset]) << 8) |
         static_cast<uint16_t>(data[offset + 1])
    );
}

[[nodiscard]] inline uint32_t readU24BE(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    detail::checkBounds(offset + 3 <= data.size(), "readU24BE: offset out of bounds");
    return (static_cast<uint32_t>(data[offset]) << 16) |
           (static_cast<uint32_t>(data[offset + 1]) << 8) |
            static_cast<uint32_t>(data[offset + 2]);
}

[[nodiscard]] inline uint32_t readU32BE(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    detail::checkBounds(offset + 4 <= data.size(), "readU32BE: offset out of bounds");
    return (static_cast<uint32_t>(data[offset]) << 24) |
           (static_cast<uint32_t>(data[offset + 1]) << 16) |
           (static_cast<uint32_t>(data[offset + 2]) << 8) |
            static_cast<uint32_t>(data[offset + 3]);
}

[[nodiscard]] inline uint64_t readU48BE(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    detail::checkBounds(offset + 6 <= data.size(), "readU48BE: offset out of bounds");
    return (static_cast<uint64_t>(data[offset]) << 40) |
           (static_cast<uint64_t>(data[offset + 1]) << 32) |
           (static_cast<uint64_t>(data[offset + 2]) << 24) |
           (static_cast<uint64_t>(data[offset + 3]) << 16) |
           (static_cast<uint64_t>(data[offset + 4]) << 8) |
            static_cast<uint64_t>(data[offset + 5]);
}

[[nodiscard]] inline uint64_t readU64BE(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    detail::checkBounds(offset + 8 <= data.size(), "readU64BE: offset out of bounds");
    return (static_cast<uint64_t>(data[offset]) << 56) |
           (static_cast<uint64_t>(data[offset + 1]) << 48) |
           (static_cast<uint64_t>(data[offset + 2]) << 40) |
           (static_cast<uint64_t>(data[offset + 3]) << 32) |
           (static_cast<uint64_t>(data[offset + 4]) << 24) |
           (static_cast<uint64_t>(data[offset + 5]) << 16) |
           (static_cast<uint64_t>(data[offset + 6]) << 8) |
            static_cast<uint64_t>(data[offset + 7]);
}

// Signed variants (two's complement)
[[nodiscard]] inline int8_t readI8(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    detail::checkBounds(offset < data.size(), "readI8: offset out of bounds");
    return static_cast<int8_t>(data[offset]);
}

[[nodiscard]] inline int16_t readI16BE(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    return static_cast<int16_t>(readU16BE(data, offset));
}

[[nodiscard]] inline int32_t readI24BE(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    uint32_t val = readU24BE(data, offset);
    // Sign extend from 24 bits
    if (val & 0x800000) {
        val |= 0xFF000000;
    }
    return static_cast<int32_t>(val);
}

[[nodiscard]] inline int32_t readI32BE(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    return static_cast<int32_t>(readU32BE(data, offset));
}

// Write functions
inline void writeU8(std::span<uint8_t> data, uint8_t value, size_t offset = 0) noexcept {
    detail::checkBounds(offset < data.size(), "writeU8: offset out of bounds");
    data[offset] = value;
}

inline void writeU16BE(std::span<uint8_t> data, uint16_t value, size_t offset = 0) noexcept {
    detail::checkBounds(offset + 2 <= data.size(), "writeU16BE: offset out of bounds");
    data[offset]     = static_cast<uint8_t>(value >> 8);
    data[offset + 1] = static_cast<uint8_t>(value);
}

inline void writeU24BE(std::span<uint8_t> data, uint32_t value, size_t offset = 0) noexcept {
    detail::checkBounds(offset + 3 <= data.size(), "writeU24BE: offset out of bounds");
    data[offset]     = static_cast<uint8_t>(value >> 16);
    data[offset + 1] = static_cast<uint8_t>(value >> 8);
    data[offset + 2] = static_cast<uint8_t>(value);
}

inline void writeU32BE(std::span<uint8_t> data, uint32_t value, size_t offset = 0) noexcept {
    detail::checkBounds(offset + 4 <= data.size(), "writeU32BE: offset out of bounds");
    data[offset]     = static_cast<uint8_t>(value >> 24);
    data[offset + 1] = static_cast<uint8_t>(value >> 16);
    data[offset + 2] = static_cast<uint8_t>(value >> 8);
    data[offset + 3] = static_cast<uint8_t>(value);
}

inline void writeU64BE(std::span<uint8_t> data, uint64_t value, size_t offset = 0) noexcept {
    detail::checkBounds(offset + 8 <= data.size(), "writeU64BE: offset out of bounds");
    data[offset]     = static_cast<uint8_t>(value >> 56);
    data[offset + 1] = static_cast<uint8_t>(value >> 48);
    data[offset + 2] = static_cast<uint8_t>(value >> 40);
    data[offset + 3] = static_cast<uint8_t>(value >> 32);
    data[offset + 4] = static_cast<uint8_t>(value >> 24);
    data[offset + 5] = static_cast<uint8_t>(value >> 16);
    data[offset + 6] = static_cast<uint8_t>(value >> 8);
    data[offset + 7] = static_cast<uint8_t>(value);
}

// ============================================================================
// Safe (bounds-checked) read functions for parsing untrusted data
// These return std::nullopt on out-of-bounds access instead of UB
// ============================================================================

[[nodiscard]] inline std::optional<uint8_t> tryReadU8(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    if (offset >= data.size()) return std::nullopt;
    return data[offset];
}

[[nodiscard]] inline std::optional<uint16_t> tryReadU16BE(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    if (offset + 2 > data.size()) return std::nullopt;
    return static_cast<uint16_t>(
        (static_cast<uint16_t>(data[offset]) << 8) |
         static_cast<uint16_t>(data[offset + 1])
    );
}

[[nodiscard]] inline std::optional<uint32_t> tryReadU24BE(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    if (offset + 3 > data.size()) return std::nullopt;
    return (static_cast<uint32_t>(data[offset]) << 16) |
           (static_cast<uint32_t>(data[offset + 1]) << 8) |
            static_cast<uint32_t>(data[offset + 2]);
}

[[nodiscard]] inline std::optional<uint32_t> tryReadU32BE(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    if (offset + 4 > data.size()) return std::nullopt;
    return (static_cast<uint32_t>(data[offset]) << 24) |
           (static_cast<uint32_t>(data[offset + 1]) << 16) |
           (static_cast<uint32_t>(data[offset + 2]) << 8) |
            static_cast<uint32_t>(data[offset + 3]);
}

[[nodiscard]] inline std::optional<uint64_t> tryReadU48BE(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    if (offset + 6 > data.size()) return std::nullopt;
    return (static_cast<uint64_t>(data[offset]) << 40) |
           (static_cast<uint64_t>(data[offset + 1]) << 32) |
           (static_cast<uint64_t>(data[offset + 2]) << 24) |
           (static_cast<uint64_t>(data[offset + 3]) << 16) |
           (static_cast<uint64_t>(data[offset + 4]) << 8) |
            static_cast<uint64_t>(data[offset + 5]);
}

[[nodiscard]] inline std::optional<uint64_t> tryReadU64BE(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    if (offset + 8 > data.size()) return std::nullopt;
    return (static_cast<uint64_t>(data[offset]) << 56) |
           (static_cast<uint64_t>(data[offset + 1]) << 48) |
           (static_cast<uint64_t>(data[offset + 2]) << 40) |
           (static_cast<uint64_t>(data[offset + 3]) << 32) |
           (static_cast<uint64_t>(data[offset + 4]) << 24) |
           (static_cast<uint64_t>(data[offset + 5]) << 16) |
           (static_cast<uint64_t>(data[offset + 6]) << 8) |
            static_cast<uint64_t>(data[offset + 7]);
}

} // namespace sentrix::utils
