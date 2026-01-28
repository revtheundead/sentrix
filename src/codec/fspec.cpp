// SPDX-License-Identifier: MIT
// SENTRIX - FSPEC Implementation

#include <sentrix/codec/fspec.hpp>

namespace sentrix::codec {

// ============================================================================
// Parsing
// ============================================================================

Result<Fspec> Fspec::parse(std::span<const uint8_t> data) {
    if (data.empty()) {
        return std::unexpected(Error(ErrorCode::BufferUnderrun,
            "Empty data for FSPEC parsing"));
    }

    Fspec fspec;
    size_t octet_idx = 0;
    size_t frn = 1;  // Field Reference Number (1-based)

    while (octet_idx < data.size() && octet_idx < kMaxFspecOctets) {
        uint8_t octet = data[octet_idx];
        fspec.raw_bytes_.push_back(octet);

        // Process bits 8-2 (7 data item presence indicators)
        for (int bit = 7; bit >= 1; --bit) {
            bool present = (octet >> bit) & 0x01;
            if (present) {
                fspec.presence_.set(frn - 1);
            }
            ++frn;
        }

        // Check FX bit (ASTERIX bit 1 = code bit 0, the LSB)
        bool fx = octet & 0x01;
        ++octet_idx;

        if (!fx) {
            // No extension, we're done
            break;
        }

        // FX=1 but no more data
        if (octet_idx >= data.size()) {
            return std::unexpected(Error(ErrorCode::MalformedFspec,
                "FSPEC FX bit set but no more data available"));
        }
    }

    if (octet_idx >= kMaxFspecOctets && (data[octet_idx - 1] & 0x01)) {
        return std::unexpected(Error(ErrorCode::MalformedFspec,
            "FSPEC exceeds maximum allowed length"));
    }

    return fspec;
}

Result<Fspec> Fspec::parse(utils::BitReader& reader) {
    auto remaining = reader.remainingData();
    auto result = parse(remaining);
    if (result) {
        reader.skipBytes(result->byteLength());
    }
    return result;
}

// ============================================================================
// Queries
// ============================================================================

std::vector<FieldRefNumber> Fspec::presentItems() const {
    std::vector<FieldRefNumber> result;
    result.reserve(presence_.count());

    for (size_t i = 0; i < kMaxDataItems; ++i) {
        if (presence_.test(i)) {
            result.push_back(frn(static_cast<uint8_t>(i + 1)));
        }
    }

    return result;
}

size_t Fspec::highestFrn() const noexcept {
    for (size_t i = kMaxDataItems; i > 0; --i) {
        if (presence_.test(i - 1)) {
            return i;
        }
    }
    return 0;
}

// ============================================================================
// Encoding
// ============================================================================

std::vector<uint8_t> Fspec::encode() const {
    std::vector<uint8_t> result;

    // Determine how many octets we need
    size_t highest = highestFrn();
    if (highest == 0) {
        // No items present - return single octet with all zeros
        result.push_back(0x00);
        return result;
    }

    // Calculate required octets: ceil(highest / 7)
    size_t required_octets = (highest + 6) / 7;

    for (size_t octet_idx = 0; octet_idx < required_octets; ++octet_idx) {
        uint8_t octet = 0;

        // Set presence bits (bits 8-2)
        for (size_t bit = 0; bit < 7; ++bit) {
            size_t frn_idx = octet_idx * 7 + bit;
            if (frn_idx < kMaxDataItems && presence_.test(frn_idx)) {
                octet |= static_cast<uint8_t>(1 << (7 - bit));
            }
        }

        // Set FX bit if more octets follow
        if (octet_idx < required_octets - 1) {
            octet |= 0x01;
        }

        result.push_back(octet);
    }

    return result;
}

void Fspec::encode(utils::BitWriter& writer) const {
    auto bytes = encode();
    writer.writeBytes(bytes);
}

size_t Fspec::encodedSize() const noexcept {
    size_t highest = highestFrn();
    if (highest == 0) return 1;
    return (highest + 6) / 7;
}

} // namespace sentrix::codec
