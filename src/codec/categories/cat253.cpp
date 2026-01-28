// SPDX-License-Identifier: MIT
// SENTRIX - Category 253 Codec Implementation
// Service Messages - Custom/Proprietary Implementation
//
// NOTE: This is NOT an official EUROCONTROL specification.
// See cat253.hpp for details on this custom UAP.

#include <sentrix/codec/categories/cat253.hpp>
#include <sentrix/codec/field_id.hpp>
#include <sentrix/codec/registry.hpp>
#include <sentrix/logging/logger.hpp>
#include <sentrix/utils/endian.hpp>
#include <cmath>
#include <sstream>
#include <iomanip>

namespace sentrix::codec::cat253 {

namespace {
    logging::CategoryLogger log("cat253");
}

// ============================================================================
// Cat253Codec Implementation
// ============================================================================

Cat253Codec::Cat253Codec() {
    initializeItemDefs();
}

void Cat253Codec::initializeItemDefs() {
    item_defs_ = {
        // I253/000 - Message Type (FRN 1)
        DataItemDef{
            .number = di(0),  // Unusual but per spec
            .frn = frn(1),
            .name = "Message Type",
            .description = "Type of service message",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = I000_Fields,
            .mandatory = true
        },

        // I253/010 - Data Source Identifier (FRN 2)
        DataItemDef{
            .number = di(10),
            .frn = frn(2),
            .name = "Data Source Identifier",
            .description = "Identification of the service",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I010_Fields,
            .mandatory = true
        },

        // I253/015 - Service Identifier (FRN 3)
        DataItemDef{
            .number = di(15),
            .frn = frn(3),
            .name = "Service Identifier",
            .description = "Unique service identifier",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = I015_Fields,
            .mandatory = false
        },

        // I253/020 - Service Status (FRN 4)
        DataItemDef{
            .number = di(20),
            .frn = frn(4),
            .name = "Service Status",
            .description = "Current status of the service",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = I020_Fields,
            .mandatory = false
        },

        // I253/030 - Time Stamp (FRN 5)
        DataItemDef{
            .number = di(30),
            .frn = frn(5),
            .name = "Time Stamp",
            .description = "Message timestamp",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = I030_Fields,
            .mandatory = false
        },

        // I253/040 - Sequence Number (FRN 6)
        DataItemDef{
            .number = di(40),
            .frn = frn(6),
            .name = "Sequence Number",
            .description = "Message sequence number",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = I040_Fields,
            .mandatory = false
        },

        // I253/050 - Service Designator (FRN 7)
        DataItemDef{
            .number = di(50),
            .frn = frn(7),
            .name = "Service Designator",
            .description = "Service name string",
            .type = DataItemType::Explicit,
            .mandatory = false
        },

        // FRN 8 = FX

        // I253/100 - Dynamic Message Data (FRN 9)
        // This is the DYNAMIC item - structure varies by Message Type
        DataItemDef{
            .number = di(100),
            .frn = frn(9),
            .name = "Message Data",
            .description = "Dynamic message data varying by message type",
            .type = DataItemType::Dynamic,
            // Dynamic parser and encoder
            .dynamic_parser = parseDI100Dynamic,
            .custom_encoder = encodeDI100Dynamic,
            .mandatory = false
        },

        // I253/110 - Error Information (FRN 10)
        DataItemDef{
            .number = di(110),
            .frn = frn(10),
            .name = "Error Information",
            .description = "Error details",
            .type = DataItemType::Variable,
            .fields = I110_Fields,
            .mandatory = false
        },

        // I253/120 - Connection Parameters (FRN 11)
        DataItemDef{
            .number = di(120),
            .frn = frn(11),
            .name = "Connection Parameters",
            .description = "Connection endpoint details",
            .type = DataItemType::Fixed,
            .fixed_size = 6,
            .fields = I120_Fields,
            .mandatory = false
        },

        // FRN 12 = FX

        // RE - Reserved Expansion Field (FRN 13)
        DataItemDef{
            .number = di(1),
            .frn = frn(13),
            .name = "Reserved Expansion Field",
            .description = "Reserved for future expansion",
            .type = DataItemType::Explicit,
            .mandatory = false
        },

        // SP - Special Purpose Field (FRN 14)
        // Using di(255) to avoid conflict with I000 which uses di(0)
        DataItemDef{
            .number = di(255),
            .frn = frn(14),
            .name = "Special Purpose Field",
            .description = "Reserved for special use",
            .type = DataItemType::Explicit,
            .mandatory = false
        }
    };
}

std::span<const FieldDef> Cat253Codec::getDI100Fields(MessageType mt) {
    switch (mt) {
        case MessageType::ServiceStatus:
            return I100_ServiceStatus_Fields;
        case MessageType::ServiceStatistics:
            return I100_ServiceStatistics_Fields;
        case MessageType::ConnectionStatus:
            return I100_ConnectionStatus_Fields;
        case MessageType::TimeSync:
            return I100_TimeSync_Fields;
        case MessageType::ErrorReport:
            return I100_ErrorReport_Fields;
        default:
            // Return empty span for unknown types
            return {};
    }
}

size_t Cat253Codec::getDI100Size(MessageType mt) {
    switch (mt) {
        case MessageType::ServiceStatus:
            return 8;   // CPU(1) + MEM(1) + CONN(2) + UPTIME(4) = 8 bytes
        case MessageType::ServiceStatistics:
            return 16;  // RXMSG(4) + TXMSG(4) + RXBYTES(4) + TXBYTES(4) = 16 bytes
        case MessageType::ConnectionStatus:
            return 7;   // STATE(1) + PORT(2) + IP(4) = 7 bytes
        case MessageType::TimeSync:
            return 7;   // OFFSET(4) + DRIFT(2) + QUALITY(1) = 7 bytes
        case MessageType::ErrorReport:
            return 4;   // CODE(2) + SEV(1) + COUNT(1) = 4 bytes
        default:
            return 0;
    }
}

Result<void> Cat253Codec::encodeDI100Dynamic(
    utils::BitWriter& writer,
    const ParsedDataItem& item,
    const DataItemDef& /*def*/
) {
    // If we have pre-encoded raw_data, use it directly
    if (!item.raw_data.empty()) {
        writer.writeBytes(item.raw_data);
        return {};
    }

    // Determine message type from the item's fields
    // Try to infer type from which fields are present
    MessageType mt = MessageType::Custom;

    // Check for ServiceStatus fields (CPU, MEM, CONN, UPTIME)
    if (item.has("CPU") || item.has("MEM") ||
        item.has("CONN") || item.has("UPTIME")) {
        mt = MessageType::ServiceStatus;
    }
    // Check for ServiceStatistics fields (RXMSG, TXMSG, RXBYTES, TXBYTES)
    else if (item.has("RXMSG") || item.has("TXMSG") ||
             item.has("RXBYTES") || item.has("TXBYTES")) {
        mt = MessageType::ServiceStatistics;
    }
    // Check for ConnectionStatus fields (STATE, PORT, IP)
    else if (item.has("STATE") && item.has("PORT")) {
        mt = MessageType::ConnectionStatus;
    }
    // Check for TimeSync fields (OFFSET, DRIFT, QUALITY)
    else if (item.has("OFFSET") || item.has("DRIFT")) {
        mt = MessageType::TimeSync;
    }
    // Check for ErrorReport fields (CODE, SEV, COUNT)
    else if (item.has("CODE") && item.has("SEV")) {
        mt = MessageType::ErrorReport;
    }

    auto fields = getDI100Fields(mt);

    if (fields.empty()) {
        // Unknown type with no raw data - write empty
        return {};
    }

    // Calculate total bits needed
    size_t total_bits = 0;
    for (const auto& f : fields) {
        size_t end_bit = f.bit_offset + f.bit_size;
        if (end_bit > total_bits) {
            total_bits = end_bit;
        }
    }
    size_t expected_bytes = (total_bits + 7) / 8;

    // Create output buffer initialized to zero
    std::vector<uint8_t> output(expected_bytes, 0);

    // Encode each field at its correct bit offset position
    for (const auto& f : fields) {
        if (f.type == FieldType::Spare) {
            continue;  // Spare bits are already zero
        }

        auto it = item.fields.find(fieldId(f.name));
        if (it == item.fields.end()) {
            continue;  // Field not present, leave as zero
        }

        // Get field value as unsigned integer
        uint64_t value = 0;
        if (auto uint_val = it->second.asUint()) {
            value = *uint_val;
        } else if (auto int_val = it->second.asInt()) {
            value = static_cast<uint64_t>(*int_val);
        } else if (auto dbl_val = it->second.asDouble()) {
            // Reverse scaling for float types
            double raw_d = (*dbl_val - f.offset) / f.scale;
            value = static_cast<uint64_t>(std::round(raw_d));
        }

        // Mask value to field size
        uint64_t mask = (f.bit_size >= 64) ? ~0ULL : ((1ULL << f.bit_size) - 1);
        value &= mask;

        // Write value at the correct bit offset in output buffer
        // Fields use big-endian bit ordering: bit 0 is MSB of first byte
        size_t bit_pos = f.bit_offset;
        size_t bits_remaining = f.bit_size;

        while (bits_remaining > 0) {
            size_t byte_idx = bit_pos / 8;
            size_t bit_in_byte = bit_pos % 8;
            size_t bits_in_this_byte = std::min(bits_remaining, 8 - bit_in_byte);

            // Extract the bits to write (from MSB side of value)
            size_t shift = bits_remaining - bits_in_this_byte;
            uint8_t bits_to_write = static_cast<uint8_t>((value >> shift) & ((1U << bits_in_this_byte) - 1));

            // Position in output byte (big-endian: bit 0 is MSB)
            size_t shift_in_byte = 8 - bit_in_byte - bits_in_this_byte;
            output[byte_idx] |= static_cast<uint8_t>(bits_to_write << shift_in_byte);

            bit_pos += bits_in_this_byte;
            bits_remaining -= bits_in_this_byte;
        }
    }

    writer.writeBytes(output);
    return {};
}

Result<ParsedDataItem> Cat253Codec::parseDI100Dynamic(
    utils::BitReader& reader,
    const DataItemDef& def,
    const ParseContext& ctx
) {
    // Get message type from previously parsed DI000
    // DI100 is a Dynamic item - its size depends on the message type
    auto mt_opt = ctx.getField<uint64_t>(di(0), "MT");
    if (!mt_opt) {
        // Cannot parse DI100 without knowing the message type
        // This is a protocol error - DI000 should always come before DI100
        log.error("DI100 dynamic parsing: Message Type (DI000) not found in context");
        return std::unexpected(Error(ErrorCode::MissingRequiredField,
            "DI100 requires Message Type (DI000) to be parsed first"));
    }

    auto message_type = static_cast<MessageType>(*mt_opt);
    auto fields = getDI100Fields(message_type);
    size_t expected_size = getDI100Size(message_type);

    if (fields.empty() || expected_size == 0) {
        // Unknown or unsupported message type
        log.warnf("DI100: Unknown message type {} - skipping", static_cast<int>(message_type));

        // For Custom type (255), we can't know the size - return error
        if (message_type == MessageType::Custom) {
            return std::unexpected(Error(ErrorCode::NotImplemented,
                "Custom message type DI100 requires explicit size information"));
        }

        // Return empty item for unsupported known types
        ParsedDataItem item;
        item.number = def.number;
        item.name = def.name;
        return item;
    }

    // Validate we have enough data
    if (!reader.hasRemaining(expected_size)) {
        return std::unexpected(Error(ErrorCode::BufferUnderrun,
            std::format("Not enough data for DI100: need {}, have {}",
                        expected_size, reader.remainingBytes())));
    }

    // Read raw data
    ParsedDataItem item;
    item.number = def.number;
    item.name = def.name;
    item.raw_data.resize(expected_size);
    for (size_t i = 0; i < expected_size; ++i) {
        auto byte = reader.readU8();
        if (byte) {
            item.raw_data[i] = *byte;
        }
    }

    // Parse fields from raw data
    utils::BitReader field_reader(item.raw_data);
    for (const auto& f : fields) {
        if (f.type == FieldType::Spare) continue;

        field_reader.reset();
        field_reader.skipBits(f.bit_offset);
        auto result = f.parse(field_reader);
        if (result) {
            item.fields[fieldId(f.name)] = *result;
        }
    }

    log.debugf("Parsed DI100 for message type {} with {} fields",
               static_cast<int>(message_type), item.fields.size());

    return item;
}

Result<void> Cat253Codec::postDecode(Message& message, ParseContext& ctx) const {
    // Store message type in context for later reference
    if (auto* di000 = message.getItem(di(0))) {
        if (auto mt = di000->get<uint64_t>("MT")) {
            ctx.set("MessageType", *mt);
        }
    }

    return {};
}

// ============================================================================
// Helper Functions
// ============================================================================

namespace helpers {

Result<Cat253Data> extractCat253Data(const Message& msg) {
    if (value(msg.category()) != 253) {
        return std::unexpected(Error(ErrorCode::InvalidCategory,
            "Message is not CAT253"));
    }

    Cat253Data data{};

    // Data Source (required)
    if (auto ds = msg.dataSourceId()) {
        data.data_source = *ds;
    }

    // Message Type (DI000)
    if (auto* di000 = msg.getItem(di(0))) {
        if (auto mt = di000->get<uint64_t>("MT")) {
            data.message_type = static_cast<MessageType>(*mt);
        }
    }

    // Service Identifier (DI015)
    if (auto* di015 = msg.getItem(di(15))) {
        if (auto sid = di015->get<uint64_t>("SID")) {
            data.service_id = static_cast<uint8_t>(*sid);
        }
    }

    // Time Stamp (DI030)
    if (auto* di030 = msg.getItem(di(30))) {
        if (auto ts = di030->get<uint64_t>("TS")) {
            data.timestamp = static_cast<uint32_t>(*ts);
        }
    }

    // Sequence Number (DI040)
    if (auto* di040 = msg.getItem(di(40))) {
        if (auto sn = di040->get<uint64_t>("SN")) {
            data.sequence_number = static_cast<uint16_t>(*sn);
        }
    }

    // Dynamic Data (DI100)
    if (auto* di100 = msg.getItem(di(100))) {
        switch (data.message_type) {
            case MessageType::ServiceStatus: {
                Cat253Data::ServiceStatusData ss;
                if (auto cpu = di100->get<uint64_t>("CPU"))
                    ss.cpu_usage = static_cast<uint8_t>(*cpu);
                if (auto mem = di100->get<uint64_t>("MEM"))
                    ss.mem_usage = static_cast<uint8_t>(*mem);
                if (auto conn = di100->get<uint64_t>("CONN"))
                    ss.connections = static_cast<uint16_t>(*conn);
                if (auto up = di100->get<uint64_t>("UPTIME"))
                    ss.uptime = static_cast<uint32_t>(*up);
                data.service_status = ss;
                break;
            }
            case MessageType::ServiceStatistics: {
                Cat253Data::StatisticsData stats;
                if (auto rx = di100->get<uint64_t>("RXMSG"))
                    stats.rx_messages = static_cast<uint32_t>(*rx);
                if (auto tx = di100->get<uint64_t>("TXMSG"))
                    stats.tx_messages = static_cast<uint32_t>(*tx);
                if (auto rxb = di100->get<uint64_t>("RXBYTES"))
                    stats.rx_bytes = static_cast<uint32_t>(*rxb);
                if (auto txb = di100->get<uint64_t>("TXBYTES"))
                    stats.tx_bytes = static_cast<uint32_t>(*txb);
                data.statistics = stats;
                break;
            }
            case MessageType::ConnectionStatus: {
                Cat253Data::ConnectionStatusData cs;
                if (auto state = di100->get<uint64_t>("STATE"))
                    cs.state = static_cast<uint8_t>(*state);
                if (auto port = di100->get<uint64_t>("PORT"))
                    cs.port = static_cast<uint16_t>(*port);
                if (auto ip = di100->get<uint64_t>("IP"))
                    cs.ip_address = static_cast<uint32_t>(*ip);
                data.connection_status = cs;
                break;
            }
            case MessageType::ErrorReport: {
                Cat253Data::ErrorData err;
                if (auto code = di100->get<uint64_t>("CODE"))
                    err.code = static_cast<uint16_t>(*code);
                if (auto sev = di100->get<uint64_t>("SEV"))
                    err.severity = static_cast<uint8_t>(*sev);
                if (auto cnt = di100->get<uint64_t>("COUNT"))
                    err.count = static_cast<uint8_t>(*cnt);
                data.error = err;
                break;
            }
            default:
                // Other types don't have specific extraction
                break;
        }
    }

    return data;
}

std::string ipToString(uint32_t ip) {
    std::ostringstream oss;
    oss << ((ip >> 24) & 0xFF) << "."
        << ((ip >> 16) & 0xFF) << "."
        << ((ip >> 8) & 0xFF) << "."
        << (ip & 0xFF);
    return oss.str();
}

} // namespace helpers

// ============================================================================
// Auto-registration
// ============================================================================

SENTRIX_REGISTER_CODEC(Cat253Codec)

} // namespace sentrix::codec::cat253
