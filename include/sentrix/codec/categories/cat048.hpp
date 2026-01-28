// SPDX-License-Identifier: MIT
// SENTRIX - Category 048 Codec
// Monoradar Target Reports, Edition 1.23

#pragma once

#include <sentrix/codec/codec_base.hpp>
#include <sentrix/codec/data_item.hpp>
#include <array>

namespace sentrix::codec::cat048 {

// ============================================================================
// CAT048 Data Item Numbers (as per specification)
// ============================================================================

namespace items {
    constexpr auto I010 = di(10);   // Data Source Identifier
    constexpr auto I140 = di(140);  // Time of Day
    constexpr auto I020 = di(20);   // Target Report Descriptor
    constexpr auto I040 = di(40);   // Measured Position in Polar Coordinates
    constexpr auto I070 = di(70);   // Mode-3/A Code in Octal Representation
    constexpr auto I090 = di(90);   // Flight Level in Binary Representation
    constexpr auto I130 = di(130);  // Radar Plot Characteristics
    constexpr auto I220 = di(220);  // Aircraft Address
    constexpr auto I240 = di(240);  // Aircraft Identification
    constexpr auto I250 = di(250);  // BDS Register Data
    constexpr auto I161 = di(161);  // Track Number
    constexpr auto I042 = di(42);   // Calculated Position in Cartesian Coordinates
    constexpr auto I200 = di(200);  // Calculated Track Velocity in Polar Coordinates
    constexpr auto I170 = di(170);  // Track Status
    constexpr auto I210 = di(210);  // Track Quality
    constexpr auto I030 = di(30);   // Warning/Error Conditions
    constexpr auto I080 = di(80);   // Mode-3/A Code Confidence Indicator
    constexpr auto I100 = di(100);  // Mode-C Code and Confidence Indicator
    constexpr auto I110 = di(110);  // Height Measured by 3D Radar
    constexpr auto I120 = di(120);  // Radial Doppler Speed
    constexpr auto I230 = di(230);  // Communications/ACAS Capability and Flight Status
    constexpr auto I260 = di(260);  // ACAS Resolution Advisory Report
    constexpr auto I055 = di(55);   // Mode-1 Code in Octal Representation
    constexpr auto I050 = di(50);   // Mode-2 Code in Octal Representation
    constexpr auto I065 = di(65);   // Mode-1 Code Confidence Indicator
    constexpr auto I060 = di(60);   // Mode-2 Code Confidence Indicator
    constexpr auto SP   = di(0);    // Special Purpose Field
    constexpr auto RE   = di(1);    // Reserved Expansion Field
}

// ============================================================================
// CAT048 Field Definitions
// ============================================================================

// I010 - Data Source Identifier (2 bytes)
inline constexpr std::array<FieldDef, 2> I010_Fields {{
    { "SAC", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "System Area Code" },
    { "SIC", 8, 8, FieldType::Unsigned, 1.0, 0.0, "", "System Identification Code" }
}};

// I140 - Time of Day (3 bytes)
inline constexpr std::array<FieldDef, 1> I140_Fields {{
    { "ToD", 0, 24, FieldType::Float, 1.0/128.0, 0.0, "s", "Time of Day" }
}};

// I020 - Target Report Descriptor (1+ bytes, extended)
inline constexpr std::array<FieldDef, 11> I020_Fields {{
    { "TYP", 0, 3, FieldType::Enum, 1.0, 0.0, "", "Type of detection" },
    { "SIM", 3, 1, FieldType::Boolean, 1.0, 0.0, "", "Simulated target" },
    { "RDP", 4, 1, FieldType::Boolean, 1.0, 0.0, "", "RDP Chain" },
    { "SPI", 5, 1, FieldType::Boolean, 1.0, 0.0, "", "Special Position Identification" },
    { "RAB", 6, 1, FieldType::Boolean, 1.0, 0.0, "", "Report from aircraft transponder" },
    // First extension
    { "TST", 8, 1, FieldType::Boolean, 1.0, 0.0, "", "Test target" },
    { "ERR", 9, 1, FieldType::Boolean, 1.0, 0.0, "", "Extended Range present" },
    { "XPP", 10, 1, FieldType::Boolean, 1.0, 0.0, "", "X-Pulse present" },
    { "ME", 11, 1, FieldType::Boolean, 1.0, 0.0, "", "Military emergency" },
    { "MI", 12, 1, FieldType::Boolean, 1.0, 0.0, "", "Military identification" },
    { "FOEFRI", 13, 2, FieldType::Enum, 1.0, 0.0, "", "FOE/FRI" }
}};

// I040 - Measured Position in Polar Coordinates (4 bytes)
inline constexpr std::array<FieldDef, 2> I040_Fields {{
    { "RHO", 0, 16, FieldType::Float, 1.0/256.0, 0.0, "NM", "Slant range" },
    { "THETA", 16, 16, FieldType::Float, 360.0/65536.0, 0.0, "deg", "Azimuth" }
}};

// I070 - Mode-3/A Code (2 bytes)
inline constexpr std::array<FieldDef, 5> I070_Fields {{
    { "V", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Validated" },
    { "G", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Garbled" },
    { "L", 2, 1, FieldType::Boolean, 1.0, 0.0, "", "Smoothed/Local track" },
    { "spare", 3, 1, FieldType::Spare, 1.0, 0.0, "", "" },
    { "MODE3A", 4, 12, FieldType::Unsigned, 1.0, 0.0, "", "Mode-3/A code (octal)" }
}};

// I090 - Flight Level (2 bytes)
// FL uses two's complement for negative values (below MSL reference)
// LSB = 1/4 FL, range approximately -12 to +1500 FL
inline constexpr std::array<FieldDef, 3> I090_Fields {{
    { "V", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Validated" },
    { "G", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Garbled" },
    { "FL", 2, 14, FieldType::SignedFloat, 0.25, 0.0, "FL", "Flight Level" }
}};

// I220 - Aircraft Address (3 bytes)
inline constexpr std::array<FieldDef, 1> I220_Fields {{
    { "ADDRESS", 0, 24, FieldType::Unsigned, 1.0, 0.0, "", "24-bit ICAO address" }
}};

// I240 - Aircraft Identification (6 bytes)
inline constexpr std::array<FieldDef, 1> I240_Fields {{
    { "IDENT", 0, 48, FieldType::String, 1.0, 0.0, "", "Aircraft identification (IA5)" }
}};

// I161 - Track Number (2 bytes)
inline constexpr std::array<FieldDef, 2> I161_Fields {{
    { "spare", 0, 4, FieldType::Spare, 1.0, 0.0, "", "" },
    { "TRN", 4, 12, FieldType::Unsigned, 1.0, 0.0, "", "Track number" }
}};

// I042 - Calculated Position in Cartesian Coordinates (4 bytes)
// Cartesian coordinates are signed (can be negative relative to radar)
inline constexpr std::array<FieldDef, 2> I042_Fields {{
    { "X", 0, 16, FieldType::SignedFloat, 1.0/128.0, 0.0, "NM", "X component" },
    { "Y", 16, 16, FieldType::SignedFloat, 1.0/128.0, 0.0, "NM", "Y component" }
}};

// I200 - Calculated Track Velocity (4 bytes)
inline constexpr std::array<FieldDef, 2> I200_Fields {{
    { "GSP", 0, 16, FieldType::Float, 1.0/16384.0, 0.0, "NM/s", "Ground speed" },
    { "HDG", 16, 16, FieldType::Float, 360.0/65536.0, 0.0, "deg", "Heading" }
}};

// I170 - Track Status (1+ bytes, extended)
inline constexpr std::array<FieldDef, 11> I170_Fields {{
    { "CNF", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Confirmed vs Tentative Track" },
    { "RAD", 1, 2, FieldType::Enum, 1.0, 0.0, "", "Type of sensor(s)" },
    { "DOU", 3, 1, FieldType::Boolean, 1.0, 0.0, "", "Doubtful association" },
    { "MAH", 4, 1, FieldType::Boolean, 1.0, 0.0, "", "Manoeuvre detection" },
    { "CDM", 5, 2, FieldType::Enum, 1.0, 0.0, "", "Climbing/Descending Mode" },
    // FX bit at position 7
    { "TRE", 8, 1, FieldType::Boolean, 1.0, 0.0, "", "Track End" },
    { "GHO", 9, 1, FieldType::Boolean, 1.0, 0.0, "", "Ghost track" },
    { "SUP", 10, 1, FieldType::Boolean, 1.0, 0.0, "", "Suppressed" },
    { "TCC", 11, 1, FieldType::Boolean, 1.0, 0.0, "", "Track created correlation" },
    { "spare1", 12, 3, FieldType::Spare, 1.0, 0.0, "", "" },
    // FX bit at position 15
    { "spare2", 16, 7, FieldType::Spare, 1.0, 0.0, "", "" }
}};

// I210 - Track Quality (4 bytes)
// Per EUROCONTROL spec: SIGX, SIGY, SIGV, SIGH each 8 bits
inline constexpr std::array<FieldDef, 4> I210_Fields {{
    { "SIGX", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "Sigma X (standard deviation)" },
    { "SIGY", 8, 8, FieldType::Unsigned, 1.0, 0.0, "", "Sigma Y (standard deviation)" },
    { "SIGV", 16, 8, FieldType::Unsigned, 1.0, 0.0, "", "Sigma V (standard deviation)" },
    { "SIGH", 24, 8, FieldType::Unsigned, 1.0, 0.0, "", "Sigma H (standard deviation)" }
}};

// I080 - Mode-3/A Code Confidence Indicator (2 bytes)
inline constexpr std::array<FieldDef, 2> I080_Fields {{
    { "spare", 0, 4, FieldType::Spare, 1.0, 0.0, "", "" },
    { "QA", 4, 12, FieldType::Unsigned, 1.0, 0.0, "", "Quality pulse bits" }
}};

// I100 - Mode-C Code and Code Confidence (4 bytes)
inline constexpr std::array<FieldDef, 6> I100_Fields {{
    { "V", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Validated" },
    { "G", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Garbled" },
    { "spare1", 2, 2, FieldType::Spare, 1.0, 0.0, "", "" },
    { "MODEC", 4, 12, FieldType::Unsigned, 1.0, 0.0, "", "Mode-C code (Gray)" },
    { "spare2", 16, 4, FieldType::Spare, 1.0, 0.0, "", "" },
    { "QC", 20, 12, FieldType::Unsigned, 1.0, 0.0, "", "Quality pulse bits" }
}};

// I110 - Height Measured by 3D Radar (2 bytes)
inline constexpr std::array<FieldDef, 2> I110_Fields {{
    { "spare", 0, 2, FieldType::Spare, 1.0, 0.0, "", "" },
    { "3DH", 2, 14, FieldType::SignedFloat, 25.0, 0.0, "ft", "3D Height" }
}};

// I230 - Communications/ACAS Capability and Flight Status (2 bytes)
inline constexpr std::array<FieldDef, 8> I230_Fields {{
    { "COM", 0, 3, FieldType::Enum, 1.0, 0.0, "", "Communications capability" },
    { "STAT", 3, 3, FieldType::Enum, 1.0, 0.0, "", "Flight Status" },
    { "SI", 6, 1, FieldType::Boolean, 1.0, 0.0, "", "SI/II Transponder Capability" },
    { "spare", 7, 1, FieldType::Spare, 1.0, 0.0, "", "" },
    { "MSSC", 8, 1, FieldType::Boolean, 1.0, 0.0, "", "Mode-S Specific Service Capability" },
    { "ARC", 9, 1, FieldType::Boolean, 1.0, 0.0, "", "Altitude Reporting Capability" },
    { "AIC", 10, 1, FieldType::Boolean, 1.0, 0.0, "", "Aircraft Identification Capability" },
    { "B1A", 11, 1, FieldType::Boolean, 1.0, 0.0, "", "BDS 1,0 bit 16" }
}};

// I260 - ACAS Resolution Advisory Report (7 bytes)
inline constexpr std::array<FieldDef, 1> I260_Fields {{
    { "ACASRA", 0, 56, FieldType::Raw, 1.0, 0.0, "", "ACAS RA data (MB data)" }
}};

// I055 - Mode-1 Code in Octal Representation (1 byte)
inline constexpr std::array<FieldDef, 4> I055_Fields {{
    { "V", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Validated" },
    { "G", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Garbled" },
    { "L", 2, 1, FieldType::Boolean, 1.0, 0.0, "", "Locally tracked" },
    { "MODE1", 3, 5, FieldType::Unsigned, 1.0, 0.0, "", "Mode-1 code (octal)" }
}};

// I050 - Mode-2 Code in Octal Representation (2 bytes)
inline constexpr std::array<FieldDef, 5> I050_Fields {{
    { "V", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Validated" },
    { "G", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Garbled" },
    { "L", 2, 1, FieldType::Boolean, 1.0, 0.0, "", "Locally tracked" },
    { "spare", 3, 1, FieldType::Spare, 1.0, 0.0, "", "" },
    { "MODE2", 4, 12, FieldType::Unsigned, 1.0, 0.0, "", "Mode-2 code (octal)" }
}};

// I250 - Mode S MB Data (8 bytes per item, repetitive)
// BDS register is split into BDS1 (high nibble) and BDS2 (low nibble) per ASTERIX spec
inline constexpr std::array<FieldDef, 3> I250_Fields {{
    { "MBDATA", 0, 56, FieldType::Raw, 1.0, 0.0, "", "Mode S Comm-B message data" },
    { "BDS1", 56, 4, FieldType::Unsigned, 1.0, 0.0, "", "BDS1" },
    { "BDS2", 60, 4, FieldType::Unsigned, 1.0, 0.0, "", "BDS2" }
}};

// I030 - Warning/Error Conditions (1+ bytes, extended)
inline constexpr std::array<FieldDef, 1> I030_Fields {{
    { "WE", 0, 7, FieldType::Unsigned, 1.0, 0.0, "", "Warning/Error condition code" }
    // FX bit at position 7
}};

// I065 - Mode-1 Code Confidence Indicator (1 byte)
inline constexpr std::array<FieldDef, 2> I065_Fields {{
    { "spare", 0, 3, FieldType::Spare, 1.0, 0.0, "", "" },
    { "QA1", 3, 5, FieldType::Unsigned, 1.0, 0.0, "", "Quality pulse bits for Mode-1" }
}};

// I060 - Mode-2 Code Confidence Indicator (2 bytes)
inline constexpr std::array<FieldDef, 2> I060_Fields {{
    { "spare", 0, 4, FieldType::Spare, 1.0, 0.0, "", "" },
    { "QA2", 4, 12, FieldType::Unsigned, 1.0, 0.0, "", "Quality pulse bits for Mode-2" }
}};

// ============================================================================
// I130 - Radar Plot Characteristics (Compound) Sub-item Fields
// ============================================================================

// I130/SRL - SSR Plot Runlength (1 byte)
inline constexpr std::array<FieldDef, 1> I130_SRL_Fields {{
    { "SRL", 0, 8, FieldType::Float, 360.0/8192.0, 0.0, "deg", "SSR Plot Runlength" }
}};

// I130/SRR - Number of Received Replies (1 byte)
inline constexpr std::array<FieldDef, 1> I130_SRR_Fields {{
    { "SRR", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "Number of Received Replies" }
}};

// I130/SAM - Amplitude of SSR Reply (1 byte, signed)
inline constexpr std::array<FieldDef, 1> I130_SAM_Fields {{
    { "SAM", 0, 8, FieldType::Signed, 1.0, 0.0, "dBm", "Amplitude of SSR Reply" }
}};

// I130/PRL - Primary Plot Runlength (1 byte)
inline constexpr std::array<FieldDef, 1> I130_PRL_Fields {{
    { "PRL", 0, 8, FieldType::Float, 360.0/8192.0, 0.0, "deg", "Primary Plot Runlength" }
}};

// I130/PAM - Amplitude of Primary Plot (1 byte, signed)
inline constexpr std::array<FieldDef, 1> I130_PAM_Fields {{
    { "PAM", 0, 8, FieldType::Signed, 1.0, 0.0, "dBm", "Amplitude of Primary Plot" }
}};

// I130/RPD - Range Difference PSR/SSR (1 byte, signed)
inline constexpr std::array<FieldDef, 1> I130_RPD_Fields {{
    { "RPD", 0, 8, FieldType::SignedFloat, 1.0/256.0, 0.0, "NM", "Range Difference PSR/SSR" }
}};

// I130/APD - Azimuth Difference PSR/SSR (1 byte, signed)
inline constexpr std::array<FieldDef, 1> I130_APD_Fields {{
    { "APD", 0, 8, FieldType::SignedFloat, 360.0/16384.0, 0.0, "deg", "Azimuth Difference PSR/SSR" }
}};

// I130 Sub-items array for compound item
// Sub-item numbers use sequential convention (di(1), di(2), etc.)
inline const std::array<DataItemDef, 7> I130_SubItems {{
    DataItemDef{
        .number = di(1),
        .frn = frn(1),
        .name = "SRL",
        .description = "SSR Plot Runlength",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I130_SRL_Fields
    },
    DataItemDef{
        .number = di(2),
        .frn = frn(2),
        .name = "SRR",
        .description = "Number of Received Replies",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I130_SRR_Fields
    },
    DataItemDef{
        .number = di(3),
        .frn = frn(3),
        .name = "SAM",
        .description = "Amplitude of SSR Reply",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I130_SAM_Fields
    },
    DataItemDef{
        .number = di(4),
        .frn = frn(4),
        .name = "PRL",
        .description = "Primary Plot Runlength",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I130_PRL_Fields
    },
    DataItemDef{
        .number = di(5),
        .frn = frn(5),
        .name = "PAM",
        .description = "Amplitude of Primary Plot",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I130_PAM_Fields
    },
    DataItemDef{
        .number = di(6),
        .frn = frn(6),
        .name = "RPD",
        .description = "Range Difference PSR/SSR",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I130_RPD_Fields
    },
    DataItemDef{
        .number = di(7),
        .frn = frn(7),
        .name = "APD",
        .description = "Azimuth Difference PSR/SSR",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I130_APD_Fields
    }
}};

// ============================================================================
// I120 - Radial Doppler Speed (Compound) Sub-item Fields
// ============================================================================

// I120/CAL - Calculated Doppler Speed (2 bytes)
inline constexpr std::array<FieldDef, 3> I120_CAL_Fields {{
    { "D", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Doppler valid" },
    { "spare", 1, 5, FieldType::Spare, 1.0, 0.0, "", "" },
    { "CAL", 6, 10, FieldType::SignedFloat, 1.0, 0.0, "m/s", "Calculated Doppler Speed" }
}};

// I120/RDS - Raw Doppler Speed (6 bytes per item, repetitive)
inline constexpr std::array<FieldDef, 3> I120_RDS_Fields {{
    { "DOP", 0, 16, FieldType::Unsigned, 1.0, 0.0, "", "Doppler Speed" },
    { "AMB", 16, 16, FieldType::Unsigned, 1.0, 0.0, "", "Ambiguity Range" },
    { "FRQ", 32, 16, FieldType::Unsigned, 1.0, 0.0, "", "Transmitter Frequency" }
}};

// I120 Sub-items array for compound item
// Sub-item numbers use sequential convention (di(1), di(2), etc.)
inline const std::array<DataItemDef, 2> I120_SubItems {{
    DataItemDef{
        .number = di(1),
        .frn = frn(1),
        .name = "CAL",
        .description = "Calculated Doppler Speed",
        .type = DataItemType::Fixed,
        .fixed_size = 2,
        .fields = I120_CAL_Fields
    },
    DataItemDef{
        .number = di(2),
        .frn = frn(2),
        .name = "RDS",
        .description = "Raw Doppler Speed",
        .type = DataItemType::Repetitive,
        .repetitive_item_size = 6,
        .fields = I120_RDS_Fields
    }
}};

// ============================================================================
// CAT048 Codec Class
// ============================================================================

class Cat048Codec : public CategoryCodecBase<48, 1, 23> {
public:
    Cat048Codec();

    [[nodiscard]] std::string_view name() const noexcept override {
        return "Monoradar Target Reports";
    }

    [[nodiscard]] std::string_view description() const noexcept override {
        return "ASTERIX Category 048 - Transmission of Monoradar Target Reports";
    }

    [[nodiscard]] std::span<const DataItemDef> dataItemDefs() const override {
        return item_defs_;
    }

protected:
    [[nodiscard]] Result<void> postDecode(Message& message,
                                          ParseContext& ctx) const override;

private:
    void initializeItemDefs();

    std::vector<DataItemDef> item_defs_;
};

// ============================================================================
// CAT048 Specific Message Helpers
// ============================================================================

namespace helpers {

// Extract common fields from CAT048 message
struct Cat048Data {
    DataSourceId data_source;
    double time_of_day;
    std::optional<PolarPosition> measured_position;
    std::optional<Mode3ACode> mode3a;
    std::optional<ModeCHeight> mode_c;
    std::optional<uint32_t> aircraft_address;
    std::optional<std::string> aircraft_id;
    std::optional<TrackNumber> track_number;
    std::optional<CartesianPosition> calculated_position;
};

[[nodiscard]] Result<Cat048Data> extractCat048Data(const Message& msg);

} // namespace helpers

} // namespace sentrix::codec::cat048
