// SPDX-License-Identifier: MIT
// SENTRIX - Category 021 Codec
// ADS-B Target Reports, Edition 2.4

#pragma once

#include <sentrix/codec/codec_base.hpp>
#include <sentrix/codec/data_item.hpp>
#include <array>

namespace sentrix::codec::cat021 {

// ============================================================================
// CAT021 Data Item Numbers
// ============================================================================

namespace items {
    constexpr auto I010 = di(10);   // Data Source Identification
    constexpr auto I040 = di(40);   // Target Report Descriptor
    constexpr auto I161 = di(161);  // Track Number
    constexpr auto I015 = di(15);   // Service Identification
    constexpr auto I071 = di(71);   // Time of Applicability for Position
    constexpr auto I130 = di(130);  // Position in WGS-84
    constexpr auto I131 = di(131);  // High-Resolution Position
    constexpr auto I072 = di(72);   // Time of Applicability for Velocity
    constexpr auto I150 = di(150);  // Air Speed
    constexpr auto I151 = di(151);  // True Airspeed
    constexpr auto I080 = di(80);   // Target Address
    constexpr auto I073 = di(73);   // Time of Message Reception for Position
    constexpr auto I074 = di(74);   // Time of Message Reception for Position-HP
    constexpr auto I075 = di(75);   // Time of Message Reception for Velocity
    constexpr auto I076 = di(76);   // Time of Message Reception for Velocity-HP
    constexpr auto I140 = di(140);  // Geometric Height
    constexpr auto I090 = di(90);   // Quality Indicators
    constexpr auto I210 = di(210);  // MOPS Version
    constexpr auto I070 = di(70);   // Mode 3/A Code
    constexpr auto I230 = di(230);  // Roll Angle
    constexpr auto I145 = di(145);  // Flight Level
    constexpr auto I152 = di(152);  // Magnetic Heading
    constexpr auto I200 = di(200);  // Target Status
    constexpr auto I155 = di(155);  // Barometric Vertical Rate
    constexpr auto I157 = di(157);  // Geometric Vertical Rate
    constexpr auto I160 = di(160);  // Airborne Ground Vector
    constexpr auto I165 = di(165);  // Track Angle Rate
    constexpr auto I077 = di(77);   // Time of Report Transmission
    constexpr auto I170 = di(170);  // Target Identification
    constexpr auto I020 = di(20);   // Emitter Category
    constexpr auto I220 = di(220);  // Met Information
    constexpr auto I146 = di(146);  // Selected Altitude
    constexpr auto I148 = di(148);  // Final State Selected Altitude
    constexpr auto I110 = di(110);  // Trajectory Intent
    constexpr auto I016 = di(16);   // Service Management
    constexpr auto I008 = di(8);    // Aircraft Operational Status
    constexpr auto I271 = di(271);  // Surface Capabilities
    constexpr auto I132 = di(132);  // Message Amplitude
    constexpr auto I250 = di(250);  // Mode S MB Data
    constexpr auto I260 = di(260);  // ACAS Resolution Advisory
    constexpr auto I400 = di(400);  // Receiver ID
    constexpr auto I295 = di(295);  // Data Ages
    constexpr auto RE   = di(1);    // Reserved Expansion Field
    constexpr auto SP   = di(0);    // Special Purpose Field
}

// ============================================================================
// CAT021 Field Definitions
// ============================================================================

// I021/010 - Data Source Identification (2 bytes)
inline constexpr std::array<FieldDef, 2> I010_Fields {{
    { "SAC", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "System Area Code" },
    { "SIC", 8, 8, FieldType::Unsigned, 1.0, 0.0, "", "System Identification Code" }
}};

// I021/040 - Target Report Descriptor (1+ bytes, extended)
// Per EUROCONTROL CAT021 Ed.2.4: Extended item with up to 3 octets
// Note: FX bits at positions 7, 15, 23 are handled automatically by extended item parsing
inline constexpr std::array<FieldDef, 17> I040_Fields {{
    // Primary Octet (bits 0-6)
    { "ATP", 0, 3, FieldType::Enum, 1.0, 0.0, "", "Address Type" },
    { "ARC", 3, 2, FieldType::Enum, 1.0, 0.0, "", "Altitude Reporting Capability" },
    { "RC", 5, 1, FieldType::Boolean, 1.0, 0.0, "", "Range Check" },
    { "RAB", 6, 1, FieldType::Boolean, 1.0, 0.0, "", "Report Type" },
    // First Extension (bits 8-14)
    { "DCR", 8, 1, FieldType::Boolean, 1.0, 0.0, "", "Differential Correction" },
    { "GBS", 9, 1, FieldType::Boolean, 1.0, 0.0, "", "Ground Bit Setting" },
    { "SIM", 10, 1, FieldType::Boolean, 1.0, 0.0, "", "Simulated Target" },
    { "TST", 11, 1, FieldType::Boolean, 1.0, 0.0, "", "Test Target" },
    { "SAA", 12, 1, FieldType::Boolean, 1.0, 0.0, "", "Selected Altitude Available" },
    { "CL", 13, 2, FieldType::Enum, 1.0, 0.0, "", "Confidence Level" },
    // Second Extension (bits 16-22)
    { "LLC", 16, 1, FieldType::Boolean, 1.0, 0.0, "", "List Lookup Check" },
    { "IPC", 17, 1, FieldType::Boolean, 1.0, 0.0, "", "Independent Position Check" },
    { "NOGO", 18, 1, FieldType::Boolean, 1.0, 0.0, "", "No-go Bit Setting" },
    { "CPR", 19, 1, FieldType::Boolean, 1.0, 0.0, "", "Compact Position Reporting" },
    { "LDPJ", 20, 1, FieldType::Boolean, 1.0, 0.0, "", "Local Decoding Position Jump" },
    { "RCF", 21, 1, FieldType::Boolean, 1.0, 0.0, "", "Range Check Failed" },
    { "spare", 22, 1, FieldType::Spare, 1.0, 0.0, "", "" }
}};

// I021/161 - Track Number (2 bytes)
inline constexpr std::array<FieldDef, 2> I161_Fields {{
    { "spare", 0, 4, FieldType::Spare, 1.0, 0.0, "", "" },
    { "TN", 4, 12, FieldType::Unsigned, 1.0, 0.0, "", "Track Number" }
}};

// I021/071 - Time of Applicability for Position (3 bytes)
inline constexpr std::array<FieldDef, 1> I071_Fields {{
    { "ToAP", 0, 24, FieldType::Float, 1.0/128.0, 0.0, "s", "Time (1/128 s)" }
}};

// I021/130 - Position in WGS-84 (6 bytes)
// Latitude/Longitude are signed (two's complement)
inline constexpr std::array<FieldDef, 2> I130_Fields {{
    { "LAT", 0, 24, FieldType::SignedFloat, 180.0/8388608.0, 0.0, "deg", "Latitude" },
    { "LON", 24, 24, FieldType::SignedFloat, 180.0/8388608.0, 0.0, "deg", "Longitude" }
}};

// I021/131 - High-Resolution Position (8 bytes)
// Latitude/Longitude are signed (two's complement)
// Scale: 180°/2^31 per LSB for ±180° range with 32-bit signed values
inline constexpr std::array<FieldDef, 2> I131_Fields {{
    { "LAT", 0, 32, FieldType::SignedFloat, 180.0/2147483648.0, 0.0, "deg", "Latitude" },
    { "LON", 32, 32, FieldType::SignedFloat, 180.0/2147483648.0, 0.0, "deg", "Longitude" }
}};

// I021/072 - Time of Applicability for Velocity (3 bytes)
inline constexpr std::array<FieldDef, 1> I072_Fields {{
    { "ToAV", 0, 24, FieldType::Float, 1.0/128.0, 0.0, "s", "Time (1/128 s)" }
}};

// I021/150 - Air Speed (2 bytes)
inline constexpr std::array<FieldDef, 2> I150_Fields {{
    { "IM", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "IAS/Mach indicator" },
    { "AS", 1, 15, FieldType::Unsigned, 1.0, 0.0, "", "Air Speed" }
}};

// I021/151 - True Airspeed (2 bytes)
inline constexpr std::array<FieldDef, 2> I151_Fields {{
    { "RE", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Range Exceeded" },
    { "TAS", 1, 15, FieldType::Unsigned, 1.0, 0.0, "kt", "True Airspeed" }
}};

// I021/080 - Target Address (3 bytes)
inline constexpr std::array<FieldDef, 1> I080_Fields {{
    { "TA", 0, 24, FieldType::Unsigned, 1.0, 0.0, "", "Target Address (ICAO 24-bit)" }
}};

// I021/073 - Time of Message Reception for Position (3 bytes)
inline constexpr std::array<FieldDef, 1> I073_Fields {{
    { "ToMRP", 0, 24, FieldType::Float, 1.0/128.0, 0.0, "s", "Time (1/128 s)" }
}};

// I021/140 - Geometric Height (2 bytes)
// Signed - can be negative below sea level
inline constexpr std::array<FieldDef, 1> I140_Fields {{
    { "GH", 0, 16, FieldType::SignedFloat, 6.25, 0.0, "ft", "Geometric Height" }
}};

// I021/090 - Quality Indicators (1+ bytes, extended)
// Per EUROCONTROL CAT021 Ed.2.4: Extended item with up to 4 octets
// Note: FX bits at positions 7, 15, 23, 31 are handled automatically
inline constexpr std::array<FieldDef, 12> I090_Fields {{
    // Primary Octet (bits 0-6)
    { "NUCr_NACv", 0, 3, FieldType::Unsigned, 1.0, 0.0, "", "NUCr or NACv" },
    { "NUCp_NIC", 3, 4, FieldType::Unsigned, 1.0, 0.0, "", "NUCp or NIC" },
    // First Extension (bits 8-14)
    { "NICBARO", 8, 1, FieldType::Unsigned, 1.0, 0.0, "", "Barometric Altitude Integrity Code" },
    { "SIL", 9, 2, FieldType::Unsigned, 1.0, 0.0, "", "Surveillance Integrity Level" },
    { "NACP", 11, 4, FieldType::Unsigned, 1.0, 0.0, "", "Navigation Accuracy Category for Position" },
    // Second Extension (bits 16-22)
    { "spare1", 16, 2, FieldType::Spare, 1.0, 0.0, "", "" },
    { "SILS", 18, 1, FieldType::Unsigned, 1.0, 0.0, "", "SIL Supplement" },
    { "SDA", 19, 2, FieldType::Unsigned, 1.0, 0.0, "", "System Design Assurance" },
    { "GVA", 21, 2, FieldType::Unsigned, 1.0, 0.0, "", "Geometric Vertical Accuracy" },
    // Third Extension (bits 24-30)
    { "PIC", 24, 4, FieldType::Unsigned, 1.0, 0.0, "", "Position Integrity Category" },
    { "spare2", 28, 3, FieldType::Spare, 1.0, 0.0, "", "" }
}};

// I021/210 - MOPS Version (1 byte)
// Bit layout: [spare(1)][VNS(1)][VN(3)][LTT(3)]
inline constexpr std::array<FieldDef, 4> I210_Fields {{
    { "spare", 0, 1, FieldType::Spare, 1.0, 0.0, "", "" },
    { "VNS", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Version Not Supported" },
    { "VN", 2, 3, FieldType::Unsigned, 1.0, 0.0, "", "Version Number" },
    { "LTT", 5, 3, FieldType::Unsigned, 1.0, 0.0, "", "Link Technology Type" }
}};

// I021/070 - Mode 3/A Code (2 bytes)
inline constexpr std::array<FieldDef, 2> I070_Fields {{
    { "spare", 0, 4, FieldType::Spare, 1.0, 0.0, "", "" },
    { "MODE3A", 4, 12, FieldType::Unsigned, 1.0, 0.0, "", "Mode 3/A Code (octal)" }
}};

// I021/230 - Roll Angle (2 bytes)
// Signed - can be negative (roll left)
inline constexpr std::array<FieldDef, 1> I230_Fields {{
    { "RA", 0, 16, FieldType::SignedFloat, 0.01, 0.0, "deg", "Roll Angle" }
}};

// I021/145 - Flight Level (2 bytes)
// Signed - can be negative below sea level
inline constexpr std::array<FieldDef, 1> I145_Fields {{
    { "FL", 0, 16, FieldType::SignedFloat, 0.25, 0.0, "FL", "Flight Level (1/4 FL)" }
}};

// I021/152 - Magnetic Heading (2 bytes)
inline constexpr std::array<FieldDef, 1> I152_Fields {{
    { "MH", 0, 16, FieldType::Float, 360.0/65536.0, 0.0, "deg", "Magnetic Heading" }
}};

// I021/200 - Target Status (1 byte)
inline constexpr std::array<FieldDef, 5> I200_Fields {{
    { "ICF", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Intent Change Flag" },
    { "LNAV", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "LNAV Mode" },
    { "ME", 2, 1, FieldType::Boolean, 1.0, 0.0, "", "Military Emergency" },
    { "PS", 3, 3, FieldType::Enum, 1.0, 0.0, "", "Priority Status" },
    { "SS", 6, 2, FieldType::Enum, 1.0, 0.0, "", "Surveillance Status" }
}};

// I021/155 - Barometric Vertical Rate (2 bytes)
// Vertical rate is signed (negative = descending)
inline constexpr std::array<FieldDef, 2> I155_Fields {{
    { "RE", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Range Exceeded" },
    { "BVR", 1, 15, FieldType::SignedFloat, 6.25, 0.0, "ft/min", "Baro Vertical Rate" }
}};

// I021/157 - Geometric Vertical Rate (2 bytes)
// Vertical rate is signed (negative = descending)
inline constexpr std::array<FieldDef, 2> I157_Fields {{
    { "RE", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Range Exceeded" },
    { "GVR", 1, 15, FieldType::SignedFloat, 6.25, 0.0, "ft/min", "Geo Vertical Rate" }
}};

// I021/160 - Airborne Ground Vector (4 bytes)
inline constexpr std::array<FieldDef, 3> I160_Fields {{
    { "RE", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Range Exceeded" },
    { "GS", 1, 15, FieldType::Float, 0.21972656, 0.0, "kt", "Ground Speed" },  // 2^-14 NM/s * 3600
    { "TA", 16, 16, FieldType::Float, 360.0/65536.0, 0.0, "deg", "Track Angle" }
}};

// I021/165 - Track Angle Rate (2 bytes)
// Track Angle Rate is signed (negative = left turn)
inline constexpr std::array<FieldDef, 2> I165_Fields {{
    { "spare", 0, 6, FieldType::Spare, 1.0, 0.0, "", "" },
    { "TAR", 6, 10, FieldType::SignedFloat, 1.0/32.0, 0.0, "deg/s", "Track Angle Rate" }
}};

// I021/077 - Time of Report Transmission (3 bytes)
inline constexpr std::array<FieldDef, 1> I077_Fields {{
    { "ToRT", 0, 24, FieldType::Float, 1.0/128.0, 0.0, "s", "Time (1/128 s)" }
}};

// I021/170 - Target Identification (6 bytes)
inline constexpr std::array<FieldDef, 1> I170_Fields {{
    { "TID", 0, 48, FieldType::String, 1.0, 0.0, "", "Target Identification (Callsign)" }
}};

// I021/146 - Selected Altitude (2 bytes)
// Altitude is signed - can be negative below sea level
inline constexpr std::array<FieldDef, 3> I146_Fields {{
    { "SAS", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Source Availability" },
    { "Source", 1, 2, FieldType::Enum, 1.0, 0.0, "", "Source" },
    { "Alt", 3, 13, FieldType::SignedFloat, 25.0, 0.0, "ft", "Altitude" }
}};

// I021/148 - Final State Selected Altitude (2 bytes)
// Altitude is signed - can be negative below sea level
inline constexpr std::array<FieldDef, 4> I148_Fields {{
    { "MV", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Manage Vertical Mode" },
    { "AH", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Altitude Hold" },
    { "AM", 2, 1, FieldType::Boolean, 1.0, 0.0, "", "Approach Mode" },
    { "Alt", 3, 13, FieldType::SignedFloat, 25.0, 0.0, "ft", "Altitude" }
}};

// I021/132 - Message Amplitude (1 byte)
inline constexpr std::array<FieldDef, 1> I132_Fields {{
    { "MAM", 0, 8, FieldType::Signed, 1.0, 0.0, "dBm", "Message Amplitude" }
}};

// I021/250 - Mode S MB Data (1+N*8 bytes, repetitive)
inline constexpr std::array<FieldDef, 3> I250_Fields {{
    { "MBDATA", 0, 56, FieldType::Raw, 1.0, 0.0, "", "Mode S Comm-B message data" },
    { "BDS1", 56, 4, FieldType::Unsigned, 1.0, 0.0, "", "BDS1" },
    { "BDS2", 60, 4, FieldType::Unsigned, 1.0, 0.0, "", "BDS2" }
}};

// I021/260 - ACAS Resolution Advisory (7 bytes)
inline constexpr std::array<FieldDef, 1> I260_Fields {{
    { "ACASRA", 0, 56, FieldType::Raw, 1.0, 0.0, "", "ACAS RA data" }
}};

// I021/400 - Receiver ID (1 byte)
inline constexpr std::array<FieldDef, 1> I400_Fields {{
    { "RID", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "Receiver ID" }
}};

// I021/015 - Service Identification (1 byte)
inline constexpr std::array<FieldDef, 1> I015_Fields {{
    { "SID", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "Service Identification" }
}};

// I021/074 - Time of Message Reception for Position-HP (4 bytes)
inline constexpr std::array<FieldDef, 2> I074_Fields {{
    { "FSI", 0, 2, FieldType::Unsigned, 1.0, 0.0, "", "Full Second Indication" },
    { "ToMRP_HP", 2, 30, FieldType::Float, 1.0/1073741824.0, 0.0, "s", "High-precision time (fractional)" }
}};

// I021/075 - Time of Message Reception for Velocity (3 bytes)
inline constexpr std::array<FieldDef, 1> I075_Fields {{
    { "ToMRV", 0, 24, FieldType::Float, 1.0/128.0, 0.0, "s", "Time (1/128 s)" }
}};

// I021/076 - Time of Message Reception for Velocity-HP (4 bytes)
inline constexpr std::array<FieldDef, 2> I076_Fields {{
    { "FSI", 0, 2, FieldType::Unsigned, 1.0, 0.0, "", "Full Second Indication" },
    { "ToMRV_HP", 2, 30, FieldType::Float, 1.0/1073741824.0, 0.0, "s", "High-precision time (fractional)" }
}};

// I021/020 - Emitter Category (1 byte)
inline constexpr std::array<FieldDef, 1> I020_Fields {{
    { "ECAT", 0, 8, FieldType::Enum, 1.0, 0.0, "", "Emitter Category" }
}};

// I021/271 - Surface Capabilities and Characteristics (1+ bytes, extended)
// Per EUROCONTROL CAT021 Ed.2.4: Extended item with up to 2 octets
// Note: FX bits at positions 7, 15 are handled automatically
inline constexpr std::array<FieldDef, 9> I271_Fields {{
    // Primary Octet (bits 0-6)
    { "spare1", 0, 2, FieldType::Spare, 1.0, 0.0, "", "" },
    { "POA", 2, 1, FieldType::Boolean, 1.0, 0.0, "", "Position Offset Applied" },
    { "CDTIS", 3, 1, FieldType::Boolean, 1.0, 0.0, "", "Cockpit Display of Traffic Info" },
    { "B2LOW", 4, 1, FieldType::Boolean, 1.0, 0.0, "", "Class B2 transmit power < 70W" },
    { "RAS", 5, 1, FieldType::Boolean, 1.0, 0.0, "", "Receiving ATC Services" },
    { "IDENT", 6, 1, FieldType::Boolean, 1.0, 0.0, "", "IDENT switch active" },
    // First Extension (bits 8-14)
    { "LW", 8, 4, FieldType::Unsigned, 1.0, 0.0, "", "Length and Width of Aircraft" },
    { "spare2", 12, 3, FieldType::Spare, 1.0, 0.0, "", "" }
}};

// ============================================================================
// I021/295 - Data Ages Sub-item Field Definitions
// Each sub-item is 1 byte with LSB = 0.1 seconds
// ============================================================================

inline constexpr std::array<FieldDef, 1> I295_Age_Fields {{
    { "AGE", 0, 8, FieldType::Float, 0.1, 0.0, "s", "Age" }
}};

// Sub-item definitions for I021/295 Data Ages compound item
// According to ASTERIX Cat021 Ed 2.4 spec
// FRN values follow the sub-FSPEC order (1-based)
inline const std::array<DataItemDef, 23> I295_SubItems {{
    // Subfield 1: AOS - Age of Aircraft Operational Status
    DataItemDef{
        .number = di(1),
        .frn = frn(1),
        .name = "AOS",
        .description = "Age of I021/008 Aircraft Operational Status",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 2: TRD - Age of Target Report Descriptor
    DataItemDef{
        .number = di(2),
        .frn = frn(2),
        .name = "TRD",
        .description = "Age of I021/040 Target Report Descriptor",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 3: M3A - Age of Mode 3/A Code
    DataItemDef{
        .number = di(3),
        .frn = frn(3),
        .name = "M3A",
        .description = "Age of I021/070 Mode 3/A Code",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 4: QI - Age of Quality Indicators
    DataItemDef{
        .number = di(4),
        .frn = frn(4),
        .name = "QI",
        .description = "Age of I021/090 Quality Indicators",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 5: TI1 - Age of Trajectory Intent
    DataItemDef{
        .number = di(5),
        .frn = frn(5),
        .name = "TI1",
        .description = "Age of I021/110 Trajectory Intent",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 6: MAM - Age of Message Amplitude
    DataItemDef{
        .number = di(6),
        .frn = frn(6),
        .name = "MAM",
        .description = "Age of I021/132 Message Amplitude",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 7: GH - Age of Geometric Height
    DataItemDef{
        .number = di(7),
        .frn = frn(7),
        .name = "GH",
        .description = "Age of I021/140 Geometric Height",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // FX at bit 8 of first octet (FRN 8 is skipped)
    // Subfield 8: FL - Age of Flight Level
    DataItemDef{
        .number = di(8),
        .frn = frn(9),
        .name = "FL",
        .description = "Age of I021/145 Flight Level",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 9: ISA - Age of Intermediate State Selected Altitude
    DataItemDef{
        .number = di(9),
        .frn = frn(10),
        .name = "ISA",
        .description = "Age of I021/146 Selected Altitude",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 10: FSA - Age of Final State Selected Altitude
    DataItemDef{
        .number = di(10),
        .frn = frn(11),
        .name = "FSA",
        .description = "Age of I021/148 Final State Selected Altitude",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 11: AS - Age of Air Speed
    DataItemDef{
        .number = di(11),
        .frn = frn(12),
        .name = "AS",
        .description = "Age of I021/150 Air Speed",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 12: TAS - Age of True Airspeed
    DataItemDef{
        .number = di(12),
        .frn = frn(13),
        .name = "TAS",
        .description = "Age of I021/151 True Airspeed",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 13: MH - Age of Magnetic Heading
    DataItemDef{
        .number = di(13),
        .frn = frn(14),
        .name = "MH",
        .description = "Age of I021/152 Magnetic Heading",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 14: BVR - Age of Barometric Vertical Rate
    DataItemDef{
        .number = di(14),
        .frn = frn(15),
        .name = "BVR",
        .description = "Age of I021/155 Barometric Vertical Rate",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // FX at bit 8 of second octet (FRN 16 is skipped)
    // Subfield 15: GVR - Age of Geometric Vertical Rate
    DataItemDef{
        .number = di(15),
        .frn = frn(17),
        .name = "GVR",
        .description = "Age of I021/157 Geometric Vertical Rate",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 16: GV - Age of Ground Vector
    DataItemDef{
        .number = di(16),
        .frn = frn(18),
        .name = "GV",
        .description = "Age of I021/160 Airborne Ground Vector",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 17: TAR - Age of Track Angle Rate
    DataItemDef{
        .number = di(17),
        .frn = frn(19),
        .name = "TAR",
        .description = "Age of I021/165 Track Angle Rate",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 18: TID - Age of Target Identification
    DataItemDef{
        .number = di(18),
        .frn = frn(20),
        .name = "TID",
        .description = "Age of I021/170 Target Identification",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 19: TS - Age of Target Status
    DataItemDef{
        .number = di(19),
        .frn = frn(21),
        .name = "TS",
        .description = "Age of I021/200 Target Status",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 20: MET - Age of Met Information
    DataItemDef{
        .number = di(20),
        .frn = frn(22),
        .name = "MET",
        .description = "Age of I021/220 Met Information",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 21: ROA - Age of Roll Angle
    DataItemDef{
        .number = di(21),
        .frn = frn(23),
        .name = "ROA",
        .description = "Age of I021/230 Roll Angle",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // FX at bit 8 of third octet (FRN 24 is skipped)
    // Subfield 22: ARA - Age of ACAS Resolution Advisory
    DataItemDef{
        .number = di(22),
        .frn = frn(25),
        .name = "ARA",
        .description = "Age of I021/260 ACAS Resolution Advisory",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    },
    // Subfield 23: SCC - Age of Surface Capabilities and Characteristics
    DataItemDef{
        .number = di(23),
        .frn = frn(26),
        .name = "SCC",
        .description = "Age of I021/271 Surface Capabilities",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I295_Age_Fields
    }
    // Remaining subfields 24-28 are spare
}};

// ============================================================================
// I021/220 - Met Information Sub-item Field Definitions
// ============================================================================

// Wind Speed sub-item (2 bytes)
inline constexpr std::array<FieldDef, 1> I220_WS_Fields {{
    { "WS", 0, 16, FieldType::Float, 1.0, 0.0, "kt", "Wind Speed" }
}};

// Wind Direction sub-item (2 bytes)
inline constexpr std::array<FieldDef, 1> I220_WD_Fields {{
    { "WD", 0, 16, FieldType::Float, 1.0, 0.0, "deg", "Wind Direction" }
}};

// Temperature sub-item (2 bytes)
// Temperature is signed - can be negative at altitude
inline constexpr std::array<FieldDef, 1> I220_TMP_Fields {{
    { "TMP", 0, 16, FieldType::SignedFloat, 0.25, 0.0, "C", "Temperature" }
}};

// Turbulence sub-item (1 byte)
inline constexpr std::array<FieldDef, 1> I220_TRB_Fields {{
    { "TRB", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "Turbulence" }
}};

inline const std::array<DataItemDef, 4> I220_SubItems {{
    // Subfield 1: WS - Wind Speed
    DataItemDef{
        .number = di(1),
        .frn = frn(1),
        .name = "WS",
        .description = "Wind Speed",
        .type = DataItemType::Fixed,
        .fixed_size = 2,
        .fields = I220_WS_Fields
    },
    // Subfield 2: WD - Wind Direction
    DataItemDef{
        .number = di(2),
        .frn = frn(2),
        .name = "WD",
        .description = "Wind Direction",
        .type = DataItemType::Fixed,
        .fixed_size = 2,
        .fields = I220_WD_Fields
    },
    // Subfield 3: TMP - Temperature
    DataItemDef{
        .number = di(3),
        .frn = frn(3),
        .name = "TMP",
        .description = "Temperature",
        .type = DataItemType::Fixed,
        .fixed_size = 2,
        .fields = I220_TMP_Fields
    },
    // Subfield 4: TRB - Turbulence
    DataItemDef{
        .number = di(4),
        .frn = frn(4),
        .name = "TRB",
        .description = "Turbulence",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = I220_TRB_Fields
    }
}};

// ============================================================================
// I021/110 - Trajectory Intent Sub-item Field Definitions
// ============================================================================

// TIS - Trajectory Intent Status (1+ bytes, extended)
inline constexpr std::array<FieldDef, 3> I110_TIS_Fields {{
    { "NAV", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Trajectory Intent Data Available" },
    { "NVB", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Trajectory Intent Data Valid" },
    { "spare", 2, 5, FieldType::Spare, 1.0, 0.0, "", "" }
    // FX at bit 7
}};

// TID - Trajectory Intent Data (15 bytes per repetition)
// ALT, LAT, LON are all signed values
// Total: 120 bits = 15 bytes
inline constexpr std::array<FieldDef, 12> I110_TID_Fields {{
    { "TCA", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "TCP Number Availability" },
    { "NC", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "TCP Compliance" },
    { "TCP", 2, 6, FieldType::Unsigned, 1.0, 0.0, "", "TCP Number" },
    { "ALT", 8, 16, FieldType::SignedFloat, 10.0, 0.0, "ft", "Altitude" },
    { "LAT", 24, 24, FieldType::SignedFloat, 180.0/8388608.0, 0.0, "deg", "Latitude" },
    { "LON", 48, 24, FieldType::SignedFloat, 180.0/8388608.0, 0.0, "deg", "Longitude" },
    { "PT", 72, 4, FieldType::Enum, 1.0, 0.0, "", "Point Type" },
    { "TD", 76, 2, FieldType::Enum, 1.0, 0.0, "", "Turn Direction" },
    { "TRA", 78, 1, FieldType::Boolean, 1.0, 0.0, "", "Turn Radius Availability" },
    { "TOA", 79, 1, FieldType::Boolean, 1.0, 0.0, "", "TOV Available" },
    { "TOV", 80, 24, FieldType::Float, 1.0/128.0, 0.0, "s", "Time Over Point" },
    { "TTR", 104, 16, FieldType::Float, 0.01, 0.0, "NM", "TCP Turn Radius" }
}};

inline const std::array<DataItemDef, 2> I110_SubItems {{
    // Subfield 1: TIS - Trajectory Intent Status
    DataItemDef{
        .number = di(1),
        .frn = frn(1),
        .name = "TIS",
        .description = "Trajectory Intent Status",
        .type = DataItemType::Extended,
        .fields = I110_TIS_Fields
    },
    // Subfield 2: TID - Trajectory Intent Data
    DataItemDef{
        .number = di(2),
        .frn = frn(2),
        .name = "TID",
        .description = "Trajectory Intent Data",
        .type = DataItemType::Repetitive,
        .repetitive_item_size = 15,
        .fields = I110_TID_Fields
    }
}};

// ============================================================================
// CAT021 Codec Class
// ============================================================================

class Cat021Codec : public CategoryCodecBase<21, 2, 4> {
public:
    Cat021Codec();

    [[nodiscard]] std::string_view name() const noexcept override {
        return "ADS-B Target Reports";
    }

    [[nodiscard]] std::string_view description() const noexcept override {
        return "ASTERIX Category 021 - ADS-B Target Reports";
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
// CAT021 Specific Message Helpers
// ============================================================================

namespace helpers {

struct Cat021Data {
    DataSourceId data_source;
    std::optional<uint32_t> icao_address;
    std::optional<std::string> callsign;
    std::optional<Mode3ACode> mode3a;
    std::optional<uint16_t> track_number;
    std::optional<WGS84Position> position;
    std::optional<WGS84Position> position_high_res;
    std::optional<double> geometric_height;  // feet
    std::optional<double> flight_level;      // FL units
    std::optional<double> magnetic_heading;  // degrees
    std::optional<double> ground_speed;      // knots
    std::optional<double> track_angle;       // degrees
    std::optional<double> baro_vertical_rate;// ft/min
    std::optional<double> geo_vertical_rate; // ft/min
    std::optional<double> roll_angle;        // degrees
    std::optional<uint8_t> receiver_id;
};

[[nodiscard]] Result<Cat021Data> extractCat021Data(const Message& msg);

} // namespace helpers

} // namespace sentrix::codec::cat021
