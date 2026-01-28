// SPDX-License-Identifier: MIT
// SENTRIX - Field ID Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/codec/field_id.hpp>
#include <unordered_map>
#include <unordered_set>
#include <string>

using namespace sentrix::codec;

// ============================================================================
// Basic Hash Function Tests
// ============================================================================

TEST_CASE("Field ID basic hashing", "[field_id]") {
    SECTION("same string produces same hash") {
        REQUIRE(fieldId("SAC") == fieldId("SAC"));
        REQUIRE(fieldId("SIC") == fieldId("SIC"));
        REQUIRE(fieldId("TimeOfDay") == fieldId("TimeOfDay"));
    }

    SECTION("different strings produce different hashes") {
        REQUIRE(fieldId("SAC") != fieldId("SIC"));
        REQUIRE(fieldId("X") != fieldId("Y"));
        REQUIRE(fieldId("ToD") != fieldId("ToP"));
    }

    SECTION("empty string has valid hash") {
        FieldId empty_hash = fieldId("");
        REQUIRE(empty_hash == 2166136261u);  // FNV-1a offset basis
    }

    SECTION("single character strings") {
        REQUIRE(fieldId("A") != fieldId("B"));
        REQUIRE(fieldId("0") != fieldId("1"));
    }
}

// ============================================================================
// Compile-Time Evaluation Tests
// ============================================================================

TEST_CASE("Field ID compile-time evaluation", "[field_id]") {
    SECTION("constexpr evaluation") {
        // These should all be compile-time constants
        constexpr FieldId sac_id = fieldId("SAC");
        constexpr FieldId sic_id = fieldId("SIC");
        constexpr FieldId tod_id = fieldId("ToD");

        REQUIRE(sac_id != 0);
        REQUIRE(sic_id != 0);
        REQUIRE(tod_id != 0);
    }

    SECTION("precomputed constants match runtime") {
        REQUIRE(fields::SAC == fieldId("SAC"));
        REQUIRE(fields::SIC == fieldId("SIC"));
        REQUIRE(fields::ToD == fieldId("ToD"));
        REQUIRE(fields::Latitude == fieldId("Latitude"));
        REQUIRE(fields::Longitude == fieldId("Longitude"));
    }
}

// ============================================================================
// Hash Collision Tests
// ============================================================================

TEST_CASE("Field ID collision resistance", "[field_id]") {
    SECTION("common ASTERIX field names are unique") {
        std::unordered_set<FieldId> ids;

        std::vector<std::string> common_fields = {
            "SAC", "SIC", "ToD", "X", "Y", "V", "G", "L",
            "Latitude", "Longitude", "Altitude", "Speed",
            "Heading", "Track", "Mode3A", "FlightLevel",
            "IDENT", "ACAS", "BDS", "MBDATA", "Target",
            "SSR", "PSR", "CMB", "SRL", "SRR", "SAM",
            "PRL", "PAM", "RPD", "APD", "TYP", "SIM",
            "RAB", "TST", "FX", "spare"
        };

        for (const auto& field : common_fields) {
            FieldId id = fieldId(field);
            bool inserted = ids.insert(id).second;
            INFO("Field '" << field << "' with ID " << id);
            REQUIRE(inserted);  // No collision with previous fields
        }
    }

    SECTION("prefixed compound field names are unique") {
        std::unordered_set<FieldId> ids;

        std::vector<std::string> compound_fields = {
            "SRL.SRL", "SRR.SRR", "SAM.SAM",
            "PRL.PRL", "PAM.PAM",
            "I010.SAC", "I010.SIC",
            "I130.SRL", "I130.SRR"
        };

        for (const auto& field : compound_fields) {
            FieldId id = fieldId(field);
            bool inserted = ids.insert(id).second;
            INFO("Field '" << field << "' with ID " << id);
            REQUIRE(inserted);
        }
    }

    SECTION("similar strings produce different hashes") {
        // Test strings that differ by only one character
        REQUIRE(fieldId("SAC") != fieldId("SAD"));
        REQUIRE(fieldId("SAC") != fieldId("SBC"));
        REQUIRE(fieldId("SAC") != fieldId("TAC"));

        // Test strings with different lengths
        REQUIRE(fieldId("X") != fieldId("XX"));
        REQUIRE(fieldId("ToD") != fieldId("ToDX"));
    }
}

// ============================================================================
// Edge Cases
// ============================================================================

TEST_CASE("Field ID edge cases", "[field_id]") {
    SECTION("long field names") {
        std::string long_name(100, 'X');
        FieldId id = fieldId(long_name);
        REQUIRE(id != 0);
        REQUIRE(fieldId(long_name) == fieldId(long_name));  // Consistent
    }

    SECTION("special characters") {
        REQUIRE(fieldId("Field_Name") != fieldId("Field-Name"));
        REQUIRE(fieldId("field.sub") != fieldId("fieldsub"));
    }

    SECTION("case sensitivity") {
        REQUIRE(fieldId("SAC") != fieldId("sac"));
        REQUIRE(fieldId("Sac") != fieldId("SAC"));
    }

    SECTION("unicode-like bytes") {
        // Test with high-bit characters (should not crash)
        std::string high_bits = "\x80\x81\x82";
        FieldId id = fieldId(high_bits);
        REQUIRE(id != 0);
    }
}

// ============================================================================
// Usage Pattern Tests
// ============================================================================

TEST_CASE("Field ID usage patterns", "[field_id]") {
    SECTION("can be used as map key") {
        std::unordered_map<FieldId, int> map;
        map[fieldId("SAC")] = 1;
        map[fieldId("SIC")] = 2;

        REQUIRE(map[fieldId("SAC")] == 1);
        REQUIRE(map[fieldId("SIC")] == 2);
        REQUIRE(map.find(fieldId("ToD")) == map.end());
    }

    SECTION("consistent hashing across calls") {
        FieldId id1 = fieldId("TestField");
        FieldId id2 = fieldId("TestField");
        FieldId id3 = fieldId("TestField");

        REQUIRE(id1 == id2);
        REQUIRE(id2 == id3);
    }
}
