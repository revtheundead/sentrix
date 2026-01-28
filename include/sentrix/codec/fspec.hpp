// SPDX-License-Identifier: MIT
// SENTRIX - FSPEC (Field Specification) Parser

#pragma once

#include <sentrix/core/error.hpp>
#include <sentrix/core/types.hpp>
#include <sentrix/utils/bit_reader.hpp>
#include <sentrix/utils/bit_writer.hpp>
#include <bitset>
#include <cstdint>
#include <span>
#include <vector>

namespace sentrix::codec {

// ============================================================================
// FSPEC: Field Specification
//
// FSPEC indicates which data items are present in a record.
// Structure: Variable-length sequence of octets
//   Bits 8-2: Presence bits for data items (FRN 1, 2, 3...)
//   Bit 1 (FX): Field Extension bit
//     FX=1: Another FSPEC octet follows
//     FX=0: Last FSPEC octet
//
// Example: FSPEC = [0xF0, 0x81]
//   First octet:  1111 0000 → Items 1,2,3,4 present, FX=0... wait, that's wrong
//   Actually:     1111 0000 → Items 1,2,3,4 present, items 5,6,7 absent, FX=0
//
// Correction: Let me re-read the ASTERIX spec.
// In ASTERIX, each octet has:
//   Bit 8 (MSB): FRN 1 (first octet), FRN 8 (second octet), etc.
//   Bit 7: FRN 2, FRN 9, etc.
//   ...
//   Bit 2: FRN 7, FRN 14, etc.
//   Bit 1 (LSB): FX - Extension indicator
//
// So 7 data item bits + 1 FX bit per octet.
// ============================================================================

constexpr size_t kFspecBitsPerOctet = 7;  // Bits for data items per octet
constexpr size_t kMaxFspecOctets = 8;     // Practical limit (56 data items)
constexpr size_t kMaxDataItems = kMaxFspecOctets * kFspecBitsPerOctet;

class Fspec {
public:
    Fspec() = default;

    // ========================================================================
    // Parsing
    // ========================================================================

    // Parse FSPEC from byte span
    // Returns number of bytes consumed, or error
    static Result<Fspec> parse(std::span<const uint8_t> data);

    // Parse from BitReader
    static Result<Fspec> parse(utils::BitReader& reader);

    // ========================================================================
    // Presence checks
    // ========================================================================

    // Check if FRN (1-based) is present
    [[nodiscard]] bool isPresent(FieldRefNumber frn) const noexcept {
        auto idx = value(frn);
        if (idx == 0 || idx > kMaxDataItems) return false;
        return presence_.test(idx - 1);
    }

    // Check by raw index (1-based for consistency with specs)
    [[nodiscard]] bool isPresent(size_t frn) const noexcept {
        if (frn == 0 || frn > kMaxDataItems) return false;
        return presence_.test(frn - 1);
    }

    // Get list of present FRNs (in order)
    [[nodiscard]] std::vector<FieldRefNumber> presentItems() const;

    // Count of present items
    [[nodiscard]] size_t presentCount() const noexcept {
        return presence_.count();
    }

    // ========================================================================
    // Building
    // ========================================================================

    // Set FRN presence (1-based)
    void setPresent(FieldRefNumber frn, bool present = true) {
        auto idx = value(frn);
        if (idx > 0 && idx <= kMaxDataItems) {
            presence_.set(idx - 1, present);
        }
    }

    void setPresent(size_t frn, bool present = true) {
        if (frn > 0 && frn <= kMaxDataItems) {
            presence_.set(frn - 1, present);
        }
    }

    // Clear all
    void clear() noexcept { presence_.reset(); }

    // ========================================================================
    // Encoding
    // ========================================================================

    // Get encoded FSPEC bytes
    [[nodiscard]] std::vector<uint8_t> encode() const;

    // Encode to BitWriter
    void encode(utils::BitWriter& writer) const;

    // Get encoded size in bytes
    [[nodiscard]] size_t encodedSize() const noexcept;

    // ========================================================================
    // Queries
    // ========================================================================

    // Get raw bytes from last parse
    [[nodiscard]] std::span<const uint8_t> rawBytes() const noexcept {
        return raw_bytes_;
    }

    [[nodiscard]] size_t byteLength() const noexcept {
        return raw_bytes_.size();
    }

    // Highest FRN present
    [[nodiscard]] size_t highestFrn() const noexcept;

    // ========================================================================
    // Iteration
    // ========================================================================

    // Iterator over present FRNs
    class Iterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type = FieldRefNumber;
        using difference_type = std::ptrdiff_t;
        using pointer = const FieldRefNumber*;
        using reference = FieldRefNumber;

        Iterator(const std::bitset<kMaxDataItems>& bits, size_t pos)
            : bits_(&bits), pos_(pos) {
            advanceToNext();
        }

        reference operator*() const { return frn(static_cast<uint8_t>(pos_ + 1)); }

        Iterator& operator++() {
            ++pos_;
            advanceToNext();
            return *this;
        }

        Iterator operator++(int) {
            Iterator tmp = *this;
            ++(*this);
            return tmp;
        }

        bool operator==(const Iterator& other) const {
            return pos_ == other.pos_;
        }

        bool operator!=(const Iterator& other) const {
            return !(*this == other);
        }

    private:
        void advanceToNext() {
            while (pos_ < kMaxDataItems && !bits_->test(pos_)) {
                ++pos_;
            }
        }

        const std::bitset<kMaxDataItems>* bits_;
        size_t pos_;
    };

    [[nodiscard]] Iterator begin() const { return Iterator(presence_, 0); }
    [[nodiscard]] Iterator end() const { return Iterator(presence_, kMaxDataItems); }

private:
    std::bitset<kMaxDataItems> presence_;
    std::vector<uint8_t> raw_bytes_;  // Original bytes from parsing
};

// ============================================================================
// FspecBuilder: Fluent builder for FSPEC
// ============================================================================

class FspecBuilder {
public:
    FspecBuilder& set(FieldRefNumber frn) {
        fspec_.setPresent(frn);
        return *this;
    }

    FspecBuilder& set(std::initializer_list<uint8_t> frns) {
        for (auto f : frns) {
            fspec_.setPresent(f);
        }
        return *this;
    }

    [[nodiscard]] Fspec build() const { return fspec_; }

    [[nodiscard]] std::vector<uint8_t> encode() const {
        return fspec_.encode();
    }

private:
    Fspec fspec_;
};

} // namespace sentrix::codec
