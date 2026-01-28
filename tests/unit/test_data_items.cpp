// SPDX-License-Identifier: MIT
// SENTRIX - Comprehensive Data Item Type Tests

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <sentrix/codec/data_item.hpp>
#include <sentrix/codec/field_id.hpp>
#include <sentrix/codec/codec_builder.hpp>
#include <sentrix/utils/bit_reader.hpp>
#include <sentrix/utils/bit_writer.hpp>
#include <cmath>

using namespace sentrix;
using namespace sentrix::codec;
using namespace sentrix::utils;
using Catch::Matchers::WithinAbs;

// ============================================================================
// Test Field Definitions for Various Types
// ============================================================================

// Fixed item fields - testing all field types
inline constexpr std::array<FieldDef, 2> FixedI010Fields {{
    { "SAC", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "System Area Code" },
    { "SIC", 8, 8, FieldType::Unsigned, 1.0, 0.0, "", "System ID Code" }
}};

inline constexpr std::array<FieldDef, 1> FixedTimeFields {{
    { "ToD", 0, 24, FieldType::Float, 1.0/128.0, 0.0, "s", "Time of Day" }
}};

inline constexpr std::array<FieldDef, 2> FixedSignedFields {{
    { "X", 0, 16, FieldType::SignedFloat, 1.0/128.0, 0.0, "NM", "X component" },
    { "Y", 16, 16, FieldType::SignedFloat, 1.0/128.0, 0.0, "NM", "Y component" }
}};

inline constexpr std::array<FieldDef, 4> FixedBooleanFields {{
    { "V", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Validated" },
    { "G", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Garbled" },
    { "L", 2, 1, FieldType::Boolean, 1.0, 0.0, "", "Local" },
    { "spare", 3, 1, FieldType::Spare, 1.0, 0.0, "", "" }
}};

inline constexpr std::array<FieldDef, 1> FixedStringFields {{
    { "IDENT", 0, 48, FieldType::String, 1.0, 0.0, "", "Aircraft ID (IA5 6-bit)" }
}};

inline constexpr std::array<FieldDef, 1> FixedRawFields {{
    { "DATA", 0, 56, FieldType::Raw, 1.0, 0.0, "", "Raw data bytes" }
}};

inline constexpr std::array<FieldDef, 2> FixedEnumFields {{
    { "TYP", 0, 3, FieldType::Enum, 1.0, 0.0, "", "Type code" },
    { "spare", 3, 5, FieldType::Spare, 1.0, 0.0, "", "" }
}};

// Extended item fields
inline constexpr std::array<FieldDef, 8> ExtendedFields {{
    { "FLAG1", 0, 1, FieldType::Boolean, 1.0, 0.0, "", "Flag 1" },
    { "FLAG2", 1, 1, FieldType::Boolean, 1.0, 0.0, "", "Flag 2" },
    { "FLAG3", 2, 1, FieldType::Boolean, 1.0, 0.0, "", "Flag 3" },
    { "VALUE1", 3, 4, FieldType::Unsigned, 1.0, 0.0, "", "Value 1" },
    // Second octet (if FX=1)
    { "FLAG4", 7, 1, FieldType::Boolean, 1.0, 0.0, "", "Flag 4" },
    { "FLAG5", 8, 1, FieldType::Boolean, 1.0, 0.0, "", "Flag 5" },
    { "VALUE2", 9, 5, FieldType::Unsigned, 1.0, 0.0, "", "Value 2" }
}};

// Repetitive item fields (each repetition) - matches CAT048 I250 format
inline constexpr std::array<FieldDef, 3> RepetitiveItemFields {{
    { "MBDATA", 0, 56, FieldType::Raw, 1.0, 0.0, "", "Mode S data" },
    { "BDS1", 56, 4, FieldType::Unsigned, 1.0, 0.0, "", "BDS1 register" },
    { "BDS2", 60, 4, FieldType::Unsigned, 1.0, 0.0, "", "BDS2 register" }
}};

// Compound sub-item fields
inline constexpr std::array<FieldDef, 1> CompoundSub1Fields {{
    { "SRL", 0, 8, FieldType::Float, 360.0/8192.0, 0.0, "deg", "SSR Runlength" }
}};

inline constexpr std::array<FieldDef, 1> CompoundSub2Fields {{
    { "SRR", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "Replies" }
}};

inline constexpr std::array<FieldDef, 1> CompoundSub3Fields {{
    { "SAM", 0, 8, FieldType::Signed, 1.0, 0.0, "dBm", "Amplitude" }
}};

// ============================================================================
// Fixed Item Tests
// ============================================================================

TEST_CASE("Fixed item parsing", "[data_item][fixed]") {
    SECTION("basic unsigned fields") {
        std::vector<uint8_t> data = {0x19, 0x64};  // SAC=25, SIC=100
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(10),
            .frn = frn(1),
            .name = "Data Source ID",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = FixedI010Fields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());

        auto sac = result->get<uint64_t>("SAC");
        auto sic = result->get<uint64_t>("SIC");
        REQUIRE(sac.has_value());
        REQUIRE(sic.has_value());
        REQUIRE(*sac == 25);
        REQUIRE(*sic == 100);
    }

    SECTION("float field with scale") {
        // Time = 32.0 seconds -> raw = 32 * 128 = 4096 = 0x001000
        std::vector<uint8_t> data = {0x00, 0x10, 0x00};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(140),
            .frn = frn(2),
            .name = "Time of Day",
            .type = DataItemType::Fixed,
            .fixed_size = 3,
            .fields = FixedTimeFields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());

        auto tod = result->get<double>("ToD");
        REQUIRE(tod.has_value());
        REQUIRE_THAT(*tod, WithinAbs(32.0, 0.01));
    }

    SECTION("signed float fields") {
        // X = -10.0 NM -> raw = -10 * 128 = -1280
        // Y = 20.0 NM -> raw = 20 * 128 = 2560
        // -1280 as 16-bit signed = 0xFB00
        // 2560 as 16-bit = 0x0A00
        std::vector<uint8_t> data = {0xFB, 0x00, 0x0A, 0x00};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(42),
            .frn = frn(10),
            .name = "Position",
            .type = DataItemType::Fixed,
            .fixed_size = 4,
            .fields = FixedSignedFields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());

        auto x = result->get<double>("X");
        auto y = result->get<double>("Y");
        REQUIRE(x.has_value());
        REQUIRE(y.has_value());
        REQUIRE_THAT(*x, WithinAbs(-10.0, 0.1));
        REQUIRE_THAT(*y, WithinAbs(20.0, 0.1));
    }

    SECTION("boolean and spare fields") {
        // V=1, G=0, L=1, spare=0 -> 0b10100000 = 0xA0
        std::vector<uint8_t> data = {0xA0};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(70),
            .frn = frn(5),
            .name = "Flags",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = FixedBooleanFields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());

        auto v = result->get<bool>("V");
        auto g = result->get<bool>("G");
        auto l = result->get<bool>("L");
        REQUIRE(v.has_value());
        REQUIRE(g.has_value());
        REQUIRE(l.has_value());
        REQUIRE(*v == true);
        REQUIRE(*g == false);
        REQUIRE(*l == true);
        // Spare field should not be in fields map
        REQUIRE_FALSE(result->has("spare"));
    }

    SECTION("IA5 string field") {
        // "TEST  " in IA5 6-bit encoding (8 characters)
        // T=54(0x36), E=37(0x25), S=51(0x33), T=54(0x36), space=32(0x20)
        // Actually, IA5 uses ASCII - 32, so T=52, E=37, S=51, T=52, space=0
        BitWriter writer;
        writer.writeIA5String("TESTID", 8);
        auto data = writer.finalize();

        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(240),
            .frn = frn(7),
            .name = "Aircraft ID",
            .type = DataItemType::Fixed,
            .fixed_size = 6,
            .fields = FixedStringFields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());

        auto ident = result->get<std::string>("IDENT");
        REQUIRE(ident.has_value());
        REQUIRE(*ident == "TESTID");
    }

    SECTION("raw bytes field") {
        std::vector<uint8_t> data = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(260),
            .frn = frn(8),
            .name = "ACAS Data",
            .type = DataItemType::Fixed,
            .fixed_size = 7,
            .fields = FixedRawFields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());

        auto raw = result->get<std::vector<uint8_t>>("DATA");
        REQUIRE(raw.has_value());
        REQUIRE(raw->size() == 7);
        REQUIRE((*raw)[0] == 0x01);
        REQUIRE((*raw)[6] == 0x07);
    }

    SECTION("enum field") {
        // TYP=5 (0b101), spare=0 -> 0b10100000 = 0xA0
        std::vector<uint8_t> data = {0xA0};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(20),
            .frn = frn(3),
            .name = "Target Descriptor",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .fields = FixedEnumFields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());

        auto typ = result->get<uint64_t>("TYP");
        REQUIRE(typ.has_value());
        REQUIRE(*typ == 5);
    }

    SECTION("buffer underrun error") {
        std::vector<uint8_t> data = {0x01};  // Only 1 byte, need 2
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(10),
            .frn = frn(1),
            .name = "Data Source ID",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = FixedI010Fields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::BufferUnderrun);
    }
}

// ============================================================================
// Extended Item Tests
// ============================================================================

TEST_CASE("Extended item parsing", "[data_item][extended]") {
    SECTION("single octet extended item (FX=0)") {
        // 7 data bits + FX=0: 0b11100100 = 0xE4
        // FLAG1=1, FLAG2=1, FLAG3=1, VALUE1=0010
        std::vector<uint8_t> data = {0xE4};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(20),
            .frn = frn(3),
            .name = "Extended Item",
            .type = DataItemType::Extended,
            .fields = ExtendedFields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 1);
    }

    SECTION("two octet extended item (FX=1 then FX=0)") {
        // First octet: FX=1 -> 0b11100101 = 0xE5
        // Second octet: FX=0 -> 0b10100000 = 0xA0
        std::vector<uint8_t> data = {0xE5, 0xA0};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(20),
            .frn = frn(3),
            .name = "Extended Item",
            .type = DataItemType::Extended,
            .fields = ExtendedFields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 2);
    }

    SECTION("three octet extended item") {
        // FX=1, FX=1, FX=0
        std::vector<uint8_t> data = {0x01, 0x01, 0x00};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(170),
            .frn = frn(11),
            .name = "Track Status",
            .type = DataItemType::Extended,
            .fields = ExtendedFields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 3);
    }

    SECTION("extended item in middle of data") {
        // Some prefix data, then extended item, then suffix
        // 0xCC = 0b11001100, FX bit (bit 0) = 0, so this is a single-octet extended item
        std::vector<uint8_t> data = {0xAA, 0xBB, 0xCC, 0x00, 0xDD, 0xEE};
        BitReader reader(data);
        reader.skipBytes(2);  // Skip prefix (0xAA, 0xBB)
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(20),
            .frn = frn(3),
            .name = "Extended Item",
            .type = DataItemType::Extended,
            .fields = ExtendedFields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        // 0xCC has FX=0 (bit 0 is 0), so only 1 byte is read
        REQUIRE(result->raw_data.size() == 1);
        REQUIRE(result->raw_data[0] == 0xCC);
    }
}

// ============================================================================
// Variable Item Tests
// ============================================================================

TEST_CASE("Variable item parsing", "[data_item][variable]") {
    SECTION("variable item with data") {
        // Length=5, followed by 5 data bytes
        std::vector<uint8_t> data = {0x05, 0x01, 0x02, 0x03, 0x04, 0x05};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(30),
            .frn = frn(4),
            .name = "Variable Item",
            .type = DataItemType::Variable,
            .fields = {}
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 5);
        REQUIRE(result->raw_data[0] == 0x01);
        REQUIRE(result->raw_data[4] == 0x05);
    }

    SECTION("variable item with zero length") {
        std::vector<uint8_t> data = {0x00};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(30),
            .frn = frn(4),
            .name = "Variable Item",
            .type = DataItemType::Variable,
            .fields = {}
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.empty());
    }

    SECTION("variable item buffer underrun") {
        // Length=10 but only 3 data bytes available
        std::vector<uint8_t> data = {0x0A, 0x01, 0x02, 0x03};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(30),
            .frn = frn(4),
            .name = "Variable Item",
            .type = DataItemType::Variable,
            .fields = {}
        };

        auto result = def.parse(reader, ctx);
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::BufferUnderrun);
    }
}

// ============================================================================
// Repetitive Item Tests
// ============================================================================

TEST_CASE("Repetitive item parsing", "[data_item][repetitive]") {
    SECTION("repetitive item with multiple entries") {
        // Count=2, each item is 8 bytes
        std::vector<uint8_t> data = {
            0x02,  // count
            // First item: 7 bytes MBDATA + 1 byte BDS
            0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x60,
            // Second item
            0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x50
        };
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(250),
            .frn = frn(9),
            .name = "BDS Data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 8,
            .fields = RepetitiveItemFields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 16);  // 2 * 8 bytes

        // Check the value contains array
        REQUIRE(result->value.has_value());
        auto* arr = result->value->get<FieldArray>();
        REQUIRE(arr != nullptr);
        REQUIRE(arr->size() == 2);

        // Check first item's BDS1 and BDS2 fields (4 bits each, total 8 bits)
        // Data byte 0x60 = 0110 0000 = BDS1=6, BDS2=0
        auto* first = (*arr)[0].get<FieldMap>();
        REQUIRE(first != nullptr);
        auto it1 = first->find(fieldId("BDS1"));
        REQUIRE(it1 != first->end());
        auto bds1 = it1->second.asUint();
        REQUIRE(bds1.has_value());
        REQUIRE(*bds1 == 0x6);  // Upper 4 bits of 0x60

        auto it2 = first->find(fieldId("BDS2"));
        REQUIRE(it2 != first->end());
        auto bds2 = it2->second.asUint();
        REQUIRE(bds2.has_value());
        REQUIRE(*bds2 == 0x0);  // Lower 4 bits of 0x60
    }

    SECTION("repetitive item with zero entries") {
        std::vector<uint8_t> data = {0x00};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(250),
            .frn = frn(9),
            .name = "BDS Data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 8,
            .fields = RepetitiveItemFields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.empty());
    }

    SECTION("repetitive item buffer underrun") {
        // Count=3 but only enough data for 1 item
        std::vector<uint8_t> data = {
            0x03,  // count=3
            0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x60  // only 1 item
        };
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(250),
            .frn = frn(9),
            .name = "BDS Data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 8,
            .fields = RepetitiveItemFields
        };

        auto result = def.parse(reader, ctx);
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::BufferUnderrun);
    }
}

// ============================================================================
// Compound Item Tests
// ============================================================================

// Sub-item definitions for compound testing
inline const std::array<DataItemDef, 3> CompoundSubItems {{
    DataItemDef{
        .number = di(1),
        .frn = frn(1),
        .name = "SRL",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = CompoundSub1Fields
    },
    DataItemDef{
        .number = di(2),
        .frn = frn(2),
        .name = "SRR",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = CompoundSub2Fields
    },
    DataItemDef{
        .number = di(3),
        .frn = frn(3),
        .name = "SAM",
        .type = DataItemType::Fixed,
        .fixed_size = 1,
        .fields = CompoundSub3Fields
    }
}};

TEST_CASE("Compound item parsing", "[data_item][compound]") {
    SECTION("compound item with all sub-items") {
        // Sub-FSPEC: 0xE0 = FRN 1,2,3 present (0b11100000)
        // SRL: 0x40 (runlength)
        // SRR: 0x05 (5 replies)
        // SAM: 0xF0 (-16 dBm as signed)
        std::vector<uint8_t> data = {0xE0, 0x40, 0x05, 0xF0};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(130),
            .frn = frn(6),
            .name = "Radar Plot Chars",
            .type = DataItemType::Compound,
            .sub_items = CompoundSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());

        // Check prefixed fields
        auto srl = result->get<double>("SRL.SRL");
        auto srr = result->get<uint64_t>("SRR.SRR");
        auto sam = result->get<int64_t>("SAM.SAM");

        REQUIRE(srl.has_value());
        REQUIRE(srr.has_value());
        REQUIRE(sam.has_value());

        REQUIRE(*srr == 5);
        REQUIRE(*sam == -16);  // 0xF0 as signed 8-bit = -16
    }

    SECTION("compound item with partial sub-items") {
        // Sub-FSPEC: 0xA0 = FRN 1,3 present (0b10100000)
        // SRL: 0x80
        // SAM: 0x10
        std::vector<uint8_t> data = {0xA0, 0x80, 0x10};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(130),
            .frn = frn(6),
            .name = "Radar Plot Chars",
            .type = DataItemType::Compound,
            .sub_items = CompoundSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());

        // SRL and SAM should be present, SRR should not
        REQUIRE(result->has("SRL.SRL"));
        REQUIRE_FALSE(result->has("SRR.SRR"));
        REQUIRE(result->has("SAM.SAM"));
    }

    SECTION("compound item with empty sub-FSPEC") {
        // Sub-FSPEC: 0x00 = no sub-items
        std::vector<uint8_t> data = {0x00};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(130),
            .frn = frn(6),
            .name = "Radar Plot Chars",
            .type = DataItemType::Compound,
            .sub_items = CompoundSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->fields.empty());
    }

    SECTION("compound with extended sub-FSPEC") {
        // Sub-FSPEC: 0x81, 0x80 = FRN 1 in first octet (FX=1), FRN 8 in second
        // For this test we only have 3 sub-items, so FRN 8 would be unknown
        // The parser should handle this gracefully
        std::vector<uint8_t> data = {0x81, 0x80, 0x55};  // SRL data
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(130),
            .frn = frn(6),
            .name = "Radar Plot Chars",
            .type = DataItemType::Compound,
            .sub_items = CompoundSubItems
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        // Should have SRL (FRN 1), unknown FRN 8 is logged but skipped
        REQUIRE(result->has("SRL.SRL"));
    }
}

// ============================================================================
// Explicit Item Tests
// ============================================================================

TEST_CASE("Explicit item parsing", "[data_item][explicit]") {
    SECTION("explicit item with data") {
        // Length=5 (includes length byte), so 4 data bytes
        std::vector<uint8_t> data = {0x05, 0x01, 0x02, 0x03, 0x04};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(0),
            .frn = frn(27),
            .name = "Special Purpose",
            .type = DataItemType::Explicit,
            .fields = {}
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 4);

        // Value should contain raw bytes
        REQUIRE(result->value.has_value());
        auto* bytes = result->value->get<std::vector<uint8_t>>();
        REQUIRE(bytes != nullptr);
        REQUIRE(bytes->size() == 4);
    }

    SECTION("explicit item with minimum length") {
        // Length=1 (just the length byte itself, no data)
        std::vector<uint8_t> data = {0x01};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(0),
            .frn = frn(27),
            .name = "Special Purpose",
            .type = DataItemType::Explicit,
            .fields = {}
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.empty());
    }

    SECTION("explicit item with invalid length") {
        // Length=0 is invalid
        std::vector<uint8_t> data = {0x00};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(0),
            .frn = frn(27),
            .name = "Special Purpose",
            .type = DataItemType::Explicit,
            .fields = {}
        };

        auto result = def.parse(reader, ctx);
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::InvalidDataItemLength);
    }
}

// ============================================================================
// Encoding Tests
// ============================================================================

TEST_CASE("Fixed item encoding", "[data_item][encoding][fixed]") {
    SECTION("encode from fields with specific values") {
        ParsedDataItem item;
        item.number = di(10);
        item.name = "Data Source ID";
        // SAC=0x19=25, SIC=0x64=100
        item.fields[fieldId("SAC")] = FieldValue(static_cast<uint64_t>(0x19));
        item.fields[fieldId("SIC")] = FieldValue(static_cast<uint64_t>(0x64));

        DataItemDef def{
            .number = di(10),
            .frn = frn(1),
            .name = "Data Source ID",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = FixedI010Fields
        };

        BitWriter writer;
        auto result = def.encode(writer, item);
        REQUIRE(result.has_value());

        auto encoded = writer.finalize();
        REQUIRE(encoded.size() == 2);
        REQUIRE(encoded[0] == 0x19);
        REQUIRE(encoded[1] == 0x64);
    }

    SECTION("encode from fields") {
        ParsedDataItem item;
        item.number = di(10);
        item.name = "Data Source ID";
        item.fields[fieldId("SAC")] = FieldValue(static_cast<uint64_t>(25));
        item.fields[fieldId("SIC")] = FieldValue(static_cast<uint64_t>(100));

        DataItemDef def{
            .number = di(10),
            .frn = frn(1),
            .name = "Data Source ID",
            .type = DataItemType::Fixed,
            .fixed_size = 2,
            .fields = FixedI010Fields
        };

        BitWriter writer;
        auto result = def.encode(writer, item);
        REQUIRE(result.has_value());

        auto encoded = writer.finalize();
        REQUIRE(encoded.size() == 2);
        REQUIRE(encoded[0] == 25);
        REQUIRE(encoded[1] == 100);
    }
}

TEST_CASE("Variable item encoding", "[data_item][encoding][variable]") {
    SECTION("encode with data via value") {
        ParsedDataItem item;
        item.number = di(30);
        item.name = "Variable";
        // Use value field (API approach) instead of raw_data
        item.value = FieldValue(std::vector<uint8_t>{0x01, 0x02, 0x03, 0x04, 0x05});

        DataItemDef def{
            .number = di(30),
            .frn = frn(4),
            .name = "Variable",
            .type = DataItemType::Variable,
            .fields = {}
        };

        BitWriter writer;
        auto result = def.encode(writer, item);
        REQUIRE(result.has_value());

        auto encoded = writer.finalize();
        REQUIRE(encoded.size() == 6);  // 1 length + 5 data
        REQUIRE(encoded[0] == 5);       // length
        REQUIRE(encoded[1] == 0x01);
    }

    SECTION("encode empty") {
        ParsedDataItem item;
        item.number = di(30);
        item.name = "Variable";

        DataItemDef def{
            .number = di(30),
            .frn = frn(4),
            .name = "Variable",
            .type = DataItemType::Variable,
            .fields = {}
        };

        BitWriter writer;
        auto result = def.encode(writer, item);
        REQUIRE(result.has_value());

        auto encoded = writer.finalize();
        REQUIRE(encoded.size() == 1);
        REQUIRE(encoded[0] == 0);  // zero length
    }
}

TEST_CASE("Repetitive item encoding", "[data_item][encoding][repetitive]") {
    SECTION("encode from FieldArray via value") {
        ParsedDataItem item;
        item.number = di(250);
        item.name = "BDS Data";

        // Use FieldArray (API approach) instead of raw_data
        FieldArray reps;

        // Repetition 1: MBDATA + BDS1=6, BDS2=0 -> last byte = 0x60
        FieldMap rep1;
        rep1[fieldId("MBDATA")] = FieldValue(std::vector<uint8_t>{0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07});
        rep1[fieldId("BDS1")] = FieldValue(static_cast<uint64_t>(6));
        rep1[fieldId("BDS2")] = FieldValue(static_cast<uint64_t>(0));
        reps.push_back(FieldValue(std::move(rep1)));

        // Repetition 2: MBDATA + BDS1=5, BDS2=0 -> last byte = 0x50
        FieldMap rep2;
        rep2[fieldId("MBDATA")] = FieldValue(std::vector<uint8_t>{0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17});
        rep2[fieldId("BDS1")] = FieldValue(static_cast<uint64_t>(5));
        rep2[fieldId("BDS2")] = FieldValue(static_cast<uint64_t>(0));
        reps.push_back(FieldValue(std::move(rep2)));

        item.value = FieldValue(std::move(reps));

        DataItemDef def{
            .number = di(250),
            .frn = frn(9),
            .name = "BDS Data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 8,
            .fields = RepetitiveItemFields
        };

        BitWriter writer;
        auto result = def.encode(writer, item);
        REQUIRE(result.has_value());

        auto encoded = writer.finalize();
        REQUIRE(encoded.size() == 17);  // 1 count + 16 data
        REQUIRE(encoded[0] == 2);        // count
    }
}

// ============================================================================
// Roundtrip Tests (Decode then Encode)
// ============================================================================

TEST_CASE("Fixed item roundtrip", "[data_item][roundtrip][fixed]") {
    std::vector<uint8_t> original = {0x19, 0x64};

    DataItemDef def{
        .number = di(10),
        .frn = frn(1),
        .name = "Data Source ID",
        .type = DataItemType::Fixed,
        .fixed_size = 2,
        .fields = FixedI010Fields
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
    REQUIRE(encoded == original);
}

TEST_CASE("Variable item roundtrip", "[data_item][roundtrip][variable]") {
    std::vector<uint8_t> original = {0x05, 0x01, 0x02, 0x03, 0x04, 0x05};

    DataItemDef def{
        .number = di(30),
        .frn = frn(4),
        .name = "Variable",
        .type = DataItemType::Variable,
        .fields = {}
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
    REQUIRE(encoded == original);
}

TEST_CASE("Repetitive item roundtrip", "[data_item][roundtrip][repetitive]") {
    std::vector<uint8_t> original = {
        0x02,
        0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x60,
        0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x50
    };

    DataItemDef def{
        .number = di(250),
        .frn = frn(9),
        .name = "BDS Data",
        .type = DataItemType::Repetitive,
        .repetitive_item_size = 8,
        .fields = RepetitiveItemFields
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
    REQUIRE(encoded == original);
}

// ============================================================================
// Field Type Edge Cases
// ============================================================================

TEST_CASE("Field parsing edge cases", "[data_item][fields]") {
    SECTION("maximum unsigned values") {
        // 8-bit max
        std::vector<uint8_t> data8 = {0xFF};
        BitReader reader8(data8);
        FieldDef field8{"max8", 0, 8, FieldType::Unsigned};
        auto val8 = field8.parse(reader8);
        REQUIRE(val8.has_value());
        REQUIRE(*val8->get<uint64_t>() == 255);

        // 16-bit max
        std::vector<uint8_t> data16 = {0xFF, 0xFF};
        BitReader reader16(data16);
        FieldDef field16{"max16", 0, 16, FieldType::Unsigned};
        auto val16 = field16.parse(reader16);
        REQUIRE(val16.has_value());
        REQUIRE(*val16->get<uint64_t>() == 65535);

        // 24-bit max
        std::vector<uint8_t> data24 = {0xFF, 0xFF, 0xFF};
        BitReader reader24(data24);
        FieldDef field24{"max24", 0, 24, FieldType::Unsigned};
        auto val24 = field24.parse(reader24);
        REQUIRE(val24.has_value());
        REQUIRE(*val24->get<uint64_t>() == 16777215);
    }

    SECTION("signed field extremes") {
        // 8-bit signed min (-128)
        std::vector<uint8_t> datamin = {0x80};
        BitReader readermin(datamin);
        FieldDef fieldmin{"min", 0, 8, FieldType::Signed};
        auto valmin = fieldmin.parse(readermin);
        REQUIRE(valmin.has_value());
        REQUIRE(*valmin->get<int64_t>() == -128);

        // 8-bit signed max (127)
        std::vector<uint8_t> datamax = {0x7F};
        BitReader readermax(datamax);
        FieldDef fieldmax{"max", 0, 8, FieldType::Signed};
        auto valmax = fieldmax.parse(readermax);
        REQUIRE(valmax.has_value());
        REQUIRE(*valmax->get<int64_t>() == 127);
    }

    SECTION("non-byte-aligned fields") {
        // 3-bit field followed by 5-bit field in same byte
        std::vector<uint8_t> data = {0xAF};  // 0b10101111
        BitReader reader(data);

        FieldDef field3{"bits3", 0, 3, FieldType::Unsigned};
        auto val3 = field3.parse(reader);
        REQUIRE(val3.has_value());
        REQUIRE(*val3->get<uint64_t>() == 5);  // 0b101 = 5

        FieldDef field5{"bits5", 0, 5, FieldType::Unsigned};
        auto val5 = field5.parse(reader);
        REQUIRE(val5.has_value());
        REQUIRE(*val5->get<uint64_t>() == 15);  // 0b01111 = 15
    }

    SECTION("float with offset") {
        // Raw=100, scale=0.5, offset=10 -> value = 100*0.5 + 10 = 60
        std::vector<uint8_t> data = {0x64};  // 100
        BitReader reader(data);
        FieldDef field{"scaled", 0, 8, FieldType::Float, 0.5, 10.0};
        auto val = field.parse(reader);
        REQUIRE(val.has_value());
        REQUIRE_THAT(*val->get<double>(), WithinAbs(60.0, 0.01));
    }
}

// ============================================================================
// Custom Parser Tests
// ============================================================================

TEST_CASE("Custom parser", "[data_item][custom]") {
    SECTION("custom parser is called") {
        bool parser_called = false;

        ItemParser custom_parser = [&parser_called](
            BitReader& reader,
            const DataItemDef& def,
            ParseContext& ctx) -> Result<ParsedDataItem> {
            parser_called = true;
            ParsedDataItem item;
            item.number = def.number;
            item.name = def.name;
            item.raw_data = {reader.readU8().value_or(0)};
            return item;
        };

        std::vector<uint8_t> data = {0x42};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(100),
            .frn = frn(10),
            .name = "Custom Item",
            .type = DataItemType::Fixed,
            .fixed_size = 1,
            .custom_parser = custom_parser
        };

        auto result = def.parse(reader, ctx);
        REQUIRE(parser_called);
        REQUIRE(result.has_value());
        REQUIRE(result->raw_data.size() == 1);
        REQUIRE(result->raw_data[0] == 0x42);
    }
}

// ============================================================================
// ParseContext Tests
// ============================================================================

TEST_CASE("ParseContext usage", "[data_item][context]") {
    ParseContext ctx(cat(48));

    SECTION("category access") {
        REQUIRE(ctx.category() == cat(48));
    }

    SECTION("custom data storage") {
        ctx.set<uint64_t>("test_value", 42);
        auto val = ctx.get<uint64_t>("test_value");
        REQUIRE(val.has_value());
        REQUIRE(*val == 42);

        auto missing = ctx.get<uint64_t>("nonexistent");
        REQUIRE_FALSE(missing.has_value());
    }

    SECTION("parsed item storage") {
        ParsedDataItem item;
        item.number = di(10);
        item.name = "Test";
        item.fields[fieldId("SAC")] = FieldValue(static_cast<uint64_t>(25));

        ctx.addParsedItem(di(10), item);

        auto* retrieved = ctx.getItemByNumber(di(10));
        REQUIRE(retrieved != nullptr);
        REQUIRE(retrieved->number == di(10));

        auto sac = ctx.getField<uint64_t>(di(10), "SAC");
        REQUIRE(sac.has_value());
        REQUIRE(*sac == 25);
    }
}

// ============================================================================
// Edge Case Tests for Bug Fixes
// ============================================================================

TEST_CASE("Extended item edge cases", "[data_item][extended][edge_cases]") {
    SECTION("extended item with no terminating octet returns error") {
        // All bytes have FX=1 (bit 0 set), no terminating octet
        std::vector<uint8_t> data = {0x01, 0x01, 0x01};  // All FX=1
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(20),
            .frn = frn(3),
            .name = "Extended Item",
            .type = DataItemType::Extended,
            .fields = ExtendedFields
        };

        // calculateSize should return error for incomplete extended item
        auto size_result = def.calculateSize(reader);
        REQUIRE_FALSE(size_result.has_value());
        REQUIRE(size_result.error().code() == ErrorCode::MalformedFspec);
    }

    SECTION("extended item empty data returns error") {
        std::vector<uint8_t> data = {};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(20),
            .frn = frn(3),
            .name = "Extended Item",
            .type = DataItemType::Extended,
            .fields = ExtendedFields
        };

        auto size_result = def.calculateSize(reader);
        REQUIRE_FALSE(size_result.has_value());
    }
}

TEST_CASE("Repetitive item edge cases", "[data_item][repetitive][edge_cases]") {
    SECTION("repetitive item with zero item size returns error") {
        std::vector<uint8_t> data = {0x02, 0x01, 0x02};
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(250),
            .frn = frn(9),
            .name = "BDS Data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 0,  // Invalid: zero size
            .fields = RepetitiveItemFields
        };

        auto size_result = def.calculateSize(reader);
        REQUIRE_FALSE(size_result.has_value());
        REQUIRE(size_result.error().code() == ErrorCode::InvalidDataItemLength);
    }

    SECTION("repetitive item with overflow count returns error") {
        // Count = 255, item_size = 1000 would overflow
        std::vector<uint8_t> data = {0xFF};  // count = 255
        BitReader reader(data);
        ParseContext ctx(cat(48));

        DataItemDef def{
            .number = di(250),
            .frn = frn(9),
            .name = "BDS Data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 1000,  // 255 * 1000 + 1 > 65536
            .fields = RepetitiveItemFields
        };

        auto size_result = def.calculateSize(reader);
        REQUIRE_FALSE(size_result.has_value());
        REQUIRE(size_result.error().code() == ErrorCode::InvalidDataItemLength);
    }
}

TEST_CASE("Variable item encoding edge cases", "[data_item][variable][edge_cases]") {
    SECTION("variable item with max size (255) encodes correctly") {
        ParsedDataItem item;
        item.number = di(30);
        item.name = "Variable";
        // Use value field (API approach) instead of raw_data
        std::vector<uint8_t> data(255, 0x42);  // 255 bytes of 0x42
        item.value = FieldValue(std::move(data));

        DataItemDef def{
            .number = di(30),
            .frn = frn(4),
            .name = "Variable",
            .type = DataItemType::Variable,
            .fields = {}
        };

        BitWriter writer;
        auto result = def.encode(writer, item);
        REQUIRE(result.has_value());

        auto encoded = writer.finalize();
        REQUIRE(encoded.size() == 256);  // 1 length + 255 data
        REQUIRE(encoded[0] == 255);
    }

    SECTION("variable item exceeding max size (256+) returns error") {
        ParsedDataItem item;
        item.number = di(30);
        item.name = "Variable";
        // Use value field (API approach) instead of raw_data
        std::vector<uint8_t> data(256, 0x42);  // 256 bytes - too large for length byte
        item.value = FieldValue(std::move(data));

        DataItemDef def{
            .number = di(30),
            .frn = frn(4),
            .name = "Variable",
            .type = DataItemType::Variable,
            .fields = {}
        };

        BitWriter writer;
        auto result = def.encode(writer, item);
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::ValueOutOfRange);
    }
}

TEST_CASE("Repetitive item encoding edge cases", "[data_item][repetitive][edge_cases]") {
    SECTION("repetitive item with max count (255) encodes correctly") {
        ParsedDataItem item;
        item.number = di(250);
        item.name = "BDS Data";

        // Use FieldArray with 255 repetitions (API approach)
        FieldArray reps;
        for (size_t i = 0; i < 255; ++i) {
            FieldMap rep;
            rep[fieldId("MBDATA")] = FieldValue(std::vector<uint8_t>{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
            rep[fieldId("BDS1")] = FieldValue(static_cast<uint64_t>(0));
            rep[fieldId("BDS2")] = FieldValue(static_cast<uint64_t>(0));
            reps.push_back(FieldValue(std::move(rep)));
        }
        item.value = FieldValue(std::move(reps));

        DataItemDef def{
            .number = di(250),
            .frn = frn(9),
            .name = "BDS Data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 8,
            .fields = RepetitiveItemFields
        };

        BitWriter writer;
        auto result = def.encode(writer, item);
        REQUIRE(result.has_value());

        auto encoded = writer.finalize();
        REQUIRE(encoded.size() == 2041);  // 1 count + 2040 data
        REQUIRE(encoded[0] == 255);  // count byte
    }

    SECTION("repetitive item exceeding max count (256+) returns error") {
        ParsedDataItem item;
        item.number = di(250);
        item.name = "BDS Data";

        // Use FieldArray with 256 repetitions (API approach) - too many for count byte
        FieldArray reps;
        for (size_t i = 0; i < 256; ++i) {
            FieldMap rep;
            rep[fieldId("MBDATA")] = FieldValue(std::vector<uint8_t>{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
            rep[fieldId("BDS1")] = FieldValue(static_cast<uint64_t>(0));
            rep[fieldId("BDS2")] = FieldValue(static_cast<uint64_t>(0));
            reps.push_back(FieldValue(std::move(rep)));
        }
        item.value = FieldValue(std::move(reps));

        DataItemDef def{
            .number = di(250),
            .frn = frn(9),
            .name = "BDS Data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 8,
            .fields = RepetitiveItemFields
        };

        BitWriter writer;
        auto result = def.encode(writer, item);
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::ValueOutOfRange);
    }

    SECTION("repetitive item with zero item size on encode returns error") {
        ParsedDataItem item;
        item.number = di(250);
        item.name = "BDS Data";

        // Use raw_data to test zero item size error path
        // (Using FieldArray would hit MissingRequiredField first)
        item.raw_data = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};

        DataItemDef def{
            .number = di(250),
            .frn = frn(9),
            .name = "BDS Data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 0,  // Invalid
            .fields = RepetitiveItemFields
        };

        BitWriter writer;
        auto result = def.encode(writer, item);
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::InvalidDataItemLength);
    }
}

// ============================================================================
// Additional API-Based Encoding Tests
// ============================================================================

TEST_CASE("Repetitive item API-based encoding", "[data_item][encode][repetitive]") {
    // Tests encoding using FieldArray API (similar to how MessageBuilder creates items)

    SECTION("encode from FieldArray produces correct bytes") {
        // Build a repetitive item using FieldArray (like MessageBuilder does)
        ParsedDataItem item;
        item.number = di(250);
        item.name = "BDS Data";

        // Create repetitions via FieldArray
        FieldArray reps;

        // Repetition 1
        FieldMap rep1;
        rep1[fieldId("MBDATA")] = FieldValue(std::vector<uint8_t>{0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07});
        rep1[fieldId("BDS1")] = FieldValue(static_cast<uint64_t>(6));
        rep1[fieldId("BDS2")] = FieldValue(static_cast<uint64_t>(0));
        reps.push_back(FieldValue(std::move(rep1)));

        // Repetition 2
        FieldMap rep2;
        rep2[fieldId("MBDATA")] = FieldValue(std::vector<uint8_t>{0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17});
        rep2[fieldId("BDS1")] = FieldValue(static_cast<uint64_t>(5));
        rep2[fieldId("BDS2")] = FieldValue(static_cast<uint64_t>(0));
        reps.push_back(FieldValue(std::move(rep2)));

        item.value = FieldValue(std::move(reps));

        DataItemDef def{
            .number = di(250),
            .frn = frn(9),
            .name = "BDS Data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 8,
            .fields = RepetitiveItemFields
        };

        BitWriter writer;
        auto result = def.encode(writer, item);
        REQUIRE(result.has_value());

        auto encoded = writer.finalize();

        // Expected: REP count (1 byte) + 2 * 8 bytes = 17 bytes
        REQUIRE(encoded.size() == 17);
        REQUIRE(encoded[0] == 0x02);  // 2 repetitions
    }

    SECTION("encode from fields _repetitions key produces correct bytes") {
        // MessageBuilder stores repetitions in fields["_repetitions"]
        ParsedDataItem item;
        item.number = di(250);
        item.name = "BDS Data";

        FieldArray reps;

        // Repetition 1
        FieldMap rep1;
        rep1[fieldId("MBDATA")] = FieldValue(std::vector<uint8_t>{0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07});
        rep1[fieldId("BDS1")] = FieldValue(static_cast<uint64_t>(6));
        rep1[fieldId("BDS2")] = FieldValue(static_cast<uint64_t>(0));
        reps.push_back(FieldValue(std::move(rep1)));

        // Repetition 2
        FieldMap rep2;
        rep2[fieldId("MBDATA")] = FieldValue(std::vector<uint8_t>{0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17});
        rep2[fieldId("BDS1")] = FieldValue(static_cast<uint64_t>(5));
        rep2[fieldId("BDS2")] = FieldValue(static_cast<uint64_t>(0));
        reps.push_back(FieldValue(std::move(rep2)));

        // Store in fields["_repetitions"] like MessageBuilder does
        item.fields[fieldId("_repetitions")] = FieldValue(std::move(reps));

        DataItemDef def{
            .number = di(250),
            .frn = frn(9),
            .name = "BDS Data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 8,
            .fields = RepetitiveItemFields
        };

        BitWriter writer;
        auto result = def.encode(writer, item);
        REQUIRE(result.has_value());

        auto encoded = writer.finalize();

        // Encoder should add REP counter: 1 (count) + 16 (data) = 17 bytes
        REQUIRE(encoded.size() == 17);
        REQUIRE(encoded[0] == 0x02);  // 2 repetitions
        REQUIRE(encoded[1] == 0x01);  // First byte of first repetition
    }

    SECTION("roundtrip via decode then encode preserves data") {
        // Original encoded data (includes REP counter)
        std::vector<uint8_t> original = {
            0x02,  // REP count = 2
            0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x60,
            0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x50
        };

        DataItemDef def{
            .number = di(250),
            .frn = frn(9),
            .name = "BDS Data",
            .type = DataItemType::Repetitive,
            .repetitive_item_size = 8,
            .fields = RepetitiveItemFields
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

        // Verify roundtrip
        auto encoded = writer.finalize();
        REQUIRE(encoded == original);
    }
}
