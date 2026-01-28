// SPDX-License-Identifier: MIT
// SENTRIX - Generic Codec Implementation

#include <sentrix/spec/generic_codec.hpp>
#include <sentrix/spec/condition_evaluator.hpp>
#include <sentrix/codec/codec_base.hpp>
#include <sentrix/codec/data_item.hpp>
#include <sentrix/codec/field_id.hpp>
#include <sentrix/codec/fspec.hpp>
#include <cmath>
#include <chrono>
#include <format>
#include <set>

namespace sentrix::spec {

using namespace codec;

// ============================================================================
// Helper Functions
// ============================================================================

namespace {

/// Convert ParseContext to DecodedItems map for condition evaluation
/// Uses pointers to avoid copying ParsedDataItem objects
ConditionEvaluator::DecodedItems contextToDecodedItems(const ParseContext& ctx) {
    ConditionEvaluator::DecodedItems result;

    // Store pointers to parsed items (O(n) where n is actual item count)
    for (const auto& [num, item] : ctx.parsedItems()) {
        result[value(num)] = &item;
    }

    return result;
}

/// Select the appropriate variation based on conditions
const ItemVariation* selectVariation(
    const DataItemSpec& item_spec,
    const ParseContext& ctx)
{
    if (item_spec.conditional_variations.empty()) {
        return &item_spec.variation;
    }

    auto decoded_items = contextToDecodedItems(ctx);

    // Evaluate each conditional variation in order
    for (const auto& cv : item_spec.conditional_variations) {
        if (ConditionEvaluator::evaluate(cv.condition, decoded_items)) {
            return &cv.variation;
        }
    }

    // No condition matched, use default variation
    return &item_spec.variation;
}

/// Safe bit mask creation (avoids UB for bit_size >= 64 or bit_size == 0)
inline uint64_t safeBitMask(uint16_t bit_size) noexcept {
    if (bit_size == 0) return 0;
    if (bit_size >= 64) return ~0ULL;
    return (1ULL << bit_size) - 1;
}

/// Safe sign bit calculation (avoids UB for bit_size == 0 or >= 64)
inline uint64_t safeSignBit(uint16_t bit_size) noexcept {
    if (bit_size == 0 || bit_size > 64) return 0;
    return 1ULL << (bit_size - 1);
}

/// Safe sign extension mask (avoids UB for bit_size >= 64)
inline uint64_t safeSignExtendMask(uint16_t bit_size) noexcept {
    if (bit_size == 0 || bit_size >= 64) return 0;
    return ~0ULL << bit_size;
}

/// Convert VariationType to DataItemType
DataItemType toDataItemType(VariationType type) {
    switch (type) {
        case VariationType::Element:
        case VariationType::Group:
            return DataItemType::Fixed;
        case VariationType::Extended:
            return DataItemType::Extended;
        case VariationType::Repetitive:
            return DataItemType::Repetitive;
        case VariationType::Compound:
            return DataItemType::Compound;
        case VariationType::Explicit:
            return DataItemType::Explicit;
    }
    return DataItemType::Fixed;
}

/// Calculate fixed size in bytes from bit size
size_t bitsToBytes(uint16_t bits) {
    return (bits + 7) / 8;
}

// Forward declarations for encoding functions (needed by encodeSubfieldVariation)
Result<void> encodeGroupFields(utils::BitWriter& writer, const ParsedDataItem& item,
                                const ItemVariation& variation);
Result<void> encodeExtended(utils::BitWriter& writer, const ParsedDataItem& item,
                             const ItemVariation& variation);
Result<void> encodeRepetitive(utils::BitWriter& writer, const ParsedDataItem& item,
                               const ItemVariation& variation);
Result<void> encodeCompound(utils::BitWriter& writer, const ParsedDataItem& item,
                             const ItemVariation& variation);
Result<void> encodeExplicit(utils::BitWriter& writer, const ParsedDataItem& item,
                             const ItemVariation& variation);

/// Check if a value is in a table
bool tableContainsValue(const std::vector<std::pair<int64_t, std::string>>& table, int64_t value) {
    for (const auto& [table_val, name] : table) {
        if (table_val == value) return true;
    }
    return false;
}

/// Parse fields from a Group variation
Result<ParsedDataItem> parseGroupFields(
    utils::BitReader& reader,
    const ItemVariation& variation,
    const DataItemSpec& item_spec,
    ParseContext& ctx)
{
    ParsedDataItem result;
    result.number = di(item_spec.number);
    result.name = item_spec.name;

    // Calculate total bits: try bit_size first, then sum fields as fallback
    size_t total_bits = variation.bit_size;
    if (total_bits == 0) {
        // Fallback: sum all field bit_sizes (works for both Element and Group)
        for (const auto& field : variation.fields) {
            total_bits += field.bit_size;
        }
    }
    size_t total_bytes = bitsToBytes(static_cast<uint16_t>(total_bits));

    // Read raw data
    if (reader.remainingBytes() < total_bytes) {
        return std::unexpected(Error(
            ErrorCode::UnexpectedEndOfData,
            std::format("Not enough data for item {}: need {} bytes, have {}",
                        item_spec.number, total_bytes, reader.remainingBytes())
        ));
    }

    result.raw_data.resize(total_bytes);
    for (size_t i = 0; i < total_bytes; ++i) {
        auto byte_opt = reader.readBits(8);
        if (!byte_opt) {
            return std::unexpected(Error(ErrorCode::UnexpectedEndOfData,
                std::format("Failed to read byte {} of item {}", i, item_spec.number)));
        }
        result.raw_data[i] = static_cast<uint8_t>(*byte_opt);
    }

    // Parse fields from raw data
    utils::BitReader field_reader(result.raw_data);

    for (const auto& field_spec : variation.fields) {
        if (field_spec.is_spare) {
            // Check if spare bits are non-zero
            auto spare_opt = field_reader.readBits(field_spec.bit_size);
            if (spare_opt && *spare_opt != 0) {
                ctx.addWarning(DecodeWarningType::ReservedBitsSet, di(item_spec.number),
                    std::format("Spare bits are non-zero (value={})", *spare_opt));
            }
            continue;
        }
        if (field_spec.is_fx) {
            field_reader.skipBits(field_spec.bit_size);
            continue;
        }

        FieldId fid = fieldId(field_spec.name);
        auto raw_opt = field_reader.readBits(field_spec.bit_size);
        if (!raw_opt) continue;  // Field not present
        uint64_t raw_value = *raw_opt;

        // Convert based on content type
        switch (field_spec.content.type) {
            case ContentType::Raw:
            case ContentType::Unsigned:
            case ContentType::StringOctal:
                result.fields[fid] = FieldValue(raw_value);
                break;

            case ContentType::Signed: {
                // Convert to signed with sign extension
                int64_t signed_val = static_cast<int64_t>(raw_value);
                if (field_spec.bit_size > 0 && field_spec.bit_size < 64) {
                    uint64_t sign_bit = safeSignBit(field_spec.bit_size);
                    if (raw_value & sign_bit) {
                        signed_val = static_cast<int64_t>(raw_value | safeSignExtendMask(field_spec.bit_size));
                    }
                }
                result.fields[fid] = FieldValue(signed_val);
                break;
            }

            case ContentType::Quantity: {
                double value;
                if (field_spec.content.is_signed) {
                    int64_t signed_val = static_cast<int64_t>(raw_value);
                    if (field_spec.bit_size > 0 && field_spec.bit_size < 64) {
                        uint64_t sign_bit = safeSignBit(field_spec.bit_size);
                        if (raw_value & sign_bit) {
                            signed_val = static_cast<int64_t>(raw_value | safeSignExtendMask(field_spec.bit_size));
                        }
                    }
                    value = static_cast<double>(signed_val) * field_spec.content.lsb;
                } else {
                    value = static_cast<double>(raw_value) * field_spec.content.lsb;
                }
                result.fields[fid] = FieldValue(value);
                break;
            }

            case ContentType::Table:
                // Store as integer, lookup can be done later
                result.fields[fid] = FieldValue(raw_value);
                // Warn if value not in table (if table is defined)
                if (!field_spec.content.table_values.empty() &&
                    !tableContainsValue(field_spec.content.table_values,
                                         static_cast<int64_t>(raw_value))) {
                    ctx.addWarning(DecodeWarningType::InvalidTableValue, di(item_spec.number),
                        std::format("Field '{}' value {} not in table definition",
                                    field_spec.name, raw_value));
                }
                break;

            case ContentType::String:
            case ContentType::StringICAO: {
                // Decode 6-bit characters
                std::string str;
                size_t num_chars = field_spec.bit_size / 6;
                uint64_t temp = raw_value;
                for (size_t i = 0; i < num_chars; ++i) {
                    uint8_t ch = static_cast<uint8_t>((temp >> (6 * (num_chars - 1 - i))) & 0x3F);
                    // ICAO alphabet: 0=space, 1-26=A-Z, 27-36=0-9, etc.
                    if (ch == 0) {
                        str += ' ';
                    } else if (ch >= 1 && ch <= 26) {
                        str += static_cast<char>('A' + ch - 1);
                    } else if (ch >= 48 && ch <= 57) {
                        str += static_cast<char>('0' + ch - 48);
                    } else {
                        str += ' ';
                    }
                }
                // Trim trailing spaces
                while (!str.empty() && str.back() == ' ') {
                    str.pop_back();
                }
                result.fields[fid] = FieldValue(std::move(str));
                break;
            }
        }
    }

    return result;
}

/// Parse extended item (FX continuation)
Result<ParsedDataItem> parseExtended(
    utils::BitReader& reader,
    const ItemVariation& variation,
    const DataItemSpec& item_spec,
    ParseContext& ctx)
{
    ParsedDataItem result;
    result.number = di(item_spec.number);
    result.name = item_spec.name;

    // Extended items in ASTERIX have variable-length "logical octets" where:
    // - Each logical octet consists of data fields followed by an FX bit
    // - The FX bit indicates if another logical octet follows
    // - variation.bit_size gives the primary logical octet size (including FX)
    // - variation.extensions[i] gives fields for extension i (may be empty)
    //
    // Two cases:
    // 1. If spec defines extensions: use spec's bit sizes for each extension
    // 2. If no extensions defined: fall back to standard 8-bit octets (7 data + 1 FX)
    //    and read until FX=0

    // Calculate extension sizes (each extension's total bit count including FX)
    auto calcExtensionBitSize = [](const std::vector<FieldSpec>& fields) {
        size_t bits = 0;
        for (const auto& f : fields) {
            bits += f.is_fx ? 1 : f.bit_size;
        }
        return bits;
    };

    // Read primary logical octet
    // Calculate primary size - try bit_size first, then sum fields as fallback
    size_t primary_bits = variation.bit_size;  // Includes FX bit
    if (primary_bits == 0) {
        // Fallback: sum field bit_sizes
        for (const auto& f : variation.fields) {
            primary_bits += f.is_fx ? 1 : f.bit_size;
        }
    }
    size_t primary_bytes = bitsToBytes(static_cast<uint16_t>(primary_bits));

    if (reader.remainingBytes() < primary_bytes) {
        return std::unexpected(Error(
            ErrorCode::UnexpectedEndOfData,
            std::format("Not enough data for extended item {}: need {} bytes, have {}",
                        item_spec.number, primary_bytes, reader.remainingBytes())
        ));
    }

    // Read primary bytes
    std::vector<uint8_t> data;
    data.reserve(primary_bytes + 16);  // Estimate for potential extensions
    for (size_t i = 0; i < primary_bytes; ++i) {
        auto byte_opt = reader.readBits(8);
        if (!byte_opt) {
            return std::unexpected(Error(
                ErrorCode::UnexpectedEndOfData,
                std::format("Failed to read byte {} of extended item {}", i, item_spec.number)
            ));
        }
        data.push_back(static_cast<uint8_t>(*byte_opt));
    }

    // Check FX bit in primary octet (it's the last bit of the primary_bits group)
    // FX bit position: bit (primary_bits - 1) from the start, or bit 0 from the end
    // In big-endian bit numbering within the byte array:
    // Bit 0 is the MSB of byte 0, bit (primary_bits-1) is the FX bit
    size_t fx_bit_pos = primary_bits - 1;  // 0-indexed from MSB
    size_t fx_byte_idx = fx_bit_pos / 8;
    size_t fx_bit_in_byte = 7 - (fx_bit_pos % 8);  // Convert to LSB-first within byte
    bool has_extension = (fx_byte_idx < data.size()) &&
                         ((data[fx_byte_idx] >> fx_bit_in_byte) & 0x01) != 0;

    // Read extension octets based on spec-defined extensions
    // We trust the spec: if no extensions defined, we don't read any even if FX=1
    // This ensures consistent behavior and puts responsibility on spec files to be complete
    for (size_t ext_idx = 0; ext_idx < variation.extensions.size() && has_extension; ++ext_idx) {
        size_t ext_bits = calcExtensionBitSize(variation.extensions[ext_idx]);
        size_t ext_bytes = bitsToBytes(static_cast<uint16_t>(ext_bits));

        if (reader.remainingBytes() < ext_bytes) {
            return std::unexpected(Error(
                ErrorCode::UnexpectedEndOfData,
                std::format("Not enough data for extension {} of item {}: need {} bytes, have {}",
                            ext_idx, item_spec.number, ext_bytes, reader.remainingBytes())
            ));
        }

        size_t ext_start = data.size();
        for (size_t i = 0; i < ext_bytes; ++i) {
            auto byte_opt = reader.readBits(8);
            if (!byte_opt) {
                return std::unexpected(Error(
                    ErrorCode::UnexpectedEndOfData,
                    std::format("Failed to read extension byte {} of item {}", i, item_spec.number)
                ));
            }
            data.push_back(static_cast<uint8_t>(*byte_opt));
        }

        // Check FX bit in this extension (last bit of ext_bits)
        size_t ext_fx_bit_pos = ext_bits - 1;  // Within this extension's bits
        size_t ext_fx_byte_idx = ext_start + ext_fx_bit_pos / 8;
        size_t ext_fx_bit_in_byte = 7 - (ext_fx_bit_pos % 8);
        has_extension = (ext_fx_byte_idx < data.size()) &&
                        ((data[ext_fx_byte_idx] >> ext_fx_bit_in_byte) & 0x01) != 0;
    }

    // Warn if FX=1 but no more extensions defined in spec
    if (has_extension && variation.extensions.empty()) {
        ctx.addWarning(DecodeWarningType::UnexpectedFxBit, di(item_spec.number),
            std::format("FX=1 in primary octet but no extensions defined in spec"),
            data.size());
    } else if (has_extension) {
        ctx.addWarning(DecodeWarningType::UnexpectedFxBit, di(item_spec.number),
            std::format("FX=1 at extension {} but spec only defines {} extensions",
                        variation.extensions.size(), variation.extensions.size()),
            data.size());
    }

    result.raw_data = std::move(data);

    // Parse fields from the raw data
    utils::BitReader field_reader(result.raw_data);

    // Parse primary fields
    for (const auto& field_spec : variation.fields) {
        if (field_spec.is_fx) {
            field_reader.skipBits(1);
            continue;
        }
        if (field_spec.is_spare) {
            field_reader.skipBits(field_spec.bit_size);
            continue;
        }

        FieldId fid = fieldId(field_spec.name);
        auto raw_opt = field_reader.readBits(field_spec.bit_size);
        if (!raw_opt) continue;
        uint64_t raw_value = *raw_opt;

        // Store value
        if (field_spec.content.type == ContentType::Quantity) {
            double value;
            if (field_spec.content.is_signed) {
                int64_t signed_val = static_cast<int64_t>(raw_value);
                if (field_spec.bit_size > 0 && field_spec.bit_size < 64) {
                    uint64_t sign_bit = safeSignBit(field_spec.bit_size);
                    if (raw_value & sign_bit) {
                        signed_val = static_cast<int64_t>(raw_value | safeSignExtendMask(field_spec.bit_size));
                    }
                }
                value = static_cast<double>(signed_val) * field_spec.content.lsb;
            } else {
                value = static_cast<double>(raw_value) * field_spec.content.lsb;
            }
            result.fields[fid] = FieldValue(value);
        } else {
            result.fields[fid] = FieldValue(raw_value);
        }
    }

    // Parse extension fields (if we read any extensions AND spec defines them)
    size_t bits_consumed = primary_bits;
    for (size_t ext_idx = 0; ext_idx < variation.extensions.size(); ++ext_idx) {
        size_t ext_bits = calcExtensionBitSize(variation.extensions[ext_idx]);

        // Check if we have data for this extension
        if (bitsToBytes(static_cast<uint16_t>(bits_consumed + ext_bits)) > result.raw_data.size()) {
            break;  // No more extension data
        }

        for (const auto& field_spec : variation.extensions[ext_idx]) {
            if (field_spec.is_fx) {
                field_reader.skipBits(1);
                continue;
            }
            if (field_spec.is_spare) {
                field_reader.skipBits(field_spec.bit_size);
                continue;
            }

            FieldId fid = fieldId(field_spec.name);
            auto ext_raw_opt = field_reader.readBits(field_spec.bit_size);
            if (!ext_raw_opt) continue;
            result.fields[fid] = FieldValue(*ext_raw_opt);
        }

        bits_consumed += ext_bits;
    }

    return result;
}

/// Parse repetitive item
Result<ParsedDataItem> parseRepetitive(
    utils::BitReader& reader,
    const ItemVariation& variation,
    const DataItemSpec& item_spec,
    ParseContext& /*ctx*/)
{
    ParsedDataItem result;
    result.number = di(item_spec.number);
    result.name = item_spec.name;

    // Check for RepetitiveFx format (counter_bits == 0 means FX-based repetition)
    if (variation.counter_bits == 0) {
        // RepetitiveFx format: [7 bits data + FX bit] per repetition
        // Read 8-bit octets until FX bit (bit 0) is 0
        uint8_t rep_count = 0;

        while (reader.remainingBytes() > 0) {
            auto octet_opt = reader.readBits(8);
            if (!octet_opt) {
                return std::unexpected(Error(
                    ErrorCode::UnexpectedEndOfData,
                    std::format("Not enough data for repetitive item {}", item_spec.number)
                ));
            }
            uint8_t octet = static_cast<uint8_t>(*octet_opt);
            result.raw_data.push_back(octet);
            ++rep_count;

            // Check FX bit (bit 0) - if 0, this is the last octet
            if ((octet & 0x01) == 0) {
                break;
            }
        }

        result.fields[fieldId("REP")] = FieldValue(static_cast<uint64_t>(rep_count));
        return result;
    }

    // Regular Repetitive format: [counter:N bits] + [repetitions]
    size_t counter_bytes = bitsToBytes(variation.counter_bits);
    if (reader.remainingBytes() < counter_bytes) {
        return std::unexpected(Error(
            ErrorCode::UnexpectedEndOfData,
            std::format("Not enough data for repetitive item {}", item_spec.number)
        ));
    }

    auto rep_opt = reader.readBits(variation.counter_bits);
    if (!rep_opt) {
        return std::unexpected(Error(
            ErrorCode::UnexpectedEndOfData,
            std::format("Failed to read repetition count for item {}", item_spec.number)
        ));
    }
    uint64_t rep_count = *rep_opt;

    // Calculate item size - try repetitive_item_size first, then sum fields as fallback
    // This must match the encoder's calculation for symmetry
    size_t item_bits = variation.repetitive_item_size;
    if (item_bits == 0 && variation.repeated_item) {
        for (const auto& field : variation.repeated_item->fields) {
            item_bits += field.bit_size;
        }
    }
    size_t item_bytes = bitsToBytes(static_cast<uint16_t>(item_bits));
    size_t total_bytes = counter_bytes + (rep_count * item_bytes);

    if (reader.remainingBytes() < rep_count * item_bytes) {
        return std::unexpected(Error(
            ErrorCode::UnexpectedEndOfData,
            std::format("Not enough data for {} repetitions of item {}",
                        rep_count, item_spec.number)
        ));
    }

    result.raw_data.reserve(total_bytes);

    // Write counter bytes to raw_data
    for (size_t i = 0; i < counter_bytes; ++i) {
        result.raw_data.push_back(static_cast<uint8_t>(rep_count >> (8 * (counter_bytes - 1 - i))));
    }

    // Read repetition data
    for (size_t i = 0; i < rep_count * item_bytes; ++i) {
        auto byte_opt = reader.readBits(8);
        if (!byte_opt) break;
        result.raw_data.push_back(static_cast<uint8_t>(*byte_opt));
    }

    // Store repetition count
    result.fields[fieldId("REP")] = FieldValue(static_cast<uint64_t>(rep_count));

    return result;
}

/// Recursively parse a subfield variation and append raw data
/// This enables proper parsing of nested compound items (Issue #13)
Result<void> parseSubfieldVariation(
    utils::BitReader& reader,
    const ItemVariation& variation,
    std::vector<uint8_t>& raw_data,
    ParseContext& ctx,
    DataItemNumber parent_item,
    size_t depth = 0)
{
    // Prevent infinite recursion
    constexpr size_t kMaxDepth = 10;
    if (depth > kMaxDepth) {
        return std::unexpected(Error(ErrorCode::ParseError,
            "Compound nesting exceeds maximum depth"));
    }

    switch (variation.type) {
        case VariationType::Element:
        case VariationType::Group: {
            size_t bits = variation.bit_size;
            if (bits == 0) {
                for (const auto& f : variation.fields) bits += f.bit_size;
            }
            size_t bytes = bitsToBytes(static_cast<uint16_t>(bits));
            for (size_t i = 0; i < bytes && reader.remainingBytes() > 0; ++i) {
                auto b = reader.readBits(8);
                if (!b) break;
                raw_data.push_back(static_cast<uint8_t>(*b));
            }
            break;
        }

        case VariationType::Extended: {
            bool has_ext = true;
            while (has_ext && reader.remainingBytes() > 0) {
                auto b = reader.readBits(8);
                if (!b) break;
                uint8_t byte = static_cast<uint8_t>(*b);
                raw_data.push_back(byte);
                has_ext = (byte & 0x01) != 0;
            }
            break;
        }

        case VariationType::Repetitive: {
            if (variation.counter_bits == 0) {
                // RepetitiveFx
                bool has_ext = true;
                while (has_ext && reader.remainingBytes() > 0) {
                    auto b = reader.readBits(8);
                    if (!b) break;
                    uint8_t byte = static_cast<uint8_t>(*b);
                    raw_data.push_back(byte);
                    has_ext = (byte & 0x01) != 0;
                }
            } else {
                // Regular repetitive
                size_t counter_bytes = bitsToBytes(variation.counter_bits);
                uint64_t count = 0;
                for (size_t i = 0; i < counter_bytes && reader.remainingBytes() > 0; ++i) {
                    auto b = reader.readBits(8);
                    if (!b) break;
                    uint8_t byte = static_cast<uint8_t>(*b);
                    raw_data.push_back(byte);
                    count = (count << 8) | byte;
                }
                size_t item_bits = variation.repetitive_item_size;
                if (item_bits == 0 && variation.repeated_item) {
                    for (const auto& f : variation.repeated_item->fields) {
                        item_bits += f.bit_size;
                    }
                }
                size_t item_bytes = bitsToBytes(static_cast<uint16_t>(item_bits));
                for (size_t i = 0; i < count * item_bytes && reader.remainingBytes() > 0; ++i) {
                    auto b = reader.readBits(8);
                    if (!b) break;
                    raw_data.push_back(static_cast<uint8_t>(*b));
                }
            }
            break;
        }

        case VariationType::Explicit: {
            if (reader.remainingBytes() > 0) {
                auto len_opt = reader.readBits(8);
                if (len_opt) {
                    uint8_t length = static_cast<uint8_t>(*len_opt);
                    raw_data.push_back(length);
                    size_t data_bytes = (length > 0) ? length - 1 : 0;
                    for (size_t i = 0; i < data_bytes && reader.remainingBytes() > 0; ++i) {
                        auto b = reader.readBits(8);
                        if (!b) break;
                        raw_data.push_back(static_cast<uint8_t>(*b));
                    }
                }
            }
            break;
        }

        case VariationType::Compound: {
            // RECURSIVE: Read nested sub-FSPEC then subfields
            std::vector<uint8_t> nested_fspec;
            bool has_ext = true;
            while (has_ext && reader.remainingBytes() > 0) {
                auto b = reader.readBits(8);
                if (!b) break;
                uint8_t byte = static_cast<uint8_t>(*b);
                nested_fspec.push_back(byte);
                raw_data.push_back(byte);
                has_ext = (byte & 0x01) != 0;
            }

            // Parse nested subfields
            size_t nested_frn = 1;
            for (size_t i = 0; i < nested_fspec.size(); ++i) {
                uint8_t octet = nested_fspec[i];
                for (int bit = 7; bit >= 1; --bit) {
                    if ((octet >> bit) & 1) {
                        if (nested_frn <= variation.subfields.size()) {
                            const auto& sf = variation.subfields[nested_frn - 1];
                            if (!sf.is_spare && sf.variation) {
                                auto res = parseSubfieldVariation(
                                    reader, *sf.variation, raw_data, ctx, parent_item, depth + 1);
                                if (!res) return res;
                            }
                        }
                    }
                    ++nested_frn;
                }
            }
            break;
        }
    }
    return {};
}

// Forward declaration for size calculation
Result<size_t> calculateVariationSize(utils::BitReader& reader, const ItemVariation& variation, size_t depth = 0);

/// Calculate compound size by scanning sub-FSPEC and subfields
Result<size_t> calculateCompoundSize(utils::BitReader& reader, const ItemVariation& variation, size_t depth) {
    constexpr size_t kMaxDepth = 10;
    if (depth > kMaxDepth) {
        return std::unexpected(Error(ErrorCode::ParseError, "Compound nesting exceeds maximum depth"));
    }

    auto remaining = reader.remainingData();
    if (remaining.empty()) {
        return std::unexpected(Error(ErrorCode::BufferUnderrun, "No data for compound size calculation"));
    }

    size_t total = 0;

    // Scan sub-FSPEC
    std::vector<uint8_t> sub_fspec;
    bool has_ext = true;
    while (has_ext && total < remaining.size()) {
        uint8_t byte = remaining[total];
        sub_fspec.push_back(byte);
        total++;
        has_ext = (byte & 0x01) != 0;
    }

    // Create sub-reader for subfields
    utils::BitReader sub_reader(remaining.subspan(total));

    // Calculate each present subfield's size
    size_t frn = 1;
    for (size_t i = 0; i < sub_fspec.size(); ++i) {
        for (int bit = 7; bit >= 1; --bit) {
            if ((sub_fspec[i] >> bit) & 1) {
                if (frn <= variation.subfields.size()) {
                    const auto& sf = variation.subfields[frn - 1];
                    if (!sf.is_spare && sf.variation) {
                        auto sz = calculateVariationSize(sub_reader, *sf.variation, depth + 1);
                        if (!sz) return sz;
                        total += *sz;
                        sub_reader.skipBytes(*sz);
                    }
                }
            }
            ++frn;
        }
    }
    return total;
}

/// Calculate size of any variation type
Result<size_t> calculateVariationSize(utils::BitReader& reader, const ItemVariation& variation, size_t depth) {
    switch (variation.type) {
        case VariationType::Element:
        case VariationType::Group: {
            size_t bits = variation.bit_size;
            if (bits == 0) {
                for (const auto& f : variation.fields) bits += f.bit_size;
            }
            return bitsToBytes(static_cast<uint16_t>(bits));
        }

        case VariationType::Extended: {
            auto rem = reader.remainingData();
            for (size_t i = 0; i < rem.size(); ++i) {
                if ((rem[i] & 0x01) == 0) return i + 1;
            }
            return std::unexpected(Error(ErrorCode::MalformedFspec, "Extended item not terminated"));
        }

        case VariationType::Repetitive: {
            if (variation.counter_bits == 0) {
                auto rem = reader.remainingData();
                for (size_t i = 0; i < rem.size(); ++i) {
                    if ((rem[i] & 0x01) == 0) return i + 1;
                }
                return std::unexpected(Error(ErrorCode::MalformedFspec, "RepetitiveFx not terminated"));
            }
            size_t counter_bytes = bitsToBytes(variation.counter_bits);
            auto rem = reader.remainingData();
            if (rem.size() < counter_bytes) {
                return std::unexpected(Error(ErrorCode::BufferUnderrun, "Not enough data for counter"));
            }
            uint64_t count = 0;
            for (size_t i = 0; i < counter_bytes; ++i) {
                count = (count << 8) | rem[i];
            }
            size_t item_bits = variation.repetitive_item_size;
            if (item_bits == 0 && variation.repeated_item) {
                for (const auto& f : variation.repeated_item->fields) item_bits += f.bit_size;
            }
            return counter_bytes + count * bitsToBytes(static_cast<uint16_t>(item_bits));
        }

        case VariationType::Explicit: {
            auto rem = reader.remainingData();
            if (rem.empty()) return std::unexpected(Error(ErrorCode::BufferUnderrun, "No data for explicit length"));
            uint8_t len = rem[0];
            if (len == 0) return std::unexpected(Error(ErrorCode::InvalidDataItemLength, "Zero length explicit"));
            return static_cast<size_t>(len);
        }

        case VariationType::Compound:
            return calculateCompoundSize(reader, variation, depth);
    }
    return std::unexpected(Error(ErrorCode::InternalError, "Unknown variation type"));
}

/// Parse compound item (sub-FSPEC)
///
/// Compound items have a sub-FSPEC followed by subfields. Each subfield
/// can be of any variation type (Element, Group, Extended, Repetitive, etc.)
/// and must be parsed according to its type to correctly determine size.
Result<ParsedDataItem> parseCompound(
    utils::BitReader& reader,
    const ItemVariation& variation,
    const DataItemSpec& item_spec,
    ParseContext& ctx)
{
    ParsedDataItem result;
    result.number = di(item_spec.number);
    result.name = item_spec.name;

    // Read sub-FSPEC
    std::vector<uint8_t> sub_fspec_bytes;
    bool has_extension = true;

    while (has_extension && reader.remainingBytes() > 0) {
        auto octet_opt = reader.readBits(8);
        if (!octet_opt) break;
        uint8_t octet = static_cast<uint8_t>(*octet_opt);
        sub_fspec_bytes.push_back(octet);
        has_extension = (octet & 0x01) != 0;
    }

    result.raw_data = sub_fspec_bytes;

    // Determine which subfields are present and parse them
    size_t sub_frn = 1;
    for (size_t byte_idx = 0; byte_idx < sub_fspec_bytes.size(); ++byte_idx) {
        uint8_t octet = sub_fspec_bytes[byte_idx];

        for (int bit = 7; bit >= 1; --bit) {  // Skip FX bit (bit 0)
            bool present = (octet >> bit) & 1;

            if (present && sub_frn <= variation.subfields.size()) {
                const auto& subfield = variation.subfields[sub_frn - 1];

                // Warn if spare subfield is present
                if (subfield.is_spare) {
                    ctx.addWarning(DecodeWarningType::ReservedBitsSet, di(item_spec.number),
                        std::format("Spare subfield at position {} is present", sub_frn));
                }

                if (!subfield.is_spare && subfield.variation) {
                    // Parse subfield based on its variation type
                    switch (subfield.variation->type) {
                        case VariationType::Element:
                        case VariationType::Group: {
                            // Fixed size - try bit_size first, then sum fields as fallback
                            size_t subfield_bits = subfield.variation->bit_size;
                            if (subfield_bits == 0) {
                                for (const auto& f : subfield.variation->fields) {
                                    subfield_bits += f.bit_size;
                                }
                            }
                            size_t subfield_bytes = bitsToBytes(static_cast<uint16_t>(subfield_bits));
                            for (size_t i = 0; i < subfield_bytes && reader.remainingBytes() > 0; ++i) {
                                auto byte_opt = reader.readBits(8);
                                if (!byte_opt) break;
                                result.raw_data.push_back(static_cast<uint8_t>(*byte_opt));
                            }
                            break;
                        }

                        case VariationType::Extended: {
                            // Variable size - read octets until FX=0
                            bool subfield_has_ext = true;
                            while (subfield_has_ext && reader.remainingBytes() > 0) {
                                auto byte_opt = reader.readBits(8);
                                if (!byte_opt) break;
                                uint8_t byte = static_cast<uint8_t>(*byte_opt);
                                result.raw_data.push_back(byte);
                                subfield_has_ext = (byte & 0x01) != 0;
                            }
                            break;
                        }

                        case VariationType::Repetitive: {
                            // Variable size - read counter then repetitions
                            size_t counter_bytes = bitsToBytes(subfield.variation->counter_bits);
                            if (counter_bytes == 0) {
                                // RepetitiveFx - read octets until FX=0
                                bool rep_has_ext = true;
                                while (rep_has_ext && reader.remainingBytes() > 0) {
                                    auto byte_opt = reader.readBits(8);
                                    if (!byte_opt) break;
                                    uint8_t byte = static_cast<uint8_t>(*byte_opt);
                                    result.raw_data.push_back(byte);
                                    rep_has_ext = (byte & 0x01) != 0;
                                }
                            } else {
                                // RepetitiveRegular - read counter then data
                                uint64_t rep_count = 0;
                                for (size_t i = 0; i < counter_bytes && reader.remainingBytes() > 0; ++i) {
                                    auto byte_opt = reader.readBits(8);
                                    if (!byte_opt) break;
                                    uint8_t byte = static_cast<uint8_t>(*byte_opt);
                                    result.raw_data.push_back(byte);
                                    rep_count = (rep_count << 8) | byte;
                                }
                                // Calculate item size - try repetitive_item_size, fallback to summing fields
                                size_t item_bits = subfield.variation->repetitive_item_size;
                                if (item_bits == 0 && subfield.variation->repeated_item) {
                                    for (const auto& f : subfield.variation->repeated_item->fields) {
                                        item_bits += f.bit_size;
                                    }
                                }
                                size_t item_bytes = bitsToBytes(static_cast<uint16_t>(item_bits));
                                for (size_t i = 0; i < rep_count * item_bytes && reader.remainingBytes() > 0; ++i) {
                                    auto byte_opt = reader.readBits(8);
                                    if (!byte_opt) break;
                                    result.raw_data.push_back(static_cast<uint8_t>(*byte_opt));
                                }
                            }
                            break;
                        }

                        case VariationType::Explicit: {
                            // Length-prefixed - length INCLUDES the length byte itself
                            if (reader.remainingBytes() > 0) {
                                auto len_opt = reader.readBits(8);
                                if (len_opt) {
                                    uint8_t length = static_cast<uint8_t>(*len_opt);
                                    result.raw_data.push_back(length);
                                    // Read length-1 data bytes (length includes the length byte)
                                    size_t data_bytes = (length > 0) ? length - 1 : 0;
                                    for (size_t i = 0; i < data_bytes && reader.remainingBytes() > 0; ++i) {
                                        auto byte_opt = reader.readBits(8);
                                        if (!byte_opt) break;
                                        result.raw_data.push_back(static_cast<uint8_t>(*byte_opt));
                                    }
                                }
                            }
                            break;
                        }

                        case VariationType::Compound: {
                            // Recursive: Parse nested compound using helper
                            auto res = parseSubfieldVariation(
                                reader, *subfield.variation, result.raw_data, ctx, di(item_spec.number), 1);
                            if (!res) {
                                ctx.addWarning(DecodeWarningType::TruncatedData, di(item_spec.number),
                                    std::format("Failed to parse nested compound subfield {}", sub_frn));
                            }
                            break;
                        }
                    }
                }
            }

            ++sub_frn;
        }
    }

    return result;
}

/// Parse explicit item (length-prefixed)
Result<ParsedDataItem> parseExplicit(
    utils::BitReader& reader,
    const ItemVariation& /*variation*/,
    const DataItemSpec& item_spec,
    ParseContext& /*ctx*/)
{
    ParsedDataItem result;
    result.number = di(item_spec.number);
    result.name = item_spec.name;

    // Read length byte
    if (reader.remainingBytes() < 1) {
        return std::unexpected(Error(
            ErrorCode::UnexpectedEndOfData,
            std::format("Not enough data for explicit item {}", item_spec.number)
        ));
    }

    auto length_opt = reader.readBits(8);
    if (!length_opt) {
        return std::unexpected(Error(
            ErrorCode::UnexpectedEndOfData,
            std::format("Failed to read length for explicit item {}", item_spec.number)
        ));
    }
    uint8_t length = static_cast<uint8_t>(*length_opt);

    // In ASTERIX, the length field INCLUDES the length byte itself.
    // So if length=5, total bytes = 5 (1 length + 4 data), not 1 + 5.
    if (length == 0) {
        // Length 0 is invalid (must at least include the length byte)
        return std::unexpected(Error(
            ErrorCode::ParseError,
            std::format("Invalid zero length for explicit item {}", item_spec.number)
        ));
    }

    size_t data_bytes = length - 1;  // Subtract the length byte itself
    if (reader.remainingBytes() < data_bytes) {
        return std::unexpected(Error(
            ErrorCode::UnexpectedEndOfData,
            std::format("Not enough data for explicit item {}: declared {} bytes, have {}",
                        item_spec.number, data_bytes, reader.remainingBytes())
        ));
    }

    result.raw_data.resize(length);
    result.raw_data[0] = length;

    for (size_t i = 0; i < data_bytes; ++i) {
        auto byte_opt = reader.readBits(8);
        if (!byte_opt) break;
        result.raw_data[1 + i] = static_cast<uint8_t>(*byte_opt);
    }

    result.fields[fieldId("LEN")] = FieldValue(static_cast<uint64_t>(length));

    return result;
}

// ============================================================================
// Encoding Helper Functions
// ============================================================================

/// Convert a FieldValue to raw bits based on content type
uint64_t fieldValueToRawBits(const FieldValue& value,
                             const FieldSpec& field_spec)
{
    switch (field_spec.content.type) {
        case ContentType::Raw:
        case ContentType::Unsigned:
        case ContentType::Table:
        case ContentType::StringOctal:
            if (auto* u64_val = value.get<uint64_t>()) {
                return *u64_val;
            }
            if (auto* i64_val = value.get<int64_t>()) {
                return static_cast<uint64_t>(*i64_val);
            }
            return 0;

        case ContentType::Signed: {
            int64_t signed_val = 0;
            if (auto* i64_val = value.get<int64_t>()) {
                signed_val = *i64_val;
            } else if (auto* u64_val = value.get<uint64_t>()) {
                signed_val = static_cast<int64_t>(*u64_val);
            }
            // Mask to bit size (safe for bit_size >= 64 or == 0)
            return static_cast<uint64_t>(signed_val) & safeBitMask(field_spec.bit_size);
        }

        case ContentType::Quantity: {
            double float_val = 0.0;
            if (auto* dbl_val = value.get<double>()) {
                float_val = *dbl_val;
            } else if (auto* i64_val = value.get<int64_t>()) {
                float_val = static_cast<double>(*i64_val);
            } else if (auto* u64_val = value.get<uint64_t>()) {
                float_val = static_cast<double>(*u64_val);
            }

            // Convert back to raw value (guard against division by zero)
            double lsb = field_spec.content.lsb;
            if (lsb == 0.0) lsb = 1.0;
            double raw = float_val / lsb;

            if (field_spec.content.is_signed) {
                int64_t signed_val = static_cast<int64_t>(std::round(raw));
                return static_cast<uint64_t>(signed_val) & safeBitMask(field_spec.bit_size);
            } else {
                return static_cast<uint64_t>(std::round(raw));
            }
        }

        case ContentType::String:
        case ContentType::StringICAO: {
            // Encode string to 6-bit ICAO format
            std::string str;
            if (auto* v = value.get<std::string>()) {
                str = *v;
            }

            size_t num_chars = field_spec.bit_size / 6;
            uint64_t result = 0;

            for (size_t i = 0; i < num_chars; ++i) {
                uint8_t ch_val = 0;  // Space
                if (i < str.size()) {
                    char ch = str[i];
                    if (ch == ' ') {
                        ch_val = 0;
                    } else if (ch >= 'A' && ch <= 'Z') {
                        ch_val = static_cast<uint8_t>(ch - 'A' + 1);
                    } else if (ch >= '0' && ch <= '9') {
                        ch_val = static_cast<uint8_t>(ch - '0' + 48);
                    }
                }
                result = (result << 6) | (ch_val & 0x3F);
            }
            return result;
        }
    }
    return 0;
}

/// Encode a Group/Element variation
Result<void> encodeGroupFields(
    utils::BitWriter& writer,
    const ParsedDataItem& item,
    const ItemVariation& variation)
{
    // If we have raw data, write it directly - TRUST the raw_data size!
    // For conditional items, raw_data represents the actual encoded bytes
    // from whichever variation was used, so we must not modify it.
    if (!item.raw_data.empty()) {
        writer.writeBytes(item.raw_data);
        return {};
    }

    // No raw_data - calculate size from variation and encode from fields
    size_t total_bits = variation.bit_size;
    if (total_bits == 0) {
        for (const auto& field : variation.fields) {
            total_bits += field.bit_size;
        }
    }
    size_t expected_bytes = bitsToBytes(static_cast<uint16_t>(total_bits));

    if (!variation.fields.empty()) {
        // Encode from field specifications
        for (const auto& field_spec : variation.fields) {
            if (field_spec.is_spare) {
                // Write zeros for spare bits - handle fields > 64 bits
                size_t remaining = field_spec.bit_size;
                while (remaining > 64) {
                    writer.writeBits(0, 64);
                    remaining -= 64;
                }
                if (remaining > 0) {
                    writer.writeBits(0, remaining);
                }
                continue;
            }
            if (field_spec.is_fx) {
                // FX bit - not expected in Group, skip
                writer.writeBit(false);
                continue;
            }

            FieldId fid = fieldId(field_spec.name);
            auto it = item.fields.find(fid);

            if (it != item.fields.end()) {
                uint64_t raw = fieldValueToRawBits(it->second, field_spec);
                // Handle fields > 64 bits: high bits are zeros, low 64 bits from raw
                if (field_spec.bit_size > 64) {
                    size_t high_bits = field_spec.bit_size - 64;
                    // Write high bits as zeros in chunks
                    while (high_bits > 64) {
                        writer.writeBits(0, 64);
                        high_bits -= 64;
                    }
                    if (high_bits > 0) {
                        writer.writeBits(0, high_bits);
                    }
                    // Write low 64 bits
                    writer.writeBits(raw, 64);
                } else {
                    writer.writeBits(raw, field_spec.bit_size);
                }
            } else {
                // Write zeros if field not present - handle fields > 64 bits
                size_t remaining = field_spec.bit_size;
                while (remaining > 64) {
                    writer.writeBits(0, 64);
                    remaining -= 64;
                }
                if (remaining > 0) {
                    writer.writeBits(0, remaining);
                }
            }
        }
    } else if (expected_bytes > 0) {
        // No fields defined but bit_size is set - write zeros
        for (size_t i = 0; i < expected_bytes; ++i) {
            writer.writeBits(0, 8);
        }
    }

    return {};
}

/// Encode an Extended variation (FX continuation)
///
/// ASTERIX Extended items use FX bits to indicate continuation:
/// - FX=1 means "more data follows"
/// - FX=0 means "this is the last octet"
///
/// Real-world ASTERIX: Only set FX=1 if there's actual extension data.
/// We determine the last extension octet that has populated fields and
/// write all octets up to that point (with proper FX chain).
Result<void> encodeExtended(
    utils::BitWriter& writer,
    const ParsedDataItem& item,
    const ItemVariation& variation)
{
    // If we have raw_data, write it directly - TRUST the raw_data!
    // For conditional/extended items, raw_data represents the actual encoded bytes
    if (!item.raw_data.empty()) {
        writer.writeBytes(item.raw_data);
        return {};
    }

    // No raw_data - calculate minimum size from variation
    size_t primary_bits = variation.bit_size;
    if (primary_bits == 0) {
        for (const auto& f : variation.fields) {
            primary_bits += f.is_fx ? 1 : f.bit_size;
        }
    }
    size_t min_bytes = bitsToBytes(static_cast<uint16_t>(primary_bits));

    // Determine how many extension octets we actually need.
    // Find the last extension that has at least one populated field.
    // We must write ALL octets up to that one (FX chain must be continuous).
    size_t last_needed_ext = 0;  // 0 means no extensions needed
    for (size_t ext_idx = 0; ext_idx < variation.extensions.size(); ++ext_idx) {
        for (const auto& field_spec : variation.extensions[ext_idx]) {
            if (field_spec.is_fx || field_spec.is_spare) continue;
            FieldId fid = fieldId(field_spec.name);
            if (item.fields.contains(fid)) {
                // Found a populated field in this extension
                last_needed_ext = ext_idx + 1;  // 1-indexed count
                break;
            }
        }
    }

    bool has_extensions = (last_needed_ext > 0);

    // Write primary octet - must match decoder's expectation
    if (!variation.fields.empty()) {
        for (const auto& field_spec : variation.fields) {
            if (field_spec.is_fx) {
                writer.writeBit(has_extensions);
                continue;
            }

            if (field_spec.is_spare) {
                writer.writeBits(0, field_spec.bit_size);
                continue;
            }

            FieldId fid = fieldId(field_spec.name);
            auto it = item.fields.find(fid);

            if (it != item.fields.end()) {
                uint64_t raw = fieldValueToRawBits(it->second, field_spec);
                writer.writeBits(raw, field_spec.bit_size);
            } else {
                writer.writeBits(0, field_spec.bit_size);
            }
        }
    } else if (min_bytes > 0) {
        // No fields defined but bit_size is set - write zeros with FX=0
        // This ensures encoder outputs same number of bytes as decoder expects
        // Write all bytes as zeros (FX bit at position 0 of last byte will be 0)
        for (size_t i = 0; i < min_bytes; ++i) {
            writer.writeBits(0, 8);
        }
    }

    // Write extension octets only up to the last needed one
    for (size_t ext_idx = 0; ext_idx < last_needed_ext; ++ext_idx) {
        bool last_ext = (ext_idx == last_needed_ext - 1);

        for (const auto& field_spec : variation.extensions[ext_idx]) {
            if (field_spec.is_fx) {
                writer.writeBit(!last_ext);  // FX=0 for last extension
                continue;
            }

            if (field_spec.is_spare) {
                writer.writeBits(0, field_spec.bit_size);
                continue;
            }

            FieldId fid = fieldId(field_spec.name);
            auto it = item.fields.find(fid);

            if (it != item.fields.end()) {
                uint64_t raw = fieldValueToRawBits(it->second, field_spec);
                writer.writeBits(raw, field_spec.bit_size);
            } else {
                writer.writeBits(0, field_spec.bit_size);
            }
        }
    }

    return {};
}

/// Encode Repetitive with FX format (counter_bits == 0)
Result<void> encodeRepetitiveFx(
    utils::BitWriter& writer,
    const FieldArray& reps,
    const ItemVariation& variation)
{
    // RepetitiveFx format: [7 bits data + FX bit] per repetition
    // Read until FX=0
    for (size_t i = 0; i < reps.size(); ++i) {
        bool has_more = (i + 1 < reps.size());

        // If we have repeated_item definition, encode the fields
        uint8_t data_bits = 0;
        if (variation.repeated_item && !variation.repeated_item->fields.empty()) {
            const auto& rep_val = reps[i];
            if (auto* fm = rep_val.get<FieldMap>()) {
                // Sum up to 7 bits from fields
                size_t bit_pos = 0;
                for (const auto& field : variation.repeated_item->fields) {
                    if (field.is_fx || bit_pos >= 7) break;

                    auto fit = fm->find(fieldId(field.name));
                    if (fit != fm->end()) {
                        uint64_t raw = fieldValueToRawBits(fit->second, field);
                        size_t bits_to_use = std::min<size_t>(field.bit_size, 7 - bit_pos);
                        data_bits |= static_cast<uint8_t>((raw & ((1 << bits_to_use) - 1)) << (7 - bit_pos - bits_to_use));
                        bit_pos += bits_to_use;
                    }
                }
            }
        }

        uint8_t octet = (data_bits & 0xFE) | (has_more ? 0x01 : 0x00);
        writer.writeBits(octet, 8);
    }

    // If no repetitions, write a single octet with FX=0
    if (reps.empty()) {
        writer.writeBits(0, 8);
    }

    return {};
}

/// Encode a Repetitive variation
Result<void> encodeRepetitive(
    utils::BitWriter& writer,
    const ParsedDataItem& item,
    const ItemVariation& variation)
{
    // Path 1: raw_data (backward compatible)
    if (!item.raw_data.empty()) {
        writer.writeBytes(item.raw_data);
        return {};
    }

    // Path 2: Field-based from _repetitions FieldArray
    static const FieldId kRepId = fieldId("_repetitions");
    auto reps_it = item.fields.find(kRepId);

    if (reps_it != item.fields.end() && reps_it->second.holds<FieldArray>()) {
        const auto& reps = *reps_it->second.get<FieldArray>();

        // RepetitiveFx format (counter_bits == 0)
        if (variation.counter_bits == 0) {
            return encodeRepetitiveFx(writer, reps, variation);
        }

        // Regular format: counter + items
        size_t rep_count = reps.size();
        uint64_t max_rep = (1ULL << variation.counter_bits) - 1;
        if (rep_count > max_rep) {
            return std::unexpected(Error(
                ErrorCode::EncodingFailed,
                std::format("Repetition count {} exceeds maximum {} for {}-bit counter",
                            rep_count, max_rep, variation.counter_bits)));
        }

        writer.writeBits(rep_count, variation.counter_bits);

        if (!variation.repeated_item) {
            return std::unexpected(Error(
                ErrorCode::EncodingFailed,
                std::format("Repetitive item {} missing repeated_item definition",
                            static_cast<uint16_t>(item.number))));
        }

        // Encode each repetition using the repeated_item variation
        for (const auto& rep : reps) {
            ParsedDataItem rep_item;
            rep_item.number = item.number;

            if (auto* fm = rep.get<FieldMap>()) {
                rep_item.fields = *fm;
            }

            auto result = encodeGroupFields(writer, rep_item, *variation.repeated_item);
            if (!result) return result;
        }

        return {};
    }

    // Path 3: Fallback - encode from REP count only (existing behavior)
    uint64_t rep_count = 0;
    auto it = item.fields.find(fieldId("REP"));
    if (it != item.fields.end()) {
        if (auto* v = it->second.get<uint64_t>()) {
            rep_count = *v;
        }
    }

    // Check for RepetitiveFx format (counter_bits == 0)
    if (variation.counter_bits == 0) {
        // RepetitiveFx format: [7 bits data + FX bit] per repetition
        // Without _repetitions data, write empty repetitions (just structure)
        for (uint64_t i = 0; i < rep_count; ++i) {
            bool has_more = (i < rep_count - 1);
            uint8_t octet = has_more ? 0x01 : 0x00;  // FX bit only
            writer.writeBits(octet, 8);
        }
        if (rep_count == 0) {
            writer.writeBits(0, 8);  // At least one octet with FX=0
        }
        return {};
    }

    // Regular Repetitive format: [counter:N bits] + [repetitions]
    writer.writeBits(rep_count, variation.counter_bits);

    // Calculate item size in bits - match decoder's calculation
    size_t item_bits = variation.repetitive_item_size;
    if (item_bits == 0 && variation.repeated_item) {
        for (const auto& field : variation.repeated_item->fields) {
            item_bits += field.bit_size;
        }
    }
    size_t item_bytes = bitsToBytes(static_cast<uint16_t>(item_bits));

    // Write zeros for each repetition (no field data available)
    for (uint64_t rep = 0; rep < rep_count; ++rep) {
        for (size_t b = 0; b < item_bytes; ++b) {
            writer.writeBits(0, 8);
        }
    }

    return {};
}

/// Encode a single subfield variation (helper for compound encoding)
Result<void> encodeSubfieldVariation(
    utils::BitWriter& writer,
    const FieldMap& subfield_fields,
    const ItemVariation& variation,
    DataItemNumber parent_item)
{
    // Create a temporary ParsedDataItem with the subfield's fields
    ParsedDataItem subitem;
    subitem.number = parent_item;
    subitem.fields = subfield_fields;

    // Dispatch based on variation type
    switch (variation.type) {
        case VariationType::Element:
        case VariationType::Group:
            return encodeGroupFields(writer, subitem, variation);

        case VariationType::Extended:
            return encodeExtended(writer, subitem, variation);

        case VariationType::Repetitive:
            return encodeRepetitive(writer, subitem, variation);

        case VariationType::Compound:
            // Nested compound - recursive call
            return encodeCompound(writer, subitem, variation);

        case VariationType::Explicit:
            return encodeExplicit(writer, subitem, variation);
    }

    return std::unexpected(Error(
        ErrorCode::EncodingFailed,
        "Unknown variation type in compound subfield"));
}

/// Encode a Compound variation (sub-FSPEC)
Result<void> encodeCompound(
    utils::BitWriter& writer,
    const ParsedDataItem& item,
    const ItemVariation& variation)
{
    // Path 1: raw_data (backward compatible)
    if (!item.raw_data.empty()) {
        writer.writeBytes(item.raw_data);
        return {};
    }

    // Path 2: Field-based encoding
    // Step 1: Find which subfields are present in item.fields
    std::vector<size_t> present_indices;
    for (size_t i = 0; i < variation.subfields.size(); ++i) {
        const auto& sf = variation.subfields[i];
        if (sf.is_spare) continue;

        FieldId sf_id = fieldId(sf.name);
        if (item.fields.contains(sf_id)) {
            present_indices.push_back(i);
        }
    }

    if (present_indices.empty()) {
        return std::unexpected(Error(ErrorCode::EncodingFailed,
            std::format("Compound item {} has no present subfields",
                        static_cast<uint16_t>(item.number))));
    }

    // Step 2: Build sub-FSPEC
    // The sub-FSPEC uses the same FX-continuation pattern as the main FSPEC
    // Each byte has 7 subfield bits (MSB to bit 1) and 1 FX bit (bit 0)
    size_t max_idx = present_indices.back();
    size_t num_fspec_bytes = (max_idx / 7) + 1;
    std::vector<uint8_t> sub_fspec(num_fspec_bytes, 0);

    for (size_t idx : present_indices) {
        size_t byte = idx / 7;
        size_t bit_in_byte = 6 - (idx % 7);  // Bits 7-1 (0-indexed: 6-0), bit 0 is FX
        sub_fspec[byte] |= static_cast<uint8_t>(1 << (bit_in_byte + 1));
    }

    // Set FX bits (except last byte)
    for (size_t i = 0; i + 1 < num_fspec_bytes; ++i) {
        sub_fspec[i] |= 0x01;  // FX = 1
    }
    // Last byte has FX = 0 (already 0)

    // Write sub-FSPEC
    writer.writeBytes(sub_fspec);

    // Step 3: Encode each present subfield in order
    for (size_t idx : present_indices) {
        const auto& sf = variation.subfields[idx];
        if (!sf.variation) continue;  // Shouldn't happen for non-spare

        // Get subfield data from item.fields
        FieldId sf_id = fieldId(sf.name);
        auto it = item.fields.find(sf_id);
        if (it == item.fields.end()) continue;

        // The subfield value should be a FieldMap containing the subfield's fields
        const FieldMap* subfield_fields = nullptr;
        if (auto* fm = it->second.get<FieldMap>()) {
            subfield_fields = fm;
        }

        if (subfield_fields) {
            auto result = encodeSubfieldVariation(writer, *subfield_fields,
                                                   *sf.variation, item.number);
            if (!result) return result;
        } else {
            // Subfield is present but not a FieldMap - might be a single value
            // Create a FieldMap with the value as a single field
            // This handles cases where the subfield is a simple Element
            if (sf.variation->type == VariationType::Element ||
                sf.variation->type == VariationType::Group) {
                // For Element/Group, encode directly from fields
                ParsedDataItem subitem;
                subitem.number = item.number;

                // If the subfield variation has fields, try to map
                if (!sf.variation->fields.empty()) {
                    // Put the value under the first field's name
                    subitem.fields[fieldId(sf.variation->fields[0].name)] = it->second;
                }

                auto result = encodeGroupFields(writer, subitem, *sf.variation);
                if (!result) return result;
            } else {
                // Other types need FieldMap
                return std::unexpected(Error(
                    ErrorCode::EncodingFailed,
                    std::format("Compound subfield {} requires FieldMap for encoding",
                                sf.name)));
            }
        }
    }

    return {};
}

/// Encode an Explicit variation (length-prefixed)
Result<void> encodeExplicit(
    utils::BitWriter& writer,
    const ParsedDataItem& item,
    const ItemVariation& /*variation*/)
{
    // If we have raw data, write it directly (assumes length byte is included)
    if (!item.raw_data.empty()) {
        writer.writeBytes(item.raw_data);
        return {};
    }

    // Check for payload in item.value (vector<uint8_t>)
    if (item.value.has_value()) {
        if (auto* payload = item.value->get<std::vector<uint8_t>>()) {
            // ASTERIX explicit length includes the length byte itself
            // So length = 1 (length byte) + payload size
            if (payload->size() > 254) {
                return std::unexpected(Error(
                    ErrorCode::EncodingFailed,
                    std::format("Explicit item {} payload too large: {} bytes (max 254)",
                                static_cast<uint16_t>(item.number), payload->size())
                ));
            }
            uint8_t length = static_cast<uint8_t>(payload->size() + 1);
            writer.writeU8(length);
            writer.writeBytes(*payload);
            return {};
        }
    }

    // Get length from LEN field (for manual field-based construction)
    auto it = item.fields.find(fieldId("LEN"));
    if (it != item.fields.end()) {
        if (auto* v = it->second.get<uint64_t>()) {
            uint8_t length = static_cast<uint8_t>(*v);
            if (length == 0) {
                return std::unexpected(Error(
                    ErrorCode::EncodingFailed,
                    std::format("Explicit item {} has zero length",
                                static_cast<uint16_t>(item.number))
                ));
            }
            writer.writeU8(length);
            // Write padding bytes for the remaining data (length includes the length byte)
            for (size_t i = 1; i < length; ++i) {
                writer.writeU8(0);
            }
            return {};
        }
    }

    // No payload data provided
    return std::unexpected(Error(
        ErrorCode::EncodingFailed,
        std::format("Explicit item {} has no payload data (set raw_data, value, or LEN field)",
                    static_cast<uint16_t>(item.number))
    ));
}

} // anonymous namespace

// ============================================================================
// GenericCodec Implementation
// ============================================================================

GenericCodec::GenericCodec(SpecDocument spec)
    : spec_(std::make_shared<SpecDocument>(std::move(spec)))
{
    buildDataItemDefs();
}

GenericCodec::GenericCodec(std::shared_ptr<const SpecDocument> spec)
    : spec_(std::move(spec))
{
    buildDataItemDefs();
}

Category GenericCodec::category() const noexcept {
    return cat(spec_->category);
}

Version GenericCodec::edition() const noexcept {
    return spec_->edition;
}

std::string_view GenericCodec::name() const noexcept {
    return name_storage_;
}

std::string_view GenericCodec::description() const noexcept {
    return description_storage_;
}

std::span<const DataItemDef> GenericCodec::dataItemDefs() const {
    return item_defs_;
}

void GenericCodec::buildDataItemDefs() {
    name_storage_ = spec_->title;
    description_storage_ = std::format("ASTERIX Category {} - {}", spec_->category, spec_->title);

    item_defs_.clear();
    item_defs_.reserve(spec_->uap.size());

    for (const auto& uap_entry : spec_->uap) {
        if (!uap_entry.item.has_value()) {
            continue;  // FX bit position
        }

        const auto* item_spec = spec_->getItem(*uap_entry.item);
        if (!item_spec) {
            continue;
        }

        auto item_def = convertItemDef(*item_spec, uap_entry.frn);
        item_defs_.push_back(std::move(item_def));
    }
}

DataItemDef GenericCodec::convertItemDef(const DataItemSpec& item_spec, uint8_t frn_val) const {
    DataItemDef def;
    def.number = di(item_spec.number);
    def.frn = frn(frn_val);
    def.name = item_spec.name;
    def.description = item_spec.title;
    def.mandatory = item_spec.mandatory;
    def.type = toDataItemType(item_spec.variation.type);

    // Set size for fixed items (Element and Group types)
    if (def.type == DataItemType::Fixed) {
        // First try bit_size directly
        uint16_t total_bits = item_spec.variation.bit_size;

        // Fallback: sum field bit_sizes if bit_size is 0
        if (total_bits == 0) {
            for (const auto& field : item_spec.variation.fields) {
                total_bits += field.bit_size;
            }
        }

        def.fixed_size = bitsToBytes(total_bits);
    }

    // Set repetitive item size - try repetitive_item_size first, then sum fields
    if (def.type == DataItemType::Repetitive) {
        uint16_t item_bits = item_spec.variation.repetitive_item_size;
        if (item_bits == 0 && item_spec.variation.repeated_item) {
            for (const auto& field : item_spec.variation.repeated_item->fields) {
                item_bits += field.bit_size;
            }
        }
        def.repetitive_item_size = bitsToBytes(item_bits);
    }

    // Set size_calculator for compound items (Issue #17)
    if (def.type == DataItemType::Compound) {
        auto var_ptr = std::make_shared<ItemVariation>(item_spec.variation.clone());
        def.size_calculator = [var_ptr](utils::BitReader& reader, const DataItemDef&) -> Result<size_t> {
            return calculateCompoundSize(reader, *var_ptr, 0);
        };
    }

    // Create custom parser and encoder
    def.custom_parser = createParser(item_spec.variation, item_spec);
    def.custom_encoder = createEncoder(item_spec.variation, item_spec);

    return def;
}

ItemParser GenericCodec::createParser(
    const ItemVariation& variation,
    const DataItemSpec& item_spec) const
{
    // Capture by value to avoid dangling references
    auto var_copy = variation.clone();
    auto item_copy = item_spec.clone();

    // Check if this item has conditional variations
    bool has_conditionals = !item_spec.conditional_variations.empty();

    if (has_conditionals) {
        // Parser with dynamic variation selection based on conditions
        return [item = std::make_shared<DataItemSpec>(std::move(item_copy))]
               (utils::BitReader& reader, const DataItemDef& /*def*/, ParseContext& ctx)
               -> Result<ParsedDataItem>
        {
            // Select variation based on conditions
            const ItemVariation* selected_var = selectVariation(*item, ctx);

            switch (selected_var->type) {
                case VariationType::Element:
                case VariationType::Group:
                    return parseGroupFields(reader, *selected_var, *item, ctx);

                case VariationType::Extended:
                    return parseExtended(reader, *selected_var, *item, ctx);

                case VariationType::Repetitive:
                    return parseRepetitive(reader, *selected_var, *item, ctx);

                case VariationType::Compound:
                    return parseCompound(reader, *selected_var, *item, ctx);

                case VariationType::Explicit:
                    return parseExplicit(reader, *selected_var, *item, ctx);
            }

            return std::unexpected(Error(
                ErrorCode::ParseError,
                std::format("Unknown variation type for item {}", item->number)
            ));
        };
    }

    // Standard parser without conditional variations
    return [var = std::make_shared<ItemVariation>(std::move(var_copy)),
            item = std::make_shared<DataItemSpec>(std::move(item_copy))]
           (utils::BitReader& reader, const DataItemDef& /*def*/, ParseContext& ctx)
           -> Result<ParsedDataItem>
    {
        switch (var->type) {
            case VariationType::Element:
            case VariationType::Group:
                return parseGroupFields(reader, *var, *item, ctx);

            case VariationType::Extended:
                return parseExtended(reader, *var, *item, ctx);

            case VariationType::Repetitive:
                return parseRepetitive(reader, *var, *item, ctx);

            case VariationType::Compound:
                return parseCompound(reader, *var, *item, ctx);

            case VariationType::Explicit:
                return parseExplicit(reader, *var, *item, ctx);
        }

        return std::unexpected(Error(
            ErrorCode::ParseError,
            std::format("Unknown variation type for item {}", item->number)
        ));
    };
}

ItemEncoder GenericCodec::createEncoder(
    const ItemVariation& variation,
    const DataItemSpec& item_spec) const
{
    // Capture by value to avoid dangling references
    auto var_copy = variation.clone();
    auto item_copy = item_spec.clone();

    // Note: For encoding, we use the default variation
    // Conditional variation selection during encoding would require additional context
    // about which variation was used during parsing (stored in raw_data typically)

    return [var = std::make_shared<ItemVariation>(std::move(var_copy)),
            item = std::make_shared<DataItemSpec>(std::move(item_copy))]
           (utils::BitWriter& writer,
            const ParsedDataItem& parsed_item,
            const DataItemDef& /*def*/)
           -> Result<void>
    {
        // If raw_data is present, we use it directly (preserves the original encoding)
        // Otherwise, use the default variation for encoding

        switch (var->type) {
            case VariationType::Element:
            case VariationType::Group:
                return encodeGroupFields(writer, parsed_item, *var);

            case VariationType::Extended:
                return encodeExtended(writer, parsed_item, *var);

            case VariationType::Repetitive:
                return encodeRepetitive(writer, parsed_item, *var);

            case VariationType::Compound:
                return encodeCompound(writer, parsed_item, *var);

            case VariationType::Explicit:
                return encodeExplicit(writer, parsed_item, *var);
        }

        return std::unexpected(Error(
            ErrorCode::EncodingFailed,
            std::format("Unknown variation type for item {}", item->number)
        ));
    };
}

// ============================================================================
// UAP Selection Implementation
// ============================================================================

bool GenericCodec::hasConditionalUaps() const {
    // Return true if there are conditional UAPs with actual conditions
    // (not Type::None, which means no condition defined)
    for (const auto& cuap : spec_->conditional_uaps) {
        if (cuap.condition.type != UapCondition::Type::None) {
            return true;
        }
    }
    return false;
}

bool GenericCodec::hasItemEqualsConditions() const {
    for (const auto& cuap : spec_->conditional_uaps) {
        if (cuap.condition.type == UapCondition::Type::ItemEquals) {
            return true;
        }
    }
    return false;
}

bool GenericCodec::evaluateUapCondition(
    const UapCondition& condition,
    std::span<const uint8_t> data,
    const Fspec* fspec,
    const std::unordered_map<DataItemNumber, ParsedDataItem>& parsed_items) const
{
    switch (condition.type) {
        case UapCondition::Type::None:
            // No condition defined - don't match, fall through to default UAP
            return false;

        case UapCondition::Type::BitSet: {
            // Check if the specified FSPEC bit (FRN) is set
            // Bit numbers are 1-based FRN values
            if (!fspec) return false;

            uint8_t bit_num = condition.bit_number;
            if (bit_num == 0) return false;

            // Use the parsed FSPEC to check if the FRN is present
            return fspec->isPresent(bit_num);
        }

        case UapCondition::Type::ByteEquals: {
            // Check if byte at position equals expected value (with optional mask)
            if (condition.byte_number == 0) return false;

            size_t byte_idx = condition.byte_number - 1;  // 1-based to 0-based
            if (byte_idx >= data.size()) return false;

            uint8_t actual = data[byte_idx] & condition.byte_mask;
            uint8_t expected = condition.byte_value & condition.byte_mask;
            return actual == expected;
        }

        case UapCondition::Type::ItemEquals: {
            // Check if a field in a parsed item equals expected value
            auto it = parsed_items.find(di(condition.item_number));
            if (it == parsed_items.end()) return false;

            const auto& item = it->second;
            auto field_value = item.get<int64_t>(condition.field_name);
            if (!field_value) {
                // Try as unsigned
                auto unsigned_val = item.get<uint64_t>(condition.field_name);
                if (!unsigned_val) return false;
                return static_cast<int64_t>(*unsigned_val) == condition.field_value;
            }
            return *field_value == condition.field_value;
        }
    }

    return false;
}

const std::vector<UapEntry>* GenericCodec::selectUap(
    std::span<const uint8_t> data,
    const Fspec* fspec,
    const std::unordered_map<DataItemNumber, ParsedDataItem>& parsed_items) const
{
    // Evaluate conditional UAPs in order; first match wins
    for (const auto& cuap : spec_->conditional_uaps) {
        if (evaluateUapCondition(cuap.condition, data, fspec, parsed_items)) {
            return &cuap.entries;
        }
    }

    // No conditional UAP matched; use default
    return &spec_->uap;
}

Result<ParsedDataItem> GenericCodec::parseDiscriminatorItem(
    utils::BitReader& reader,
    uint16_t item_number,
    uint8_t frn_val) const
{
    const auto* item_spec = spec_->getItem(item_number);
    if (!item_spec) {
        return std::unexpected(Error(ErrorCode::UnknownDataItem,
            std::format("Discriminator item {} not found in spec", item_number)));
    }

    // Create a temporary parser for this item
    auto parser = createParser(item_spec->variation, *item_spec);
    ParseContext ctx(category());

    // Create a temporary DataItemDef for the parser
    DataItemDef temp_def;
    temp_def.number = di(item_number);
    temp_def.frn = frn(frn_val);
    temp_def.name = item_spec->name;

    return parser(reader, temp_def, ctx);
}

std::vector<DataItemDef> GenericCodec::buildItemDefsForUap(
    const std::vector<UapEntry>& uap_entries) const
{
    std::vector<DataItemDef> defs;
    defs.reserve(uap_entries.size());

    for (const auto& entry : uap_entries) {
        if (!entry.item.has_value()) {
            continue;  // FX bit position
        }

        const auto* item_spec = spec_->getItem(*entry.item);
        if (!item_spec) {
            continue;
        }

        auto def = convertItemDef(*item_spec, entry.frn);
        defs.push_back(std::move(def));
    }

    return defs;
}

Result<Message> GenericCodec::decode(std::span<const uint8_t> record_data) const {
    if (record_data.empty()) {
        return std::unexpected(Error(ErrorCode::RecordTooShort, "Empty record data"));
    }

    // If no conditional UAPs with ItemEquals conditions, use the base class implementation
    if (!hasConditionalUaps()) {
        return ICategoryCodec::decode(record_data);
    }

    Message message(category());
    message.setTimestamp(std::chrono::system_clock::now());

    utils::BitReader reader(record_data);
    size_t start_position = reader.bytePosition();

    // Parse FSPEC
    auto fspec_result = Fspec::parse(reader);
    if (!fspec_result) {
        return std::unexpected(Error(ErrorCode::MalformedFspec,
            std::format("Failed to parse FSPEC for CAT{:03d}: {}",
                        value(category()), fspec_result.error().message())));
    }

    message.setFspec(*fspec_result);

    // Determine which UAP to use
    const std::vector<UapEntry>* selected_uap = nullptr;
    std::unordered_map<DataItemNumber, ParsedDataItem> bootstrap_items;

    // Check for ItemEquals conditions - these require bootstrap parsing
    if (hasItemEqualsConditions()) {
        // Collect all discriminator items needed
        std::set<uint16_t> discriminator_items;
        for (const auto& cuap : spec_->conditional_uaps) {
            if (cuap.condition.type == UapCondition::Type::ItemEquals) {
                discriminator_items.insert(cuap.condition.item_number);
            }
        }

        // Bootstrap parsing: parse discriminator items only
        // Save reader position after FSPEC
        size_t fspec_end_pos = reader.bytePosition();

        // Find discriminator items in the default UAP
        // (Constraint: discriminator items must have same structure in all UAPs)
        ParseContext bootstrap_ctx(category());

        for (auto frn_val : *fspec_result) {
            // Find the item for this FRN in the default UAP
            const UapEntry* entry = nullptr;
            for (const auto& e : spec_->uap) {
                if (e.frn == value(frn_val) && e.item.has_value()) {
                    entry = &e;
                    break;
                }
            }

            if (!entry || !entry->item.has_value()) {
                // Try conditional UAPs
                for (const auto& cuap : spec_->conditional_uaps) {
                    for (const auto& e : cuap.entries) {
                        if (e.frn == value(frn_val) && e.item.has_value()) {
                            entry = &e;
                            break;
                        }
                    }
                    if (entry) break;
                }
            }

            if (!entry || !entry->item.has_value()) {
                // Unknown FRN - can't continue
                return std::unexpected(Error(ErrorCode::UnknownDataItem,
                    std::format("Unknown FRN {} during bootstrap parsing", value(frn_val))));
            }

            // Parse this item
            auto item_result = parseDiscriminatorItem(reader, *entry->item, entry->frn);
            if (!item_result) {
                return std::unexpected(item_result.error());
            }

            // Store in bootstrap items
            bootstrap_items[di(*entry->item)] = *item_result;
            bootstrap_ctx.addParsedItem(di(*entry->item), *item_result);

            // If this is a discriminator item, check if we have all we need
            if (discriminator_items.contains(*entry->item)) {
                discriminator_items.erase(*entry->item);
            }

            // Early exit: if we have all discriminator items, we can select UAP
            if (discriminator_items.empty()) {
                break;
            }
        }

        // Select UAP based on bootstrap items (use parsed FSPEC for BitSet conditions)
        selected_uap = selectUap(record_data, &(*fspec_result), bootstrap_items);

        // Reset reader to after FSPEC for full decode
        reader = utils::BitReader(record_data);
        reader.skipBytes(fspec_end_pos);

    } else {
        // Non-ItemEquals conditions: evaluate against raw data and parsed FSPEC
        selected_uap = selectUap(record_data, &(*fspec_result), bootstrap_items);
    }

    // Build item definitions for the selected UAP
    auto selected_defs = buildItemDefsForUap(*selected_uap);

    // Build lookup map for selected UAP
    std::unordered_map<FieldRefNumber, const DataItemDef*> frn_lookup;
    for (const auto& def : selected_defs) {
        frn_lookup[def.frn] = &def;
    }

    // Create parse context
    ParseContext ctx(category());

    // If we did bootstrap parsing, copy those items to context
    for (const auto& [num, item] : bootstrap_items) {
        ctx.addParsedItem(num, item);
    }

    // Parse each present data item in FRN order
    for (auto frn_val : *fspec_result) {
        auto it = frn_lookup.find(frn_val);
        if (it == frn_lookup.end()) {
            // FRN not found in selected UAP
            return std::unexpected(Error(ErrorCode::UnknownDataItem,
                std::format("Unknown FRN {} for selected UAP in CAT{:03d}",
                            value(frn_val), value(category()))));
        }

        const DataItemDef* item_def = it->second;

        // Check if we already parsed this item during bootstrap
        if (bootstrap_items.contains(item_def->number)) {
            // Use the bootstrap-parsed item and advance reader past it
            const auto& bootstrap_item = bootstrap_items[item_def->number];
            reader.skipBytes(bootstrap_item.raw_data.size());
            message.addItem(bootstrap_item);
            continue;
        }

        auto item_result = item_def->parse(reader, ctx);
        if (!item_result) {
            if (item_def->mandatory) {
                return std::unexpected(item_result.error());
            }
            continue;
        }

        ctx.addParsedItem(item_def->number, *item_result);
        message.addItem(std::move(*item_result));
    }

    // Calculate consumed bytes and store as raw_data
    size_t consumed_bytes = reader.bytePosition() - start_position;
    message.setRawData(std::vector<uint8_t>(
        record_data.begin(),
        record_data.begin() + static_cast<std::ptrdiff_t>(consumed_bytes)));

    // Extract common fields (Data Source Identifier)
    if (auto* di010 = message.getItem(di(10))) {
        if (auto sac = di010->get<uint64_t>("SAC")) {
            if (auto sic = di010->get<uint64_t>("SIC")) {
                message.setDataSourceId(DataSourceId{
                    .sac = static_cast<uint8_t>(*sac),
                    .sic = static_cast<uint8_t>(*sic)
                });
            }
        }
    }

    // Call post-decode hook
    auto post_result = postDecode(message, ctx);
    if (!post_result) {
        return std::unexpected(post_result.error());
    }

    return message;
}

} // namespace sentrix::spec
