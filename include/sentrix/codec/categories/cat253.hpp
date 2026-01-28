// SPDX-License-Identifier: MIT
// SENTRIX - Category 253 Codec
// Service Messages - Custom/Proprietary Implementation
//
// NOTE: EUROCONTROL explicitly states "no standard exists for ASTERIX
// category 253". This implementation uses a custom UAP (User Application
// Profile) designed for internal service messages, monitoring, and
// diagnostics. This is NOT an official EUROCONTROL specification.
//
// The UAP defined here is specific to this transceiver implementation
// and may not be compatible with other ASTERIX Category 253 implementations.

#pragma once

#include <sentrix/codec/codec_base.hpp>
#include <sentrix/codec/data_item.hpp>
#include <array>

namespace sentrix::codec::cat253 {

// ============================================================================
// CAT253 Message Types (DI000 values)
// These determine the structure of DI100
// ============================================================================

enum class MessageType : uint8_t {
    ServiceStatus = 1,
    ServiceConfiguration = 2,
    ServiceStatistics = 3,
    ConnectionStatus = 4,
    HeartBeat = 5,
    TimeSync = 6,
    ErrorReport = 7,
    Custom = 255
};

// ============================================================================
// CAT253 Data Item Numbers
// ============================================================================

namespace items {
    constexpr auto I000 = di(0);    // Message Type (note: same number as SP convention)
    constexpr auto I010 = di(10);   // Data Source Identifier
    constexpr auto I015 = di(15);   // Service Identifier
    constexpr auto I020 = di(20);   // Service Status
    constexpr auto I030 = di(30);   // Time Stamp
    constexpr auto I040 = di(40);   // Sequence Number
    constexpr auto I050 = di(50);   // Service Designator
    constexpr auto I100 = di(100);  // Dynamic Message Data (varies by DI000)
    constexpr auto I110 = di(110);  // Error Information
    constexpr auto I120 = di(120);  // Connection Parameters
    constexpr auto RE   = di(1);    // Reserved Expansion Field
    constexpr auto SP   = di(255);  // Special Purpose Field (using 255 to avoid conflict with I000)
}

// ============================================================================
// CAT253 Field Definitions
// ============================================================================

// I253/000 - Message Type (1 byte)
inline constexpr std::array<FieldDef, 1> I000_Fields {{
    { "MT", 0, 8, FieldType::Enum, 1.0, 0.0, "", "Message Type" }
}};

// I253/010 - Data Source Identifier (2 bytes)
inline constexpr std::array<FieldDef, 2> I010_Fields {{
    { "SAC", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "System Area Code" },
    { "SIC", 8, 8, FieldType::Unsigned, 1.0, 0.0, "", "System Identification Code" }
}};

// I253/015 - Service Identifier (1 byte)
inline constexpr std::array<FieldDef, 1> I015_Fields {{
    { "SID", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "Service Identifier" }
}};

// I253/020 - Service Status (1 byte)
inline constexpr std::array<FieldDef, 4> I020_Fields {{
    { "OP", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Operational" },
    { "DG", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Degraded" },
    { "MN", 2, 1, FieldType::Boolean, 1.0, 0.0, "", "Maintenance" },
    { "STATUS", 3, 5, FieldType::Enum, 1.0, 0.0, "", "Status code" }
}};

// I253/030 - Time Stamp (4 bytes)
inline constexpr std::array<FieldDef, 1> I030_Fields {{
    { "TS", 0, 32, FieldType::Unsigned, 1.0, 0.0, "s", "Unix timestamp" }
}};

// I253/040 - Sequence Number (2 bytes)
inline constexpr std::array<FieldDef, 1> I040_Fields {{
    { "SN", 0, 16, FieldType::Unsigned, 1.0, 0.0, "", "Sequence Number" }
}};

// I253/050 - Service Designator (Variable - string)
// Explicit length item containing service name

// ============================================================================
// I253/100 - Dynamic Message Data
// Structure varies based on Message Type (DI000)
// ============================================================================

// DI100 for ServiceStatus (MT=1)
inline constexpr std::array<FieldDef, 4> I100_ServiceStatus_Fields {{
    { "CPU", 0, 8, FieldType::Unsigned, 1.0, 0.0, "%", "CPU Usage" },
    { "MEM", 8, 8, FieldType::Unsigned, 1.0, 0.0, "%", "Memory Usage" },
    { "CONN", 16, 16, FieldType::Unsigned, 1.0, 0.0, "", "Active Connections" },
    { "UPTIME", 32, 32, FieldType::Unsigned, 1.0, 0.0, "s", "Uptime seconds" }
}};

// DI100 for ServiceStatistics (MT=3)
inline constexpr std::array<FieldDef, 4> I100_ServiceStatistics_Fields {{
    { "RXMSG", 0, 32, FieldType::Unsigned, 1.0, 0.0, "", "Messages Received" },
    { "TXMSG", 32, 32, FieldType::Unsigned, 1.0, 0.0, "", "Messages Transmitted" },
    { "RXBYTES", 64, 32, FieldType::Unsigned, 1.0, 0.0, "B", "Bytes Received" },
    { "TXBYTES", 96, 32, FieldType::Unsigned, 1.0, 0.0, "B", "Bytes Transmitted" }
}};

// DI100 for ConnectionStatus (MT=4)
inline constexpr std::array<FieldDef, 3> I100_ConnectionStatus_Fields {{
    { "STATE", 0, 8, FieldType::Enum, 1.0, 0.0, "", "Connection State" },
    { "PORT", 8, 16, FieldType::Unsigned, 1.0, 0.0, "", "Port Number" },
    { "IP", 24, 32, FieldType::Unsigned, 1.0, 0.0, "", "IP Address (IPv4)" }
}};

// DI100 for TimeSync (MT=6)
inline constexpr std::array<FieldDef, 3> I100_TimeSync_Fields {{
    { "OFFSET", 0, 32, FieldType::Signed, 0.001, 0.0, "ms", "Time Offset" },
    { "DRIFT", 32, 16, FieldType::Signed, 0.001, 0.0, "ms/s", "Clock Drift" },
    { "QUALITY", 48, 8, FieldType::Unsigned, 1.0, 0.0, "", "Sync Quality" }
}};

// DI100 for ErrorReport (MT=7)
inline constexpr std::array<FieldDef, 3> I100_ErrorReport_Fields {{
    { "CODE", 0, 16, FieldType::Unsigned, 1.0, 0.0, "", "Error Code" },
    { "SEV", 16, 8, FieldType::Enum, 1.0, 0.0, "", "Severity" },
    { "COUNT", 24, 8, FieldType::Unsigned, 1.0, 0.0, "", "Occurrence Count" }
}};

// I253/110 - Error Information (variable)
inline constexpr std::array<FieldDef, 2> I110_Fields {{
    { "ECODE", 0, 16, FieldType::Unsigned, 1.0, 0.0, "", "Error Code" },
    { "ESEV", 16, 8, FieldType::Enum, 1.0, 0.0, "", "Error Severity" }
}};

// I253/120 - Connection Parameters (6 bytes)
inline constexpr std::array<FieldDef, 3> I120_Fields {{
    { "IP", 0, 32, FieldType::Unsigned, 1.0, 0.0, "", "IP Address (IPv4)" },
    { "PORT", 32, 16, FieldType::Unsigned, 1.0, 0.0, "", "Port Number" }
}};

// ============================================================================
// CAT253 Codec Class
// ============================================================================

class Cat253Codec : public CategoryCodecBase<253, 9, 0> {
public:
    Cat253Codec();

    [[nodiscard]] std::string_view name() const noexcept override {
        return "Service Messages";
    }

    [[nodiscard]] std::string_view description() const noexcept override {
        return "ASTERIX Category 253 - Service Messages with Dynamic Data Items";
    }

    [[nodiscard]] std::span<const DataItemDef> dataItemDefs() const override {
        return item_defs_;
    }

protected:
    [[nodiscard]] Result<void> postDecode(Message& message,
                                          ParseContext& ctx) const override;

private:
    void initializeItemDefs();

    // Dynamic parser for DI100
    static Result<ParsedDataItem> parseDI100Dynamic(
        utils::BitReader& reader,
        const DataItemDef& def,
        const ParseContext& ctx
    );

    // Dynamic encoder for DI100
    static Result<void> encodeDI100Dynamic(
        utils::BitWriter& writer,
        const ParsedDataItem& item,
        const DataItemDef& def
    );

    // Get field definitions for DI100 based on message type
    static std::span<const FieldDef> getDI100Fields(MessageType mt);

    // Get size for DI100 based on message type
    static size_t getDI100Size(MessageType mt);

    std::vector<DataItemDef> item_defs_;
};

// ============================================================================
// CAT253 Specific Message Helpers
// ============================================================================

namespace helpers {

struct Cat253Data {
    DataSourceId data_source;
    MessageType message_type = MessageType::ServiceStatus;
    std::optional<uint8_t> service_id;
    std::optional<uint32_t> timestamp;
    std::optional<uint16_t> sequence_number;

    // Service Status (MT=1)
    struct ServiceStatusData {
        uint8_t cpu_usage = 0;
        uint8_t mem_usage = 0;
        uint16_t connections = 0;
        uint32_t uptime = 0;
    };
    std::optional<ServiceStatusData> service_status;

    // Service Statistics (MT=3)
    struct StatisticsData {
        uint32_t rx_messages = 0;
        uint32_t tx_messages = 0;
        uint32_t rx_bytes = 0;
        uint32_t tx_bytes = 0;
    };
    std::optional<StatisticsData> statistics;

    // Connection Status (MT=4)
    struct ConnectionStatusData {
        uint8_t state = 0;
        uint16_t port = 0;
        uint32_t ip_address = 0;
    };
    std::optional<ConnectionStatusData> connection_status;

    // Error (MT=7)
    struct ErrorData {
        uint16_t code = 0;
        uint8_t severity = 0;
        uint8_t count = 0;
    };
    std::optional<ErrorData> error;
};

[[nodiscard]] Result<Cat253Data> extractCat253Data(const Message& msg);

// Convert IP address to string
[[nodiscard]] std::string ipToString(uint32_t ip);

} // namespace helpers

} // namespace sentrix::codec::cat253
