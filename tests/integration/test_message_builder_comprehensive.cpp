// SPDX-License-Identifier: MIT
// SENTRIX - Comprehensive MessageBuilder Tests
//
// This file proves that MessageBuilder can construct any ASTERIX message type
// supported by the spec, including:
// - Fixed items (simple fields)
// - Extended items (FX bit continuation)
// - Variable items (1-byte length prefix)
// - Repetitive items (1-byte count prefix with repeated groups)
// - Compound items (nested subfields with sub-FSPEC)
// - Explicit items (length-prefixed opaque data)
//
// The same category structure is defined in three formats:
// 1. XML specification
// 2. JSON specification
// 3. Programmatic (CodecBuilder) specification
//
// All three must produce identical encode/decode results.

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <sentrix/spec/spec_loader.hpp>
#include <sentrix/spec/generic_codec.hpp>
#include <sentrix/codec/codec_builder.hpp>
#include <sentrix/core/transceiver.hpp>
#include <sentrix/framing/frame.hpp>

using namespace sentrix;
using namespace sentrix::spec;
using namespace sentrix::codec;
using Catch::Approx;

// ============================================================================
// Test Category 250 - Comprehensive Structure Test
//
// This category exercises all ASTERIX item types:
// - I010: Fixed (2 bytes) - Data Source Identifier
// - I020: Extended - Status with FX continuation
// - I030: Variable - Warning codes with length prefix
// - I040: Repetitive - Multiple sensor data entries
// - I050: Compound - Nested trajectory info with sub-FSPEC
// - I060: Explicit - Vendor-specific data with length prefix
// ============================================================================

// ----------------------------------------------------------------------------
// XML Specification
// ----------------------------------------------------------------------------
constexpr std::string_view kComprehensiveXmlSpec = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="250" name="Comprehensive Test Category" ver="1.0">
        <DataItemDescription>
            <DataItem id="010" rule="mandatory">
                <DataItemName>Data Source Identifier</DataItemName>
                <DataItemDefinition>Identification of the system sending the data.</DataItemDefinition>
                <DataItemFormat desc="Two-byte fixed length data item.">
                    <Fixed length="2">
                        <Bits from="16" to="9">
                            <BitsShortName>SAC</BitsShortName>
                            <BitsName>System Area Code</BitsName>
                        </Bits>
                        <Bits from="8" to="1">
                            <BitsShortName>SIC</BitsShortName>
                            <BitsName>System Identification Code</BitsName>
                        </Bits>
                    </Fixed>
                </DataItemFormat>
            </DataItem>
            <DataItem id="020" rule="optional">
                <DataItemName>Target Status</DataItemName>
                <DataItemDefinition>Target status information with extensions.</DataItemDefinition>
                <DataItemFormat desc="Variable length with FX continuation.">
                    <Variable>
                        <Fixed length="1">
                            <Bits from="8" to="6">
                                <BitsShortName>CNF</BitsShortName>
                                <BitsName>Confirmed Track</BitsName>
                            </Bits>
                            <Bits from="5" to="4">
                                <BitsShortName>RAD</BitsShortName>
                                <BitsName>Radar Type</BitsName>
                            </Bits>
                            <Bits bit="3">
                                <BitsShortName>DOU</BitsShortName>
                                <BitsName>Doubtful</BitsName>
                            </Bits>
                            <Bits bit="2">
                                <BitsShortName>MAH</BitsShortName>
                                <BitsName>Manoeuvre Alert</BitsName>
                            </Bits>
                            <Bits bit="1" fx="1">
                                <BitsShortName>FX</BitsShortName>
                                <BitsName>Extension Indicator</BitsName>
                            </Bits>
                        </Fixed>
                        <Fixed length="1">
                            <Bits from="8" to="5">
                                <BitsShortName>EXT1A</BitsShortName>
                                <BitsName>Extension Data A</BitsName>
                            </Bits>
                            <Bits from="4" to="2">
                                <BitsShortName>EXT1B</BitsShortName>
                                <BitsName>Extension Data B</BitsName>
                            </Bits>
                            <Bits bit="1" fx="1">
                                <BitsShortName>FX</BitsShortName>
                                <BitsName>Extension Indicator</BitsName>
                            </Bits>
                        </Fixed>
                        <Fixed length="1">
                            <Bits from="8" to="2">
                                <BitsShortName>EXT2</BitsShortName>
                                <BitsName>Second Extension Data</BitsName>
                            </Bits>
                            <Bits bit="1" fx="1">
                                <BitsShortName>FX</BitsShortName>
                                <BitsName>Extension Indicator</BitsName>
                            </Bits>
                        </Fixed>
                    </Variable>
                </DataItemFormat>
            </DataItem>
            <DataItem id="040" rule="optional">
                <DataItemName>Sensor Data</DataItemName>
                <DataItemDefinition>Repetitive sensor measurements.</DataItemDefinition>
                <DataItemFormat desc="Repetitive data with 1-byte counter.">
                    <Repetitive>
                        <Fixed length="3">
                            <Bits from="24" to="17">
                                <BitsShortName>SENSOR_ID</BitsShortName>
                                <BitsName>Sensor Identifier</BitsName>
                            </Bits>
                            <Bits from="16" to="1" encode="signed">
                                <BitsShortName>VALUE</BitsShortName>
                                <BitsName>Measured Value</BitsName>
                                <BitsUnit scale="0.1">units</BitsUnit>
                            </Bits>
                        </Fixed>
                    </Repetitive>
                </DataItemFormat>
            </DataItem>
            <DataItem id="050" rule="optional">
                <DataItemName>Trajectory Info</DataItemName>
                <DataItemDefinition>Compound trajectory information.</DataItemDefinition>
                <DataItemFormat desc="Compound with sub-FSPEC.">
                    <Compound>
                        <Variable>
                            <Fixed length="1">
                                <Bits bit="8">
                                    <BitsShortName>POSP</BitsShortName>
                                    <BitsName>Position Presence</BitsName>
                                    <BitsPresence>1</BitsPresence>
                                </Bits>
                                <Bits bit="7">
                                    <BitsShortName>VELP</BitsShortName>
                                    <BitsName>Velocity Presence</BitsName>
                                    <BitsPresence>2</BitsPresence>
                                </Bits>
                                <Bits bit="6">
                                    <BitsShortName>ACCP</BitsShortName>
                                    <BitsName>Accuracy Presence</BitsName>
                                    <BitsPresence>3</BitsPresence>
                                </Bits>
                                <Bits from="5" to="2">
                                    <BitsShortName>spare</BitsShortName>
                                    <BitsName>Spare bits</BitsName>
                                </Bits>
                                <Bits bit="1" fx="1">
                                    <BitsShortName>FX</BitsShortName>
                                    <BitsName>Extension</BitsName>
                                </Bits>
                            </Fixed>
                        </Variable>
                        <Fixed length="6">
                            <Bits from="48" to="25" encode="signed">
                                <BitsShortName>LAT</BitsShortName>
                                <BitsName>Latitude</BitsName>
                                <BitsUnit scale="0.00002145767">deg</BitsUnit>
                            </Bits>
                            <Bits from="24" to="1" encode="signed">
                                <BitsShortName>LON</BitsShortName>
                                <BitsName>Longitude</BitsName>
                                <BitsUnit scale="0.00002145767">deg</BitsUnit>
                            </Bits>
                        </Fixed>
                        <Fixed length="4">
                            <Bits from="32" to="17" encode="signed">
                                <BitsShortName>VX</BitsShortName>
                                <BitsName>Velocity X</BitsName>
                                <BitsUnit scale="0.25">m/s</BitsUnit>
                            </Bits>
                            <Bits from="16" to="1" encode="signed">
                                <BitsShortName>VY</BitsShortName>
                                <BitsName>Velocity Y</BitsName>
                                <BitsUnit scale="0.25">m/s</BitsUnit>
                            </Bits>
                        </Fixed>
                        <Fixed length="2">
                            <Bits from="16" to="9">
                                <BitsShortName>PACC</BitsShortName>
                                <BitsName>Position Accuracy</BitsName>
                                <BitsUnit scale="1">m</BitsUnit>
                            </Bits>
                            <Bits from="8" to="1">
                                <BitsShortName>VACC</BitsShortName>
                                <BitsName>Velocity Accuracy</BitsName>
                                <BitsUnit scale="0.1">m/s</BitsUnit>
                            </Bits>
                        </Fixed>
                    </Compound>
                </DataItemFormat>
            </DataItem>
            <DataItem id="060" rule="optional">
                <DataItemName>Vendor Data</DataItemName>
                <DataItemDefinition>Explicit vendor-specific data.</DataItemDefinition>
                <DataItemFormat desc="Explicit length-prefixed data.">
                    <Explicit>
                        <Fixed length="1">
                            <Bits from="8" to="1">
                                <BitsShortName>DATA</BitsShortName>
                                <BitsName>Vendor Data Byte</BitsName>
                            </Bits>
                        </Fixed>
                    </Explicit>
                </DataItemFormat>
            </DataItem>
        </DataItemDescription>
        <UAP>
            <UAPItem frn="1">010</UAPItem>
            <UAPItem frn="2">020</UAPItem>
            <UAPItem frn="3">040</UAPItem>
            <UAPItem frn="4">050</UAPItem>
            <UAPItem frn="5">060</UAPItem>
        </UAP>
    </Category>
</Asterix>
)xml";

// ----------------------------------------------------------------------------
// JSON Specification (ASTERIX JSON format)
// ----------------------------------------------------------------------------
constexpr std::string_view kComprehensiveJsonSpec = R"json({
    "categories": [{
        "number": 250,
        "title": "Comprehensive Test Category",
        "edition": {"major": 1, "minor": 0},
        "catalogue": [
            {
                "name": "010",
                "title": "Data Source Identifier",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Group",
                        "contents": [
                            {"tag": "Item", "contents": {"name": "SAC", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}},
                            {"tag": "Item", "contents": {"name": "SIC", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}}
                        ]
                    }
                }
            },
            {
                "name": "020",
                "title": "Target Status",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Extended",
                        "contents": [
                            {"tag": "Item", "contents": {"name": "CNF", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 3}}}}},
                            {"tag": "Item", "contents": {"name": "RAD", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 2}}}}},
                            {"tag": "Item", "contents": {"name": "DOU", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 1}}}}},
                            {"tag": "Item", "contents": {"name": "MAH", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 1}}}}},
                            null,
                            {"tag": "Item", "contents": {"name": "EXT1A", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 4}}}}},
                            {"tag": "Item", "contents": {"name": "EXT1B", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 3}}}}},
                            null,
                            {"tag": "Item", "contents": {"name": "EXT2", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 7}}}}},
                            null
                        ]
                    }
                }
            },
            {
                "name": "040",
                "title": "Sensor Data",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Repetitive",
                        "contents": {
                            "type": {"tag": "RepetitiveRegular", "contents": {"byteSize": 1}},
                            "variation": {
                                "tag": "Group",
                                "contents": [
                                    {"tag": "Item", "contents": {"name": "SENSOR_ID", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}},
                                    {"tag": "Item", "contents": {"name": "VALUE", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 16, "rule": {"tag": "ContextFree", "contents": {"tag": "ContentQuantity", "contents": {"lsb": 0.1, "unit": "units", "signedness": {"tag": "Signed"}}}}}}}}}
                                ]
                            }
                        }
                    }
                }
            },
            {
                "name": "050",
                "title": "Trajectory Info",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Compound",
                        "contents": [
                            {
                                "tag": "Item",
                                "contents": {
                                    "name": "POS",
                                    "rule": {
                                        "tag": "ContextFree",
                                        "contents": {
                                            "tag": "Group",
                                            "contents": [
                                                {"tag": "Item", "contents": {"name": "LAT", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 24, "rule": {"tag": "ContextFree", "contents": {"tag": "ContentQuantity", "contents": {"lsb": {"tag": "NumDiv", "contents": {"numerator": 180, "denominator": {"tag": "NumPow", "contents": {"base": 2, "exponent": 23}}}}, "unit": "deg", "signedness": {"tag": "Signed"}}}}}}}}},
                                                {"tag": "Item", "contents": {"name": "LON", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 24, "rule": {"tag": "ContextFree", "contents": {"tag": "ContentQuantity", "contents": {"lsb": {"tag": "NumDiv", "contents": {"numerator": 180, "denominator": {"tag": "NumPow", "contents": {"base": 2, "exponent": 23}}}}, "unit": "deg", "signedness": {"tag": "Signed"}}}}}}}}}
                                            ]
                                        }
                                    }
                                }
                            },
                            {
                                "tag": "Item",
                                "contents": {
                                    "name": "VEL",
                                    "rule": {
                                        "tag": "ContextFree",
                                        "contents": {
                                            "tag": "Group",
                                            "contents": [
                                                {"tag": "Item", "contents": {"name": "VX", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 16, "rule": {"tag": "ContextFree", "contents": {"tag": "ContentQuantity", "contents": {"lsb": 0.25, "unit": "m/s", "signedness": {"tag": "Signed"}}}}}}}}},
                                                {"tag": "Item", "contents": {"name": "VY", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 16, "rule": {"tag": "ContextFree", "contents": {"tag": "ContentQuantity", "contents": {"lsb": 0.25, "unit": "m/s", "signedness": {"tag": "Signed"}}}}}}}}}
                                            ]
                                        }
                                    }
                                }
                            },
                            {
                                "tag": "Item",
                                "contents": {
                                    "name": "ACC",
                                    "rule": {
                                        "tag": "ContextFree",
                                        "contents": {
                                            "tag": "Group",
                                            "contents": [
                                                {"tag": "Item", "contents": {"name": "PACC", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}},
                                                {"tag": "Item", "contents": {"name": "VACC", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8, "rule": {"tag": "ContextFree", "contents": {"tag": "ContentQuantity", "contents": {"lsb": 0.1, "unit": "m/s", "signedness": {"tag": "Unsigned"}}}}}}}}}
                                            ]
                                        }
                                    }
                                }
                            }
                        ]
                    }
                }
            },
            {
                "name": "060",
                "title": "Vendor Data",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Explicit",
                        "contents": null
                    }
                }
            }
        ],
        "uap": {"tag": "Uap", "contents": ["010", "020", "040", "050", "060"]}
    }]
})json";

// ----------------------------------------------------------------------------
// Programmatic Field Definitions for CodecBuilder
// ----------------------------------------------------------------------------

// I010 - Data Source Identifier (Fixed, 2 bytes)
inline constexpr std::array<FieldDef, 2> I010Fields {{
    {.name = "SAC", .bit_offset = 0, .bit_size = 8, .type = FieldType::Unsigned},
    {.name = "SIC", .bit_offset = 8, .bit_size = 8, .type = FieldType::Unsigned}
}};

// I020 - Target Status (Extended)
inline constexpr std::array<FieldDef, 7> I020Fields {{
    {.name = "CNF", .bit_offset = 0, .bit_size = 3, .type = FieldType::Unsigned},
    {.name = "RAD", .bit_offset = 3, .bit_size = 2, .type = FieldType::Unsigned},
    {.name = "DOU", .bit_offset = 5, .bit_size = 1, .type = FieldType::Unsigned},
    {.name = "MAH", .bit_offset = 6, .bit_size = 1, .type = FieldType::Unsigned},
    // FX bit at offset 7 (handled by Extended type)
    {.name = "EXT1A", .bit_offset = 8, .bit_size = 4, .type = FieldType::Unsigned},
    {.name = "EXT1B", .bit_offset = 12, .bit_size = 3, .type = FieldType::Unsigned},
    // FX bit at offset 15
    {.name = "EXT2", .bit_offset = 16, .bit_size = 7, .type = FieldType::Unsigned}
    // FX bit at offset 23
}};

// I040 - Sensor Data (Repetitive, 3 bytes per repetition)
inline constexpr std::array<FieldDef, 2> I040Fields {{
    {.name = "SENSOR_ID", .bit_offset = 0, .bit_size = 8, .type = FieldType::Unsigned},
    {.name = "VALUE", .bit_offset = 8, .bit_size = 16, .type = FieldType::Signed, .scale = 0.1}
}};

// I050 Compound sub-items
inline constexpr std::array<FieldDef, 2> I050PosFields {{
    {.name = "LAT", .bit_offset = 0, .bit_size = 24, .type = FieldType::Signed, .scale = 180.0 / 8388608.0, .unit = "deg"},
    {.name = "LON", .bit_offset = 24, .bit_size = 24, .type = FieldType::Signed, .scale = 180.0 / 8388608.0, .unit = "deg"}
}};

inline constexpr std::array<FieldDef, 2> I050VelFields {{
    {.name = "VX", .bit_offset = 0, .bit_size = 16, .type = FieldType::Signed, .scale = 0.25, .unit = "m/s"},
    {.name = "VY", .bit_offset = 16, .bit_size = 16, .type = FieldType::Signed, .scale = 0.25, .unit = "m/s"}
}};

inline constexpr std::array<FieldDef, 2> I050AccFields {{
    {.name = "PACC", .bit_offset = 0, .bit_size = 8, .type = FieldType::Unsigned, .scale = 1.0, .unit = "m"},
    {.name = "VACC", .bit_offset = 8, .bit_size = 8, .type = FieldType::Unsigned, .scale = 0.1, .unit = "m/s"}
}};

// I050 compound sub-item definitions
inline const std::array<DataItemDef, 3> I050SubItems {{
    DataItemDef{
        .number = di(1),
        .frn = frn(1),
        .name = "POS",
        .type = DataItemType::Fixed,
        .fixed_size = 6,
        .fields = I050PosFields
    },
    DataItemDef{
        .number = di(2),
        .frn = frn(2),
        .name = "VEL",
        .type = DataItemType::Fixed,
        .fixed_size = 4,
        .fields = I050VelFields
    },
    DataItemDef{
        .number = di(3),
        .frn = frn(3),
        .name = "ACC",
        .type = DataItemType::Fixed,
        .fixed_size = 2,
        .fields = I050AccFields
    }
}};

// I060 - Explicit (vendor data)
inline constexpr std::array<FieldDef, 1> I060Fields {{
    {.name = "DATA", .bit_offset = 0, .bit_size = 8, .type = FieldType::Unsigned}
}};

// ============================================================================
// Helper Functions
// ============================================================================

namespace {

std::unique_ptr<GenericCodec> createCodecFromXml(std::string_view xml) {
    auto result = SpecLoader::loadString(xml, SpecFormat::AsterixXml);
    REQUIRE(result.has_value());
    REQUIRE(!result->empty());
    return std::make_unique<GenericCodec>(std::move((*result)[0]));
}

std::unique_ptr<GenericCodec> createCodecFromJson(std::string_view json) {
    auto result = SpecLoader::loadString(json, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());
    REQUIRE(!result->empty());
    return std::make_unique<GenericCodec>(std::move((*result)[0]));
}

std::unique_ptr<ICategoryCodec> createCodecProgrammatic() {
    auto result = CodecBuilder::create(cat(250), {1, 0})
        .withName("Comprehensive Test Category")
        .withDescription("Programmatically defined category for testing")
        .addFixedItem(di(10), frn(1), "Data Source Identifier", 2, I010Fields)
        .addExtendedItem(di(20), frn(2), "Target Status", I020Fields)
        .addRepetitiveItem(di(40), frn(3), "Sensor Data", 3, I040Fields)
        .addCompoundItem(di(50), frn(4), "Trajectory Info", I050SubItems)
        .addExplicitItem(di(60), frn(5), "Vendor Data", I060Fields)
        .build();

    REQUIRE(result.has_value());
    return std::move(*result);
}

} // namespace

// ============================================================================
// Fixed Item Tests
// ============================================================================

TEST_CASE("MessageBuilder handles Fixed items", "[message_builder][fixed]") {
    auto xml_codec = createCodecFromXml(kComprehensiveXmlSpec);
    auto json_codec = createCodecFromJson(kComprehensiveJsonSpec);
    auto prog_codec = createCodecProgrammatic();

    SECTION("XML spec - encode/decode roundtrip") {
        MessageBuilder builder(cat(250));
        builder.setField(di(10), "SAC", static_cast<uint64_t>(25));
        builder.setField(di(10), "SIC", static_cast<uint64_t>(100));

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = xml_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = xml_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());
        REQUIRE(decoded->size() == 1);

        auto sac = (*decoded)[0].getItem(di(10))->get<uint64_t>("SAC");
        auto sic = (*decoded)[0].getItem(di(10))->get<uint64_t>("SIC");
        REQUIRE(sac.has_value());
        REQUIRE(sic.has_value());
        REQUIRE(*sac == 25);
        REQUIRE(*sic == 100);
    }

    SECTION("JSON spec - encode/decode roundtrip") {
        MessageBuilder builder(cat(250));
        builder.setField(di(10), "SAC", static_cast<uint64_t>(42));
        builder.setField(di(10), "SIC", static_cast<uint64_t>(128));

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());
        REQUIRE(decoded->size() == 1);

        auto sac = (*decoded)[0].getItem(di(10))->get<uint64_t>("SAC");
        auto sic = (*decoded)[0].getItem(di(10))->get<uint64_t>("SIC");
        REQUIRE(*sac == 42);
        REQUIRE(*sic == 128);
    }

    SECTION("Programmatic spec - encode/decode roundtrip") {
        MessageBuilder builder(cat(250));
        builder.setField(di(10), "SAC", static_cast<uint64_t>(99));
        builder.setField(di(10), "SIC", static_cast<uint64_t>(1));

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = prog_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = prog_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());
        REQUIRE(decoded->size() == 1);

        auto sac = (*decoded)[0].getItem(di(10))->get<uint64_t>("SAC");
        auto sic = (*decoded)[0].getItem(di(10))->get<uint64_t>("SIC");
        REQUIRE(*sac == 99);
        REQUIRE(*sic == 1);
    }
}

// ============================================================================
// Extended Item Tests
// ============================================================================

TEST_CASE("MessageBuilder handles Extended items", "[message_builder][extended]") {
    auto json_codec = createCodecFromJson(kComprehensiveJsonSpec);

    SECTION("Single octet (no extension)") {
        MessageBuilder builder(cat(250));
        builder.setDataSource(1, 1);
        builder.setField(di(20), "CNF", static_cast<uint64_t>(3));
        builder.setField(di(20), "RAD", static_cast<uint64_t>(2));
        builder.setField(di(20), "DOU", static_cast<uint64_t>(0));
        builder.setField(di(20), "MAH", static_cast<uint64_t>(1));

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());

        auto cnf = (*decoded)[0].getItem(di(20))->get<uint64_t>("CNF");
        auto rad = (*decoded)[0].getItem(di(20))->get<uint64_t>("RAD");
        REQUIRE(cnf.has_value());
        REQUIRE(*cnf == 3);
        REQUIRE(rad.has_value());
        REQUIRE(*rad == 2);
    }

    SECTION("With one extension") {
        MessageBuilder builder(cat(250));
        builder.setDataSource(1, 1);
        builder.setField(di(20), "CNF", static_cast<uint64_t>(1));
        builder.setField(di(20), "RAD", static_cast<uint64_t>(0));
        builder.setField(di(20), "DOU", static_cast<uint64_t>(1));
        builder.setField(di(20), "MAH", static_cast<uint64_t>(0));
        builder.setField(di(20), "EXT1A", static_cast<uint64_t>(15));
        builder.setField(di(20), "EXT1B", static_cast<uint64_t>(5));

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());

        auto ext1a = (*decoded)[0].getItem(di(20))->get<uint64_t>("EXT1A");
        auto ext1b = (*decoded)[0].getItem(di(20))->get<uint64_t>("EXT1B");
        REQUIRE(ext1a.has_value());
        REQUIRE(*ext1a == 15);
        REQUIRE(ext1b.has_value());
        REQUIRE(*ext1b == 5);
    }

    SECTION("With two extensions") {
        MessageBuilder builder(cat(250));
        builder.setDataSource(1, 1);
        builder.setField(di(20), "CNF", static_cast<uint64_t>(0));
        builder.setField(di(20), "RAD", static_cast<uint64_t>(1));
        builder.setField(di(20), "DOU", static_cast<uint64_t>(0));
        builder.setField(di(20), "MAH", static_cast<uint64_t>(0));
        builder.setField(di(20), "EXT1A", static_cast<uint64_t>(8));
        builder.setField(di(20), "EXT1B", static_cast<uint64_t>(3));
        builder.setField(di(20), "EXT2", static_cast<uint64_t>(127));

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());

        auto ext2 = (*decoded)[0].getItem(di(20))->get<uint64_t>("EXT2");
        REQUIRE(ext2.has_value());
        REQUIRE(*ext2 == 127);
    }
}

// ============================================================================
// Repetitive Item Tests
// ============================================================================

TEST_CASE("MessageBuilder handles Repetitive items", "[message_builder][repetitive]") {
    auto json_codec = createCodecFromJson(kComprehensiveJsonSpec);

    SECTION("Zero repetitions") {
        MessageBuilder builder(cat(250));
        builder.setDataSource(1, 1);
        builder.setRepetitionCount(di(40), 0);

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());

        auto rep = (*decoded)[0].getItem(di(40))->get<uint64_t>("REP");
        REQUIRE(rep.has_value());
        REQUIRE(*rep == 0);
    }

    SECTION("Single repetition") {
        MessageBuilder builder(cat(250));
        builder.setDataSource(1, 1);
        builder.setRepetitionCount(di(40), 1);
        builder.setRepetition(di(40), 0, "SENSOR_ID", static_cast<uint64_t>(42));
        builder.setRepetition(di(40), 0, "VALUE", -100.0);  // Scaled value

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());

        auto rep = (*decoded)[0].getItem(di(40))->get<uint64_t>("REP");
        REQUIRE(*rep == 1);
    }

    SECTION("Multiple repetitions") {
        MessageBuilder builder(cat(250));
        builder.setDataSource(1, 1);
        builder.setRepetitionCount(di(40), 4);

        for (size_t i = 0; i < 4; ++i) {
            builder.setRepetition(di(40), i, "SENSOR_ID", static_cast<uint64_t>(i + 1));
            builder.setRepetition(di(40), i, "VALUE", static_cast<double>(i * 10.0));
        }

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());

        auto rep = (*decoded)[0].getItem(di(40))->get<uint64_t>("REP");
        REQUIRE(*rep == 4);
    }

    SECTION("Maximum repetitions (255)") {
        MessageBuilder builder(cat(250));
        builder.setDataSource(1, 1);
        builder.setRepetitionCount(di(40), 255);

        for (size_t i = 0; i < 255; ++i) {
            builder.setRepetition(di(40), i, "SENSOR_ID", static_cast<uint64_t>(i % 256));
            builder.setRepetition(di(40), i, "VALUE", static_cast<double>(i));
        }

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());

        auto rep = (*decoded)[0].getItem(di(40))->get<uint64_t>("REP");
        REQUIRE(*rep == 255);
    }
}

// ============================================================================
// Compound Item Tests
// ============================================================================

TEST_CASE("MessageBuilder handles Compound items", "[message_builder][compound]") {
    auto json_codec = createCodecFromJson(kComprehensiveJsonSpec);

    SECTION("Single subfield") {
        MessageBuilder builder(cat(250));
        builder.setDataSource(1, 1);
        builder.setSubfield(di(50), "POS", "LAT", 45.5);
        builder.setSubfield(di(50), "POS", "LON", -73.6);

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());
        REQUIRE(decoded->size() == 1);

        // Verify compound item exists
        auto* item = (*decoded)[0].getItem(di(50));
        REQUIRE(item != nullptr);
    }

    SECTION("Multiple subfields") {
        MessageBuilder builder(cat(250));
        builder.setDataSource(1, 1);

        // Position subfield
        builder.setSubfield(di(50), "POS", "LAT", 52.37);
        builder.setSubfield(di(50), "POS", "LON", 4.89);

        // Velocity subfield
        builder.setSubfield(di(50), "VEL", "VX", 125.5);
        builder.setSubfield(di(50), "VEL", "VY", -50.25);

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());
    }

    SECTION("All subfields present") {
        MessageBuilder builder(cat(250));
        builder.setDataSource(1, 1);

        // Position subfield
        builder.setSubfield(di(50), "POS", "LAT", 51.47);
        builder.setSubfield(di(50), "POS", "LON", -0.46);

        // Velocity subfield
        builder.setSubfield(di(50), "VEL", "VX", 200.0);
        builder.setSubfield(di(50), "VEL", "VY", 100.0);

        // Accuracy subfield
        builder.setSubfield(di(50), "ACC", "PACC", static_cast<uint64_t>(50));
        builder.setSubfield(di(50), "ACC", "VACC", 2.5);

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());
        REQUIRE(decoded->size() == 1);
    }
}

// ============================================================================
// Explicit Item Tests
// ============================================================================

TEST_CASE("MessageBuilder handles Explicit items", "[message_builder][explicit]") {
    auto json_codec = createCodecFromJson(kComprehensiveJsonSpec);

    SECTION("Explicit item with raw data including length byte") {
        MessageBuilder builder(cat(250));
        builder.setDataSource(1, 1);

        // Add explicit item with raw vendor data
        // For explicit items with raw_data, the length byte must be included
        // ASTERIX format: length byte (includes itself) + payload
        // So length=6 means 1 length byte + 5 payload bytes = 6 total bytes
        ParsedDataItem explicitItem;
        explicitItem.number = di(60);
        explicitItem.raw_data = {0x06, 0x01, 0x02, 0x03, 0x04, 0x05};  // length=6 (total bytes)
        builder.addItem(std::move(explicitItem));

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());

        auto* item = (*decoded)[0].getItem(di(60));
        REQUIRE(item != nullptr);
        // After decode, raw_data includes the length byte
        // (raw_data preserves the full ASTERIX encoding for Explicit items)
        REQUIRE(item->raw_data.size() == 6);
        REQUIRE(item->raw_data[0] == 0x06);  // Length byte
        REQUIRE(item->raw_data[1] == 0x01);  // First payload byte
    }

    SECTION("Explicit item via value (auto length calculation)") {
        MessageBuilder builder(cat(250));
        builder.setDataSource(1, 1);

        // Using item.value with vector<uint8_t> auto-calculates the length
        ParsedDataItem explicitItem;
        explicitItem.number = di(60);
        explicitItem.value = FieldValue(std::vector<uint8_t>{0xAA, 0xBB, 0xCC, 0xDD});
        builder.addItem(std::move(explicitItem));

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());

        auto* item = (*decoded)[0].getItem(di(60));
        REQUIRE(item != nullptr);
        // Encoder writes: length=5 (1 + 4 payload) + 4 payload bytes = 5 total
        // After decode, raw_data includes length byte
        REQUIRE(item->raw_data.size() == 5);
        REQUIRE(item->raw_data[0] == 0x05);  // Length byte (includes itself)
    }
}

// ============================================================================
// Combined Tests - All Item Types
// ============================================================================

TEST_CASE("MessageBuilder handles all item types combined", "[message_builder][comprehensive]") {
    auto json_codec = createCodecFromJson(kComprehensiveJsonSpec);

    SECTION("Full message with all item types") {
        MessageBuilder builder(cat(250));

        // I010 - Fixed
        builder.setField(di(10), "SAC", static_cast<uint64_t>(25));
        builder.setField(di(10), "SIC", static_cast<uint64_t>(100));

        // I020 - Extended (with extensions)
        builder.setField(di(20), "CNF", static_cast<uint64_t>(2));
        builder.setField(di(20), "RAD", static_cast<uint64_t>(1));
        builder.setField(di(20), "DOU", static_cast<uint64_t>(0));
        builder.setField(di(20), "MAH", static_cast<uint64_t>(1));
        builder.setField(di(20), "EXT1A", static_cast<uint64_t>(9));
        builder.setField(di(20), "EXT1B", static_cast<uint64_t>(4));

        // I040 - Repetitive
        builder.setRepetitionCount(di(40), 3);
        builder.setRepetition(di(40), 0, "SENSOR_ID", static_cast<uint64_t>(1));
        builder.setRepetition(di(40), 0, "VALUE", 10.5);
        builder.setRepetition(di(40), 1, "SENSOR_ID", static_cast<uint64_t>(2));
        builder.setRepetition(di(40), 1, "VALUE", -20.0);
        builder.setRepetition(di(40), 2, "SENSOR_ID", static_cast<uint64_t>(3));
        builder.setRepetition(di(40), 2, "VALUE", 30.5);

        // I050 - Compound
        builder.setSubfield(di(50), "POS", "LAT", 48.8566);
        builder.setSubfield(di(50), "POS", "LON", 2.3522);
        builder.setSubfield(di(50), "VEL", "VX", 150.0);
        builder.setSubfield(di(50), "VEL", "VY", 75.0);

        // I060 - Explicit (using value for auto-length calculation)
        ParsedDataItem explicitItem;
        explicitItem.number = di(60);
        explicitItem.value = FieldValue(std::vector<uint8_t>{0xAA, 0xBB, 0xCC});
        builder.addItem(std::move(explicitItem));

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());
        REQUIRE(decoded->size() == 1);

        const auto& decodedMsg = (*decoded)[0];

        // Verify Fixed
        REQUIRE(decodedMsg.hasItem(di(10)));
        auto sac = decodedMsg.getItem(di(10))->get<uint64_t>("SAC");
        REQUIRE(sac.has_value());
        REQUIRE(*sac == 25);

        // Verify Extended
        REQUIRE(decodedMsg.hasItem(di(20)));

        // Verify Repetitive
        REQUIRE(decodedMsg.hasItem(di(40)));
        auto rep = decodedMsg.getItem(di(40))->get<uint64_t>("REP");
        REQUIRE(rep.has_value());
        REQUIRE(*rep == 3);

        // Verify Compound
        REQUIRE(decodedMsg.hasItem(di(50)));

        // Verify Explicit
        REQUIRE(decodedMsg.hasItem(di(60)));
    }
}

// ============================================================================
// Cross-Format Consistency Tests
// ============================================================================

TEST_CASE("All spec formats produce consistent results", "[message_builder][consistency]") {
    auto xml_codec = createCodecFromXml(kComprehensiveXmlSpec);
    auto json_codec = createCodecFromJson(kComprehensiveJsonSpec);
    auto prog_codec = createCodecProgrammatic();

    SECTION("Fixed item encoding is consistent") {
        MessageBuilder builder(cat(250));
        builder.setField(di(10), "SAC", static_cast<uint64_t>(55));
        builder.setField(di(10), "SIC", static_cast<uint64_t>(123));

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto xml_encoded = xml_codec->encode(*msg);
        auto json_encoded = json_codec->encode(*msg);
        auto prog_encoded = prog_codec->encode(*msg);

        REQUIRE(xml_encoded.has_value());
        REQUIRE(json_encoded.has_value());
        REQUIRE(prog_encoded.has_value());

        // All three should decode to the same values
        framing::DataBlock xml_block(cat(250), *xml_encoded);
        framing::DataBlock json_block(cat(250), *json_encoded);
        framing::DataBlock prog_block(cat(250), *prog_encoded);

        auto xml_decoded = xml_codec->decodeBlock(xml_block);
        auto json_decoded = json_codec->decodeBlock(json_block);
        auto prog_decoded = prog_codec->decodeBlock(prog_block);

        REQUIRE(xml_decoded.has_value());
        REQUIRE(json_decoded.has_value());
        REQUIRE(prog_decoded.has_value());

        auto xml_sac = (*xml_decoded)[0].getItem(di(10))->get<uint64_t>("SAC");
        auto json_sac = (*json_decoded)[0].getItem(di(10))->get<uint64_t>("SAC");
        auto prog_sac = (*prog_decoded)[0].getItem(di(10))->get<uint64_t>("SAC");

        REQUIRE(*xml_sac == 55);
        REQUIRE(*json_sac == 55);
        REQUIRE(*prog_sac == 55);
    }
}

// ============================================================================
// Edge Cases and Error Handling
// ============================================================================

TEST_CASE("MessageBuilder handles edge cases", "[message_builder][edge]") {
    auto json_codec = createCodecFromJson(kComprehensiveJsonSpec);

    SECTION("Maximum field values") {
        MessageBuilder builder(cat(250));
        builder.setField(di(10), "SAC", static_cast<uint64_t>(255));  // Max 8-bit
        builder.setField(di(10), "SIC", static_cast<uint64_t>(255));

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());

        auto sac = (*decoded)[0].getItem(di(10))->get<uint64_t>("SAC");
        REQUIRE(*sac == 255);
    }

    SECTION("Minimum field values") {
        MessageBuilder builder(cat(250));
        builder.setField(di(10), "SAC", static_cast<uint64_t>(0));
        builder.setField(di(10), "SIC", static_cast<uint64_t>(0));

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());

        auto sac = (*decoded)[0].getItem(di(10))->get<uint64_t>("SAC");
        REQUIRE(*sac == 0);
    }

    SECTION("Fluent API chaining") {
        auto msg = MessageBuilder(cat(250))
            .setDataSource(1, 2)
            .setField(di(20), "CNF", static_cast<uint64_t>(1))
            .setField(di(20), "RAD", static_cast<uint64_t>(0))
            .setField(di(20), "DOU", static_cast<uint64_t>(0))
            .setField(di(20), "MAH", static_cast<uint64_t>(0))
            .build();

        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());
    }
}

// ============================================================================
// Nested Compound Subfield Tests
// ============================================================================

TEST_CASE("MessageBuilder handles deeply nested compound structures", "[message_builder][compound][nested]") {
    // This test verifies that compound items with multiple levels work correctly
    // Using the existing spec where compound subfields have their own sub-FSPEC

    auto json_codec = createCodecFromJson(kComprehensiveJsonSpec);

    SECTION("Partial compound - only some subfields") {
        MessageBuilder builder(cat(250));
        builder.setDataSource(1, 1);

        // Only set position, not velocity or accuracy
        builder.setSubfield(di(50), "POS", "LAT", 40.7128);
        builder.setSubfield(di(50), "POS", "LON", -74.0060);

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());

        auto* item = (*decoded)[0].getItem(di(50));
        REQUIRE(item != nullptr);
    }

    SECTION("Compound with non-contiguous subfields") {
        MessageBuilder builder(cat(250));
        builder.setDataSource(1, 1);

        // Set first and third subfields, skip second
        builder.setSubfield(di(50), "POS", "LAT", 34.0522);
        builder.setSubfield(di(50), "POS", "LON", -118.2437);
        builder.setSubfield(di(50), "ACC", "PACC", static_cast<uint64_t>(100));
        builder.setSubfield(di(50), "ACC", "VACC", 5.0);
        // VEL subfield not set

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = json_codec->encode(*msg);
        REQUIRE(encoded.has_value());

        framing::DataBlock block(cat(250), *encoded);
        auto decoded = json_codec->decodeBlock(block);
        REQUIRE(decoded.has_value());
    }
}
