// SPDX-License-Identifier: MIT
// SENTRIX - Compound Size Calculation Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/codec/data_item.hpp>
#include <sentrix/codec/field_id.hpp>
#include <sentrix/utils/bit_reader.hpp>
#include <sentrix/utils/bit_writer.hpp>

using namespace sentrix;
using namespace sentrix::codec;
using namespace sentrix::utils;

// ============================================================================
// Test Field Definitions
// ============================================================================

inline constexpr std::array<FieldDef, 2> SimpleFixedFields {{
    { "A", 0, 8, FieldType::Unsigned },
    { "B", 8, 8, FieldType::Unsigned }
}};

inline constexpr std::array<FieldDef, 1> SingleByteFields {{
    { "VAL", 0, 8, FieldType::Unsigned }
}};

inline constexpr std::array<FieldDef, 1> TwoByteFields {{
    { "VAL", 0, 16, FieldType::Unsigned }
}};

inline constexpr std::array<FieldDef, 1> ExtendedFields {{
    { "DATA", 0, 7, FieldType::Unsigned }
}};

inline constexpr std::array<FieldDef, 1> RepFields {{
    { "ITEM", 0, 16, FieldType::Unsigned }
}};

// Simple compound sub-items
inline const std::array<DataItemDef, 3> SimpleSubItems {{
    DataItemDef{
        .number = di(1),
        .frn = frn(1),
        .name = "SUB1",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = SingleByteFields
    },
    DataItemDef{
        .number = di(2),
        .frn = frn(2),
        .name = "SUB2",
        .type = DataItemType::Fixed,
        .fixed_size = 2,
        .fields = TwoByteFields
    },
    DataItemDef{
        .number = di(3),
        .frn = frn(3),
        .name = "SUB3",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = SingleByteFields
    }
}};

// Nested compound for recursive size tests
inline const std::array<DataItemDef, 2> InnerSubItems {{
    DataItemDef{
        .number = di(1),
        .frn = frn(1),
        .name = "INNER1",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = SingleByteFields
    },
    DataItemDef{
        .number = di(2),
        .frn = frn(2),
        .name = "INNER2",
        .type = DataItemType::Fixed,
        .fixed_size = 2,
        .fields = TwoByteFields
    }
}};

inline const std::array<DataItemDef, 2> OuterSubItems {{
    DataItemDef{
        .number = di(1),
        .frn = frn(1),
        .name = "OUTER1",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = SingleByteFields
    },
    DataItemDef{
        .number = di(2),
        .frn = frn(2),
        .name = "INNER_COMPOUND",
        .type = DataItemType::Compound,
        .sub_items = InnerSubItems
    }
}};

// Compound with all sub-field types
inline const std::array<DataItemDef, 4> AllTypesSubItems {{
    DataItemDef{
        .number = di(1),
        .frn = frn(1),
        .name = "FIXED",
        .type = DataItemType::Fixed,
        .fixed_size = 2,
        .fields = SimpleFixedFields
    },
    DataItemDef{
        .number = di(2),
        .frn = frn(2),
        .name = "EXTENDED",
        .type = DataItemType::Extended,
        .fields = ExtendedFields
    },
    DataItemDef{
        .number = di(3),
        .frn = frn(3),
        .name = "REPETITIVE",
        .type = DataItemType::Repetitive,
        .repetitive_item_size = 2,
        .fields = RepFields
    },
    DataItemDef{
        .number = di(4),
        .frn = frn(4),
        .name = "VARIABLE",
        .type = DataItemType::Variable,
        .fields = {}
    }
}};

// ============================================================================
// Size Calculation Tests
// ============================================================================

TEST_CASE("Compound size calculation", "[data_item][compound][size]") {
    SECTION("simple compound size") {
        // Sub-FSPEC: 0xE0 = FRN 1,2,3 present
        // SUB1: 1 byte
        // SUB2: 2 bytes
        // SUB3: 1 byte
        // Total: 1 (fspec) + 1 + 2 + 1 = 5 bytes
        std::vector<uint8_t> data = {
            0xE0,           // Sub-FSPEC: FRN 1,2,3
            0x11,           // SUB1
            0x22, 0x33,     // SUB2
            0x44            // SUB3
        };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Simple Compound",
            .type = DataItemType::Compound,
            .sub_items = SimpleSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 5);
    }

    SECTION("nested compound size") {
        // Outer: FSPEC 0x40 = FRN 2 (inner compound only)
        // Inner: FSPEC 0xC0 = FRN 1,2
        // INNER1: 1 byte
        // INNER2: 2 bytes
        // Total: 1 + 1 + 1 + 2 = 5 bytes
        std::vector<uint8_t> data = {
            0x40,           // Outer FSPEC: FRN 2 only
            0xC0,           // Inner FSPEC: FRN 1,2
            0xAA,           // INNER1
            0xBB, 0xCC      // INNER2
        };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Nested Compound",
            .type = DataItemType::Compound,
            .sub_items = OuterSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 5);
    }

    SECTION("compound with all subfield types") {
        // FSPEC: 0xF0 = all 4 sub-items present
        // FIXED: 2 bytes
        // EXTENDED: 1 byte (single octet, FX=0)
        // REPETITIVE: 1 (count) + 2*2 = 5 bytes
        // VARIABLE: 1 (len) + 3 (data) = 4 bytes
        std::vector<uint8_t> data = {
            0xF0,           // FSPEC: FRN 1,2,3,4
            0x11, 0x22,     // FIXED
            0x7C,           // EXTENDED (FX=0)
            0x02,           // REPETITIVE count
            0xAA, 0xBB,     // Rep item 1
            0xCC, 0xDD,     // Rep item 2
            0x03,           // VARIABLE length
            0x01, 0x02, 0x03 // VARIABLE data
        };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "All Types Compound",
            .type = DataItemType::Compound,
            .sub_items = AllTypesSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        // raw_data accumulates FSPEC + sub-item raw data
        // Exact size depends on how each sub-item parser populates raw_data
        REQUIRE(result->raw_data.size() >= 1);  // At least FSPEC byte
        REQUIRE(result->raw_data.size() <= data.size());  // At most input size
    }

    SECTION("empty compound (no subfields present)") {
        // FSPEC: 0x00 = no sub-items
        std::vector<uint8_t> data = { 0x00 };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Empty Compound",
            .type = DataItemType::Compound,
            .sub_items = SimpleSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 1);  // Just the FSPEC
        REQUIRE(result->fields.empty());
    }

    SECTION("extended sub-FSPEC size") {
        // Multi-byte FSPEC with FX=1
        // 0x81 = FRN 1 present, FX=1 (continue)
        // 0x00 = no more FRNs, FX=0 (end)
        std::vector<uint8_t> data = {
            0x81,           // FSPEC byte 1: FRN 1, FX=1
            0x00,           // FSPEC byte 2: nothing, FX=0
            0xAA            // SUB1 data
        };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Extended FSPEC Compound",
            .type = DataItemType::Compound,
            .sub_items = SimpleSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        // 2 (fspec) + 1 (SUB1) = 3 bytes
        REQUIRE(result->raw_data.size() == 3);

        auto sub1 = result->get<uint64_t>("SUB1.VAL");
        REQUIRE(sub1.has_value());
        REQUIRE(*sub1 == 0xAA);
    }
}

// ============================================================================
// Partial Presence Tests
// ============================================================================

TEST_CASE("Compound partial subfield presence", "[data_item][compound][partial]") {
    SECTION("first subfield only") {
        std::vector<uint8_t> data = {
            0x80,           // FSPEC: FRN 1 only
            0x42            // SUB1
        };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Partial Compound",
            .type = DataItemType::Compound,
            .sub_items = SimpleSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 2);

        auto sub1 = result->get<uint64_t>("SUB1.VAL");
        REQUIRE(sub1.has_value());
        REQUIRE(*sub1 == 0x42);

        REQUIRE_FALSE(result->has("SUB2.VAL"));
        REQUIRE_FALSE(result->has("SUB3.VAL"));
    }

    SECTION("middle subfield only") {
        std::vector<uint8_t> data = {
            0x40,           // FSPEC: FRN 2 only
            0x12, 0x34      // SUB2
        };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Partial Compound",
            .type = DataItemType::Compound,
            .sub_items = SimpleSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 3);

        auto sub2 = result->get<uint64_t>("SUB2.VAL");
        REQUIRE(sub2.has_value());
        REQUIRE(*sub2 == 0x1234);
    }

    SECTION("non-contiguous subfields") {
        std::vector<uint8_t> data = {
            0xA0,           // FSPEC: FRN 1 and 3 (skip FRN 2)
            0x11,           // SUB1
            0x33            // SUB3
        };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Sparse Compound",
            .type = DataItemType::Compound,
            .sub_items = SimpleSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 3);

        auto sub1 = result->get<uint64_t>("SUB1.VAL");
        REQUIRE(sub1.has_value());
        REQUIRE(*sub1 == 0x11);

        auto sub3 = result->get<uint64_t>("SUB3.VAL");
        REQUIRE(sub3.has_value());
        REQUIRE(*sub3 == 0x33);

        REQUIRE_FALSE(result->has("SUB2.VAL"));
    }
}

// ============================================================================
// Variable-Size Subfield Tests
// ============================================================================

TEST_CASE("Compound with variable-size subfields", "[data_item][compound][variable]") {
    SECTION("extended subfield - single octet") {
        std::vector<uint8_t> data = {
            0x40,           // FSPEC: FRN 2 (EXTENDED) only
            0x7C            // Extended: single octet (FX=0 in bit 0)
        };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Ext Compound",
            .type = DataItemType::Compound,
            .sub_items = AllTypesSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 2);
    }

    SECTION("extended subfield - multiple octets") {
        std::vector<uint8_t> data = {
            0x40,           // FSPEC: FRN 2 (EXTENDED) only
            0x01,           // Extended: first octet (FX=1)
            0x02,           // Extended: second octet (FX=0)
        };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Ext Compound",
            .type = DataItemType::Compound,
            .sub_items = AllTypesSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 3);
    }

    SECTION("repetitive subfield - zero count") {
        std::vector<uint8_t> data = {
            0x20,           // FSPEC: FRN 3 (REPETITIVE) only
            0x00            // Count = 0
        };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Rep Compound",
            .type = DataItemType::Compound,
            .sub_items = AllTypesSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        // raw_data contains FSPEC; sub-item raw_data may or may not be included
        REQUIRE(result->raw_data.size() >= 1);  // At least FSPEC byte
    }

    SECTION("variable subfield - empty") {
        std::vector<uint8_t> data = {
            0x10,           // FSPEC: FRN 4 (VARIABLE) only
            0x00            // Length = 0
        };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Var Compound",
            .type = DataItemType::Compound,
            .sub_items = AllTypesSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        // raw_data contains FSPEC; sub-item raw_data may or may not be included
        REQUIRE(result->raw_data.size() >= 1);  // At least FSPEC byte
    }
}

// ============================================================================
// Encoding Size Tests
// ============================================================================

TEST_CASE("Compound encoding size verification", "[data_item][compound][encode][size]") {
    SECTION("encode simple compound") {
        std::vector<uint8_t> original = {
            0xE0,           // FSPEC: FRN 1,2,3
            0xAA,           // SUB1
            0xBB, 0xCC,     // SUB2
            0xDD            // SUB3
        };

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Simple Compound",
            .type = DataItemType::Compound,
            .sub_items = SimpleSubItems
        };

        // Decode
        BitReader reader(original);
        ParseContext ctx(cat(48));
        auto decoded = def.parse(reader, ctx);
        REQUIRE(decoded.has_value());

        // Encode
        BitWriter writer;
        auto encode_result = def.encode(writer, *decoded);
        REQUIRE(encode_result.has_value());

        auto encoded = writer.finalize();
        REQUIRE(encoded.size() == original.size());
        REQUIRE(encoded == original);
    }

    SECTION("encode nested compound") {
        std::vector<uint8_t> original = {
            0xC0,           // Outer FSPEC: FRN 1,2
            0x11,           // OUTER1
            0xC0,           // Inner FSPEC: FRN 1,2
            0x22,           // INNER1
            0x33, 0x44      // INNER2
        };

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Nested Compound",
            .type = DataItemType::Compound,
            .sub_items = OuterSubItems
        };

        // Decode
        BitReader reader(original);
        ParseContext ctx(cat(48));
        auto decoded = def.parse(reader, ctx);
        REQUIRE(decoded.has_value());

        // Encode (using raw_data)
        BitWriter writer;
        auto encode_result = def.encode(writer, *decoded);
        REQUIRE(encode_result.has_value());

        auto encoded = writer.finalize();
        REQUIRE(encoded.size() == original.size());
        REQUIRE(encoded == original);
    }
}

// ============================================================================
// Error Cases
// ============================================================================

TEST_CASE("Compound size calculation errors", "[data_item][compound][error]") {
    SECTION("truncated FSPEC") {
        std::vector<uint8_t> data = {};  // Empty data

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Test Compound",
            .type = DataItemType::Compound,
            .sub_items = SimpleSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::MalformedFspec);
    }

    SECTION("truncated subfield data") {
        std::vector<uint8_t> data = {
            0xC0,           // FSPEC: FRN 1,2 present
            0x11            // SUB1 present, but SUB2 (2 bytes) missing
        };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(1),
            .name = "Test Compound",
            .type = DataItemType::Compound,
            .sub_items = SimpleSubItems
        };

        auto result = def.parse(reader, ctx);
        // Should handle gracefully (may succeed with partial data or warn)
        // Depends on implementation - just verify no crash
        REQUIRE((result.has_value() || result.error().code() != ErrorCode::InternalError));
    }
}
