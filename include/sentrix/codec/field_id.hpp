// SPDX-License-Identifier: MIT
// SENTRIX - Field ID Interning (Compile-time FNV-1a Hash)

#pragma once

#include <cstdint>
#include <string_view>

namespace sentrix::codec {

// ============================================================================
// FieldId: Unique identifier for field names using compile-time hashing
//
// This eliminates per-field string allocations by using integer IDs computed
// at compile time from field names. Uses FNV-1a hash for good distribution.
// ============================================================================

using FieldId = uint32_t;

// Compile-time FNV-1a hash for field name interning
constexpr FieldId fieldId(std::string_view name) noexcept {
    uint32_t hash = 2166136261u;  // FNV offset basis
    for (char c : name) {
        hash ^= static_cast<uint32_t>(static_cast<unsigned char>(c));
        hash *= 16777619u;  // FNV prime
    }
    return hash;
}

// ============================================================================
// Precomputed common field IDs
//
// These can be used for high-performance lookups without runtime hashing.
// ============================================================================

namespace fields {

// Data Source Identifier (I010)
inline constexpr FieldId SAC = fieldId("SAC");
inline constexpr FieldId SIC = fieldId("SIC");

// Time of Day (I140)
inline constexpr FieldId ToD = fieldId("ToD");
inline constexpr FieldId TimeOfDay = fieldId("TimeOfDay");

// Track Number (I040)
inline constexpr FieldId TrackNumber = fieldId("TrackNumber");

// Track Status (I170)
inline constexpr FieldId CNF = fieldId("CNF");
inline constexpr FieldId TRE = fieldId("TRE");
inline constexpr FieldId CST = fieldId("CST");
inline constexpr FieldId MAH = fieldId("MAH");
inline constexpr FieldId TCC = fieldId("TCC");
inline constexpr FieldId STH = fieldId("STH");
inline constexpr FieldId FX = fieldId("FX");

// Position (various items)
inline constexpr FieldId Latitude = fieldId("Latitude");
inline constexpr FieldId Longitude = fieldId("Longitude");
inline constexpr FieldId X = fieldId("X");
inline constexpr FieldId Y = fieldId("Y");
inline constexpr FieldId Rho = fieldId("Rho");
inline constexpr FieldId Theta = fieldId("Theta");

// Velocity
inline constexpr FieldId Vx = fieldId("Vx");
inline constexpr FieldId Vy = fieldId("Vy");
inline constexpr FieldId GroundSpeed = fieldId("GroundSpeed");
inline constexpr FieldId Heading = fieldId("Heading");

// Mode 3/A (I070)
inline constexpr FieldId V = fieldId("V");
inline constexpr FieldId G = fieldId("G");
inline constexpr FieldId L = fieldId("L");
inline constexpr FieldId Mode3A = fieldId("Mode3A");
inline constexpr FieldId Code = fieldId("Code");

// Mode C / Flight Level (I090)
inline constexpr FieldId FlightLevel = fieldId("FlightLevel");

// Aircraft Identification (I245)
inline constexpr FieldId TargetIdentification = fieldId("TargetIdentification");
inline constexpr FieldId Callsign = fieldId("Callsign");

// ICAO Address (I220)
inline constexpr FieldId ICAOAddress = fieldId("ICAOAddress");
inline constexpr FieldId AircraftAddress = fieldId("AircraftAddress");

// Quality indicators
inline constexpr FieldId SRL = fieldId("SRL");
inline constexpr FieldId SRR = fieldId("SRR");
inline constexpr FieldId SAM = fieldId("SAM");
inline constexpr FieldId PRL = fieldId("PRL");
inline constexpr FieldId PAM = fieldId("PAM");

// Message Type (I000)
inline constexpr FieldId MessageType = fieldId("MessageType");
inline constexpr FieldId MsgTyp = fieldId("MsgTyp");

// Track Age indicators
inline constexpr FieldId DAP = fieldId("DAP");
inline constexpr FieldId MFL = fieldId("MFL");
inline constexpr FieldId MD1 = fieldId("MD1");
inline constexpr FieldId MD2 = fieldId("MD2");
inline constexpr FieldId MDA = fieldId("MDA");
inline constexpr FieldId MD4 = fieldId("MD4");
inline constexpr FieldId MD5 = fieldId("MD5");
inline constexpr FieldId MHG = fieldId("MHG");
inline constexpr FieldId IAS = fieldId("IAS");
inline constexpr FieldId TAS = fieldId("TAS");
inline constexpr FieldId SAL = fieldId("SAL");
inline constexpr FieldId FSS = fieldId("FSS");
inline constexpr FieldId TID = fieldId("TID");
inline constexpr FieldId COM = fieldId("COM");
inline constexpr FieldId SAB = fieldId("SAB");
inline constexpr FieldId ACS = fieldId("ACS");
inline constexpr FieldId BVR = fieldId("BVR");
inline constexpr FieldId GVR = fieldId("GVR");
inline constexpr FieldId RAN = fieldId("RAN");
inline constexpr FieldId TAR = fieldId("TAR");
inline constexpr FieldId TAN = fieldId("TAN");
inline constexpr FieldId GSP = fieldId("GSP");
inline constexpr FieldId VUN = fieldId("VUN");
inline constexpr FieldId MET = fieldId("MET");
inline constexpr FieldId EMC = fieldId("EMC");
inline constexpr FieldId POS = fieldId("POS");
inline constexpr FieldId GAL = fieldId("GAL");
inline constexpr FieldId PUN = fieldId("PUN");
inline constexpr FieldId MB = fieldId("MB");
inline constexpr FieldId IAR = fieldId("IAR");
inline constexpr FieldId MAC = fieldId("MAC");
inline constexpr FieldId BPS = fieldId("BPS");

} // namespace fields

} // namespace sentrix::codec
