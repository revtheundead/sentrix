// SPDX-License-Identifier: MIT
// SENTRIX - Spec Loading Integration Tests
// Tests full roundtrip: load spec -> create codec -> encode/decode -> verify

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <sentrix/sentrix.hpp>
#include <sentrix/spec/spec_loader.hpp>
#include <sentrix/spec/generic_codec.hpp>
#include <sentrix/spec/spec_document.hpp>
#include <sentrix/framing/frame.hpp>
#include <sentrix/core/transceiver.hpp>
#include <sentrix/codec/field_id.hpp>

#include <filesystem>
#include <fstream>
#include <cmath>

using namespace sentrix;
using namespace sentrix::spec;
using namespace sentrix::codec;
using namespace sentrix::framing;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

// ============================================================================
// Test Specifications - Comprehensive specs for ASTERIX formats
// ============================================================================

// ASTERIX JSON format (official ASTERIX specs format)
constexpr std::string_view kAsterixJsonSpec = R"json({
    "categories": [
        {
            "number": 221,
            "title": "ASTERIX Format Test",
            "edition": {
                "major": 2,
                "minor": 0
            },
            "catalogue": [
                {
                    "name": "010",
                    "title": "Data Source Identifier",
                    "rule": {
                        "tag": "ContextFree",
                        "contents": {
                            "type": "Group",
                            "contents": [
                                {
                                    "name": "SAC",
                                    "title": "System Area Code",
                                    "rule": {
                                        "tag": "ContextFree",
                                        "contents": {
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
                                        "tag": "ContextFree",
                                        "contents": {
                                            "type": "Element",
                                            "size": 8,
                                            "encode": {"type": "Unsigned"}
                                        }
                                    }
                                }
                            ]
                        }
                    }
                },
                {
                    "name": "140",
                    "title": "Time of Day",
                    "rule": {
                        "tag": "ContextFree",
                        "contents": {
                            "type": "Element",
                            "size": 24,
                            "encode": {
                                "type": "Quantity",
                                "fractionalBits": 7,
                                "scale": 1,
                                "unit": "s"
                            }
                        }
                    }
                }
            ],
            "uap": {
                "tag": "Uap",
                "contents": ["010", "140"]
            }
        }
    ]
})json";

// XML format spec
constexpr std::string_view kXmlSpec = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="222" name="XML Format Test" ver="1.0">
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
            <DataItem id="140" rule="optional">
                <DataItemName>Time of Day</DataItemName>
                <DataItemDefinition>Absolute time stamping.</DataItemDefinition>
                <DataItemFormat desc="Three-byte fixed length.">
                    <Fixed length="3">
                        <Bits from="24" to="1" encode="unsigned">
                            <BitsShortName>ToD</BitsShortName>
                            <BitsName>Time of Day</BitsName>
                            <BitsUnit scale="0.0078125">s</BitsUnit>
                        </Bits>
                    </Fixed>
                </DataItemFormat>
            </DataItem>
        </DataItemDescription>
        <UAP>
            <UAPItem frn="1">010</UAPItem>
            <UAPItem frn="2">140</UAPItem>
        </UAP>
    </Category>
</Asterix>
)xml";

// ============================================================================
// Helper Functions
// ============================================================================

std::unique_ptr<GenericCodec> loadCodecFromString(std::string_view content, SpecFormat format) {
    auto result = SpecLoader::loadString(content, format);
    if (!result || result->empty()) {
        return nullptr;
    }
    return std::make_unique<GenericCodec>(std::move((*result)[0]));
}

// ============================================================================
// Basic Roundtrip Tests - All Formats
// ============================================================================

TEST_CASE("Spec roundtrip - ASTERIX JSON format", "[integration][spec][asterix]") {
    auto codec = loadCodecFromString(kAsterixJsonSpec, SpecFormat::AsterixJson);
    REQUIRE(codec != nullptr);
    REQUIRE(value(codec->category()) == 221);
    REQUIRE(codec->edition().major == 2);
    REQUIRE(codec->edition().minor == 0);

    SECTION("decode simple message") {
        std::vector<uint8_t> data = {0x80, 15, 30};
        DataBlock block(cat(221), data);

        auto result = codec->decodeBlock(block);
        REQUIRE(result.has_value());

        auto& msg = (*result)[0];
        auto* item = msg.getItem(di(10));
        REQUIRE(item != nullptr);

        auto sac = item->get<uint64_t>("SAC");
        auto sic = item->get<uint64_t>("SIC");
        REQUIRE(sac.value_or(0) == 15);
        REQUIRE(sic.value_or(0) == 30);
    }

    SECTION("roundtrip encoding") {
        std::vector<uint8_t> original = {0x80, 99, 88};
        DataBlock block(cat(221), original);

        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());

        auto encode_result = codec->encode((*decode_result)[0]);
        REQUIRE(encode_result.has_value());
        REQUIRE(*encode_result == original);
    }
}

TEST_CASE("Spec roundtrip - XML format", "[integration][spec][xml]") {
    auto codec = loadCodecFromString(kXmlSpec, SpecFormat::AsterixXml);
    REQUIRE(codec != nullptr);
    REQUIRE(value(codec->category()) == 222);
    REQUIRE(codec->edition().major == 1);
    REQUIRE(codec->edition().minor == 0);

    SECTION("decode simple message") {
        std::vector<uint8_t> data = {0x80, 77, 88};
        DataBlock block(cat(222), data);

        auto result = codec->decodeBlock(block);
        REQUIRE(result.has_value());

        auto& msg = (*result)[0];
        auto* item = msg.getItem(di(10));
        REQUIRE(item != nullptr);

        auto sac = item->get<uint64_t>("SAC");
        auto sic = item->get<uint64_t>("SIC");
        REQUIRE(sac.value_or(0) == 77);
        REQUIRE(sic.value_or(0) == 88);
    }

    SECTION("roundtrip encoding") {
        std::vector<uint8_t> original = {0x80, 11, 22};
        DataBlock block(cat(222), original);

        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());

        auto encode_result = codec->encode((*decode_result)[0]);
        REQUIRE(encode_result.has_value());
        REQUIRE(*encode_result == original);
    }
}

// ============================================================================
// Format Auto-Detection Tests
// ============================================================================

TEST_CASE("Spec auto-detection roundtrip", "[integration][spec][auto]") {
    SECTION("auto-detects and loads ASTERIX JSON format") {
        auto result = SpecLoader::loadString(kAsterixJsonSpec, SpecFormat::Auto);
        REQUIRE(result.has_value());
        REQUIRE(result->size() >= 1);
        REQUIRE((*result)[0].source_format == SpecFormat::AsterixJson);
        REQUIRE((*result)[0].category == 221);
    }

    SECTION("auto-detects and loads XML format") {
        auto result = SpecLoader::loadString(kXmlSpec, SpecFormat::Auto);
        REQUIRE(result.has_value());
        REQUIRE(result->size() >= 1);
        REQUIRE((*result)[0].source_format == SpecFormat::AsterixXml);
        REQUIRE((*result)[0].category == 222);
    }
}

// ============================================================================
// Error Handling Tests
// ============================================================================

TEST_CASE("Spec loading error handling", "[integration][spec][error]") {
    SECTION("rejects invalid JSON") {
        auto result = SpecLoader::loadString("{ invalid json }", SpecFormat::AsterixJson);
        REQUIRE_FALSE(result.has_value());
    }

    SECTION("rejects invalid XML") {
        auto result = SpecLoader::loadString("<invalid>xml", SpecFormat::AsterixXml);
        // Should fail since no Asterix container
        REQUIRE_FALSE(result.has_value());
    }

    SECTION("codec rejects wrong category") {
        auto codec = loadCodecFromString(kAsterixJsonSpec, SpecFormat::AsterixJson);
        REQUIRE(codec != nullptr);

        std::vector<uint8_t> data = {0x80, 1, 2};
        DataBlock block(cat(99), data);  // Wrong category

        auto result = codec->decodeBlock(block);
        REQUIRE_FALSE(result.has_value());
    }

    SECTION("codec handles truncated data gracefully") {
        auto codec = loadCodecFromString(kAsterixJsonSpec, SpecFormat::AsterixJson);
        REQUIRE(codec != nullptr);

        std::vector<uint8_t> data = {0x80};  // FSPEC says I010 present, but no data
        DataBlock block(cat(221), data);

        auto result = codec->decodeBlock(block);
        // Codec handles truncated data gracefully - returns a result without crashing
        // May return empty or partial results depending on implementation
        REQUIRE(result.has_value());
    }

    SECTION("handles empty data block") {
        auto codec = loadCodecFromString(kAsterixJsonSpec, SpecFormat::AsterixJson);
        REQUIRE(codec != nullptr);

        std::vector<uint8_t> data = {};
        DataBlock block(cat(221), data);

        auto result = codec->decodeBlock(block);
        if (result.has_value()) {
            REQUIRE(result->empty());
        }
    }
}

// ============================================================================
// Multiple Messages in Block Tests
// ============================================================================

TEST_CASE("Spec roundtrip - Multiple messages in block", "[integration][spec][multi]") {
    auto codec = loadCodecFromString(kAsterixJsonSpec, SpecFormat::AsterixJson);
    REQUIRE(codec != nullptr);

    SECTION("decode multiple records") {
        // Two records: both have I010 (FRN 1)
        std::vector<uint8_t> data = {
            0x80, 1, 2,     // Record 1: SAC=1, SIC=2
            0x80, 3, 4      // Record 2: SAC=3, SIC=4
        };

        DataBlock block(cat(221), data);
        auto result = codec->decodeBlock(block);
        REQUIRE(result.has_value());
        REQUIRE(result->size() == 2);

        // Verify first record
        auto* item1 = (*result)[0].getItem(di(10));
        REQUIRE(item1 != nullptr);
        REQUIRE(item1->get<uint64_t>("SAC").value_or(0) == 1);
        REQUIRE(item1->get<uint64_t>("SIC").value_or(0) == 2);

        // Verify second record
        auto* item2 = (*result)[1].getItem(di(10));
        REQUIRE(item2 != nullptr);
        REQUIRE(item2->get<uint64_t>("SAC").value_or(0) == 3);
        REQUIRE(item2->get<uint64_t>("SIC").value_or(0) == 4);
    }
}

// ============================================================================
// SpecDocument API Tests
// ============================================================================

TEST_CASE("SpecDocument API integration", "[integration][spec][document]") {
    auto result = SpecLoader::loadString(kAsterixJsonSpec, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());
    REQUIRE(result->size() >= 1);
    auto& doc = (*result)[0];

    SECTION("getItem returns correct items") {
        REQUIRE(doc.getItem(10) != nullptr);
        REQUIRE(doc.getItem(140) != nullptr);
        REQUIRE(doc.getItem(999) == nullptr);
    }

    SECTION("hasItem reports correctly") {
        REQUIRE(doc.hasItem(10));
        REQUIRE(doc.hasItem(140));
        REQUIRE_FALSE(doc.hasItem(999));
    }

    SECTION("getItemByFrn maps correctly") {
        REQUIRE(doc.getItemByFrn(1)->number == 10);
        REQUIRE(doc.getItemByFrn(2)->number == 140);
        REQUIRE(doc.getItemByFrn(99) == nullptr);
    }

    SECTION("getFrnForItem reverse lookup works") {
        REQUIRE(doc.getFrnForItem(10) == 1);
        REQUIRE(doc.getFrnForItem(140) == 2);
        REQUIRE(doc.getFrnForItem(999) == 0);
    }

    SECTION("iterating items works") {
        size_t count = 0;
        for (const auto& [item_num, item_spec] : doc.items) {
            REQUIRE(item_num > 0);
            count++;
        }
        REQUIRE(count == 2);  // 2 items defined in kAsterixJsonSpec
    }
}

// ============================================================================
// GenericCodec Metadata Tests
// ============================================================================

TEST_CASE("GenericCodec metadata", "[integration][spec][codec]") {
    auto codec = loadCodecFromString(kAsterixJsonSpec, SpecFormat::AsterixJson);
    REQUIRE(codec != nullptr);

    SECTION("reports correct category") {
        REQUIRE(value(codec->category()) == 221);
    }

    SECTION("reports correct edition") {
        REQUIRE(codec->edition().major == 2);
        REQUIRE(codec->edition().minor == 0);
    }

    SECTION("provides data item definitions") {
        auto defs = codec->dataItemDefs();
        REQUIRE(defs.size() >= 2);

        // Check FRN mappings
        bool found_i010 = false;
        bool found_i140 = false;
        for (const auto& def : defs) {
            if (value(def.number) == 10) {
                found_i010 = true;
                REQUIRE(def.frn == frn(1));
            }
            if (value(def.number) == 140) {
                found_i140 = true;
                REQUIRE(def.frn == frn(2));
            }
        }
        REQUIRE(found_i010);
        REQUIRE(found_i140);
    }

    SECTION("provides access to underlying spec") {
        const auto& spec = codec->spec();
        REQUIRE(spec.category == 221);
        REQUIRE(spec.title == "ASTERIX Format Test");
    }
}

// ============================================================================
// Cross-Format Compatibility Tests
// ============================================================================

TEST_CASE("Cross-format spec compatibility", "[integration][spec][compat]") {
    // Both specs define item 10 (Data Source ID) with SAC/SIC fields
    // They should all decode the same binary data identically

    std::vector<uint8_t> common_data = {0x80, 42, 84};  // SAC=42, SIC=84

    SECTION("ASTERIX JSON format decodes correctly") {
        auto codec = loadCodecFromString(kAsterixJsonSpec, SpecFormat::AsterixJson);
        REQUIRE(codec != nullptr);

        DataBlock block(cat(221), common_data);
        auto result = codec->decodeBlock(block);
        REQUIRE(result.has_value());

        auto* item = (*result)[0].getItem(di(10));
        REQUIRE(item != nullptr);
        REQUIRE(item->get<uint64_t>("SAC").value_or(0) == 42);
        REQUIRE(item->get<uint64_t>("SIC").value_or(0) == 84);
    }

    SECTION("XML format decodes correctly") {
        auto codec = loadCodecFromString(kXmlSpec, SpecFormat::AsterixXml);
        REQUIRE(codec != nullptr);

        DataBlock block(cat(222), common_data);
        auto result = codec->decodeBlock(block);
        REQUIRE(result.has_value());

        auto* item = (*result)[0].getItem(di(10));
        REQUIRE(item != nullptr);
        REQUIRE(item->get<uint64_t>("SAC").value_or(0) == 42);
        REQUIRE(item->get<uint64_t>("SIC").value_or(0) == 84);
    }
}

// ============================================================================
// File I/O Tests (if test data directory exists)
// ============================================================================

TEST_CASE("Spec file loading", "[integration][spec][file]") {
    std::filesystem::path test_data_dir = TEST_DATA_DIR;

    SECTION("load from JSON file") {
        auto json_path = test_data_dir / "test_spec.json";
        if (std::filesystem::exists(json_path)) {
            auto result = SpecLoader::loadFile(json_path.string());
            REQUIRE(result.has_value());
            REQUIRE(result->size() >= 1);
            REQUIRE((*result)[0].category > 0);
        } else {
            SKIP("Test spec file not found: " + json_path.string());
        }
    }

    SECTION("load from XML file") {
        auto xml_path = test_data_dir / "test_spec.xml";
        if (std::filesystem::exists(xml_path)) {
            auto result = SpecLoader::loadFile(xml_path.string());
            REQUIRE(result.has_value());
            REQUIRE(result->size() >= 1);
            REQUIRE((*result)[0].category > 0);
        } else {
            SKIP("Test spec file not found: " + xml_path.string());
        }
    }

    SECTION("error on non-existent file") {
        auto result = SpecLoader::loadFile("/nonexistent/path/spec.json");
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::FileNotFound);
    }
}

// ============================================================================
// Byte-level Encoding/Decoding Verification Tests
// These tests verify the exact bytes produced by encoding and consumed by decoding
// to pinpoint any mismatches between encoder and decoder.
// ============================================================================

TEST_CASE("Byte-level: CAT008 item 010 (Group) encode/decode verification", "[byte-level][cat008]") {
    // Load CAT008 from extensive_categories.json
    std::filesystem::path test_file = "tests/data/extensive_categories.json";
    if (!std::filesystem::exists(test_file)) {
        test_file = std::filesystem::path(__FILE__).parent_path() / ".." / "data" / "extensive_categories.json";
    }
    REQUIRE(std::filesystem::exists(test_file));

    auto specs_result = SpecLoader::loadFile(test_file.string(), SpecFormat::AsterixJson);
    REQUIRE(specs_result.has_value());

    // Find CAT008
    const SpecDocument* cat8_spec = nullptr;
    for (const auto& spec : *specs_result) {
        if (spec.category == 8) {
            cat8_spec = &spec;
            break;
        }
    }
    REQUIRE(cat8_spec != nullptr);

    // Create codec from spec
    GenericCodec codec(cat8_spec->clone());

    // Verify item 010 structure
    const auto* item010_spec = cat8_spec->getItem(10);
    REQUIRE(item010_spec != nullptr);

    INFO("Item 010 variation type: " << static_cast<int>(item010_spec->variation.type));
    INFO("Item 010 bit_size: " << item010_spec->variation.bit_size);
    INFO("Item 010 fields count: " << item010_spec->variation.fields.size());

    REQUIRE(item010_spec->variation.type == VariationType::Group);
    REQUIRE(item010_spec->variation.bit_size == 16);  // SAC(8) + SIC(8)
    REQUIRE(item010_spec->variation.fields.size() == 2);
    REQUIRE(item010_spec->variation.fields[0].name == "SAC");
    REQUIRE(item010_spec->variation.fields[0].bit_size == 8);
    REQUIRE(item010_spec->variation.fields[1].name == "SIC");
    REQUIRE(item010_spec->variation.fields[1].bit_size == 8);

    // Create message with known SAC/SIC values
    MessageBuilder builder(cat(8));
    builder.setField(di(10), "SAC", static_cast<uint64_t>(0x12));
    builder.setField(di(10), "SIC", static_cast<uint64_t>(0x34));

    auto msg_result = builder.build();
    REQUIRE(msg_result.has_value());

    // Encode the message
    auto encode_result = codec.encode(*msg_result);
    REQUIRE(encode_result.has_value());

    // Verify encoded bytes
    // Expected format: [FSPEC: 0x80] [Item 010: SAC=0x12, SIC=0x34]
    // FSPEC: bit 7 set (FRN 1 = item 010 present), bit 0 clear (no FX)
    const auto& encoded = *encode_result;

    INFO("Encoded bytes (" << encoded.size() << " total):");
    std::string hex_dump;
    for (size_t i = 0; i < encoded.size(); ++i) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%02X ", encoded[i]);
        hex_dump += buf;
    }
    INFO(hex_dump);

    REQUIRE(encoded.size() == 3);  // 1 byte FSPEC + 2 bytes item 010
    CHECK(encoded[0] == 0x80);  // FSPEC: only FRN 1 set
    CHECK(encoded[1] == 0x12);  // SAC
    CHECK(encoded[2] == 0x34);  // SIC

    // Now decode and verify
    DataBlock block(cat(8), encoded);
    auto decode_result = codec.decodeBlock(block);
    REQUIRE(decode_result.has_value());
    REQUIRE(decode_result->size() == 1);

    const auto& decoded_msg = (*decode_result)[0];
    const auto* decoded_item010 = decoded_msg.getItem(di(10));
    REQUIRE(decoded_item010 != nullptr);

    auto decoded_sac = decoded_item010->get<uint64_t>("SAC");
    auto decoded_sic = decoded_item010->get<uint64_t>("SIC");

    REQUIRE(decoded_sac.has_value());
    REQUIRE(decoded_sic.has_value());
    CHECK(*decoded_sac == 0x12);
    CHECK(*decoded_sic == 0x34);
}

TEST_CASE("Byte-level: CAT008 item 000 (Element) encode/decode verification", "[byte-level][cat008]") {
    // Load CAT008
    std::filesystem::path test_file = "tests/data/extensive_categories.json";
    if (!std::filesystem::exists(test_file)) {
        test_file = std::filesystem::path(__FILE__).parent_path() / ".." / "data" / "extensive_categories.json";
    }
    REQUIRE(std::filesystem::exists(test_file));

    auto specs_result = SpecLoader::loadFile(test_file.string(), SpecFormat::AsterixJson);
    REQUIRE(specs_result.has_value());

    const SpecDocument* cat8_spec = nullptr;
    for (const auto& spec : *specs_result) {
        if (spec.category == 8) {
            cat8_spec = &spec;
            break;
        }
    }
    REQUIRE(cat8_spec != nullptr);

    GenericCodec codec(cat8_spec->clone());

    // Verify item 000 structure (Message Type - should be Element with 8 bits)
    const auto* item000_spec = cat8_spec->getItem(0);
    REQUIRE(item000_spec != nullptr);

    INFO("Item 000 variation type: " << static_cast<int>(item000_spec->variation.type));
    INFO("Item 000 bit_size: " << item000_spec->variation.bit_size);
    INFO("Item 000 fields count: " << item000_spec->variation.fields.size());

    // Element items should have a synthetic "value" field after parsing
    REQUIRE(item000_spec->variation.type == VariationType::Element);
    REQUIRE(item000_spec->variation.bit_size == 8);
    // After the synthetic field fix, Element items should have 1 field
    CHECK(item000_spec->variation.fields.size() >= 1);

    // Create message with item 010 (mandatory) and item 000
    MessageBuilder builder(cat(8));
    builder.setField(di(10), "SAC", static_cast<uint64_t>(0x11));
    builder.setField(di(10), "SIC", static_cast<uint64_t>(0x22));
    builder.setField(di(0), "value", static_cast<uint64_t>(0x01));  // Message type = 1 (Polar vector)

    auto msg_result = builder.build();
    REQUIRE(msg_result.has_value());

    auto encode_result = codec.encode(*msg_result);
    REQUIRE(encode_result.has_value());

    const auto& encoded = *encode_result;
    INFO("Encoded bytes (" << encoded.size() << " total):");
    std::string hex_dump;
    for (size_t i = 0; i < encoded.size(); ++i) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%02X ", encoded[i]);
        hex_dump += buf;
    }
    INFO(hex_dump);

    // Expected: FSPEC with FRN 1 (item 010) and FRN 2 (item 000) set
    // FSPEC byte: 0xC0 = 11000000 (bits 7 and 6 set, no FX)
    // Then item 010 (2 bytes) then item 000 (1 byte)
    REQUIRE(encoded.size() == 4);  // 1 FSPEC + 2 (item 010) + 1 (item 000)
    CHECK(encoded[0] == 0xC0);  // FSPEC: FRN 1 and FRN 2 set
    CHECK(encoded[1] == 0x11);  // SAC
    CHECK(encoded[2] == 0x22);  // SIC
    CHECK(encoded[3] == 0x01);  // Message type

    // Decode and verify
    DataBlock block(cat(8), encoded);
    auto decode_result = codec.decodeBlock(block);
    REQUIRE(decode_result.has_value());
    REQUIRE(decode_result->size() == 1);

    const auto& decoded_msg = (*decode_result)[0];

    auto* decoded_item010 = decoded_msg.getItem(di(10));
    REQUIRE(decoded_item010 != nullptr);
    CHECK(decoded_item010->get<uint64_t>("SAC").value_or(0) == 0x11);
    CHECK(decoded_item010->get<uint64_t>("SIC").value_or(0) == 0x22);

    auto* decoded_item000 = decoded_msg.getItem(di(0));
    REQUIRE(decoded_item000 != nullptr);
    // Element items store value under "value" field name
    auto msg_type = decoded_item000->get<uint64_t>("value");
    CHECK(msg_type.value_or(0) == 0x01);
}

TEST_CASE("Byte-level: CAT008 item 020 (Extended) encode/decode verification", "[byte-level][cat008]") {
    // Load CAT008
    std::filesystem::path test_file = "tests/data/extensive_categories.json";
    if (!std::filesystem::exists(test_file)) {
        test_file = std::filesystem::path(__FILE__).parent_path() / ".." / "data" / "extensive_categories.json";
    }
    REQUIRE(std::filesystem::exists(test_file));

    auto specs_result = SpecLoader::loadFile(test_file.string(), SpecFormat::AsterixJson);
    REQUIRE(specs_result.has_value());

    const SpecDocument* cat8_spec = nullptr;
    for (const auto& spec : *specs_result) {
        if (spec.category == 8) {
            cat8_spec = &spec;
            break;
        }
    }
    REQUIRE(cat8_spec != nullptr);

    GenericCodec codec(cat8_spec->clone());

    // Verify item 020 structure (Vector Qualifier - Extended type)
    const auto* item020_spec = cat8_spec->getItem(20);
    REQUIRE(item020_spec != nullptr);

    INFO("Item 020 variation type: " << static_cast<int>(item020_spec->variation.type));
    INFO("Item 020 bit_size: " << item020_spec->variation.bit_size);
    INFO("Item 020 fields count: " << item020_spec->variation.fields.size());
    INFO("Item 020 extensions count: " << item020_spec->variation.extensions.size());

    REQUIRE(item020_spec->variation.type == VariationType::Extended);

    // Log all primary fields
    for (size_t i = 0; i < item020_spec->variation.fields.size(); ++i) {
        const auto& f = item020_spec->variation.fields[i];
        INFO("  Primary field[" << i << "]: name=" << f.name << " bits=" << f.bit_size
             << " fx=" << f.is_fx << " spare=" << f.is_spare);
    }

    // Create message with only primary octet (no extensions)
    // Item 020 primary octet: ORG(1) + I(3) + S(3) + FX(1) = 8 bits
    // We'll set ORG=1, I=2, S=5 and FX=0
    MessageBuilder builder(cat(8));
    builder.setField(di(10), "SAC", static_cast<uint64_t>(0xAA));
    builder.setField(di(10), "SIC", static_cast<uint64_t>(0xBB));
    builder.setField(di(20), "ORG", static_cast<uint64_t>(1));
    builder.setField(di(20), "I", static_cast<uint64_t>(2));
    builder.setField(di(20), "S", static_cast<uint64_t>(5));

    auto msg_result = builder.build();
    REQUIRE(msg_result.has_value());

    auto encode_result = codec.encode(*msg_result);
    REQUIRE(encode_result.has_value());

    const auto& encoded = *encode_result;
    INFO("Encoded bytes (" << encoded.size() << " total):");
    std::string hex_dump;
    for (size_t i = 0; i < encoded.size(); ++i) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%02X ", encoded[i]);
        hex_dump += buf;
    }
    INFO(hex_dump);

    // Expected: FSPEC with FRN 1 (010) and FRN 3 (020) set = 0xA0 = 10100000
    // Item 010: 0xAA 0xBB
    // Item 020: Extended but no extension fields populated
    //   Primary: ORG(1)=1, I(3)=2, S(3)=5, FX(1)=0 (no extensions needed)
    //   Binary: 1 010 101 0 = 0xAA (with FX=0)
    // Total: 1 + 2 + 1 = 4 bytes (no extension bytes written)

    REQUIRE(encoded.size() == 4);
    CHECK(encoded[0] == 0xA0);  // FSPEC: FRN 1 and 3
    CHECK(encoded[1] == 0xAA);  // SAC
    CHECK(encoded[2] == 0xBB);  // SIC
    CHECK(encoded[3] == 0xAA);  // Item 020 primary: ORG=1, I=2, S=5, FX=0

    // Decode and verify
    DataBlock block(cat(8), encoded);
    auto decode_result = codec.decodeBlock(block);
    REQUIRE(decode_result.has_value());
    REQUIRE(decode_result->size() == 1);

    const auto& decoded_msg = (*decode_result)[0];
    auto* decoded_item020 = decoded_msg.getItem(di(20));
    REQUIRE(decoded_item020 != nullptr);

    CHECK(decoded_item020->get<uint64_t>("ORG").value_or(99) == 1);
    CHECK(decoded_item020->get<uint64_t>("I").value_or(99) == 2);
    CHECK(decoded_item020->get<uint64_t>("S").value_or(99) == 5);
}

TEST_CASE("Byte-level: CAT008 item 020 (Extended) with extension fields", "[byte-level][cat008][extended]") {
    // This test verifies that extension bytes ARE written when extension fields are populated
    std::filesystem::path test_file = "tests/data/extensive_categories.json";
    if (!std::filesystem::exists(test_file)) {
        test_file = std::filesystem::path(__FILE__).parent_path() / ".." / "data" / "extensive_categories.json";
    }
    REQUIRE(std::filesystem::exists(test_file));

    auto specs_result = SpecLoader::loadFile(test_file.string(), SpecFormat::AsterixJson);
    REQUIRE(specs_result.has_value());

    const SpecDocument* cat8_spec = nullptr;
    for (const auto& spec : *specs_result) {
        if (spec.category == 8) {
            cat8_spec = &spec;
            break;
        }
    }
    REQUIRE(cat8_spec != nullptr);

    GenericCodec codec(cat8_spec->clone());

    // Create message with primary AND extension fields
    // Item 020: Primary (ORG, I, S) + Extension (TST, ER)
    MessageBuilder builder(cat(8));
    builder.setField(di(10), "SAC", static_cast<uint64_t>(0xAA));
    builder.setField(di(10), "SIC", static_cast<uint64_t>(0xBB));
    builder.setField(di(20), "ORG", static_cast<uint64_t>(1));
    builder.setField(di(20), "I", static_cast<uint64_t>(2));
    builder.setField(di(20), "S", static_cast<uint64_t>(5));
    builder.setField(di(20), "TST", static_cast<uint64_t>(1));  // Extension field!
    builder.setField(di(20), "ER", static_cast<uint64_t>(0));

    auto msg_result = builder.build();
    REQUIRE(msg_result.has_value());

    auto encode_result = codec.encode(*msg_result);
    REQUIRE(encode_result.has_value());

    const auto& encoded = *encode_result;
    INFO("Encoded bytes (" << encoded.size() << " total):");
    std::string hex_dump;
    for (size_t i = 0; i < encoded.size(); ++i) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%02X ", encoded[i]);
        hex_dump += buf;
    }
    INFO(hex_dump);

    // Expected: With TST extension field populated:
    //   Primary: ORG(1)=1, I(3)=2, S(3)=5, FX(1)=1 -> 1 010 101 1 = 0xAB
    //   Extension: spare(5)=0, TST(1)=1, ER(1)=0, FX(1)=0 -> 00000 1 0 0 = 0x04
    // Total: 1 + 2 + 2 = 5 bytes

    REQUIRE(encoded.size() == 5);
    CHECK(encoded[0] == 0xA0);  // FSPEC: FRN 1 and 3
    CHECK(encoded[1] == 0xAA);  // SAC
    CHECK(encoded[2] == 0xBB);  // SIC
    CHECK(encoded[3] == 0xAB);  // Item 020 primary: ORG=1, I=2, S=5, FX=1
    CHECK(encoded[4] == 0x04);  // Item 020 extension: TST=1, ER=0, FX=0

    // Decode and verify
    DataBlock block(cat(8), encoded);
    auto decode_result = codec.decodeBlock(block);
    REQUIRE(decode_result.has_value());
    REQUIRE(decode_result->size() == 1);

    const auto& decoded_msg = (*decode_result)[0];
    auto* decoded_item020 = decoded_msg.getItem(di(20));
    REQUIRE(decoded_item020 != nullptr);

    CHECK(decoded_item020->get<uint64_t>("ORG").value_or(99) == 1);
    CHECK(decoded_item020->get<uint64_t>("I").value_or(99) == 2);
    CHECK(decoded_item020->get<uint64_t>("S").value_or(99) == 5);
    CHECK(decoded_item020->get<uint64_t>("TST").value_or(99) == 1);
    CHECK(decoded_item020->get<uint64_t>("ER").value_or(99) == 0);
}

// ============================================================================
// XML Format Comprehensive Roundtrip Tests
// These tests verify that XML-specified categories work correctly for all item types
// ============================================================================

// Comprehensive XML spec with all item types for roundtrip testing
constexpr std::string_view kComprehensiveXmlSpec = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="230" name="Comprehensive XML Test" ver="1.0">
        <DataItemDescription>
            <DataItem id="010" rule="mandatory">
                <DataItemName>Data Source Identifier</DataItemName>
                <DataItemFormat>
                    <Fixed length="2">
                        <Bits from="16" to="9">
                            <BitsShortName>SAC</BitsShortName>
                        </Bits>
                        <Bits from="8" to="1">
                            <BitsShortName>SIC</BitsShortName>
                        </Bits>
                    </Fixed>
                </DataItemFormat>
            </DataItem>
            <DataItem id="020" rule="optional">
                <DataItemName>Target Report Descriptor</DataItemName>
                <DataItemFormat>
                    <Variable>
                        <Fixed length="1">
                            <Bits from="8" to="6">
                                <BitsShortName>TYP</BitsShortName>
                            </Bits>
                            <Bits from="5" to="3">
                                <BitsShortName>DCR</BitsShortName>
                            </Bits>
                            <Bits bit="2">
                                <BitsShortName>CHN</BitsShortName>
                            </Bits>
                            <Bits bit="1" fx="1">
                                <BitsShortName>FX</BitsShortName>
                            </Bits>
                        </Fixed>
                        <Fixed length="1">
                            <Bits from="8" to="2">
                                <BitsShortName>spare</BitsShortName>
                                <BitsConst>0</BitsConst>
                            </Bits>
                            <Bits bit="1" fx="1">
                                <BitsShortName>FX</BitsShortName>
                            </Bits>
                        </Fixed>
                    </Variable>
                </DataItemFormat>
            </DataItem>
            <DataItem id="030" rule="optional">
                <DataItemName>Time of Day</DataItemName>
                <DataItemFormat>
                    <Fixed length="3">
                        <Bits from="24" to="1" encode="unsigned">
                            <BitsShortName>ToD</BitsShortName>
                            <BitsUnit scale="0.0078125">s</BitsUnit>
                        </Bits>
                    </Fixed>
                </DataItemFormat>
            </DataItem>
            <DataItem id="040" rule="optional">
                <DataItemName>Cartesian Position</DataItemName>
                <DataItemFormat>
                    <Fixed length="4">
                        <Bits from="32" to="17" encode="signed">
                            <BitsShortName>X</BitsShortName>
                            <BitsUnit scale="0.0078125">NM</BitsUnit>
                        </Bits>
                        <Bits from="16" to="1" encode="signed">
                            <BitsShortName>Y</BitsShortName>
                            <BitsUnit scale="0.0078125">NM</BitsUnit>
                        </Bits>
                    </Fixed>
                </DataItemFormat>
            </DataItem>
            <DataItem id="050" rule="optional">
                <DataItemName>Flight Level</DataItemName>
                <DataItemFormat>
                    <Fixed length="2">
                        <Bits bit="16">
                            <BitsShortName>V</BitsShortName>
                        </Bits>
                        <Bits bit="15">
                            <BitsShortName>G</BitsShortName>
                        </Bits>
                        <Bits from="14" to="1" encode="signed">
                            <BitsShortName>FL</BitsShortName>
                            <BitsUnit scale="0.25">FL</BitsUnit>
                        </Bits>
                    </Fixed>
                </DataItemFormat>
            </DataItem>
            <DataItem id="060" rule="optional">
                <DataItemName>Track Quality</DataItemName>
                <DataItemFormat>
                    <Repetitive>
                        <Fixed length="2">
                            <Bits from="16" to="9">
                                <BitsShortName>TYP</BitsShortName>
                            </Bits>
                            <Bits from="8" to="1">
                                <BitsShortName>VAL</BitsShortName>
                            </Bits>
                        </Fixed>
                    </Repetitive>
                </DataItemFormat>
            </DataItem>
        </DataItemDescription>
        <UAP>
            <UAPItem frn="1">010</UAPItem>
            <UAPItem frn="2">020</UAPItem>
            <UAPItem frn="3">030</UAPItem>
            <UAPItem frn="4">040</UAPItem>
            <UAPItem frn="5">050</UAPItem>
            <UAPItem frn="6">060</UAPItem>
        </UAP>
    </Category>
</Asterix>
)xml";

TEST_CASE("XML Format: Fixed item (Group) roundtrip", "[xml][roundtrip][group]") {
    auto codec = loadCodecFromString(kComprehensiveXmlSpec, SpecFormat::AsterixXml);
    REQUIRE(codec != nullptr);
    REQUIRE(value(codec->category()) == 230);

    SECTION("encode and decode SAC/SIC") {
        MessageBuilder builder(cat(230));
        builder.setField(di(10), "SAC", static_cast<uint64_t>(0x12));
        builder.setField(di(10), "SIC", static_cast<uint64_t>(0x34));

        auto msg_result = builder.build();
        REQUIRE(msg_result.has_value());

        auto encode_result = codec->encode(*msg_result);
        REQUIRE(encode_result.has_value());

        const auto& encoded = *encode_result;
        REQUIRE(encoded.size() == 3);  // FSPEC + 2 bytes
        CHECK(encoded[0] == 0x80);     // FSPEC: FRN 1 only
        CHECK(encoded[1] == 0x12);     // SAC
        CHECK(encoded[2] == 0x34);     // SIC

        // Decode and verify
        DataBlock block(cat(230), encoded);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        auto* item = (*decode_result)[0].getItem(di(10));
        REQUIRE(item != nullptr);
        CHECK(item->get<uint64_t>("SAC").value_or(0) == 0x12);
        CHECK(item->get<uint64_t>("SIC").value_or(0) == 0x34);
    }

    SECTION("roundtrip preserves exact bytes") {
        std::vector<uint8_t> original = {0x80, 0xAB, 0xCD};
        DataBlock block(cat(230), original);

        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());

        auto encode_result = codec->encode((*decode_result)[0]);
        REQUIRE(encode_result.has_value());
        CHECK(*encode_result == original);
    }
}

TEST_CASE("XML Format: Extended item (Variable) roundtrip", "[xml][roundtrip][extended]") {
    auto codec = loadCodecFromString(kComprehensiveXmlSpec, SpecFormat::AsterixXml);
    REQUIRE(codec != nullptr);

    SECTION("single octet without extension (FX=0)") {
        // FSPEC: FRN 1 and FRN 2 = 0xC0
        // Item 010: SAC=0x11, SIC=0x22
        // Item 020: TYP=3, DCR=5, CHN=1, FX=0 -> binary: 011 101 1 0 = 0x76
        std::vector<uint8_t> data = {0xC0, 0x11, 0x22, 0x76};

        DataBlock block(cat(230), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        auto& msg = (*decode_result)[0];
        auto* item020 = msg.getItem(di(20));
        REQUIRE(item020 != nullptr);
        CHECK(item020->get<uint64_t>("TYP").value_or(99) == 3);
        CHECK(item020->get<uint64_t>("DCR").value_or(99) == 5);
        CHECK(item020->get<uint64_t>("CHN").value_or(99) == 1);
        CHECK(item020->raw_data.size() == 1);

        // Re-encode and verify
        auto encode_result = codec->encode(msg);
        REQUIRE(encode_result.has_value());
        CHECK(*encode_result == data);
    }

    SECTION("extended with FX=1") {
        // Item 020 with extension: TYP=7, DCR=0, CHN=0, FX=1, then extension with FX=0
        // Primary: 111 000 0 1 = 0xE1
        // Extension: 0000000 0 = 0x00
        std::vector<uint8_t> data = {0xC0, 0x11, 0x22, 0xE1, 0x00};

        DataBlock block(cat(230), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        auto& msg = (*decode_result)[0];
        auto* item020 = msg.getItem(di(20));
        REQUIRE(item020 != nullptr);
        CHECK(item020->get<uint64_t>("TYP").value_or(99) == 7);
        CHECK(item020->raw_data.size() == 2);

        // Re-encode and verify
        auto encode_result = codec->encode(msg);
        REQUIRE(encode_result.has_value());
        CHECK(*encode_result == data);
    }
}

TEST_CASE("XML Format: Signed quantity roundtrip", "[xml][roundtrip][signed]") {
    auto codec = loadCodecFromString(kComprehensiveXmlSpec, SpecFormat::AsterixXml);
    REQUIRE(codec != nullptr);

    SECTION("positive signed values") {
        // Item 040 (Cartesian Position): X=100 NM, Y=50 NM
        // X: 100 / 0.0078125 = 12800 = 0x3200 (positive 16-bit signed)
        // Y: 50 / 0.0078125 = 6400 = 0x1900 (positive 16-bit signed)
        std::vector<uint8_t> data = {0x10, 0x32, 0x00, 0x19, 0x00};  // FSPEC=FRN4, X=0x3200, Y=0x1900

        DataBlock block(cat(230), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        auto& msg = (*decode_result)[0];
        auto* item040 = msg.getItem(di(40));
        REQUIRE(item040 != nullptr);

        auto x = item040->get<double>("X");
        auto y = item040->get<double>("Y");
        REQUIRE(x.has_value());
        REQUIRE(y.has_value());
        CHECK(*x == Approx(100.0).margin(0.1));
        CHECK(*y == Approx(50.0).margin(0.1));

        // Re-encode and verify
        auto encode_result = codec->encode(msg);
        REQUIRE(encode_result.has_value());
        CHECK(*encode_result == data);
    }

    SECTION("negative signed values") {
        // Item 040: X=-50 NM, Y=-100 NM
        // X: -50 / 0.0078125 = -6400 = 0xE700 (16-bit two's complement)
        // Y: -100 / 0.0078125 = -12800 = 0xCE00 (16-bit two's complement)
        std::vector<uint8_t> data = {0x10, 0xE7, 0x00, 0xCE, 0x00};

        DataBlock block(cat(230), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        auto& msg = (*decode_result)[0];
        auto* item040 = msg.getItem(di(40));
        REQUIRE(item040 != nullptr);

        auto x = item040->get<double>("X");
        auto y = item040->get<double>("Y");
        REQUIRE(x.has_value());
        REQUIRE(y.has_value());
        CHECK(*x == Approx(-50.0).margin(0.1));
        CHECK(*y == Approx(-100.0).margin(0.1));

        // Re-encode and verify
        auto encode_result = codec->encode(msg);
        REQUIRE(encode_result.has_value());
        CHECK(*encode_result == data);
    }

    SECTION("signed Flight Level field") {
        // Item 050: V=0, G=0, FL=-10.0
        // FL: -10.0 / 0.25 = -40 = 0x3FD8 as 14-bit two's complement
        // Full 16-bit: V(0) G(0) FL(14-bit) = 0x3FD8
        std::vector<uint8_t> data = {0x08, 0x3F, 0xD8};  // FSPEC=FRN5

        DataBlock block(cat(230), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        auto& msg = (*decode_result)[0];
        auto* item050 = msg.getItem(di(50));
        REQUIRE(item050 != nullptr);

        auto fl = item050->get<double>("FL");
        REQUIRE(fl.has_value());
        CHECK(*fl == Approx(-10.0).margin(0.1));
    }
}

TEST_CASE("XML Format: Repetitive item roundtrip", "[xml][roundtrip][repetitive]") {
    auto codec = loadCodecFromString(kComprehensiveXmlSpec, SpecFormat::AsterixXml);
    REQUIRE(codec != nullptr);

    SECTION("zero repetitions") {
        // Item 060 with REP=0
        std::vector<uint8_t> data = {0x84, 0x11, 0x22, 0x00};  // FSPEC=FRN1+FRN6, I010, REP=0

        DataBlock block(cat(230), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        auto& msg = (*decode_result)[0];
        auto* item060 = msg.getItem(di(60));
        REQUIRE(item060 != nullptr);
        CHECK(item060->get<uint64_t>("REP").value_or(99) == 0);
    }

    SECTION("multiple repetitions") {
        // Item 060 with REP=3, each repetition is 2 bytes (TYP + VAL)
        std::vector<uint8_t> data = {
            0x84,              // FSPEC: FRN 1 and 6
            0x11, 0x22,        // Item 010: SAC/SIC
            0x03,              // REP = 3
            0x01, 0x10,        // Rep 1: TYP=1, VAL=16
            0x02, 0x20,        // Rep 2: TYP=2, VAL=32
            0x03, 0x30         // Rep 3: TYP=3, VAL=48
        };

        DataBlock block(cat(230), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        auto& msg = (*decode_result)[0];
        auto* item060 = msg.getItem(di(60));
        REQUIRE(item060 != nullptr);
        CHECK(item060->get<uint64_t>("REP").value_or(0) == 3);
        CHECK(item060->raw_data.size() == 7);  // 1 counter + 3*2 data bytes

        // Re-encode and verify
        auto encode_result = codec->encode(msg);
        REQUIRE(encode_result.has_value());
        CHECK(*encode_result == data);
    }
}

TEST_CASE("XML Format: Multiple items in single message", "[xml][roundtrip][multi-item]") {
    auto codec = loadCodecFromString(kComprehensiveXmlSpec, SpecFormat::AsterixXml);
    REQUIRE(codec != nullptr);

    SECTION("all item types together") {
        // Create message with items 010, 020, 030, 040, 050
        MessageBuilder builder(cat(230));
        builder.setField(di(10), "SAC", static_cast<uint64_t>(0xAA));
        builder.setField(di(10), "SIC", static_cast<uint64_t>(0xBB));
        builder.setField(di(20), "TYP", static_cast<uint64_t>(5));
        builder.setField(di(20), "DCR", static_cast<uint64_t>(3));
        builder.setField(di(20), "CHN", static_cast<uint64_t>(1));
        // ToD: 1000 seconds = 1000 / 0.0078125 = 128000 = 0x01F400
        builder.setField(di(30), "ToD", 1000.0);
        builder.setField(di(40), "X", 25.0);
        builder.setField(di(40), "Y", -25.0);
        builder.setField(di(50), "V", static_cast<uint64_t>(0));
        builder.setField(di(50), "G", static_cast<uint64_t>(0));
        builder.setField(di(50), "FL", 350.0);  // FL 350

        auto msg_result = builder.build();
        REQUIRE(msg_result.has_value());

        auto encode_result = codec->encode(*msg_result);
        REQUIRE(encode_result.has_value());

        // Decode and verify all fields roundtrip correctly
        DataBlock block(cat(230), *encode_result);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        auto& msg = (*decode_result)[0];

        // Verify I010
        auto* i010 = msg.getItem(di(10));
        REQUIRE(i010 != nullptr);
        CHECK(i010->get<uint64_t>("SAC").value_or(0) == 0xAA);
        CHECK(i010->get<uint64_t>("SIC").value_or(0) == 0xBB);

        // Verify I020
        auto* i020 = msg.getItem(di(20));
        REQUIRE(i020 != nullptr);
        CHECK(i020->get<uint64_t>("TYP").value_or(0) == 5);
        CHECK(i020->get<uint64_t>("DCR").value_or(0) == 3);
        CHECK(i020->get<uint64_t>("CHN").value_or(0) == 1);

        // Verify I030 (ToD)
        auto* i030 = msg.getItem(di(30));
        REQUIRE(i030 != nullptr);
        auto tod = i030->get<double>("ToD");
        REQUIRE(tod.has_value());
        CHECK(*tod == Approx(1000.0).margin(1.0));

        // Verify I040 (signed position)
        auto* i040 = msg.getItem(di(40));
        REQUIRE(i040 != nullptr);
        auto x = i040->get<double>("X");
        auto y = i040->get<double>("Y");
        REQUIRE(x.has_value());
        REQUIRE(y.has_value());
        CHECK(*x == Approx(25.0).margin(0.1));
        CHECK(*y == Approx(-25.0).margin(0.1));

        // Verify I050 (signed FL)
        auto* i050 = msg.getItem(di(50));
        REQUIRE(i050 != nullptr);
        auto fl = i050->get<double>("FL");
        REQUIRE(fl.has_value());
        CHECK(*fl == Approx(350.0).margin(0.1));
    }
}

TEST_CASE("XML vs JSON Format: Cross-format consistency", "[xml][json][consistency]") {
    // This test verifies that XML and JSON parsers produce equivalent results
    // for the same category definition

    // Load extensive_categories from both XML and JSON
    std::filesystem::path test_data_dir = "tests/data";
    if (!std::filesystem::exists(test_data_dir)) {
        test_data_dir = std::filesystem::path(__FILE__).parent_path() / ".." / "data";
    }

    auto xml_path = test_data_dir / "extensive_categories.xml";
    auto json_path = test_data_dir / "extensive_categories.json";

    if (!std::filesystem::exists(xml_path) || !std::filesystem::exists(json_path)) {
        SKIP("Test data files not found");
    }

    auto xml_result = SpecLoader::loadFile(xml_path.string(), SpecFormat::AsterixXml);
    auto json_result = SpecLoader::loadFile(json_path.string(), SpecFormat::AsterixJson);

    REQUIRE(xml_result.has_value());
    REQUIRE(json_result.has_value());

    SECTION("CAT001 structure matches") {
        const SpecDocument* xml_cat1 = nullptr;
        const SpecDocument* json_cat1 = nullptr;

        for (const auto& spec : *xml_result) {
            if (spec.category == 1) { xml_cat1 = &spec; break; }
        }
        for (const auto& spec : *json_result) {
            if (spec.category == 1) { json_cat1 = &spec; break; }
        }

        if (xml_cat1 && json_cat1) {
            // Compare item 010 (SAC/SIC)
            auto* xml_i010 = xml_cat1->getItem(10);
            auto* json_i010 = json_cat1->getItem(10);

            REQUIRE(xml_i010 != nullptr);
            REQUIRE(json_i010 != nullptr);

            CHECK(xml_i010->variation.type == json_i010->variation.type);
            CHECK(xml_i010->variation.bit_size == json_i010->variation.bit_size);
            CHECK(xml_i010->variation.fields.size() == json_i010->variation.fields.size());

            if (!xml_i010->variation.fields.empty() && !json_i010->variation.fields.empty()) {
                CHECK(xml_i010->variation.fields[0].name == json_i010->variation.fields[0].name);
                CHECK(xml_i010->variation.fields[0].bit_size == json_i010->variation.fields[0].bit_size);
            }
        }
    }

    SECTION("same binary data decodes identically") {
        const SpecDocument* xml_cat1 = nullptr;
        const SpecDocument* json_cat1 = nullptr;

        for (const auto& spec : *xml_result) {
            if (spec.category == 1) { xml_cat1 = &spec; break; }
        }
        for (const auto& spec : *json_result) {
            if (spec.category == 1) { json_cat1 = &spec; break; }
        }

        if (xml_cat1 && json_cat1) {
            GenericCodec xml_codec(xml_cat1->clone());
            GenericCodec json_codec(json_cat1->clone());

            // Simple I010 message: SAC=0x42, SIC=0x84
            std::vector<uint8_t> data = {0x80, 0x42, 0x84};
            DataBlock block(cat(1), data);

            auto xml_decode = xml_codec.decodeBlock(block);
            auto json_decode = json_codec.decodeBlock(block);

            REQUIRE(xml_decode.has_value());
            REQUIRE(json_decode.has_value());
            REQUIRE(xml_decode->size() == json_decode->size());

            if (!xml_decode->empty()) {
                auto* xml_item = (*xml_decode)[0].getItem(di(10));
                auto* json_item = (*json_decode)[0].getItem(di(10));

                REQUIRE(xml_item != nullptr);
                REQUIRE(json_item != nullptr);

                CHECK(xml_item->get<uint64_t>("SAC") == json_item->get<uint64_t>("SAC"));
                CHECK(xml_item->get<uint64_t>("SIC") == json_item->get<uint64_t>("SIC"));
            }
        }
    }

    SECTION("CAT020 I090 FL field properties match") {
        // This specifically tests the Flight Level field which uses signed quantity encoding
        const SpecDocument* xml_cat20 = nullptr;
        const SpecDocument* json_cat20 = nullptr;

        for (const auto& spec : *xml_result) {
            if (spec.category == 20) { xml_cat20 = &spec; break; }
        }
        for (const auto& spec : *json_result) {
            if (spec.category == 20) { json_cat20 = &spec; break; }
        }

        if (xml_cat20 && json_cat20) {
            auto* xml_i090 = xml_cat20->getItem(90);
            auto* json_i090 = json_cat20->getItem(90);

            REQUIRE(xml_i090 != nullptr);
            REQUIRE(json_i090 != nullptr);

            // Check overall item structure
            CHECK(xml_i090->variation.type == json_i090->variation.type);
            CHECK(xml_i090->variation.bit_size == json_i090->variation.bit_size);

            // Find the FL field in both specs
            const FieldSpec* xml_fl = nullptr;
            const FieldSpec* json_fl = nullptr;

            for (const auto& field : xml_i090->variation.fields) {
                if (field.name == "FL") { xml_fl = &field; break; }
            }
            for (const auto& field : json_i090->variation.fields) {
                if (field.name == "FL") { json_fl = &field; break; }
            }

            REQUIRE(xml_fl != nullptr);
            REQUIRE(json_fl != nullptr);

            // Check FL field properties - these are critical for signed encoding
            INFO("XML FL: bit_size=" << xml_fl->bit_size
                 << ", is_signed=" << xml_fl->content.is_signed
                 << ", lsb=" << xml_fl->content.lsb
                 << ", type=" << static_cast<int>(xml_fl->content.type));
            INFO("JSON FL: bit_size=" << json_fl->bit_size
                 << ", is_signed=" << json_fl->content.is_signed
                 << ", lsb=" << json_fl->content.lsb
                 << ", type=" << static_cast<int>(json_fl->content.type));

            CHECK(xml_fl->bit_size == json_fl->bit_size);
            CHECK(xml_fl->bit_size == 14);  // FL is 14 bits

            CHECK(xml_fl->content.is_signed == json_fl->content.is_signed);
            CHECK(xml_fl->content.is_signed == true);  // FL is signed

            CHECK(xml_fl->content.lsb == json_fl->content.lsb);
            CHECK(xml_fl->content.lsb == Catch::Approx(0.25));  // FL LSB is 0.25

            CHECK(xml_fl->content.type == json_fl->content.type);
            CHECK(xml_fl->content.type == ContentType::Quantity);  // FL is a quantity
        } else {
            WARN("CAT020 not found in both XML and JSON specs - skipping FL comparison");
        }
    }

    SECTION("CAT020 signed FL encodes/decodes correctly") {
        // Test actual encoding/decoding of a signed FL value
        const SpecDocument* xml_cat20 = nullptr;
        const SpecDocument* json_cat20 = nullptr;

        for (const auto& spec : *xml_result) {
            if (spec.category == 20) { xml_cat20 = &spec; break; }
        }
        for (const auto& spec : *json_result) {
            if (spec.category == 20) { json_cat20 = &spec; break; }
        }

        if (xml_cat20 && json_cat20) {
            GenericCodec xml_codec(xml_cat20->clone());
            GenericCodec json_codec(json_cat20->clone());

            // Build a message with signed FL = -100.0 (negative flight level)
            MessageBuilder builder(cat(20));
            builder.setDataSource(1, 1);
            builder.setField(di(90), "V", 0ULL);
            builder.setField(di(90), "G", 0ULL);
            builder.setField(di(90), "FL", -100.0);  // Negative FL

            auto msg_result = builder.build();
            REQUIRE(msg_result.has_value());

            // Encode with XML codec
            auto xml_encoded = xml_codec.encodeBlock(std::span(&*msg_result, 1));
            REQUIRE(xml_encoded.has_value());

            // Decode with XML codec
            auto xml_decoded = xml_codec.decodeBlock(*xml_encoded);
            REQUIRE(xml_decoded.has_value());
            REQUIRE(!xml_decoded->empty());

            auto* xml_fl_item = (*xml_decoded)[0].getItem(di(90));
            REQUIRE(xml_fl_item != nullptr);
            auto xml_fl_val = xml_fl_item->get<double>("FL");
            REQUIRE(xml_fl_val.has_value());
            CHECK(*xml_fl_val == Catch::Approx(-100.0).margin(0.01));

            // Encode with JSON codec
            auto json_encoded = json_codec.encodeBlock(std::span(&*msg_result, 1));
            REQUIRE(json_encoded.has_value());

            // Decode with JSON codec
            auto json_decoded = json_codec.decodeBlock(*json_encoded);
            REQUIRE(json_decoded.has_value());
            REQUIRE(!json_decoded->empty());

            auto* json_fl_item = (*json_decoded)[0].getItem(di(90));
            REQUIRE(json_fl_item != nullptr);
            auto json_fl_val = json_fl_item->get<double>("FL");
            REQUIRE(json_fl_val.has_value());
            CHECK(*json_fl_val == Catch::Approx(-100.0).margin(0.01));

            // Cross-decode: XML encoded -> JSON decoded (and vice versa)
            auto cross_decoded = json_codec.decodeBlock(*xml_encoded);
            if (cross_decoded.has_value() && !cross_decoded->empty()) {
                auto* cross_fl_item = (*cross_decoded)[0].getItem(di(90));
                if (cross_fl_item) {
                    auto cross_fl_val = cross_fl_item->get<double>("FL");
                    if (cross_fl_val.has_value()) {
                        CHECK(*cross_fl_val == Catch::Approx(-100.0).margin(0.01));
                    }
                }
            }
        } else {
            WARN("CAT020 not found in both specs - skipping encode/decode test");
        }
    }
}

TEST_CASE("XML Format: File loading extensive categories", "[xml][file][extensive]") {
    std::filesystem::path xml_path = "tests/data/extensive_categories.xml";
    if (!std::filesystem::exists(xml_path)) {
        xml_path = std::filesystem::path(__FILE__).parent_path() / ".." / "data" / "extensive_categories.xml";
    }

    if (!std::filesystem::exists(xml_path)) {
        SKIP("extensive_categories.xml not found");
    }

    auto result = SpecLoader::loadFile(xml_path.string(), SpecFormat::AsterixXml);
    REQUIRE(result.has_value());
    REQUIRE(result->size() > 0);

    SECTION("loads multiple categories") {
        INFO("Loaded " << result->size() << " categories from XML");
        CHECK(result->size() >= 5);  // Should have at least 5 categories

        // Check that CAT001 is loaded
        bool found_cat1 = false;
        for (const auto& spec : *result) {
            if (spec.category == 1) {
                found_cat1 = true;
                CHECK(spec.source_format == SpecFormat::AsterixXml);
                CHECK(!spec.title.empty());
                break;
            }
        }
        CHECK(found_cat1);
    }

    SECTION("CAT001 Fixed item roundtrip from XML file") {
        const SpecDocument* cat1 = nullptr;
        for (const auto& spec : *result) {
            if (spec.category == 1) {
                cat1 = &spec;
                break;
            }
        }
        REQUIRE(cat1 != nullptr);

        GenericCodec codec(cat1->clone());

        // Create a simple message
        MessageBuilder builder(cat(1));
        builder.setField(di(10), "SAC", static_cast<uint64_t>(0x55));
        builder.setField(di(10), "SIC", static_cast<uint64_t>(0xAA));

        auto msg = builder.build();
        REQUIRE(msg.has_value());

        auto encoded = codec.encode(*msg);
        REQUIRE(encoded.has_value());

        DataBlock block(cat(1), *encoded);
        auto decoded = codec.decodeBlock(block);
        REQUIRE(decoded.has_value());
        REQUIRE(decoded->size() == 1);

        auto* item = (*decoded)[0].getItem(di(10));
        REQUIRE(item != nullptr);
        CHECK(item->get<uint64_t>("SAC").value_or(0) == 0x55);
        CHECK(item->get<uint64_t>("SIC").value_or(0) == 0xAA);
    }

    SECTION("CAT001 Extended item (Variable) roundtrip from XML file") {
        const SpecDocument* cat1 = nullptr;
        for (const auto& spec : *result) {
            if (spec.category == 1) {
                cat1 = &spec;
                break;
            }
        }
        REQUIRE(cat1 != nullptr);

        // Check that item 020 is Extended type
        const auto* item020_spec = cat1->getItem(20);
        if (item020_spec) {
            INFO("Item 020 type: " << static_cast<int>(item020_spec->variation.type));
            CHECK(item020_spec->variation.type == VariationType::Extended);

            GenericCodec codec(cat1->clone());

            // Decode a message with Extended item
            // Item 020 in CAT001 is Target Report Descriptor
            std::vector<uint8_t> data = {0xC0, 0x55, 0xAA, 0x10};  // FSPEC, I010, I020 (1 byte, FX=0)

            DataBlock block(cat(1), data);
            auto decoded = codec.decodeBlock(block);
            REQUIRE(decoded.has_value());
            REQUIRE(decoded->size() == 1);

            auto* item020 = (*decoded)[0].getItem(di(20));
            REQUIRE(item020 != nullptr);
            CHECK(item020->raw_data.size() >= 1);

            // Re-encode and verify bytes match
            auto encoded = codec.encode((*decoded)[0]);
            REQUIRE(encoded.has_value());
            CHECK(*encoded == data);
        }
    }
}

TEST_CASE("Byte-level: CAT008 item 034 (Repetitive) encode/decode verification", "[byte-level][cat008][repetitive]") {
    // Load CAT008
    std::filesystem::path test_file = "tests/data/extensive_categories.json";
    if (!std::filesystem::exists(test_file)) {
        test_file = std::filesystem::path(__FILE__).parent_path() / ".." / "data" / "extensive_categories.json";
    }
    REQUIRE(std::filesystem::exists(test_file));

    auto specs_result = SpecLoader::loadFile(test_file.string(), SpecFormat::AsterixJson);
    REQUIRE(specs_result.has_value());

    const SpecDocument* cat8_spec = nullptr;
    for (const auto& spec : *specs_result) {
        if (spec.category == 8) {
            cat8_spec = &spec;
            break;
        }
    }
    REQUIRE(cat8_spec != nullptr);

    GenericCodec codec(cat8_spec->clone());

    // Verify item 034 structure (Sequence of Polar Vectors - Repetitive)
    const auto* item034_spec = cat8_spec->getItem(34);
    REQUIRE(item034_spec != nullptr);

    INFO("Item 034 variation type: " << static_cast<int>(item034_spec->variation.type));
    INFO("Item 034 counter_bits: " << static_cast<int>(item034_spec->variation.counter_bits));
    INFO("Item 034 repetitive_item_size: " << item034_spec->variation.repetitive_item_size);

    REQUIRE(item034_spec->variation.type == VariationType::Repetitive);
    // RepetitiveRegular with byteSize=1 means 8-bit counter
    CHECK(item034_spec->variation.counter_bits == 8);

    if (item034_spec->variation.repeated_item) {
        INFO("Item 034 repeated_item type: " << static_cast<int>(item034_spec->variation.repeated_item->type));
        INFO("Item 034 repeated_item bit_size: " << item034_spec->variation.repeated_item->bit_size);
        INFO("Item 034 repeated_item fields count: " << item034_spec->variation.repeated_item->fields.size());
        for (size_t i = 0; i < item034_spec->variation.repeated_item->fields.size(); ++i) {
            const auto& f = item034_spec->variation.repeated_item->fields[i];
            INFO("  Repeated field[" << i << "]: name=" << f.name << " bits=" << f.bit_size);
        }
    }

    // Create message with item 010 (mandatory) and item 034 (repetitive)
    // Use MessageBuilder API for repetitive encoding
    MessageBuilder builder(cat(8));
    builder.setField(di(10), "SAC", static_cast<uint64_t>(0x55));
    builder.setField(di(10), "SIC", static_cast<uint64_t>(0x66));

    // From the spec, each repetition is a Group with STR(8) + ENDR(8) + AZ(16) = 32 bits = 4 bytes
    // We'll encode 2 repetitions using the MessageBuilder API
    builder.setRepetitionCount(di(34), 2);

    // First repetition: STR=0x11, ENDR=0x22, AZ with engineering value
    // AZ has scale 360/65536 deg/LSB
    // Using 72.0 degrees which encodes to a specific raw value
    builder.setRepetition(di(34), 0, "STR", static_cast<uint64_t>(0x11));
    builder.setRepetition(di(34), 0, "ENDR", static_cast<uint64_t>(0x22));
    builder.setRepetition(di(34), 0, "AZ", 72.0);

    // Second repetition: STR=0x55, ENDR=0x66, AZ with engineering value
    // Using 168.0 degrees which encodes to a specific raw value
    builder.setRepetition(di(34), 1, "STR", static_cast<uint64_t>(0x55));
    builder.setRepetition(di(34), 1, "ENDR", static_cast<uint64_t>(0x66));
    builder.setRepetition(di(34), 1, "AZ", 168.0);

    auto msg_result = builder.build();
    REQUIRE(msg_result.has_value());

    auto encode_result = codec.encode(*msg_result);
    REQUIRE(encode_result.has_value());

    const auto& encoded = *encode_result;
    INFO("Encoded bytes (" << encoded.size() << " total):");
    std::string hex_dump;
    for (size_t i = 0; i < encoded.size(); ++i) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%02X ", encoded[i]);
        hex_dump += buf;
    }
    INFO(hex_dump);

    // Expected: FSPEC with FRN 1 (010) and FRN 5 (034) set
    // Looking at CAT008 UAP: FRN1=010, FRN2=000, FRN3=020, FRN4=036, FRN5=034
    // FSPEC byte: FRN1 + FRN5 = 10001000 = 0x88
    // Then item 010 (2 bytes) then item 034 (9 bytes: 1 counter + 2*4 data)
    // Total: 1 + 2 + 9 = 12 bytes

    REQUIRE(encoded.size() == 12);
    CHECK(encoded[0] == 0x88);   // FSPEC: FRN 1 and 5
    CHECK(encoded[1] == 0x55);   // SAC
    CHECK(encoded[2] == 0x66);   // SIC
    CHECK(encoded[3] == 0x02);   // REP counter
    CHECK(encoded[4] == 0x11);   // First STR
    CHECK(encoded[5] == 0x22);   // First ENDR
    // AZ 72.0 deg = round(72.0 * 65536 / 360) = 13107 = 0x3333
    CHECK(encoded[6] == 0x33);   // First AZ high
    CHECK(encoded[7] == 0x33);   // First AZ low
    CHECK(encoded[8] == 0x55);   // Second STR
    CHECK(encoded[9] == 0x66);   // Second ENDR
    // AZ 168.0 deg encodes to 0x7777 (30583)
    CHECK(encoded[10] == 0x77);  // Second AZ high
    CHECK(encoded[11] == 0x77);  // Second AZ low

    // Decode and verify
    DataBlock block(cat(8), encoded);
    auto decode_result = codec.decodeBlock(block);
    REQUIRE(decode_result.has_value());
    REQUIRE(decode_result->size() == 1);

    const auto& decoded_msg = (*decode_result)[0];
    auto* decoded_item034 = decoded_msg.getItem(di(34));
    REQUIRE(decoded_item034 != nullptr);

    // Check raw_data matches (counter + 2 repetitions * 4 bytes each = 9 bytes)
    CHECK(decoded_item034->raw_data.size() == 9);
    if (decoded_item034->raw_data.size() >= 9) {
        CHECK(decoded_item034->raw_data[0] == 0x02);  // Counter
        CHECK(decoded_item034->raw_data[1] == 0x11);  // First STR
        CHECK(decoded_item034->raw_data[2] == 0x22);  // First ENDR
        CHECK(decoded_item034->raw_data[3] == 0x33);  // First AZ high
        CHECK(decoded_item034->raw_data[4] == 0x33);  // First AZ low (72.0 deg -> 0x3333)
        CHECK(decoded_item034->raw_data[5] == 0x55);  // Second STR
        CHECK(decoded_item034->raw_data[6] == 0x66);  // Second ENDR
        CHECK(decoded_item034->raw_data[7] == 0x77);  // Second AZ high
        CHECK(decoded_item034->raw_data[8] == 0x77);  // Second AZ low (168.0 deg -> 0x7777)
    }

    // Check REP field
    CHECK(decoded_item034->get<uint64_t>("REP").value_or(0) == 2);
}
