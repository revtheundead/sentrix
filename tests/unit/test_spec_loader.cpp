// SPDX-License-Identifier: MIT
// SENTRIX - Spec Loader Unit Tests

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <sentrix/spec/spec_loader.hpp>
#include <sentrix/spec/spec_document.hpp>
#include <sentrix/spec/spec_types.hpp>
#include <sentrix/spec/generic_codec.hpp>
#include <sentrix/framing/frame.hpp>
#include <sentrix/codec/codec_base.hpp>
#include <sentrix/codec/data_item.hpp>
#include <sentrix/core/types.hpp>
#include <sentrix/core/error.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>

using namespace sentrix;
using namespace sentrix::spec;
using namespace sentrix::codec;
using namespace sentrix::framing;
using Catch::Matchers::ContainsSubstring;

// ============================================================================
// Test Data - Minimal ASTERIX JSON Spec (Unified Format)
// ============================================================================

constexpr std::string_view kMinimalAsterixJson = R"json({
    "categories": [
        {
            "number": 200,
            "title": "Test Category",
            "edition": {
                "major": 1,
                "minor": 0
            },
            "catalogue": [
                {
                    "name": "010",
                    "title": "Data Source Identifier",
                    "rule": {
                        "type": "ContextFree",
                        "content": {
                            "type": "Group",
                            "items": [
                                {
                                    "name": "SAC",
                                    "title": "System Area Code",
                                    "rule": {
                                        "type": "ContextFree",
                                        "content": {
                                            "type": "Element",
                                            "size": 8,
                                            "encode": {"type": "Unsigned"}
                                        }
                                    }
                                },
                                {
                                    "name": "SIC",
                                    "title": "System Identification Code",
                                    "rule": {
                                        "type": "ContextFree",
                                        "content": {
                                            "type": "Element",
                                            "size": 8,
                                            "encode": {"type": "Unsigned"}
                                        }
                                    }
                                }
                            ]
                        }
                    }
                }
            ],
            "uap": {
                "tag": "Uap",
                "contents": ["010"]
            }
        }
    ]
})json";

// ============================================================================
// Test Data - Minimal ASTERIX XML Spec (Unified Format)
// ============================================================================

constexpr std::string_view kMinimalAsterixXml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="202" name="Test XML Category" ver="1.5">
        <DataItemDescription>
            <DataItem id="010" rule="mandatory">
                <DataItemName>Data Source Identifier</DataItemName>
                <DataItemDefinition>Identification of the system sending the data.</DataItemDefinition>
                <DataItemFormat desc="Two-byte fixed length.">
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
        </DataItemDescription>
        <UAP>
            <UAPItem frn="1">010</UAPItem>
        </UAP>
    </Category>
</Asterix>
)xml";

// ============================================================================
// Format Detection Tests
// ============================================================================

TEST_CASE("SpecLoader format detection", "[spec][loader][format]") {
    SECTION("detects ASTERIX JSON format") {
        auto format = SpecLoader::detectFormat(kMinimalAsterixJson);
        REQUIRE(format == SpecFormat::AsterixJson);
    }

    SECTION("detects XML format") {
        auto format = SpecLoader::detectFormat(kMinimalAsterixXml);
        REQUIRE(format == SpecFormat::AsterixXml);
    }

    SECTION("returns Auto for empty content") {
        auto format = SpecLoader::detectFormat("");
        REQUIRE(format == SpecFormat::Auto);
    }

    SECTION("returns Auto for whitespace-only content") {
        auto format = SpecLoader::detectFormat("   \n\t  ");
        REQUIRE(format == SpecFormat::Auto);
    }

    SECTION("detects format from .json extension") {
        auto format = SpecLoader::detectFormatFromPath("cat021.json");
        REQUIRE(format == SpecFormat::AsterixJson);
    }

    SECTION("detects format from .xml extension") {
        auto format = SpecLoader::detectFormatFromPath("cat021.xml");
        REQUIRE(format == SpecFormat::AsterixXml);
    }

    SECTION("returns Auto for unknown extension") {
        auto format = SpecLoader::detectFormatFromPath("cat021.txt");
        REQUIRE(format == SpecFormat::Auto);
    }
}

// ============================================================================
// ASTERIX JSON Loading Tests
// ============================================================================

TEST_CASE("SpecLoader loads ASTERIX JSON", "[spec][loader][json]") {
    SECTION("loads minimal valid JSON spec") {
        auto result = SpecLoader::loadString(kMinimalAsterixJson, SpecFormat::AsterixJson);
        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& doc = (*result)[0];
        REQUIRE(doc.category == 200);
        REQUIRE(doc.title == "Test Category");
        REQUIRE(doc.edition.major == 1);
        REQUIRE(doc.edition.minor == 0);
    }

    SECTION("parses data items correctly") {
        auto result = SpecLoader::loadString(kMinimalAsterixJson, SpecFormat::AsterixJson);
        REQUIRE(result.has_value());
        REQUIRE(result->size() >= 1);

        const auto& doc = (*result)[0];
        REQUIRE(doc.hasItem(10));

        auto* item = doc.getItem(10);
        REQUIRE(item != nullptr);
        REQUIRE(item->number == 10);
        REQUIRE(item->title == "Data Source Identifier");
    }

    SECTION("parses UAP correctly") {
        auto result = SpecLoader::loadString(kMinimalAsterixJson, SpecFormat::AsterixJson);
        REQUIRE(result.has_value());

        const auto& doc = (*result)[0];
        REQUIRE_FALSE(doc.uap.empty());

        // FRN 1 should map to item 10
        auto* item = doc.getItemByFrn(1);
        REQUIRE(item != nullptr);
        REQUIRE(item->number == 10);
    }

    SECTION("fails on invalid JSON") {
        auto result = SpecLoader::loadString("{ invalid json", SpecFormat::AsterixJson);
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::ParseError);
    }

    SECTION("fails on missing categories array") {
        auto result = SpecLoader::loadString("{}", SpecFormat::AsterixJson);
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::ParseError);
    }
}

// ============================================================================
// XML Loading Tests
// ============================================================================

TEST_CASE("SpecLoader loads ASTERIX XML", "[spec][loader][xml]") {
    SECTION("loads minimal valid XML spec") {
        auto result = SpecLoader::loadString(kMinimalAsterixXml, SpecFormat::AsterixXml);
        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& doc = (*result)[0];
        REQUIRE(doc.category == 202);
        REQUIRE(doc.edition.major == 1);
        REQUIRE(doc.edition.minor == 5);
    }

    SECTION("parses data items from XML") {
        auto result = SpecLoader::loadString(kMinimalAsterixXml, SpecFormat::AsterixXml);
        REQUIRE(result.has_value());

        const auto& doc = (*result)[0];
        REQUIRE(doc.hasItem(10));

        auto* item = doc.getItem(10);
        REQUIRE(item != nullptr);
        REQUIRE(item->mandatory == true);
    }

    SECTION("fails on missing Asterix container") {
        constexpr std::string_view kInvalidXml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Category id="202" name="Test" ver="1.0">
    <UAP><UAPItem frn="1">010</UAPItem></UAP>
</Category>
)xml";
        auto result = SpecLoader::loadString(kInvalidXml, SpecFormat::AsterixXml);
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::ParseError);
    }
}

// ============================================================================
// XML Repetitive Counter Size Tests
// ============================================================================

TEST_CASE("SpecLoader parses XML Repetitive rep attribute", "[spec][loader][xml][repetitive]") {
    SECTION("parses default 1-byte counter when rep attribute missing") {
        constexpr std::string_view xml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="220" name="Repetitive Test" ver="1.0">
        <DataItem id="080">
            <DataItemName>Repetitive Data</DataItemName>
            <DataItemFormat>
                <Repetitive>
                    <Fixed length="2">
                        <Bits from="16" to="9"><BitsShortName>A</BitsShortName></Bits>
                        <Bits from="8" to="1"><BitsShortName>B</BitsShortName></Bits>
                    </Fixed>
                </Repetitive>
            </DataItemFormat>
        </DataItem>
        <UAP><UAPItem frn="1">080</UAPItem></UAP>
    </Category>
</Asterix>
)xml";
        auto result = SpecLoader::loadString(xml, SpecFormat::AsterixXml);
        REQUIRE(result.has_value());

        const auto& doc = (*result)[0];
        auto* item = doc.getItem(80);
        REQUIRE(item != nullptr);
        REQUIRE(item->variation.type == VariationType::Repetitive);
        REQUIRE(item->variation.counter_bits == 8);  // Default 1-byte
    }

    SECTION("parses rep=\"1\" for 1-byte counter") {
        constexpr std::string_view xml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="221" name="Repetitive Test" ver="1.0">
        <DataItem id="080">
            <DataItemName>Repetitive Data</DataItemName>
            <DataItemFormat>
                <Repetitive rep="1">
                    <Fixed length="2">
                        <Bits from="16" to="9"><BitsShortName>A</BitsShortName></Bits>
                        <Bits from="8" to="1"><BitsShortName>B</BitsShortName></Bits>
                    </Fixed>
                </Repetitive>
            </DataItemFormat>
        </DataItem>
        <UAP><UAPItem frn="1">080</UAPItem></UAP>
    </Category>
</Asterix>
)xml";
        auto result = SpecLoader::loadString(xml, SpecFormat::AsterixXml);
        REQUIRE(result.has_value());

        const auto& doc = (*result)[0];
        auto* item = doc.getItem(80);
        REQUIRE(item != nullptr);
        REQUIRE(item->variation.type == VariationType::Repetitive);
        REQUIRE(item->variation.counter_bits == 8);  // 1 byte = 8 bits
    }

    SECTION("parses rep=\"2\" for 2-byte counter") {
        constexpr std::string_view xml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="222" name="Repetitive 2-Byte Test" ver="1.0">
        <DataItem id="090">
            <DataItemName>Large Repetitive Data</DataItemName>
            <DataItemFormat>
                <Repetitive rep="2">
                    <Fixed length="4">
                        <Bits from="32" to="17"><BitsShortName>ID</BitsShortName></Bits>
                        <Bits from="16" to="1"><BitsShortName>VAL</BitsShortName></Bits>
                    </Fixed>
                </Repetitive>
            </DataItemFormat>
        </DataItem>
        <UAP><UAPItem frn="1">090</UAPItem></UAP>
    </Category>
</Asterix>
)xml";
        auto result = SpecLoader::loadString(xml, SpecFormat::AsterixXml);
        REQUIRE(result.has_value());

        const auto& doc = (*result)[0];
        auto* item = doc.getItem(90);
        REQUIRE(item != nullptr);
        REQUIRE(item->variation.type == VariationType::Repetitive);
        REQUIRE(item->variation.counter_bits == 16);  // 2 bytes = 16 bits
    }

    SECTION("parses rep=\"0\" for FX-based repetition") {
        constexpr std::string_view xml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="223" name="Repetitive FX Test" ver="1.0">
        <DataItem id="100">
            <DataItemName>FX-based Repetitive</DataItemName>
            <DataItemFormat>
                <Repetitive rep="0">
                    <Variable>
                        <Fixed length="1">
                            <Bits from="8" to="2"><BitsShortName>DATA</BitsShortName></Bits>
                            <Bits bit="1" fx="1"><BitsShortName>FX</BitsShortName></Bits>
                        </Fixed>
                    </Variable>
                </Repetitive>
            </DataItemFormat>
        </DataItem>
        <UAP><UAPItem frn="1">100</UAPItem></UAP>
    </Category>
</Asterix>
)xml";
        auto result = SpecLoader::loadString(xml, SpecFormat::AsterixXml);
        REQUIRE(result.has_value());

        const auto& doc = (*result)[0];
        auto* item = doc.getItem(100);
        REQUIRE(item != nullptr);
        REQUIRE(item->variation.type == VariationType::Repetitive);
        REQUIRE(item->variation.counter_bits == 0);  // FX-based (no counter)
    }

    SECTION("parses rep=\"3\" for 3-byte counter") {
        constexpr std::string_view xml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="224" name="Repetitive 3-Byte Test" ver="1.0">
        <DataItem id="110">
            <DataItemName>Very Large Repetitive</DataItemName>
            <DataItemFormat>
                <Repetitive rep="3">
                    <Fixed length="2">
                        <Bits from="16" to="9"><BitsShortName>X</BitsShortName></Bits>
                        <Bits from="8" to="1"><BitsShortName>Y</BitsShortName></Bits>
                    </Fixed>
                </Repetitive>
            </DataItemFormat>
        </DataItem>
        <UAP><UAPItem frn="1">110</UAPItem></UAP>
    </Category>
</Asterix>
)xml";
        auto result = SpecLoader::loadString(xml, SpecFormat::AsterixXml);
        REQUIRE(result.has_value());

        const auto& doc = (*result)[0];
        auto* item = doc.getItem(110);
        REQUIRE(item != nullptr);
        REQUIRE(item->variation.type == VariationType::Repetitive);
        REQUIRE(item->variation.counter_bits == 24);  // 3 bytes = 24 bits
    }
}

TEST_CASE("SpecLoader XML rep=0 encode/decode roundtrip", "[spec][loader][xml][repetitive][codec]") {
    // XML spec with FX-based repetition (rep="0")
    constexpr std::string_view xml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="225" name="RepetitiveFx Codec Test" ver="1.0">
        <DataItem id="010">
            <DataItemName>Data Source ID</DataItemName>
            <DataItemFormat>
                <Fixed length="2">
                    <Bits from="16" to="9"><BitsShortName>SAC</BitsShortName></Bits>
                    <Bits from="8" to="1"><BitsShortName>SIC</BitsShortName></Bits>
                </Fixed>
            </DataItemFormat>
        </DataItem>
        <DataItem id="080">
            <DataItemName>FX-based Repetitive</DataItemName>
            <DataItemFormat>
                <Repetitive rep="0">
                    <Fixed length="1">
                        <Bits from="8" to="2"><BitsShortName>DATA</BitsShortName></Bits>
                        <Bits bit="1" fx="1"><BitsShortName>FX</BitsShortName></Bits>
                    </Fixed>
                </Repetitive>
            </DataItemFormat>
        </DataItem>
        <UAP>
            <UAPItem frn="1">010</UAPItem>
            <UAPItem frn="2">080</UAPItem>
        </UAP>
    </Category>
</Asterix>
)xml";

    auto result = SpecLoader::loadString(xml, SpecFormat::AsterixXml);
    REQUIRE(result.has_value());
    REQUIRE(!result->empty());

    // Create codec from loaded spec
    auto codec = std::make_unique<GenericCodec>(std::move((*result)[0]));

    SECTION("decodes single FX-terminated repetition") {
        // FSPEC: 0x40 (FRN 2) + I080: 0xAA (DATA=0x55, FX=0)
        std::vector<uint8_t> data = {0x40, 0xAA};

        DataBlock block(cat(225), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        const auto& msg = (*decode_result)[0];
        auto it = msg.items().find(di(80));
        REQUIRE(it != msg.items().end());
        REQUIRE(it->second.raw_data.size() == 1);
        REQUIRE(it->second.raw_data[0] == 0xAA);
    }

    SECTION("decodes multiple FX-chained repetitions") {
        // FSPEC: 0x40 (FRN 2) + I080: 3 octets with FX chain
        // 0x55 = DATA=0x2A, FX=1 (continue)
        // 0x57 = DATA=0x2B, FX=1 (continue)
        // 0x54 = DATA=0x2A, FX=0 (last)
        std::vector<uint8_t> data = {0x40, 0x55, 0x57, 0x54};

        DataBlock block(cat(225), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        const auto& msg = (*decode_result)[0];
        auto it = msg.items().find(di(80));
        REQUIRE(it != msg.items().end());
        REQUIRE(it->second.raw_data.size() == 3);
        REQUIRE(it->second.raw_data[0] == 0x55);
        REQUIRE(it->second.raw_data[1] == 0x57);
        REQUIRE(it->second.raw_data[2] == 0x54);
    }

    SECTION("encodes and roundtrips FX-based repetitions") {
        // Create message with FX-based repetitive item using raw_data
        Message msg;
        msg.setCategory(cat(225));

        ParsedDataItem item;
        item.number = di(80);
        // Raw data: 3 octets with FX chain (FX=1, FX=1, FX=0)
        item.raw_data = {0x55, 0x57, 0x54};

        msg.addItem(std::move(item));

        auto encode_result = codec->encode(msg);
        REQUIRE(encode_result.has_value());

        // Should produce FSPEC(1) + 3 octets
        REQUIRE(encode_result->size() == 4);
        REQUIRE((*encode_result)[0] == 0x40);  // FSPEC with FRN 2
        REQUIRE((*encode_result)[1] == 0x55);
        REQUIRE((*encode_result)[2] == 0x57);
        REQUIRE((*encode_result)[3] == 0x54);

        // Verify decode of encoded data matches original
        DataBlock block(cat(225), *encode_result);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());

        const auto& decoded_msg = (*decode_result)[0];
        auto it = decoded_msg.items().find(di(80));
        REQUIRE(it != decoded_msg.items().end());
        REQUIRE(it->second.raw_data.size() == 3);
    }
}

// ============================================================================
// Auto-Detection Loading Tests
// ============================================================================

TEST_CASE("SpecLoader auto-detects format", "[spec][loader][auto]") {
    SECTION("auto-detects ASTERIX JSON") {
        auto result = SpecLoader::loadString(kMinimalAsterixJson, SpecFormat::Auto);
        REQUIRE(result.has_value());
        REQUIRE((*result)[0].category == 200);
        REQUIRE((*result)[0].source_format == SpecFormat::AsterixJson);
    }

    SECTION("auto-detects XML") {
        auto result = SpecLoader::loadString(kMinimalAsterixXml, SpecFormat::Auto);
        REQUIRE(result.has_value());
        REQUIRE((*result)[0].category == 202);
        REQUIRE((*result)[0].source_format == SpecFormat::AsterixXml);
    }
}

// ============================================================================
// Error Handling Tests
// ============================================================================

TEST_CASE("SpecLoader error handling", "[spec][loader][error]") {
    SECTION("returns error for non-existent file") {
        auto result = SpecLoader::loadFile("/nonexistent/path/to/spec.json");
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::FileNotFound);
    }

    SECTION("returns error for empty content with explicit format") {
        auto result = SpecLoader::loadString("", SpecFormat::AsterixJson);
        REQUIRE_FALSE(result.has_value());
    }

    SECTION("returns error for undetectable format") {
        auto result = SpecLoader::loadString("random content", SpecFormat::Auto);
        // Should fail since format cannot be determined
        REQUIRE_FALSE(result.has_value());
    }
}

// ============================================================================
// SpecDocument Method Tests
// ============================================================================

TEST_CASE("SpecDocument methods", "[spec][document]") {
    auto result = SpecLoader::loadString(kMinimalAsterixJson, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());
    auto& doc = (*result)[0];

    SECTION("getItem returns correct item") {
        auto* item = doc.getItem(10);
        REQUIRE(item != nullptr);
        REQUIRE(item->number == 10);
    }

    SECTION("getItem returns nullptr for non-existent item") {
        auto* item = doc.getItem(999);
        REQUIRE(item == nullptr);
    }

    SECTION("hasItem returns true for existing item") {
        REQUIRE(doc.hasItem(10));
    }

    SECTION("hasItem returns false for non-existent item") {
        REQUIRE_FALSE(doc.hasItem(999));
    }

    SECTION("getItemByFrn returns correct item") {
        auto* item = doc.getItemByFrn(1);
        REQUIRE(item != nullptr);
        REQUIRE(item->number == 10);
    }

    SECTION("getItemByFrn returns nullptr for invalid FRN") {
        auto* item = doc.getItemByFrn(99);
        REQUIRE(item == nullptr);
    }
}

// ============================================================================
// Multi-Category Loading Tests
// ============================================================================

// Test data for multi-category files
constexpr std::string_view kMultiCategoryAsterixJson = R"json({
    "categories": [
        {
            "number": 252,
            "title": "Test Category 252",
            "edition": {"major": 1, "minor": 0},
            "catalogue": [
                {
                    "name": "010",
                    "title": "Data Source ID",
                    "rule": {
                        "type": "ContextFree",
                        "content": {
                            "type": "Group",
                            "items": [
                                {"name": "SAC", "rule": {"type": "ContextFree", "content": {"type": "Element", "size": 8}}},
                                {"name": "SIC", "rule": {"type": "ContextFree", "content": {"type": "Element", "size": 8}}}
                            ]
                        }
                    }
                }
            ],
            "uap": {"tag": "Uap", "contents": ["010"]}
        },
        {
            "number": 253,
            "title": "Test Category 253",
            "edition": {"major": 1, "minor": 1},
            "catalogue": [
                {
                    "name": "010",
                    "title": "Data Source ID",
                    "rule": {
                        "type": "ContextFree",
                        "content": {
                            "type": "Group",
                            "items": [
                                {"name": "SAC", "rule": {"type": "ContextFree", "content": {"type": "Element", "size": 8}}},
                                {"name": "SIC", "rule": {"type": "ContextFree", "content": {"type": "Element", "size": 8}}}
                            ]
                        }
                    }
                }
            ],
            "uap": {"tag": "Uap", "contents": ["010"]}
        }
    ]
})json";

constexpr std::string_view kMultiCategoryXml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="254" name="Test Category 254" ver="1.0">
        <DataItemDescription>
            <DataItem id="010">
                <DataItemName>Data Source ID</DataItemName>
                <DataItemFormat><Fixed length="2">
                    <Bits from="16" to="9"><BitsShortName>SAC</BitsShortName></Bits>
                    <Bits from="8" to="1"><BitsShortName>SIC</BitsShortName></Bits>
                </Fixed></DataItemFormat>
            </DataItem>
        </DataItemDescription>
        <UAP><UAPItem frn="1">010</UAPItem></UAP>
    </Category>
    <Category id="255" name="Test Category 255" ver="1.1">
        <DataItemDescription>
            <DataItem id="010">
                <DataItemName>Data Source ID</DataItemName>
                <DataItemFormat><Fixed length="2">
                    <Bits from="16" to="9"><BitsShortName>SAC</BitsShortName></Bits>
                    <Bits from="8" to="1"><BitsShortName>SIC</BitsShortName></Bits>
                </Fixed></DataItemFormat>
            </DataItem>
        </DataItemDescription>
        <UAP><UAPItem frn="1">010</UAPItem></UAP>
    </Category>
</Asterix>
)xml";

TEST_CASE("SpecLoader loads multiple categories from ASTERIX JSON", "[spec][loader][multi]") {
    SECTION("loads multiple categories") {
        auto result = SpecLoader::loadString(kMultiCategoryAsterixJson, SpecFormat::AsterixJson);
        REQUIRE(result.has_value());
        REQUIRE(result->size() == 2);

        REQUIRE((*result)[0].category == 252);
        REQUIRE((*result)[0].edition.major == 1);
        REQUIRE((*result)[0].edition.minor == 0);

        REQUIRE((*result)[1].category == 253);
        REQUIRE((*result)[1].edition.major == 1);
        REQUIRE((*result)[1].edition.minor == 1);
    }

    SECTION("single category file returns vector with one element") {
        auto result = SpecLoader::loadString(kMinimalAsterixJson, SpecFormat::AsterixJson);
        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);
        REQUIRE((*result)[0].category == 200);
    }
}

TEST_CASE("SpecLoader loads multiple categories from XML", "[spec][loader][multi]") {
    SECTION("loads multiple categories from Asterix container") {
        auto result = SpecLoader::loadString(kMultiCategoryXml, SpecFormat::AsterixXml);
        REQUIRE(result.has_value());
        REQUIRE(result->size() == 2);

        REQUIRE((*result)[0].category == 254);
        REQUIRE((*result)[0].edition.major == 1);
        REQUIRE((*result)[0].edition.minor == 0);

        REQUIRE((*result)[1].category == 255);
        REQUIRE((*result)[1].edition.major == 1);
        REQUIRE((*result)[1].edition.minor == 1);
    }

    SECTION("single category file returns vector with one element") {
        auto result = SpecLoader::loadString(kMinimalAsterixXml, SpecFormat::AsterixXml);
        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);
        REQUIRE((*result)[0].category == 202);
    }
}

TEST_CASE("SpecLoader multi-category file loading", "[spec][loader][multi][file]") {
    std::filesystem::path test_data_dir = TEST_DATA_DIR;

    SECTION("loads ASTERIX JSON multi-category file") {
        auto path = test_data_dir / "multi_category_asterix.json";
        if (std::filesystem::exists(path)) {
            auto result = SpecLoader::loadFile(path);
            REQUIRE(result.has_value());
            REQUIRE(result->size() >= 2);
        } else {
            SKIP("Test file not found: " + path.string());
        }
    }

    SECTION("loads XML multi-category file") {
        auto path = test_data_dir / "multi_category.xml";
        if (std::filesystem::exists(path)) {
            auto result = SpecLoader::loadFile(path);
            REQUIRE(result.has_value());
            REQUIRE(result->size() >= 2);
        } else {
            SKIP("Test file not found: " + path.string());
        }
    }
}

// ============================================================================
// Codec Creation Tests
// ============================================================================

TEST_CASE("SpecLoader creates codecs", "[spec][loader][codec]") {
    SECTION("createCodec from single document") {
        auto result = SpecLoader::loadString(kMinimalAsterixJson, SpecFormat::AsterixJson);
        REQUIRE(result.has_value());
        REQUIRE(result->size() >= 1);

        auto codec = SpecLoader::createCodec((*result)[0]);
        REQUIRE(codec.has_value());
        REQUIRE(codec->get() != nullptr);
        REQUIRE((*codec)->category() == cat(200));
    }

    SECTION("createCodecs from vector of documents") {
        auto result = SpecLoader::loadString(kMultiCategoryAsterixJson, SpecFormat::AsterixJson);
        REQUIRE(result.has_value());
        REQUIRE(result->size() >= 2);

        auto codecs = SpecLoader::createCodecs(*result);
        REQUIRE(codecs.has_value());
        REQUIRE(codecs->size() == 2);
        REQUIRE((*codecs)[0]->category() == cat(252));
        REQUIRE((*codecs)[1]->category() == cat(253));
    }

    SECTION("loadCodecs convenience method") {
        std::filesystem::path test_data_dir = TEST_DATA_DIR;
        auto path = test_data_dir / "multi_category_asterix.json";

        if (std::filesystem::exists(path)) {
            auto codecs = SpecLoader::loadCodecs(path);
            REQUIRE(codecs.has_value());
            REQUIRE(codecs->size() >= 2);
        } else {
            SKIP("Test file not found: " + path.string());
        }
    }
}

// ============================================================================
// XML UAP BitSet Tests
// ============================================================================

TEST_CASE("SpecLoader parses XML UAP BitSet condition", "[spec][loader][xml][uap]") {
    SECTION("parses use_if_bit_set attribute") {
        constexpr std::string_view xml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="229" name="BitSet Test" ver="1.0">
        <DataItem id="010"><DataItemFormat><Fixed length="2">
            <Bits from="16" to="9"><BitsShortName>SAC</BitsShortName></Bits>
            <Bits from="8" to="1"><BitsShortName>SIC</BitsShortName></Bits>
        </Fixed></DataItemFormat></DataItem>
        <DataItem id="030"><DataItemFormat><Fixed length="1">
            <Bits from="8" to="1"><BitsShortName>Flag</BitsShortName></Bits>
        </Fixed></DataItemFormat></DataItem>
        <UAP>
            <UAPItem frn="1">010</UAPItem>
            <UAPItem frn="2">-</UAPItem>
            <UAPItem frn="3">030</UAPItem>
        </UAP>
        <UAP use_if_bit_set="3">
            <UAPItem frn="1">010</UAPItem>
            <UAPItem frn="2">-</UAPItem>
            <UAPItem frn="3">030</UAPItem>
        </UAP>
    </Category>
</Asterix>
)xml";
        auto result = SpecLoader::loadString(xml, SpecFormat::AsterixXml);
        REQUIRE(result.has_value());

        const auto& doc = (*result)[0];
        REQUIRE(doc.conditional_uaps.size() == 1);
        REQUIRE(doc.conditional_uaps[0].condition.type == UapCondition::Type::BitSet);
        REQUIRE(doc.conditional_uaps[0].condition.bit_number == 3);
    }
}

// ============================================================================
// XML UAP ByteEquals Mask Tests
// ============================================================================

TEST_CASE("SpecLoader parses XML UAP ByteEquals with mask", "[spec][loader][xml][uap]") {
    SECTION("parses mask attribute in decimal") {
        constexpr std::string_view xml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="230" name="ByteMask Test" ver="1.0">
        <DataItem id="010"><DataItemFormat><Fixed length="2">
            <Bits from="16" to="9"><BitsShortName>SAC</BitsShortName></Bits>
            <Bits from="8" to="1"><BitsShortName>SIC</BitsShortName></Bits>
        </Fixed></DataItemFormat></DataItem>
        <DataItem id="000"><DataItemFormat><Fixed length="1">
            <Bits from="8" to="1"><BitsShortName>TYP</BitsShortName></Bits>
        </Fixed></DataItemFormat></DataItem>
        <UAP>
            <UAPItem frn="1">010</UAPItem>
            <UAPItem frn="2">000</UAPItem>
        </UAP>
        <UAP use_if_byte_nr="4" is_set_to="1" mask="7">
            <UAPItem frn="1">010</UAPItem>
            <UAPItem frn="2">000</UAPItem>
        </UAP>
    </Category>
</Asterix>
)xml";
        auto result = SpecLoader::loadString(xml, SpecFormat::AsterixXml);
        REQUIRE(result.has_value());

        const auto& doc = (*result)[0];
        REQUIRE(doc.conditional_uaps.size() == 1);
        REQUIRE(doc.conditional_uaps[0].condition.type == UapCondition::Type::ByteEquals);
        REQUIRE(doc.conditional_uaps[0].condition.byte_number == 4);
        REQUIRE(doc.conditional_uaps[0].condition.byte_value == 1);
        REQUIRE(doc.conditional_uaps[0].condition.byte_mask == 7);
    }

    SECTION("parses mask attribute in hexadecimal") {
        constexpr std::string_view xml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="231" name="ByteMask Hex Test" ver="1.0">
        <DataItem id="010"><DataItemFormat><Fixed length="2">
            <Bits from="16" to="9"><BitsShortName>SAC</BitsShortName></Bits>
            <Bits from="8" to="1"><BitsShortName>SIC</BitsShortName></Bits>
        </Fixed></DataItemFormat></DataItem>
        <UAP>
            <UAPItem frn="1">010</UAPItem>
        </UAP>
        <UAP use_if_byte_nr="3" is_set_to="5" mask="0x0F">
            <UAPItem frn="1">010</UAPItem>
        </UAP>
    </Category>
</Asterix>
)xml";
        auto result = SpecLoader::loadString(xml, SpecFormat::AsterixXml);
        REQUIRE(result.has_value());

        const auto& doc = (*result)[0];
        REQUIRE(doc.conditional_uaps.size() == 1);
        REQUIRE(doc.conditional_uaps[0].condition.byte_mask == 0x0F);
    }
}

// ============================================================================
// XML UAP ItemEquals Tests
// ============================================================================

TEST_CASE("SpecLoader parses XML UAP ItemEquals condition", "[spec][loader][xml][uap]") {
    SECTION("parses use_if_item, field, equals attributes") {
        constexpr std::string_view xml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="232" name="ItemEquals Test" ver="1.0">
        <DataItem id="010"><DataItemFormat><Fixed length="2">
            <Bits from="16" to="9"><BitsShortName>SAC</BitsShortName></Bits>
            <Bits from="8" to="1"><BitsShortName>SIC</BitsShortName></Bits>
        </Fixed></DataItemFormat></DataItem>
        <DataItem id="000"><DataItemFormat><Fixed length="1">
            <Bits from="8" to="1"><BitsShortName>MsgType</BitsShortName></Bits>
        </Fixed></DataItemFormat></DataItem>
        <UAP>
            <UAPItem frn="1">010</UAPItem>
            <UAPItem frn="2">000</UAPItem>
        </UAP>
        <UAP use_if_item="000" field="MsgType" equals="2">
            <UAPItem frn="1">010</UAPItem>
            <UAPItem frn="2">000</UAPItem>
        </UAP>
    </Category>
</Asterix>
)xml";
        auto result = SpecLoader::loadString(xml, SpecFormat::AsterixXml);
        REQUIRE(result.has_value());

        const auto& doc = (*result)[0];
        REQUIRE(doc.conditional_uaps.size() == 1);
        REQUIRE(doc.conditional_uaps[0].condition.type == UapCondition::Type::ItemEquals);
        REQUIRE(doc.conditional_uaps[0].condition.item_number == 0);
        REQUIRE(doc.conditional_uaps[0].condition.field_name == "MsgType");
        REQUIRE(doc.conditional_uaps[0].condition.field_value == 2);
    }
}

// ============================================================================
// JSON UAP Selector Tests
// ============================================================================

TEST_CASE("SpecLoader parses JSON UAP selector mechanism", "[spec][loader][json][uap]") {
    SECTION("parses selector with item and field") {
        constexpr std::string_view json_spec = R"json({
            "categories": [{
                "number": 233,
                "title": "JSON Selector Test",
                "edition": {"major": 1, "minor": 0},
                "catalogue": [
                    {"name": "010", "rule": {"tag": "ContextFree", "contents": {"tag": "Group", "contents": [
                        {"tag": "Item", "contents": {"name": "SAC", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}},
                        {"tag": "Item", "contents": {"name": "SIC", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}}
                    ]}}},
                    {"name": "000", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}
                ],
                "uap": {
                    "tag": "Uaps",
                    "contents": {
                        "selector": {"item": "000", "field": ""},
                        "uaps": {
                            "default_uap": ["010", "000", null],
                            "type_1_uap": ["010", "000", null]
                        },
                        "cases": [
                            {"value": 1, "uap": "type_1_uap"}
                        ],
                        "default": "default_uap"
                    }
                }
            }]
        })json";

        auto result = SpecLoader::loadString(json_spec, SpecFormat::AsterixJson);
        REQUIRE(result.has_value());

        const auto& doc = (*result)[0];
        // Should have default UAP and one conditional
        REQUIRE(doc.conditional_uaps.size() == 1);
        REQUIRE(doc.conditional_uaps[0].condition.type == UapCondition::Type::ItemEquals);
        REQUIRE(doc.conditional_uaps[0].condition.item_number == 0);
        REQUIRE(doc.conditional_uaps[0].condition.field_value == 1);
    }

    SECTION("parses ByteEquals condition with mask") {
        constexpr std::string_view json_spec = R"json({
            "categories": [{
                "number": 234,
                "title": "JSON ByteEquals Mask Test",
                "edition": {"major": 1, "minor": 0},
                "catalogue": [
                    {"name": "010", "rule": {"tag": "ContextFree", "contents": {"tag": "Group", "contents": [
                        {"tag": "Item", "contents": {"name": "SAC", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}},
                        {"tag": "Item", "contents": {"name": "SIC", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}}
                    ]}}}
                ],
                "uap": {
                    "tag": "Uaps",
                    "contents": {
                        "uaps": {
                            "default_uap": ["010", null],
                            "masked_uap": ["010", null]
                        },
                        "cases": [
                            {
                                "condition": {"type": "ByteEquals", "byte": 3, "value": 5, "mask": 15},
                                "uap": "masked_uap"
                            }
                        ],
                        "default": "default_uap"
                    }
                }
            }]
        })json";

        auto result = SpecLoader::loadString(json_spec, SpecFormat::AsterixJson);
        REQUIRE(result.has_value());

        const auto& doc = (*result)[0];
        REQUIRE(doc.conditional_uaps.size() == 1);
        REQUIRE(doc.conditional_uaps[0].condition.type == UapCondition::Type::ByteEquals);
        REQUIRE(doc.conditional_uaps[0].condition.byte_number == 3);
        REQUIRE(doc.conditional_uaps[0].condition.byte_value == 5);
        REQUIRE(doc.conditional_uaps[0].condition.byte_mask == 15);
    }
}
