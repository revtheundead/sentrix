// SPDX-License-Identifier: MIT
// SENTRIX - Data Item Parsing/Encoding Implementation

#include <sentrix/codec/condition.hpp>
#include <sentrix/codec/data_item.hpp>
#include <sentrix/codec/fspec.hpp>
#include <sentrix/logging/logger.hpp>
#include <algorithm>
#include <cmath>

namespace sentrix::codec {

namespace {
    logging::CategoryLogger log("codec");

    /// Maximum reasonable size for ASTERIX data items (bytes)
    /// Used to prevent excessive memory allocation from malformed data
    constexpr size_t kMaxDataItemSize = 65536;
}

// ============================================================================
// FieldDef::parse - Parse a single field from BitReader
// ============================================================================

Result<FieldValue> FieldDef::parse(utils::BitReader& reader) const {
    if (!reader.hasBitsRemaining(bit_size)) {
        return std::unexpected(Error(ErrorCode::BufferUnderrun,
            std::format("Not enough bits for field '{}': need {}, have {}",
                        name, bit_size, reader.remainingBits())));
    }

    switch (type) {
        case FieldType::Unsigned: {
            auto raw = reader.readBits(bit_size);
            if (!raw) {
                return std::unexpected(Error(ErrorCode::DecodingFailed,
                    std::format("Failed to read unsigned field '{}'", name)));
            }
            return FieldValue(static_cast<uint64_t>(*raw));
        }

        case FieldType::Signed: {
            auto raw = reader.readSignedBits(bit_size);
            if (!raw) {
                return std::unexpected(Error(ErrorCode::DecodingFailed,
                    std::format("Failed to read signed field '{}'", name)));
            }
            return FieldValue(static_cast<int64_t>(*raw));
        }

        case FieldType::Float: {
            // Unsigned float: raw value is treated as unsigned
            auto raw = reader.readBits(bit_size);
            if (!raw) {
                return std::unexpected(Error(ErrorCode::DecodingFailed,
                    std::format("Failed to read float field '{}'", name)));
            }
            double value = static_cast<double>(*raw) * scale + offset;
            return FieldValue(value);
        }

        case FieldType::SignedFloat: {
            // Signed float: raw value is treated as two's complement signed
            auto raw = reader.readSignedBits(bit_size);
            if (!raw) {
                return std::unexpected(Error(ErrorCode::DecodingFailed,
                    std::format("Failed to read signed float field '{}'", name)));
            }
            double value = static_cast<double>(*raw) * scale + offset;
            return FieldValue(value);
        }

        case FieldType::Boolean: {
            auto raw = reader.readBit();
            if (!raw) {
                return std::unexpected(Error(ErrorCode::DecodingFailed,
                    std::format("Failed to read boolean field '{}'", name)));
            }
            return FieldValue(static_cast<bool>(*raw));
        }

        case FieldType::Spare: {
            // Skip spare bits
            reader.skipBits(bit_size);
            return FieldValue(std::monostate{});
        }

        case FieldType::Enum: {
            auto raw = reader.readBits(bit_size);
            if (!raw) {
                return std::unexpected(Error(ErrorCode::DecodingFailed,
                    std::format("Failed to read enum field '{}'", name)));
            }
            // Store as unsigned, lookup can be done later
            return FieldValue(static_cast<uint64_t>(*raw));
        }

        case FieldType::String: {
            // Assuming IA5 6-bit encoding, calculate character count
            size_t char_count = bit_size / 6;
            auto str = reader.readIA5String(char_count);
            if (!str) {
                return std::unexpected(Error(ErrorCode::DecodingFailed,
                    std::format("Failed to read string field '{}'", name)));
            }
            // Trim trailing spaces
            while (!str->empty() && str->back() == ' ') {
                str->pop_back();
            }
            return FieldValue(std::move(*str));
        }

        case FieldType::Raw: {
            size_t byte_count = (bit_size + 7) / 8;
            auto bytes = reader.readBytes(byte_count);
            if (!bytes) {
                return std::unexpected(Error(ErrorCode::DecodingFailed,
                    std::format("Failed to read raw field '{}'", name)));
            }
            return FieldValue(std::vector<uint8_t>(bytes->begin(), bytes->end()));
        }

        case FieldType::Custom:
            // Custom fields require external handling
            return std::unexpected(Error(ErrorCode::NotImplemented,
                std::format("Custom field '{}' requires external parser", name)));
    }

    return std::unexpected(Error(ErrorCode::InternalError,
        std::format("Unknown field type for '{}'", name)));
}

// ============================================================================
// FieldDef::encode - Encode a field value to BitWriter
// ============================================================================

Result<void> FieldDef::encode(utils::BitWriter& writer, const FieldValue& value) const {
    switch (type) {
        case FieldType::Unsigned: {
            auto val = value.asUint();
            if (!val) {
                return std::unexpected(Error(ErrorCode::EncodingFailed,
                    std::format("Cannot encode non-numeric value as unsigned for '{}'", name)));
            }
            writer.writeBits(*val, bit_size);
            return {};
        }

        case FieldType::Signed: {
            auto val = value.asInt();
            if (!val) {
                return std::unexpected(Error(ErrorCode::EncodingFailed,
                    std::format("Cannot encode non-numeric value as signed for '{}'", name)));
            }
            writer.writeSignedBits(*val, bit_size);
            return {};
        }

        case FieldType::Float: {
            auto val = value.asDouble();
            if (!val) {
                return std::unexpected(Error(ErrorCode::EncodingFailed,
                    std::format("Cannot encode non-numeric value as float for '{}'", name)));
            }
            // Validate scale to prevent division by zero
            if (scale == 0.0) {
                return std::unexpected(Error(ErrorCode::EncodingFailed,
                    std::format("Field '{}' has invalid scale factor of 0", name)));
            }
            // Reverse the scaling: raw = (value - offset) / scale
            double raw_d = (*val - offset) / scale;
            uint64_t raw = static_cast<uint64_t>(std::round(raw_d));
            writer.writeBits(raw, bit_size);
            return {};
        }

        case FieldType::SignedFloat: {
            auto val = value.asDouble();
            if (!val) {
                return std::unexpected(Error(ErrorCode::EncodingFailed,
                    std::format("Cannot encode non-numeric value as signed float for '{}'", name)));
            }
            // Validate scale to prevent division by zero
            if (scale == 0.0) {
                return std::unexpected(Error(ErrorCode::EncodingFailed,
                    std::format("Field '{}' has invalid scale factor of 0", name)));
            }
            // Reverse the scaling: raw = (value - offset) / scale
            double raw_d = (*val - offset) / scale;
            int64_t raw = static_cast<int64_t>(std::round(raw_d));
            writer.writeSignedBits(raw, bit_size);
            return {};
        }

        case FieldType::Boolean: {
            auto val = value.asBool();
            if (!val) {
                return std::unexpected(Error(ErrorCode::EncodingFailed,
                    std::format("Cannot encode non-boolean value for '{}'", name)));
            }
            writer.writeBit(*val);
            return {};
        }

        case FieldType::Spare: {
            // Write zeros for spare bits
            writer.writeBits(0, bit_size);
            return {};
        }

        case FieldType::Enum: {
            auto val = value.asUint();
            if (!val) {
                return std::unexpected(Error(ErrorCode::EncodingFailed,
                    std::format("Cannot encode non-numeric value as enum for '{}'", name)));
            }
            writer.writeBits(*val, bit_size);
            return {};
        }

        case FieldType::String: {
            auto* str = value.get<std::string>();
            if (!str) {
                return std::unexpected(Error(ErrorCode::EncodingFailed,
                    std::format("Cannot encode non-string value for '{}'", name)));
            }
            size_t char_count = bit_size / 6;
            writer.writeIA5String(*str, char_count);
            return {};
        }

        case FieldType::Raw: {
            auto* bytes = value.get<std::vector<uint8_t>>();
            if (!bytes) {
                return std::unexpected(Error(ErrorCode::EncodingFailed,
                    std::format("Cannot encode non-bytes value for '{}'", name)));
            }
            writer.writeBytes(*bytes);
            return {};
        }

        case FieldType::Custom:
            return std::unexpected(Error(ErrorCode::NotImplemented,
                std::format("Custom field '{}' requires external encoder", name)));
    }

    return std::unexpected(Error(ErrorCode::InternalError,
        std::format("Unknown field type for '{}'", name)));
}

// ============================================================================
// DataItemDef::calculateSize
// ============================================================================

Result<size_t> DataItemDef::calculateSize(utils::BitReader& reader) const {
    switch (type) {
        case DataItemType::Fixed:
            return fixed_size;

        case DataItemType::Extended: {
            // Scan for FX bits to determine length
            // Note: We use peekU8 which doesn't advance position, then manually
            // track how far to look ahead
            size_t size = 0;
            size_t scan_offset = 0;

            // Get remaining data as a span for scanning without modifying reader
            auto remaining = reader.remainingData();

            while (scan_offset < remaining.size()) {
                uint8_t byte = remaining[scan_offset];
                size++;
                scan_offset++;

                // Check FX bit (LSB) - if 0, this is the last octet
                if ((byte & 0x01) == 0) {
                    return size;
                }
            }

            // Ran out of data without finding terminating octet (FX=0)
            // This is an error - extended items must have a terminating octet
            return std::unexpected(Error(ErrorCode::MalformedFspec,
                std::format("Extended item '{}' has no terminating octet (FX=0 not found after {} bytes)",
                            name, size)));
        }

        case DataItemType::Variable: {
            // First byte is length
            auto len = reader.peekU8();
            if (!len) {
                return std::unexpected(Error(ErrorCode::BufferUnderrun,
                    "Cannot read variable item length"));
            }
            return static_cast<size_t>(*len) + 1;  // +1 for length byte itself
        }

        case DataItemType::Repetitive: {
            // First byte is count
            auto count = reader.peekU8();
            if (!count) {
                return std::unexpected(Error(ErrorCode::BufferUnderrun,
                    "Cannot read repetitive item count"));
            }

            // Check for zero item size (invalid configuration)
            if (repetitive_item_size == 0) {
                return std::unexpected(Error(ErrorCode::InvalidDataItemLength,
                    std::format("Repetitive item '{}' has zero item size", name)));
            }

            // Check for multiplication overflow
            size_t count_val = static_cast<size_t>(*count);
            if (count_val > (kMaxDataItemSize - 1) / repetitive_item_size) {
                return std::unexpected(Error(ErrorCode::InvalidDataItemLength,
                    std::format("Repetitive item '{}' size would overflow", name)));
            }

            return 1 + count_val * repetitive_item_size;
        }

        case DataItemType::Compound: {
            // Need to parse sub-FSPEC to determine size
            // This requires knowing sub-item definitions
            if (size_calculator) {
                return size_calculator(reader, *this);
            }
            return std::unexpected(Error(ErrorCode::NotImplemented,
                "Compound item size calculation requires custom calculator"));
        }

        case DataItemType::Explicit: {
            // First byte is length
            auto len = reader.peekU8();
            if (!len) {
                return std::unexpected(Error(ErrorCode::BufferUnderrun,
                    "Cannot read explicit item length"));
            }
            return static_cast<size_t>(*len);
        }

        case DataItemType::Dynamic:
            // Dynamic items require context to determine size
            if (size_calculator) {
                return size_calculator(reader, *this);
            }
            return std::unexpected(Error(ErrorCode::NotImplemented,
                "Dynamic item size calculation requires custom calculator"));
    }

    return std::unexpected(Error(ErrorCode::InternalError, "Unknown data item type"));
}

// ============================================================================
// DataItemDef::parse
// ============================================================================

Result<ParsedDataItem> DataItemDef::parse(utils::BitReader& reader, ParseContext& ctx) const {
    // Use custom parser if provided
    if (custom_parser) {
        return custom_parser(reader, *this, ctx);
    }

    // Use dynamic parser for Dynamic type
    if (type == DataItemType::Dynamic && dynamic_parser) {
        return dynamic_parser(reader, *this, ctx);
    }

    // Use standard parsers
    auto parser = parsers::getParserForType(type);
    return parser(reader, *this, ctx);
}

// ============================================================================
// Encoder Forward Declarations
// ============================================================================

namespace encoders {
    Result<void> encodeFixed(utils::BitWriter& writer, const ParsedDataItem& item, const DataItemDef& def);
    Result<void> encodeExtended(utils::BitWriter& writer, const ParsedDataItem& item, const DataItemDef& def);
    Result<void> encodeVariable(utils::BitWriter& writer, const ParsedDataItem& item, const DataItemDef& def);
    Result<void> encodeRepetitive(utils::BitWriter& writer, const ParsedDataItem& item, const DataItemDef& def);
    Result<void> encodeCompound(utils::BitWriter& writer, const ParsedDataItem& item, const DataItemDef& def);
    Result<void> encodeExplicit(utils::BitWriter& writer, const ParsedDataItem& item, const DataItemDef& def);
}

// ============================================================================
// DataItemDef::encode
// ============================================================================

Result<void> DataItemDef::encode(utils::BitWriter& writer, const ParsedDataItem& item) const {
    // Use empty context for backward compatibility
    ParseContext empty_ctx(cat(0));
    return encode(writer, item, empty_ctx);
}

Result<void> DataItemDef::encode(utils::BitWriter& writer, const ParsedDataItem& item,
                                  const ParseContext& ctx) const {
    if (custom_encoder) {
        return custom_encoder(writer, item, *this);
    }

    // For fixed items with conditional fields, select the appropriate field set
    if (type == DataItemType::Fixed && !conditional_fields.empty()) {
        for (const auto& cfs : conditional_fields) {
            if (cfs.condition.evaluate(ctx)) {
                // Create a temporary def with selected fields
                DataItemDef selected_def = *this;
                selected_def.fields = cfs.fields;
                if (cfs.fixed_size > 0) {
                    selected_def.fixed_size = cfs.fixed_size;
                }
                selected_def.conditional_fields = {};  // Clear to prevent recursion
                return encoders::encodeFixed(writer, item, selected_def);
            }
        }
        // No condition matched, use default
    }

    switch (type) {
        case DataItemType::Fixed:
            return encoders::encodeFixed(writer, item, *this);
        case DataItemType::Extended:
            return encoders::encodeExtended(writer, item, *this);
        case DataItemType::Variable:
            return encoders::encodeVariable(writer, item, *this);
        case DataItemType::Repetitive:
            return encoders::encodeRepetitive(writer, item, *this);
        case DataItemType::Compound:
            return encoders::encodeCompound(writer, item, *this);
        case DataItemType::Explicit:
            return encoders::encodeExplicit(writer, item, *this);
        default:
            return std::unexpected(Error(ErrorCode::NotImplemented,
                std::format("Encoding not implemented for item type {}", static_cast<int>(type))));
    }
}

// ============================================================================
// Standard Parsers
// ============================================================================

namespace parsers {

Result<ParsedDataItem> parseFixed(utils::BitReader& reader,
                                  const DataItemDef& def,
                                  ParseContext& ctx) {
    // For items with conditional fields, select the appropriate field set
    size_t size_to_read = def.fixed_size;
    std::span<const FieldDef> fields_to_use = def.fields;

    if (!def.conditional_fields.empty()) {
        // Only evaluate conditions if there are conditional field sets
        for (const auto& cfs : def.conditional_fields) {
            if (cfs.condition.evaluate(ctx)) {
                if (cfs.fixed_size > 0) {
                    size_to_read = cfs.fixed_size;
                }
                fields_to_use = cfs.fields;
                break;
            }
        }
    }

    if (!reader.hasRemaining(size_to_read)) {
        return std::unexpected(Error(ErrorCode::BufferUnderrun,
            std::format("Not enough data for fixed item '{}': need {}, have {}",
                        def.name, size_to_read, reader.remainingBytes())));
    }

    ParsedDataItem item;
    item.number = def.number;
    item.name = def.name;

    // Read raw bytes
    auto raw = reader.readBytes(size_to_read);
    if (!raw) {
        return std::unexpected(Error(ErrorCode::BufferUnderrun,
            std::format("Failed to read fixed item '{}'", def.name)));
    }
    item.raw_data.assign(raw->begin(), raw->end());

    // Parse individual fields
    utils::BitReader field_reader(item.raw_data);
    for (const auto& field : fields_to_use) {
        if (field.type == FieldType::Spare) {
            field_reader.skipBits(field.bit_size);
            continue;
        }

        auto value = field.parse(field_reader);
        if (!value) {
            log.warnf("Failed to parse field '{}' in item '{}': {}",
                      field.name, def.name, value.error().message());
            continue;  // Continue with other fields
        }
        item.fields[fieldId(field.name)] = std::move(*value);
    }

    return item;
}

Result<ParsedDataItem> parseExtended(utils::BitReader& reader,
                                     const DataItemDef& def,
                                     ParseContext& ctx) {
    // For items with conditional fields, select the appropriate field set
    std::span<const FieldDef> fields = def.fields;

    if (!def.conditional_fields.empty()) {
        for (const auto& cfs : def.conditional_fields) {
            if (cfs.condition.evaluate(ctx)) {
                fields = cfs.fields;
                break;
            }
        }
    }

    ParsedDataItem item;
    item.number = def.number;
    item.name = def.name;

    // Read octets until FX=0
    while (reader.hasRemaining(1)) {
        auto byte = reader.readU8();
        if (!byte) {
            return std::unexpected(Error(ErrorCode::BufferUnderrun,
                std::format("Failed to read extended item '{}'", def.name)));
        }
        item.raw_data.push_back(*byte);

        // Check FX bit (bit 1, LSB)
        if ((*byte & 0x01) == 0) {
            break;  // Last octet
        }
    }

    if (item.raw_data.empty()) {
        return std::unexpected(Error(ErrorCode::MalformedFspec,
            std::format("Extended item '{}' has no data", def.name)));
    }

    // Parse fields across all octets using selected field set
    // Extended items have 7 data bits + 1 FX bit per octet
    // Fields are packed sequentially across the 7-bit data portions
    utils::BitReader field_reader(item.raw_data);
    size_t field_idx = 0;
    size_t bits_in_octet = 0;  // Track position within current octet's 7 data bits
    size_t current_octet = 0;

    while (field_idx < fields.size() && current_octet < item.raw_data.size()) {
        const auto& field = fields[field_idx];

        // Check if we have enough bits remaining in this octet
        size_t bits_remaining_in_octet = 7 - bits_in_octet;

        if (field.bit_size <= bits_remaining_in_octet) {
            // Field fits entirely in current octet's data portion
            if (field.type == FieldType::Spare) {
                field_reader.skipBits(field.bit_size);
            } else if (field.bit_size == 1) {
                auto value = field_reader.readBit();
                if (value) {
                    item.fields[fieldId(field.name)] = FieldValue(static_cast<bool>(*value));
                }
            } else {
                auto value = field.parse(field_reader);
                if (value) {
                    item.fields[fieldId(field.name)] = std::move(*value);
                }
            }
            bits_in_octet += field.bit_size;
            ++field_idx;

            // If we've consumed all 7 data bits, skip FX and move to next octet
            if (bits_in_octet >= 7) {
                field_reader.skipBits(1);  // Skip FX bit
                bits_in_octet = 0;
                ++current_octet;
            }
        } else {
            // Field spans across octet boundary - this indicates a malformed field definition
            // Log warning and skip to avoid infinite loop (Bug #4 fix)
            log.warnf("Field '{}' (size {} bits) spans octet boundary at bit {} in item '{}' - skipping",
                      field.name, field.bit_size, bits_in_octet, def.name);

            // Skip remaining bits in this octet + FX bit and continue
            field_reader.skipBits(bits_remaining_in_octet + 1);
            bits_in_octet = 0;
            ++current_octet;
            ++field_idx;  // Move to next field to avoid infinite loop
        }
    }

    return item;
}

Result<ParsedDataItem> parseVariable(utils::BitReader& reader,
                                     const DataItemDef& def,
                                     ParseContext& /*ctx*/) {
    // First byte is length
    auto length = reader.readU8();
    if (!length) {
        return std::unexpected(Error(ErrorCode::BufferUnderrun,
            std::format("Cannot read length for variable item '{}'", def.name)));
    }

    ParsedDataItem item;
    item.number = def.number;
    item.name = def.name;

    // Read the data
    auto data = reader.readBytes(*length);
    if (!data) {
        return std::unexpected(Error(ErrorCode::BufferUnderrun,
            std::format("Cannot read data for variable item '{}': need {}, have {}",
                        def.name, *length, reader.remainingBytes())));
    }
    item.raw_data.assign(data->begin(), data->end());

    // Parse fields if defined
    if (!def.fields.empty()) {
        utils::BitReader field_reader(item.raw_data);
        for (const auto& field : def.fields) {
            if (field.type == FieldType::Spare) {
                field_reader.skipBits(field.bit_size);
                continue;
            }
            auto value = field.parse(field_reader);
            if (value) {
                item.fields[fieldId(field.name)] = std::move(*value);
            }
        }
    }

    return item;
}

Result<ParsedDataItem> parseRepetitive(utils::BitReader& reader,
                                       const DataItemDef& def,
                                       ParseContext& /*ctx*/) {
    // First byte is repetition count
    auto count = reader.readU8();
    if (!count) {
        return std::unexpected(Error(ErrorCode::BufferUnderrun,
            std::format("Cannot read count for repetitive item '{}'", def.name)));
    }

    ParsedDataItem item;
    item.number = def.number;
    item.name = def.name;

    // Validate total size to prevent excessive memory allocation
    // Check for multiplication overflow before computing total_size
    if (def.repetitive_item_size > 0 &&
        static_cast<size_t>(*count) > kMaxDataItemSize / def.repetitive_item_size) {
        return std::unexpected(Error(ErrorCode::InvalidDataItemLength,
            std::format("Repetitive item '{}' would overflow (count={}, item_size={})",
                        def.name, *count, def.repetitive_item_size)));
    }
    size_t total_size = static_cast<size_t>(*count) * def.repetitive_item_size;
    if (total_size > kMaxDataItemSize) {
        return std::unexpected(Error(ErrorCode::InvalidDataItemLength,
            std::format("Repetitive item '{}' size {} exceeds maximum {} (count={}, item_size={})",
                        def.name, total_size, kMaxDataItemSize, *count, def.repetitive_item_size)));
    }

    auto data = reader.readBytes(total_size);
    if (!data) {
        return std::unexpected(Error(ErrorCode::BufferUnderrun,
            std::format("Cannot read data for repetitive item '{}': need {}, have {}",
                        def.name, total_size, reader.remainingBytes())));
    }
    item.raw_data.assign(data->begin(), data->end());

    // Parse each repetition
    FieldArray repetitions;
    for (size_t i = 0; i < *count; ++i) {
        FieldMap rep_fields;
        utils::BitReader rep_reader(
            std::span(item.raw_data).subspan(i * def.repetitive_item_size, def.repetitive_item_size));

        for (const auto& field : def.fields) {
            if (field.type == FieldType::Spare) {
                rep_reader.skipBits(field.bit_size);
                continue;
            }
            auto value = field.parse(rep_reader);
            if (value) {
                rep_fields[fieldId(field.name)] = std::move(*value);
            }
        }
        repetitions.push_back(FieldValue(std::move(rep_fields)));
    }

    item.value = FieldValue(std::move(repetitions));
    return item;
}

Result<ParsedDataItem> parseCompound(utils::BitReader& reader,
                                     const DataItemDef& def,
                                     ParseContext& ctx) {
    // Parse sub-FSPEC
    auto sub_fspec = Fspec::parse(reader);
    if (!sub_fspec) {
        return std::unexpected(Error(ErrorCode::MalformedFspec,
            std::format("Failed to parse sub-FSPEC for compound item '{}': {}",
                        def.name, sub_fspec.error().message())));
    }

    ParsedDataItem item;
    item.number = def.number;
    item.name = def.name;

    // Store FSPEC bytes
    auto fspec_bytes = sub_fspec->rawBytes();
    item.raw_data.assign(fspec_bytes.begin(), fspec_bytes.end());

    // Parse present sub-items
    for (auto frn : *sub_fspec) {
        // Find sub-item definition
        const DataItemDef* sub_def = nullptr;
        for (const auto& sub : def.sub_items) {
            if (sub.frn == frn) {
                sub_def = &sub;
                break;
            }
        }

        if (!sub_def) {
            log.warnf("Unknown sub-item FRN {} in compound item '{}'",
                      value(frn), def.name);
            continue;
        }

        // Parse sub-item
        auto sub_item = sub_def->parse(reader, ctx);
        if (!sub_item) {
            log.warnf("Failed to parse sub-item '{}' in compound '{}': {}",
                      sub_def->name, def.name, sub_item.error().message());
            continue;
        }

        // Add sub-item's raw data
        item.raw_data.insert(item.raw_data.end(),
                             sub_item->raw_data.begin(),
                             sub_item->raw_data.end());

        // Merge fields with prefix
        // For compound items, we find the original field name and construct
        // the prefixed name "SubItemName.FieldName" for the hash
        for (auto& [field_id, val] : sub_item->fields) {
            // Find the field name by matching field_id against sub_def's fields
            std::string_view field_name;
            for (const auto& f : sub_def->fields) {
                if (fieldId(f.name) == field_id) {
                    field_name = f.name;
                    break;
                }
            }

            // Construct the prefixed field ID using the full name
            // This allows users to look up with has("SRL.SRL") etc.
            std::string prefixed_name = std::string(sub_def->name) + "." + std::string(field_name);
            FieldId prefixed_id = fieldId(prefixed_name);
            item.fields[prefixed_id] = std::move(val);
        }
    }

    return item;
}

Result<ParsedDataItem> parseExplicit(utils::BitReader& reader,
                                     const DataItemDef& def,
                                     ParseContext& /*ctx*/) {
    // First byte is length (including the length byte itself)
    auto length = reader.readU8();
    if (!length) {
        return std::unexpected(Error(ErrorCode::BufferUnderrun,
            std::format("Cannot read length for explicit item '{}'", def.name)));
    }

    if (*length < 1) {
        return std::unexpected(Error(ErrorCode::InvalidDataItemLength,
            std::format("Invalid length {} for explicit item '{}'", *length, def.name)));
    }

    ParsedDataItem item;
    item.number = def.number;
    item.name = def.name;

    // Read remaining data (length - 1 bytes since length byte is included)
    size_t data_len = static_cast<size_t>(*length) - 1;
    if (data_len > 0) {
        auto data = reader.readBytes(data_len);
        if (!data) {
            return std::unexpected(Error(ErrorCode::BufferUnderrun,
                std::format("Cannot read data for explicit item '{}': need {}, have {}",
                            def.name, data_len, reader.remainingBytes())));
        }
        item.raw_data.assign(data->begin(), data->end());
    }

    // Store raw bytes as the value
    item.value = FieldValue(item.raw_data);
    return item;
}

ItemParser getParserForType(DataItemType type) {
    switch (type) {
        case DataItemType::Fixed:
            return parseFixed;
        case DataItemType::Extended:
            return parseExtended;
        case DataItemType::Variable:
            return parseVariable;
        case DataItemType::Repetitive:
            return parseRepetitive;
        case DataItemType::Compound:
            return parseCompound;
        case DataItemType::Explicit:
            return parseExplicit;
        case DataItemType::Dynamic:
            // Dynamic type should use custom parser
            return [](utils::BitReader&, const DataItemDef& def, ParseContext&)
                -> Result<ParsedDataItem> {
                return std::unexpected(Error(ErrorCode::NotImplemented,
                    std::format("Dynamic item '{}' requires custom parser", def.name)));
            };
    }

    return [](utils::BitReader&, const DataItemDef&, ParseContext&)
        -> Result<ParsedDataItem> {
        return std::unexpected(Error(ErrorCode::InternalError, "Unknown data item type"));
    };
}

} // namespace parsers

// ============================================================================
// Standard Encoders
// ============================================================================

namespace encoders {

Result<void> encodeFixed(utils::BitWriter& writer,
                         const ParsedDataItem& item,
                         const DataItemDef& def) {
    // If we have raw data, just write it
    if (!item.raw_data.empty()) {
        writer.writeBytes(item.raw_data);
        return {};
    }

    // Record starting position to calculate written bits
    size_t start_bits = writer.sizeBits();

    // Otherwise, encode from fields
    for (const auto& field : def.fields) {
        auto it = item.fields.find(fieldId(field.name));
        if (it == item.fields.end()) {
            if (field.type == FieldType::Spare) {
                writer.writeBits(0, field.bit_size);
            } else {
                return std::unexpected(Error(ErrorCode::MissingRequiredField,
                    std::format("Missing required field '{}' in item '{}'",
                                field.name, def.name)));
            }
        } else {
            auto result = field.encode(writer, it->second);
            if (!result) {
                return result;
            }
        }
    }

    // Pad to fixed_size if fields don't cover all bits
    // This handles field definitions with gaps (missing spare bits)
    size_t expected_bits = def.fixed_size * 8;
    size_t written_bits = writer.sizeBits() - start_bits;
    if (written_bits < expected_bits) {
        writer.writeBits(0, expected_bits - written_bits);
    }

    return {};
}

Result<void> encodeExtended(utils::BitWriter& writer,
                            const ParsedDataItem& item,
                            const DataItemDef& def) {
    // For extended items, we need to determine which octets are needed
    // based on which fields are present

    if (!item.raw_data.empty()) {
        writer.writeBytes(item.raw_data);
        return {};
    }

    // Extended items have 7 data bits + 1 FX bit per octet
    // Fields are assigned in order across octets
    // We need to determine the last required octet based on present fields

    if (def.fields.empty()) {
        // No fields defined, can't encode
        return std::unexpected(Error(ErrorCode::EncodingFailed,
            std::format("Extended item '{}' has no field definitions", def.name)));
    }

    // Calculate total bits needed and determine last required octet
    // First pass: find the last octet with a non-default/present field
    size_t last_required_octet = 0;
    size_t current_bit = 0;

    for (size_t i = 0; i < def.fields.size(); ++i) {
        const auto& field = def.fields[i];

        // Track which octet this field belongs to
        size_t field_octet = current_bit / 7;

        // Check if this field is present and non-default
        if (field.type != FieldType::Spare) {
            auto it = item.fields.find(fieldId(field.name));
            if (it != item.fields.end()) {
                // Field is present, this octet is required
                last_required_octet = field_octet;
            }
        }

        current_bit += field.bit_size;
    }

    // Ensure at least one octet
    size_t num_octets = last_required_octet + 1;

    // Second pass: encode the octets
    // Each octet layout: [bit7..bit1 = 7 data bits][bit0 = FX]
    std::vector<uint8_t> octets(num_octets, 0);

    current_bit = 0;
    for (const auto& field : def.fields) {
        size_t field_octet = current_bit / 7;
        size_t bit_in_octet = current_bit % 7;  // 0-6, position within 7 data bits

        if (field_octet >= num_octets) {
            break; // Beyond the required octets
        }

        if (field.type == FieldType::Spare) {
            // Leave as zero
            current_bit += field.bit_size;
            continue;
        }

        auto it = item.fields.find(fieldId(field.name));
        if (it == item.fields.end()) {
            // Field not present, leave as zero
            current_bit += field.bit_size;
            continue;
        }

        // Get field value as unsigned integer
        uint64_t value = 0;
        if (field.bit_size == 1) {
            auto val = it->second.asBool();
            value = (val && *val) ? 1 : 0;
        } else {
            auto val = it->second.asUint();
            value = val.value_or(0);
        }

        // Mask value to field size (handle 64-bit edge case to avoid UB)
        uint64_t mask = (field.bit_size >= 64) ? ~0ULL : ((1ULL << field.bit_size) - 1);
        value &= mask;

        // Encode field bits into octet(s)
        // Data bits in octet are at positions 7-1 (bit 0 is FX)
        // bit_in_octet=0 maps to byte bit 7, bit_in_octet=6 maps to byte bit 1
        size_t bits_remaining = field.bit_size;
        size_t local_bit = bit_in_octet;
        size_t octet_idx = field_octet;

        while (bits_remaining > 0 && octet_idx < num_octets) {
            // How many bits can we write in this octet?
            size_t bits_available = 7 - local_bit;
            size_t bits_to_write = std::min(bits_remaining, bits_available);

            // Extract the top 'bits_to_write' bits from our value
            size_t shift_in_value = bits_remaining - bits_to_write;
            uint8_t bits_chunk = static_cast<uint8_t>((value >> shift_in_value) & ((1U << bits_to_write) - 1));

            // Position in byte: data starts at bit 7, local_bit=0 means bit 7
            // After writing 'bits_to_write' bits starting at local_bit,
            // the LSB of the chunk lands at byte bit (7 - local_bit - bits_to_write + 1)
            size_t byte_bit_pos = 7 - local_bit - bits_to_write + 1;
            octets[octet_idx] |= static_cast<uint8_t>(bits_chunk << byte_bit_pos);

            bits_remaining -= bits_to_write;
            local_bit = 0;  // Next octet starts at bit 0
            octet_idx++;
        }

        current_bit += field.bit_size;
    }

    // Set FX bits: FX=1 for all except last octet
    for (size_t i = 0; i < num_octets - 1; ++i) {
        octets[i] |= 0x01; // Set FX bit (bit 1)
    }
    // Last octet has FX=0 (already zero)

    writer.writeBytes(octets);
    return {};
}

Result<void> encodeVariable(utils::BitWriter& writer,
                            const ParsedDataItem& item,
                            const DataItemDef& def) {
    // Get data from value (std::vector<uint8_t>) or raw_data
    // MessageBuilder and API usage populates value, raw_data is fallback
    const std::vector<uint8_t>* data = nullptr;

    if (item.value.has_value()) {
        data = item.value->get<std::vector<uint8_t>>();
    }

    // Fall back to raw_data
    if (!data) {
        data = &item.raw_data;
    }

    if (data->empty()) {
        // Write zero length
        writer.writeU8(0);
        return {};
    }

    // Validate size fits in length byte (max 255)
    if (data->size() > 255) {
        return std::unexpected(Error(ErrorCode::ValueOutOfRange,
            std::format("Variable item '{}' size {} exceeds maximum 255",
                        def.name, data->size())));
    }

    // Write length + data
    writer.writeU8(static_cast<uint8_t>(data->size()));
    writer.writeBytes(*data);
    return {};
}

Result<void> encodeRepetitive(utils::BitWriter& writer,
                              const ParsedDataItem& item,
                              const DataItemDef& def) {
    // Get repetition count from value or fields["_repetitions"]
    // (MessageBuilder stores in fields["_repetitions"], direct construction uses value)
    const FieldArray* arr = nullptr;
    if (item.value.has_value()) {
        arr = item.value->get<FieldArray>();
    }

    // Also check fields["_repetitions"] (used by MessageBuilder API)
    if (!arr) {
        static const FieldId kRepId = fieldId("_repetitions");
        auto it = item.fields.find(kRepId);
        if (it != item.fields.end()) {
            arr = it->second.get<FieldArray>();
        }
    }

    if (!arr) {
        // Try raw data
        if (!item.raw_data.empty()) {
            if (def.repetitive_item_size == 0) {
                return std::unexpected(Error(ErrorCode::InvalidDataItemLength,
                    std::format("Repetitive item '{}' has zero item size", def.name)));
            }
            size_t count = item.raw_data.size() / def.repetitive_item_size;
            if (count > 255) {
                return std::unexpected(Error(ErrorCode::ValueOutOfRange,
                    std::format("Repetitive item '{}' count {} exceeds maximum 255",
                                def.name, count)));
            }
            writer.writeU8(static_cast<uint8_t>(count));
            writer.writeBytes(item.raw_data);
            return {};
        }
        // Empty repetitive item
        writer.writeU8(0);
        return {};
    }

    // Validate count fits in a single byte
    if (arr->size() > 255) {
        return std::unexpected(Error(ErrorCode::ValueOutOfRange,
            std::format("Repetitive item '{}' count {} exceeds maximum 255",
                        def.name, arr->size())));
    }

    writer.writeU8(static_cast<uint8_t>(arr->size()));

    for (const auto& rep : *arr) {
        auto* rep_map = rep.get<FieldMap>();
        if (!rep_map) continue;

        for (const auto& field : def.fields) {
            auto it = rep_map->find(fieldId(field.name));
            if (it != rep_map->end()) {
                auto result = field.encode(writer, it->second);
                if (!result) return result;
            } else if (field.type == FieldType::Spare) {
                writer.writeBits(0, field.bit_size);
            } else {
                return std::unexpected(Error(ErrorCode::MissingRequiredField,
                    std::format("Missing field '{}' in repetitive item", field.name)));
            }
        }
    }

    return {};
}

Result<void> encodeExplicit(utils::BitWriter& writer,
                            const ParsedDataItem& item,
                            const DataItemDef& /*def*/) {
    // Get data from value (std::vector<uint8_t>) or raw_data
    // API usage populates value, raw_data is fallback
    const std::vector<uint8_t>* data = nullptr;

    if (item.value.has_value()) {
        data = item.value->get<std::vector<uint8_t>>();
    }

    // Fall back to raw_data
    if (!data) {
        data = &item.raw_data;
    }

    // Explicit items have a length byte that includes itself
    // Length = 1 (for length byte) + data_size
    size_t total_len = 1 + data->size();

    if (total_len > 255) {
        return std::unexpected(Error(ErrorCode::ValueOutOfRange,
            std::format("Explicit item data too large: {} bytes", data->size())));
    }

    // Write length byte (includes itself)
    writer.writeU8(static_cast<uint8_t>(total_len));

    // Write data
    if (!data->empty()) {
        writer.writeBytes(*data);
    }

    return {};
}

Result<void> encodeCompound(utils::BitWriter& writer,
                            const ParsedDataItem& item,
                            const DataItemDef& def) {
    // For compound items, we need the FSPEC and sub-items
    // The raw_data should contain the complete encoded form
    if (!item.raw_data.empty()) {
        writer.writeBytes(item.raw_data);
        return {};
    }

    // Build sub-FSPEC based on which sub-items have data
    // Sub-items are identified by their prefixed FieldId (e.g., fieldId("SRL.SRL"))
    std::vector<FieldRefNumber> present_frns;

    for (const auto& sub_def : def.sub_items) {
        // Check if any field with this sub-item's prefix exists
        // We use prefixed names like "SubItemName.FieldName"
        bool has_data = false;

        for (const auto& f : sub_def.fields) {
            if (f.type == FieldType::Spare) continue;

            std::string prefixed_name = std::string(sub_def.name) + "." + std::string(f.name);
            FieldId prefixed_id = fieldId(prefixed_name);
            if (item.fields.find(prefixed_id) != item.fields.end()) {
                has_data = true;
                break;
            }
        }

        // Also check for sub-items stored directly
        if (!has_data && item.value.has_value()) {
            auto* sub_items_map = item.value->get<FieldMap>();
            if (sub_items_map) {
                auto it = sub_items_map->find(fieldId(sub_def.name));
                if (it != sub_items_map->end()) {
                    has_data = true;
                }
            }
        }

        if (has_data) {
            present_frns.push_back(sub_def.frn);
        }
    }

    if (present_frns.empty()) {
        // No sub-items present - write empty FSPEC (single zero byte)
        writer.writeU8(0);
        return {};
    }

    // Sort FRNs for consistent ordering
    std::sort(present_frns.begin(), present_frns.end(),
              [](FieldRefNumber a, FieldRefNumber b) { return value(a) < value(b); });

    // Build and write sub-FSPEC
    Fspec sub_fspec;
    for (auto f : present_frns) {
        sub_fspec.setPresent(f);
    }
    auto fspec_bytes = sub_fspec.encode();
    writer.writeBytes(fspec_bytes);

    // Encode each present sub-item in FRN order
    for (auto sub_frn : present_frns) {
        // Find sub-item definition
        const DataItemDef* sub_def = nullptr;
        for (const auto& sub : def.sub_items) {
            if (sub.frn == sub_frn) {
                sub_def = &sub;
                break;
            }
        }

        if (!sub_def) {
            continue; // Should not happen
        }

        // Build ParsedDataItem for this sub-item from prefixed fields
        ParsedDataItem sub_item;
        sub_item.number = sub_def->number;
        sub_item.name = sub_def->name;

        // Extract fields for this sub-item using prefixed names
        // Fields are stored as fieldId("SubItemName.FieldName")
        for (const auto& f : sub_def->fields) {
            if (f.type == FieldType::Spare) continue;

            std::string prefixed_name = std::string(sub_def->name) + "." + std::string(f.name);
            FieldId prefixed_id = fieldId(prefixed_name);
            auto it = item.fields.find(prefixed_id);
            if (it != item.fields.end()) {
                // Store with the original (unprefixed) field ID for encoding
                sub_item.fields[fieldId(f.name)] = it->second;
            }
        }

        // Encode the sub-item
        auto result = sub_def->encode(writer, sub_item);
        if (!result) {
            return std::unexpected(Error(ErrorCode::EncodingFailed,
                std::format("Failed to encode sub-item '{}' in compound '{}': {}",
                            sub_def->name, def.name, result.error().message())));
        }
    }

    return {};
}

} // namespace encoders

} // namespace sentrix::codec
