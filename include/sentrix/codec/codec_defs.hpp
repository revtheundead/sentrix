// SPDX-License-Identifier: MIT
// SENTRIX - Declarative Codec Definitions
// Provides macros and utilities for data-driven category codec definitions

#pragma once

#include <sentrix/codec/codec_base.hpp>
#include <sentrix/codec/data_item.hpp>
#include <array>
#include <span>

namespace sentrix::codec {

// ============================================================================
// Field Definition Macros
// Simplify the verbose FieldDef struct initialization
// ============================================================================

/// Define an unsigned integer field
#define FIELD_UINT(name_, offset_, bits_, desc_) \
    FieldDef{ name_, offset_, bits_, FieldType::Unsigned, 1.0, 0.0, "", desc_ }

/// Define a signed integer field
#define FIELD_INT(name_, offset_, bits_, desc_) \
    FieldDef{ name_, offset_, bits_, FieldType::Signed, 1.0, 0.0, "", desc_ }

/// Define a boolean field (1 bit)
#define FIELD_BOOL(name_, offset_, desc_) \
    FieldDef{ name_, offset_, 1, FieldType::Boolean, 1.0, 0.0, "", desc_ }

/// Define an enum field
#define FIELD_ENUM(name_, offset_, bits_, desc_) \
    FieldDef{ name_, offset_, bits_, FieldType::Enum, 1.0, 0.0, "", desc_ }

/// Define a spare field
#define FIELD_SPARE(offset_, bits_) \
    FieldDef{ "spare", offset_, bits_, FieldType::Spare, 1.0, 0.0, "", "" }

/// Define a float field with scale and unit
#define FIELD_FLOAT(name_, offset_, bits_, scale_, unit_, desc_) \
    FieldDef{ name_, offset_, bits_, FieldType::Float, scale_, 0.0, unit_, desc_ }

/// Define a signed float field with scale and unit
#define FIELD_SFLOAT(name_, offset_, bits_, scale_, unit_, desc_) \
    FieldDef{ name_, offset_, bits_, FieldType::SignedFloat, scale_, 0.0, unit_, desc_ }

/// Define a raw bytes field
#define FIELD_RAW(name_, offset_, bits_, desc_) \
    FieldDef{ name_, offset_, bits_, FieldType::Raw, 1.0, 0.0, "", desc_ }

/// Define an ICAO string field (6-bit characters)
#define FIELD_ICAO(name_, offset_, bits_, desc_) \
    FieldDef{ name_, offset_, bits_, FieldType::String, 1.0, 0.0, "", desc_ }

// ============================================================================
// Data Item Definition Helpers
// ============================================================================

/// Create a Fixed data item definition
template<size_t N>
constexpr DataItemDef makeFixedItem(
    DataItemNumber number,
    FieldRefNumber frn_val,
    const char* name,
    const char* description,
    uint16_t size_bytes,
    const std::array<FieldDef, N>& fields,
    bool mandatory = false)
{
    return DataItemDef{
        .number = number,
        .frn = frn_val,
        .name = name,
        .description = description,
        .type = DataItemType::Fixed,
        .fixed_size = size_bytes,
        .fields = fields,
        .mandatory = mandatory
    };
}

/// Create an Extended data item definition
template<size_t N>
constexpr DataItemDef makeExtendedItem(
    DataItemNumber number,
    FieldRefNumber frn_val,
    const char* name,
    const char* description,
    const std::array<FieldDef, N>& fields,
    bool mandatory = false)
{
    return DataItemDef{
        .number = number,
        .frn = frn_val,
        .name = name,
        .description = description,
        .type = DataItemType::Extended,
        .fields = fields,
        .mandatory = mandatory
    };
}

/// Create a Repetitive data item definition
template<size_t N>
constexpr DataItemDef makeRepetitiveItem(
    DataItemNumber number,
    FieldRefNumber frn_val,
    const char* name,
    const char* description,
    uint16_t item_size_bytes,
    const std::array<FieldDef, N>& fields,
    bool mandatory = false)
{
    return DataItemDef{
        .number = number,
        .frn = frn_val,
        .name = name,
        .description = description,
        .type = DataItemType::Repetitive,
        .repetitive_item_size = item_size_bytes,
        .fields = fields,
        .mandatory = mandatory
    };
}

/// Create a Compound data item definition
template<size_t N>
constexpr DataItemDef makeCompoundItem(
    DataItemNumber number,
    FieldRefNumber frn_val,
    const char* name,
    const char* description,
    const std::array<DataItemDef, N>& sub_items,
    bool mandatory = false)
{
    return DataItemDef{
        .number = number,
        .frn = frn_val,
        .name = name,
        .description = description,
        .type = DataItemType::Compound,
        .sub_items = sub_items,
        .mandatory = mandatory
    };
}

/// Create an Explicit data item definition
constexpr DataItemDef makeExplicitItem(
    DataItemNumber number,
    FieldRefNumber frn_val,
    const char* name,
    const char* description,
    bool mandatory = false)
{
    return DataItemDef{
        .number = number,
        .frn = frn_val,
        .name = name,
        .description = description,
        .type = DataItemType::Explicit,
        .mandatory = mandatory
    };
}

// ============================================================================
// Common Field Definitions
// Reusable field definitions for common data items across categories
// ============================================================================

namespace common_fields {

/// I010 - Data Source Identifier (SAC/SIC) - 2 bytes
inline constexpr std::array<FieldDef, 2> DataSourceId {{
    FIELD_UINT("SAC", 0, 8, "System Area Code"),
    FIELD_UINT("SIC", 8, 8, "System Identification Code")
}};

/// I140 - Time of Day - 3 bytes (LSB = 1/128 s)
inline constexpr std::array<FieldDef, 1> TimeOfDay {{
    FIELD_FLOAT("ToD", 0, 24, 1.0/128.0, "s", "Time of Day (UTC)")
}};

/// I161 - Track Number - 2 bytes
inline constexpr std::array<FieldDef, 2> TrackNumber {{
    FIELD_SPARE(0, 4),
    FIELD_UINT("TRN", 4, 12, "Track Number")
}};

/// I220 - Aircraft Address - 3 bytes (24-bit ICAO)
inline constexpr std::array<FieldDef, 1> AircraftAddress {{
    FIELD_UINT("ADDRESS", 0, 24, "24-bit ICAO Aircraft Address")
}};

/// I240 - Aircraft Identification - 6 bytes (ICAO callsign)
inline constexpr std::array<FieldDef, 1> AircraftId {{
    FIELD_ICAO("ACID", 0, 48, "Aircraft Identification (Callsign)")
}};

/// Mode-3/A Code - 2 bytes
inline constexpr std::array<FieldDef, 5> Mode3ACode {{
    FIELD_BOOL("V", 0, "Validated"),
    FIELD_BOOL("G", 1, "Garbled"),
    FIELD_BOOL("L", 2, "Locally tracked"),
    FIELD_SPARE(3, 1),
    FIELD_UINT("MODE3A", 4, 12, "Mode-3/A code (octal)")
}};

/// Flight Level - 2 bytes (LSB = 1/4 FL)
inline constexpr std::array<FieldDef, 3> FlightLevel {{
    FIELD_BOOL("V", 0, "Validated"),
    FIELD_BOOL("G", 1, "Garbled"),
    FIELD_SFLOAT("FL", 2, 14, 0.25, "FL", "Flight Level")
}};

/// Polar Position (RHO, THETA) - 4 bytes
inline constexpr std::array<FieldDef, 2> PolarPosition {{
    FIELD_FLOAT("RHO", 0, 16, 1.0/256.0, "NM", "Slant range"),
    FIELD_FLOAT("THETA", 16, 16, 360.0/65536.0, "deg", "Azimuth")
}};

/// Cartesian Position (X, Y) - 4 bytes
inline constexpr std::array<FieldDef, 2> CartesianPosition {{
    FIELD_SFLOAT("X", 0, 16, 1.0/128.0, "NM", "X component"),
    FIELD_SFLOAT("Y", 16, 16, 1.0/128.0, "NM", "Y component")
}};

/// WGS-84 Position (LAT, LON) - 8 bytes
inline constexpr std::array<FieldDef, 2> WGS84Position {{
    FIELD_SFLOAT("LAT", 0, 32, 180.0/2147483648.0, "deg", "Latitude"),
    FIELD_SFLOAT("LON", 32, 32, 180.0/2147483648.0, "deg", "Longitude")
}};

/// Track Velocity (Polar) - 4 bytes
inline constexpr std::array<FieldDef, 2> TrackVelocityPolar {{
    FIELD_FLOAT("GSP", 0, 16, 1.0/16384.0, "NM/s", "Ground Speed"),
    FIELD_FLOAT("HDG", 16, 16, 360.0/65536.0, "deg", "Heading")
}};

} // namespace common_fields

// ============================================================================
// Category Codec Registration Helper
// ============================================================================

/// Helper to auto-register a codec with the category registry
template<typename CodecType>
struct AutoRegister {
    AutoRegister() {
        // Registration happens in constructor when global object is created
        // The actual registration is done by the codec's constructor
    }
};

} // namespace sentrix::codec
