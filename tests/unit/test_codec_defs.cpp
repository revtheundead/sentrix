// SPDX-License-Identifier: MIT
// SENTRIX - Codec Definition Macros and Helpers Unit Tests

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <sentrix/codec/codec_defs.hpp>

using namespace sentrix;
using namespace sentrix::codec;
using Catch::Approx;

// ============================================================================
// Field Definition Macro Tests
// ============================================================================

TEST_CASE("FIELD_UINT creates unsigned integer fields", "[codec][defs][field]") {
    constexpr auto field = FIELD_UINT("TEST", 0, 8, "Test field");

    REQUIRE(field.name == "TEST");
    REQUIRE(field.bit_offset == 0);
    REQUIRE(field.bit_size == 8);
    REQUIRE(field.type == FieldType::Unsigned);
    REQUIRE(field.scale == 1.0);
    REQUIRE(field.offset == 0.0);
    REQUIRE(field.description == "Test field");
}

TEST_CASE("FIELD_INT creates signed integer fields", "[codec][defs][field]") {
    constexpr auto field = FIELD_INT("SIGNED", 8, 16, "Signed field");

    REQUIRE(field.name == "SIGNED");
    REQUIRE(field.bit_offset == 8);
    REQUIRE(field.bit_size == 16);
    REQUIRE(field.type == FieldType::Signed);
}

TEST_CASE("FIELD_BOOL creates boolean fields", "[codec][defs][field]") {
    constexpr auto field = FIELD_BOOL("FLAG", 0, "Boolean flag");

    REQUIRE(field.name == "FLAG");
    REQUIRE(field.bit_offset == 0);
    REQUIRE(field.bit_size == 1);
    REQUIRE(field.type == FieldType::Boolean);
}

TEST_CASE("FIELD_ENUM creates enum fields", "[codec][defs][field]") {
    constexpr auto field = FIELD_ENUM("STATUS", 4, 3, "Status enum");

    REQUIRE(field.name == "STATUS");
    REQUIRE(field.bit_offset == 4);
    REQUIRE(field.bit_size == 3);
    REQUIRE(field.type == FieldType::Enum);
}

TEST_CASE("FIELD_SPARE creates spare fields", "[codec][defs][field]") {
    constexpr auto field = FIELD_SPARE(7, 1);

    REQUIRE(field.name == "spare");
    REQUIRE(field.bit_offset == 7);
    REQUIRE(field.bit_size == 1);
    REQUIRE(field.type == FieldType::Spare);
}

TEST_CASE("FIELD_FLOAT creates unsigned float fields", "[codec][defs][field]") {
    constexpr auto field = FIELD_FLOAT("RANGE", 0, 16, 1.0/256.0, "NM", "Slant range");

    REQUIRE(field.name == "RANGE");
    REQUIRE(field.bit_size == 16);
    REQUIRE(field.type == FieldType::Float);
    REQUIRE(field.scale == Approx(1.0/256.0));
    REQUIRE(field.unit == "NM");
}

TEST_CASE("FIELD_SFLOAT creates signed float fields", "[codec][defs][field]") {
    constexpr auto field = FIELD_SFLOAT("LAT", 0, 24, 180.0/8388608.0, "deg", "Latitude");

    REQUIRE(field.name == "LAT");
    REQUIRE(field.bit_size == 24);
    REQUIRE(field.type == FieldType::SignedFloat);
    REQUIRE(field.scale == Approx(180.0/8388608.0));
    REQUIRE(field.unit == "deg");
}

TEST_CASE("FIELD_RAW creates raw byte fields", "[codec][defs][field]") {
    constexpr auto field = FIELD_RAW("DATA", 0, 64, "Raw data");

    REQUIRE(field.name == "DATA");
    REQUIRE(field.bit_size == 64);
    REQUIRE(field.type == FieldType::Raw);
}

TEST_CASE("FIELD_ICAO creates ICAO string fields", "[codec][defs][field]") {
    constexpr auto field = FIELD_ICAO("ACID", 0, 48, "Aircraft callsign");

    REQUIRE(field.name == "ACID");
    REQUIRE(field.bit_size == 48);
    REQUIRE(field.type == FieldType::String);
}

// ============================================================================
// Common Field Definition Tests
// ============================================================================

TEST_CASE("Common field definitions are correct", "[codec][defs][common]") {
    // Use fully qualified names to avoid ambiguity with sentrix types
    namespace cf = common_fields;

    SECTION("DataSourceId has SAC and SIC") {
        REQUIRE(cf::DataSourceId.size() == 2);
        REQUIRE(cf::DataSourceId[0].name == "SAC");
        REQUIRE(cf::DataSourceId[0].bit_size == 8);
        REQUIRE(cf::DataSourceId[1].name == "SIC");
        REQUIRE(cf::DataSourceId[1].bit_size == 8);
    }

    SECTION("TimeOfDay has correct scale") {
        REQUIRE(cf::TimeOfDay.size() == 1);
        REQUIRE(cf::TimeOfDay[0].name == "ToD");
        REQUIRE(cf::TimeOfDay[0].bit_size == 24);
        REQUIRE(cf::TimeOfDay[0].scale == Approx(1.0/128.0));
        REQUIRE(cf::TimeOfDay[0].unit == "s");
    }

    SECTION("TrackNumber has spare and TRN") {
        REQUIRE(cf::TrackNumber.size() == 2);
        REQUIRE(cf::TrackNumber[0].type == FieldType::Spare);
        REQUIRE(cf::TrackNumber[0].bit_size == 4);
        REQUIRE(cf::TrackNumber[1].name == "TRN");
        REQUIRE(cf::TrackNumber[1].bit_size == 12);
    }

    SECTION("AircraftAddress is 24 bits") {
        REQUIRE(cf::AircraftAddress.size() == 1);
        REQUIRE(cf::AircraftAddress[0].name == "ADDRESS");
        REQUIRE(cf::AircraftAddress[0].bit_size == 24);
    }

    SECTION("AircraftId is ICAO string") {
        REQUIRE(cf::AircraftId.size() == 1);
        REQUIRE(cf::AircraftId[0].name == "ACID");
        REQUIRE(cf::AircraftId[0].bit_size == 48);
        REQUIRE(cf::AircraftId[0].type == FieldType::String);
    }

    SECTION("Mode3ACode has V, G, L, spare, CODE") {
        REQUIRE(cf::Mode3ACode.size() == 5);
        REQUIRE(cf::Mode3ACode[0].name == "V");
        REQUIRE(cf::Mode3ACode[0].bit_size == 1);
        REQUIRE(cf::Mode3ACode[1].name == "G");
        REQUIRE(cf::Mode3ACode[2].name == "L");
        REQUIRE(cf::Mode3ACode[3].type == FieldType::Spare);
        REQUIRE(cf::Mode3ACode[4].name == "MODE3A");
        REQUIRE(cf::Mode3ACode[4].bit_size == 12);
    }

    SECTION("FlightLevel has V, G, FL") {
        REQUIRE(cf::FlightLevel.size() == 3);
        REQUIRE(cf::FlightLevel[0].name == "V");
        REQUIRE(cf::FlightLevel[1].name == "G");
        REQUIRE(cf::FlightLevel[2].name == "FL");
        REQUIRE(cf::FlightLevel[2].bit_size == 14);
        REQUIRE(cf::FlightLevel[2].scale == Approx(0.25));
        REQUIRE(cf::FlightLevel[2].unit == "FL");
    }

    SECTION("PolarPosition has RHO and THETA") {
        REQUIRE(cf::PolarPosition.size() == 2);
        REQUIRE(cf::PolarPosition[0].name == "RHO");
        REQUIRE(cf::PolarPosition[0].scale == Approx(1.0/256.0));
        REQUIRE(cf::PolarPosition[1].name == "THETA");
        REQUIRE(cf::PolarPosition[1].scale == Approx(360.0/65536.0));
    }

    SECTION("CartesianPosition has X and Y") {
        REQUIRE(cf::CartesianPosition.size() == 2);
        REQUIRE(cf::CartesianPosition[0].name == "X");
        REQUIRE(cf::CartesianPosition[0].type == FieldType::SignedFloat);
        REQUIRE(cf::CartesianPosition[1].name == "Y");
        REQUIRE(cf::CartesianPosition[1].type == FieldType::SignedFloat);
    }

    SECTION("WGS84Position has LAT and LON") {
        REQUIRE(cf::WGS84Position.size() == 2);
        REQUIRE(cf::WGS84Position[0].name == "LAT");
        REQUIRE(cf::WGS84Position[0].bit_size == 32);
        REQUIRE(cf::WGS84Position[0].scale == Approx(180.0/2147483648.0));
        REQUIRE(cf::WGS84Position[1].name == "LON");
        REQUIRE(cf::WGS84Position[1].bit_size == 32);
    }

    SECTION("TrackVelocityPolar has GSP and HDG") {
        REQUIRE(cf::TrackVelocityPolar.size() == 2);
        REQUIRE(cf::TrackVelocityPolar[0].name == "GSP");
        REQUIRE(cf::TrackVelocityPolar[0].scale == Approx(1.0/16384.0));
        REQUIRE(cf::TrackVelocityPolar[1].name == "HDG");
        REQUIRE(cf::TrackVelocityPolar[1].scale == Approx(360.0/65536.0));
    }
}

// ============================================================================
// Data Item Helper Function Tests
// ============================================================================

TEST_CASE("makeFixedItem creates fixed items", "[codec][defs][item]") {
    constexpr std::array<FieldDef, 2> fields {{
        FIELD_UINT("SAC", 0, 8, "System Area Code"),
        FIELD_UINT("SIC", 8, 8, "System Identification Code")
    }};

    auto item = makeFixedItem(
        di(10), frn(1), "I010", "Data Source Identifier",
        2, fields, true
    );

    REQUIRE(value(item.number) == 10);
    REQUIRE(item.frn == frn(1));
    REQUIRE(item.name == "I010");
    REQUIRE(item.description == "Data Source Identifier");
    REQUIRE(item.type == DataItemType::Fixed);
    REQUIRE(item.fixed_size == 2);
    REQUIRE(item.mandatory == true);
    REQUIRE(item.fields.size() == 2);
}

TEST_CASE("makeExtendedItem creates extended items", "[codec][defs][item]") {
    constexpr std::array<FieldDef, 2> fields {{
        FIELD_UINT("DATA", 0, 7, "Data bits"),
        FIELD_BOOL("FX", 7, "Extension indicator")
    }};

    auto item = makeExtendedItem(
        di(70), frn(7), "I070", "Target Status",
        fields, false
    );

    REQUIRE(value(item.number) == 70);
    REQUIRE(item.frn == frn(7));
    REQUIRE(item.type == DataItemType::Extended);
    REQUIRE(item.mandatory == false);
}

TEST_CASE("makeRepetitiveItem creates repetitive items", "[codec][defs][item]") {
    constexpr std::array<FieldDef, 2> fields {{
        FIELD_UINT("TYPE", 0, 8, "Alert type"),
        FIELD_UINT("LEVEL", 8, 8, "Alert level")
    }};

    auto item = makeRepetitiveItem(
        di(80), frn(8), "I080", "Alerts",
        2, fields, false
    );

    REQUIRE(value(item.number) == 80);
    REQUIRE(item.type == DataItemType::Repetitive);
    REQUIRE(item.repetitive_item_size == 2);
}

TEST_CASE("makeExplicitItem creates explicit items", "[codec][defs][item]") {
    auto item = makeExplicitItem(
        di(250), frn(14), "I250", "Mode S MB Data",
        false
    );

    REQUIRE(value(item.number) == 250);
    REQUIRE(item.type == DataItemType::Explicit);
}

TEST_CASE("makeCompoundItem creates compound items", "[codec][defs][item]") {
    constexpr std::array<FieldDef, 2> sub1_fields {{
        FIELD_UINT("A", 0, 8, "Field A"),
        FIELD_UINT("B", 8, 8, "Field B")
    }};

    constexpr std::array<FieldDef, 1> sub2_fields {{
        FIELD_UINT("C", 0, 16, "Field C")
    }};

    // Note: In real usage, sub_items would be an array of DataItemDef
    // This test verifies the function signature works
    std::array<DataItemDef, 2> sub_items {{
        makeFixedItem(di(1), frn(1), "SUB1", "Subfield 1", 2, sub1_fields),
        makeFixedItem(di(2), frn(2), "SUB2", "Subfield 2", 2, sub2_fields)
    }};

    auto item = makeCompoundItem(
        di(120), frn(12), "I120", "Compound Data",
        sub_items, false
    );

    REQUIRE(value(item.number) == 120);
    REQUIRE(item.type == DataItemType::Compound);
    REQUIRE(item.sub_items.size() == 2);
}

// ============================================================================
// Constexpr Verification Tests
// ============================================================================

TEST_CASE("Field definitions are constexpr", "[codec][defs][constexpr]") {
    // These should compile if the macros produce constexpr results
    constexpr auto uint_field = FIELD_UINT("U", 0, 8, "");
    constexpr auto int_field = FIELD_INT("I", 0, 8, "");
    constexpr auto bool_field = FIELD_BOOL("B", 0, "");
    constexpr auto spare_field = FIELD_SPARE(0, 1);
    constexpr auto float_field = FIELD_FLOAT("F", 0, 16, 1.0, "", "");
    constexpr auto sfloat_field = FIELD_SFLOAT("SF", 0, 16, 1.0, "", "");

    REQUIRE(uint_field.type == FieldType::Unsigned);
    REQUIRE(int_field.type == FieldType::Signed);
    REQUIRE(bool_field.type == FieldType::Boolean);
    REQUIRE(spare_field.type == FieldType::Spare);
    REQUIRE(float_field.type == FieldType::Float);
    REQUIRE(sfloat_field.type == FieldType::SignedFloat);
}

TEST_CASE("Common fields are constexpr arrays", "[codec][defs][constexpr]") {
    // Use fully qualified names to avoid ambiguity with sentrix types
    namespace cf = common_fields;

    // These should compile - verifying constexpr
    static_assert(cf::DataSourceId.size() == 2);
    static_assert(cf::TimeOfDay.size() == 1);
    static_assert(cf::TrackNumber.size() == 2);
    static_assert(cf::AircraftAddress.size() == 1);
    static_assert(cf::AircraftId.size() == 1);
    static_assert(cf::Mode3ACode.size() == 5);
    static_assert(cf::FlightLevel.size() == 3);
    static_assert(cf::PolarPosition.size() == 2);
    static_assert(cf::CartesianPosition.size() == 2);
    static_assert(cf::WGS84Position.size() == 2);
    static_assert(cf::TrackVelocityPolar.size() == 2);

    REQUIRE(true);  // If we got here, static_asserts passed
}
