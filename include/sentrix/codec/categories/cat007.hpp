// SPDX-License-Identifier: MIT
// SENTRIX - Category 007 Codec
// Transmission of Directed Interrogation Messages, Edition 1.12
// Based on EUROCONTROL-SPEC-0149-21

#pragma once

#include <sentrix/codec/codec_base.hpp>
#include <sentrix/codec/data_item.hpp>
#include <array>

namespace sentrix::codec::cat007 {

// ============================================================================
// CAT007 Message Types (I007/410 values)
// These determine which UAP to use
// ============================================================================

enum class MessageType : uint8_t {
    // Downlink UAP (values 0-4)
    Acknowledge = 0,
    Reject = 1,
    InterrogationFinished = 2,
    Completed = 3,
    TargetReport = 4,
    // Uplink UAP (values 5-8)
    RequestTypeA = 5,
    RequestTypeB = 6,
    RequestTypeC = 7,
    SelectiveBDS = 8
};

// Returns true if message type uses Uplink UAP
inline constexpr bool isUplinkMessage(MessageType mt) {
    return static_cast<uint8_t>(mt) >= 5;
}

// ============================================================================
// CAT007 Data Item Numbers
// ============================================================================

namespace items {
    constexpr auto I010 = di(10);   // Data Source Identifier
    constexpr auto I025 = di(25);   // Data Destination Identifier
    constexpr auto I020 = di(20);   // Target Report Type and Capabilities
    constexpr auto I030 = di(30);   // Warning/Error Conditions
    constexpr auto I040 = di(40);   // Measured Position (Polar)
    constexpr auto I042 = di(42);   // Calculated Position (Cartesian)
    constexpr auto I050 = di(50);   // Mode-2 Code
    constexpr auto I055 = di(55);   // Mode-1 Code
    constexpr auto I060 = di(60);   // Mode-2 Confidence Indicator
    constexpr auto I065 = di(65);   // Mode-1 Confidence Indicator
    constexpr auto I070 = di(70);   // Mode-3/A Code
    constexpr auto I080 = di(80);   // Mode-3/A Confidence Indicator
    constexpr auto I085 = di(85);   // Mode 5/Extended Mode 1/X-Pulse
    constexpr auto I090 = di(90);   // Flight Level
    constexpr auto I100 = di(100);  // Mode-C Code and Confidence
    constexpr auto I110 = di(110);  // Height Measured by 3D Radar
    constexpr auto I120 = di(120);  // Radial Doppler Speed
    constexpr auto I130 = di(130);  // Radar Plot Characteristics
    constexpr auto I140 = di(140);  // Time of Day
    constexpr auto I161 = di(161);  // Track Number
    constexpr auto I170 = di(170);  // Track Status
    constexpr auto I200 = di(200);  // Track Velocity (Polar)
    constexpr auto I210 = di(210);  // Track Quality
    constexpr auto I220 = di(220);  // Aircraft Address
    constexpr auto I230 = di(230);  // Communications/ACAS Capability
    constexpr auto I240 = di(240);  // Aircraft Identification
    constexpr auto I250 = di(250);  // Mode S MB Data
    constexpr auto I260 = di(260);  // ACAS Resolution Advisory
    constexpr auto I400 = di(400);  // Directed Interrogation Request Number
    constexpr auto I410 = di(410);  // Directed Interrogation Message Type
    constexpr auto I415 = di(415);  // Required Interrogation Modes
    constexpr auto I420 = di(420);  // Directed Interrogation Window
    constexpr auto I440 = di(440);  // DI BDS Register Request
    constexpr auto I450 = di(450);  // Directed Interrogation Result
    constexpr auto SP   = di(0);    // Special Purpose Field
    constexpr auto RE   = di(1);    // Reserved Expansion Field
}

// ============================================================================
// CAT007 Field Definitions
// ============================================================================

// I007/010 - Data Source Identifier (2 bytes)
inline constexpr std::array<FieldDef, 2> I010_Fields {{
    { "SAC", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "System Area Code" },
    { "SIC", 8, 8, FieldType::Unsigned, 1.0, 0.0, "", "System Identification Code" }
}};

// I007/025 - Data Destination Identifier (2 bytes)
inline constexpr std::array<FieldDef, 2> I025_Fields {{
    { "SAC", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "System Area Code" },
    { "SIC", 8, 8, FieldType::Unsigned, 1.0, 0.0, "", "System Identification Code" }
}};

// I007/020 - Target Report Type and Capabilities (1+ bytes, extended)
inline constexpr std::array<FieldDef, 7> I020_Fields {{
    { "TYP", 0, 3, FieldType::Enum, 1.0, 0.0, "", "Type of detection" },
    { "SIM", 3, 1, FieldType::Boolean, 1.0, 0.0, "", "Simulated target" },
    { "RDP", 4, 1, FieldType::Boolean, 1.0, 0.0, "", "RDP Chain" },
    { "SPI", 5, 1, FieldType::Boolean, 1.0, 0.0, "", "Special Position Identification" },
    { "RAB", 6, 1, FieldType::Boolean, 1.0, 0.0, "", "Report from aircraft transponder" },
    // FX bit at position 7
    { "TST", 8, 1, FieldType::Boolean, 1.0, 0.0, "", "Test target" },
    { "ME", 9, 1, FieldType::Boolean, 1.0, 0.0, "", "Military emergency" }
}};

// I007/030 - Warning/Error Conditions (1+ bytes, extended)
inline constexpr std::array<FieldDef, 1> I030_Fields {{
    { "WE", 0, 7, FieldType::Unsigned, 1.0, 0.0, "", "Warning/Error condition code" }
    // FX bit at position 7
}};

// I007/040 - Measured Position in Polar Coordinates (4 bytes)
inline constexpr std::array<FieldDef, 2> I040_Fields {{
    { "RHO", 0, 16, FieldType::Float, 1.0/256.0, 0.0, "NM", "Slant range (LSB=1/256 NM)" },
    { "THETA", 16, 16, FieldType::Float, 360.0/65536.0, 0.0, "deg", "Azimuth (LSB=360/2^16 deg)" }
}};

// I007/042 - Calculated Position in Cartesian Coordinates (4 bytes)
// Signed values relative to radar position
inline constexpr std::array<FieldDef, 2> I042_Fields {{
    { "X", 0, 16, FieldType::SignedFloat, 1.0/128.0, 0.0, "NM", "X component (LSB=1/128 NM)" },
    { "Y", 16, 16, FieldType::SignedFloat, 1.0/128.0, 0.0, "NM", "Y component (LSB=1/128 NM)" }
}};

// I007/050 - Mode-2 Code in Octal Representation (2 bytes)
inline constexpr std::array<FieldDef, 5> I050_Fields {{
    { "V", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Validated" },
    { "G", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Garbled" },
    { "L", 2, 1, FieldType::Boolean, 1.0, 0.0, "", "Locally tracked" },
    { "spare", 3, 1, FieldType::Spare, 1.0, 0.0, "", "" },
    { "MODE2", 4, 12, FieldType::Unsigned, 1.0, 0.0, "", "Mode-2 code (octal)" }
}};

// I007/055 - Mode-1 Code in Octal Representation (1 byte)
inline constexpr std::array<FieldDef, 4> I055_Fields {{
    { "V", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Validated" },
    { "G", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Garbled" },
    { "L", 2, 1, FieldType::Boolean, 1.0, 0.0, "", "Locally tracked" },
    { "MODE1", 3, 5, FieldType::Unsigned, 1.0, 0.0, "", "Mode-1 code (octal)" }
}};

// I007/060 - Mode-2 Code Confidence Indicator (2 bytes)
inline constexpr std::array<FieldDef, 2> I060_Fields {{
    { "spare", 0, 4, FieldType::Spare, 1.0, 0.0, "", "" },
    { "QA2", 4, 12, FieldType::Unsigned, 1.0, 0.0, "", "Quality pulse bits for Mode-2" }
}};

// I007/065 - Mode-1 Code Confidence Indicator (1 byte)
inline constexpr std::array<FieldDef, 2> I065_Fields {{
    { "spare", 0, 3, FieldType::Spare, 1.0, 0.0, "", "" },
    { "QA1", 3, 5, FieldType::Unsigned, 1.0, 0.0, "", "Quality pulse bits for Mode-1" }
}};

// I007/070 - Mode-3/A Code in Octal Representation (2 bytes)
inline constexpr std::array<FieldDef, 5> I070_Fields {{
    { "V", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Validated" },
    { "G", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Garbled" },
    { "L", 2, 1, FieldType::Boolean, 1.0, 0.0, "", "Locally tracked" },
    { "spare", 3, 1, FieldType::Spare, 1.0, 0.0, "", "" },
    { "MODE3A", 4, 12, FieldType::Unsigned, 1.0, 0.0, "", "Mode-3/A code (octal)" }
}};

// I007/080 - Mode-3/A Code Confidence Indicator (2 bytes)
inline constexpr std::array<FieldDef, 2> I080_Fields {{
    { "spare", 0, 4, FieldType::Spare, 1.0, 0.0, "", "" },
    { "QA", 4, 12, FieldType::Unsigned, 1.0, 0.0, "", "Quality pulse bits for Mode-3/A" }
}};

// I007/090 - Flight Level in Binary Representation (2 bytes)
// Flight level is signed (can be negative below sea level)
inline constexpr std::array<FieldDef, 3> I090_Fields {{
    { "V", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Validated" },
    { "G", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Garbled" },
    { "FL", 2, 14, FieldType::SignedFloat, 0.25, 0.0, "FL", "Flight Level (LSB=1/4 FL)" }
}};

// I007/100 - Mode-C Code and Confidence Indicator (4 bytes)
inline constexpr std::array<FieldDef, 6> I100_Fields {{
    { "V", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Validated" },
    { "G", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Garbled" },
    { "spare1", 2, 2, FieldType::Spare, 1.0, 0.0, "", "" },
    { "MODEC", 4, 12, FieldType::Unsigned, 1.0, 0.0, "", "Mode-C code (Gray notation)" },
    { "spare2", 16, 4, FieldType::Spare, 1.0, 0.0, "", "" },
    { "QC", 20, 12, FieldType::Unsigned, 1.0, 0.0, "", "Quality pulse bits" }
}};

// I007/110 - Height Measured by 3D Radar (2 bytes)
inline constexpr std::array<FieldDef, 2> I110_Fields {{
    { "spare", 0, 2, FieldType::Spare, 1.0, 0.0, "", "" },
    { "3DH", 2, 14, FieldType::SignedFloat, 25.0, 0.0, "ft", "3D Height (LSB=25 ft)" }
}};

// I007/140 - Time of Day (3 bytes)
inline constexpr std::array<FieldDef, 1> I140_Fields {{
    { "ToD", 0, 24, FieldType::Float, 1.0/128.0, 0.0, "s", "Time of Day (LSB=1/128 s)" }
}};

// I007/161 - Track Number (2 bytes)
inline constexpr std::array<FieldDef, 2> I161_Fields {{
    { "spare", 0, 4, FieldType::Spare, 1.0, 0.0, "", "" },
    { "TRN", 4, 12, FieldType::Unsigned, 1.0, 0.0, "", "Track Number" }
}};

// I007/170 - Track Status (1+ bytes, extended)
inline constexpr std::array<FieldDef, 7> I170_Fields {{
    { "CNF", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Confirmed vs Tentative" },
    { "RAD", 1, 2, FieldType::Enum, 1.0, 0.0, "", "Type of sensor" },
    { "DOU", 3, 1, FieldType::Boolean, 1.0, 0.0, "", "Doubtful correlation" },
    { "MAH", 4, 1, FieldType::Boolean, 1.0, 0.0, "", "Manoeuvre detection" },
    { "CDM", 5, 2, FieldType::Enum, 1.0, 0.0, "", "Climbing/Descending Mode" },
    // FX bit at position 7
    { "TRE", 8, 1, FieldType::Boolean, 1.0, 0.0, "", "Track End" },
    { "GHO", 9, 1, FieldType::Boolean, 1.0, 0.0, "", "Ghost track" }
}};

// I007/200 - Track Velocity in Polar Coordinates (4 bytes)
inline constexpr std::array<FieldDef, 2> I200_Fields {{
    { "GSP", 0, 16, FieldType::Float, 1.0/16384.0, 0.0, "NM/s", "Ground speed (LSB=2^-14 NM/s)" },
    { "HDG", 16, 16, FieldType::Float, 360.0/65536.0, 0.0, "deg", "Heading (LSB=360/2^16 deg)" }
}};

// I007/210 - Track Quality (4 bytes)
inline constexpr std::array<FieldDef, 4> I210_Fields {{
    { "SIGX", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "Sigma X" },
    { "SIGY", 8, 8, FieldType::Unsigned, 1.0, 0.0, "", "Sigma Y" },
    { "SIGV", 16, 8, FieldType::Unsigned, 1.0, 0.0, "", "Sigma V" },
    { "SIGH", 24, 8, FieldType::Unsigned, 1.0, 0.0, "", "Sigma H" }
}};

// I007/220 - Aircraft Address (3 bytes)
inline constexpr std::array<FieldDef, 1> I220_Fields {{
    { "ADDRESS", 0, 24, FieldType::Unsigned, 1.0, 0.0, "", "24-bit ICAO address" }
}};

// I007/230 - Communications/ACAS Capability and Flight Status (2 bytes)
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

// I007/240 - Aircraft Identification (6 bytes)
inline constexpr std::array<FieldDef, 1> I240_Fields {{
    { "IDENT", 0, 48, FieldType::String, 1.0, 0.0, "", "Aircraft identification (IA5)" }
}};

// I007/250 - Mode S MB Data (1+N*8 bytes, repetitive)
inline constexpr std::array<FieldDef, 3> I250_Fields {{
    { "MBDATA", 0, 56, FieldType::Raw, 1.0, 0.0, "", "Mode S Comm-B message data" },
    { "BDS1", 56, 4, FieldType::Unsigned, 1.0, 0.0, "", "BDS1" },
    { "BDS2", 60, 4, FieldType::Unsigned, 1.0, 0.0, "", "BDS2" }
}};

// I007/260 - ACAS Resolution Advisory Report (7 bytes)
inline constexpr std::array<FieldDef, 1> I260_Fields {{
    { "ACASRA", 0, 56, FieldType::Raw, 1.0, 0.0, "", "ACAS RA data" }
}};

// I007/400 - Directed Interrogation Request Number (2 bytes)
inline constexpr std::array<FieldDef, 2> I400_Fields {{
    { "PRI", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Priority (0=Normal, 1=High)" },
    { "RN", 1, 15, FieldType::Unsigned, 1.0, 0.0, "", "Request Number" }
}};

// I007/410 - Directed Interrogation Message Type (1 byte)
inline constexpr std::array<FieldDef, 1> I410_Fields {{
    { "MT", 0, 8, FieldType::Enum, 1.0, 0.0, "", "Message Type (0-4=Downlink, 5-8=Uplink)" }
}};

// I007/420 - Directed Interrogation Window (8 bytes)
inline constexpr std::array<FieldDef, 4> I420_Fields {{
    { "RS", 0, 16, FieldType::Float, 1.0/256.0, 0.0, "NM", "Rho Start (LSB=1/256 NM)" },
    { "RE", 16, 16, FieldType::Float, 1.0/256.0, 0.0, "NM", "Rho End (LSB=1/256 NM)" },
    { "TS", 32, 16, FieldType::Float, 360.0/65536.0, 0.0, "deg", "Theta Start (LSB=360/2^16 deg)" },
    { "TE", 48, 16, FieldType::Float, 360.0/65536.0, 0.0, "deg", "Theta End (LSB=360/2^16 deg)" }
}};

// I007/440 - DI BDS Register Request (N*2 bytes, repetitive)
inline constexpr std::array<FieldDef, 2> I440_Fields {{
    { "BDS1", 0, 4, FieldType::Unsigned, 1.0, 0.0, "", "BDS1" },
    { "BDS2", 4, 4, FieldType::Unsigned, 1.0, 0.0, "", "BDS2" }
}};

// ============================================================================
// I007/130 - Radar Plot Characteristics (Compound) Sub-item Fields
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
// I007/120 - Radial Doppler Speed (Compound) Sub-item Fields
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
// I007/415 - Required Interrogation Modes (Compound) Sub-item Fields
// ============================================================================

// I415/RIM - Required Interrogation Modes (5 bytes)
inline constexpr std::array<FieldDef, 8> I415_RIM_Fields {{
    { "M1", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Mode 1 required" },
    { "M2", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Mode 2 required" },
    { "M3A", 2, 1, FieldType::Boolean, 1.0, 0.0, "", "Mode 3/A required" },
    { "MC", 3, 1, FieldType::Boolean, 1.0, 0.0, "", "Mode C required" },
    { "MS", 4, 1, FieldType::Boolean, 1.0, 0.0, "", "Mode S required" },
    { "M4", 5, 1, FieldType::Boolean, 1.0, 0.0, "", "Mode 4 required" },
    { "M5", 6, 1, FieldType::Boolean, 1.0, 0.0, "", "Mode 5 required" },
    { "spare", 7, 33, FieldType::Spare, 1.0, 0.0, "", "" }
}};

// I415/MIPT - MIP Table (1 byte)
inline constexpr std::array<FieldDef, 1> I415_MIPT_Fields {{
    { "MIPT", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "MIP Table" }
}};

// I415 Sub-items array for compound item
inline const std::array<DataItemDef, 2> I415_SubItems {{
    DataItemDef{
        .number = di(1),
        .frn = frn(1),
        .name = "RIM",
        .description = "Required Interrogation Modes",
        .type = DataItemType::Fixed,
        .fixed_size = 5,
        .fields = I415_RIM_Fields
    },
    DataItemDef{
        .number = di(2),
        .frn = frn(2),
        .name = "MIPT",
        .description = "MIP Table",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I415_MIPT_Fields
    }
}};

// ============================================================================
// I007/450 - Directed Interrogation Result (Compound) Sub-item Fields
// ============================================================================

// I450/TR - Truncation (1 byte)
inline constexpr std::array<FieldDef, 5> I450_TR_Fields {{
    { "spare", 0, 4, FieldType::Spare, 1.0, 0.0, "", "" },
    { "N", 4, 1, FieldType::Boolean, 1.0, 0.0, "", "No reply" },
    { "T", 5, 1, FieldType::Boolean, 1.0, 0.0, "", "Truncated" },
    { "A", 6, 1, FieldType::Boolean, 1.0, 0.0, "", "A part" },
    { "C", 7, 1, FieldType::Boolean, 1.0, 0.0, "", "C part" }
}};

// I450/M4 - Mode 4 Interrogation Result (1 byte)
inline constexpr std::array<FieldDef, 1> I450_M4_Fields {{
    { "M4", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "Mode 4 result" }
}};

// I450/M5 - Mode 5 Interrogation Result (1 byte)
inline constexpr std::array<FieldDef, 1> I450_M5_Fields {{
    { "M5", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "Mode 5 result" }
}};

// I450 Sub-items array for compound item
inline const std::array<DataItemDef, 3> I450_SubItems {{
    DataItemDef{
        .number = di(1),
        .frn = frn(1),
        .name = "TR",
        .description = "Truncation",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I450_TR_Fields
    },
    DataItemDef{
        .number = di(2),
        .frn = frn(2),
        .name = "M4",
        .description = "Mode 4 Interrogation Result",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I450_M4_Fields
    },
    DataItemDef{
        .number = di(3),
        .frn = frn(3),
        .name = "M5",
        .description = "Mode 5 Interrogation Result",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I450_M5_Fields
    }
}};

// ============================================================================
// CAT007 Codec Class
// ============================================================================

class Cat007Codec : public CategoryCodecBase<7, 1, 12> {
public:
    Cat007Codec();

    [[nodiscard]] std::string_view name() const noexcept override {
        return "Transmission of Directed Interrogation Messages";
    }

    [[nodiscard]] std::string_view description() const noexcept override {
        return "ASTERIX Category 007 - Directed Interrogation Messages";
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
// CAT007 Specific Message Helpers
// ============================================================================

namespace helpers {

struct Cat007Data {
    DataSourceId data_source;
    std::optional<DataSourceId> data_destination;
    MessageType message_type = MessageType::Acknowledge;
    double time_of_day = 0.0;
    std::optional<uint16_t> request_number;
    bool high_priority = false;
    std::optional<PolarPosition> measured_position;
    std::optional<CartesianPosition> calculated_position;
    std::optional<Mode3ACode> mode3a;
    std::optional<uint32_t> aircraft_address;
    std::optional<std::string> aircraft_id;
    std::optional<uint16_t> track_number;
    std::optional<double> flight_level;
};

[[nodiscard]] Result<Cat007Data> extractCat007Data(const Message& msg);

} // namespace helpers

} // namespace sentrix::codec::cat007
