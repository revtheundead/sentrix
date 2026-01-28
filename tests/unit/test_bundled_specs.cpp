// SPDX-License-Identifier: MIT
// SENTRIX - Bundled Specs Unit Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/sentrix.hpp>
#include <memory>

using namespace sentrix;
using namespace sentrix::codec;
using namespace sentrix::spec;

// ============================================================================
// Test Spec Data (kept in test file, not in library source)
// ============================================================================

namespace {

// Minimal valid ASTERIX JSON spec for testing (matches asterix-specs format)
constexpr std::string_view kTestSpecJson = R"json({
    "categories": [{
        "number": 99,
        "title": "Test Category",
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
                "title": "Test Fixed Item",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Group",
                        "contents": [
                            {"tag": "Item", "contents": {"name": "VALUE", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}}
                        ]
                    }
                }
            }
        ],
        "uap": {"tag": "Uap", "contents": ["010", "020"]}
    }]
})json";

// A malformed spec for error testing (invalid JSON syntax)
constexpr std::string_view kMalformedSpecJson = R"json({
    "categories": [
        { "number": 99, "missing_closing_brace"
    ]
})json";

// Minimal valid ASTERIX XML spec for testing
constexpr std::string_view kTestSpecXml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="98" name="Test Category XML" ver="2.1">
        <DataItemDescription>
            <DataItem id="010" rule="mandatory">
                <DataItemName>Data Source Identifier</DataItemName>
                <DataItemDefinition>Test data source ID</DataItemDefinition>
                <DataItemFormat desc="Two-byte fixed length">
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
                <DataItemName>Test Value</DataItemName>
                <DataItemDefinition>Single byte test value</DataItemDefinition>
                <DataItemFormat desc="One-byte fixed length">
                    <Fixed length="1">
                        <Bits from="8" to="1">
                            <BitsShortName>VAL</BitsShortName>
                            <BitsName>Value</BitsName>
                        </Bits>
                    </Fixed>
                </DataItemFormat>
            </DataItem>
        </DataItemDescription>
        <UAP>
            <UAPItem frn="1">010</UAPItem>
            <UAPItem frn="2">020</UAPItem>
        </UAP>
    </Category>
</Asterix>
)xml";

// Malformed XML spec (unclosed tag)
constexpr std::string_view kMalformedSpecXml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="98" name="Broken" ver="1.0">
        <DataItemDescription>
            <DataItem id="010" rule="mandatory">
                <!-- Missing closing tags -->
</Asterix>
)xml";

} // anonymous namespace

// ============================================================================
// BundledSpecEntry Tests
// ============================================================================

TEST_CASE("BundledSpecEntry parsing", "[bundled][spec]") {

    SECTION("parse valid JSON spec") {
        BundledSpecEntry entry{
            .category = cat(99),
            .version = {1, 0},
            .json_content = kTestSpecJson,
            .format = SpecFormat::AsterixJson
        };

        auto result = entry.parse();
        REQUIRE(result.has_value());

        auto& doc = *result;
        REQUIRE(doc.category == 99);
        REQUIRE(doc.title == "Test Category");
        REQUIRE(doc.edition.major == 1);
        REQUIRE(doc.edition.minor == 0);
        REQUIRE(doc.items.size() == 2);

        // Verify item 010 exists
        REQUIRE(doc.items.contains(10));
        REQUIRE(doc.items.at(10).title == "Data Source Identifier");
    }

    SECTION("parse malformed JSON returns error") {
        BundledSpecEntry entry{
            .category = cat(99),
            .version = {1, 0},
            .json_content = kMalformedSpecJson,
            .format = SpecFormat::AsterixJson
        };

        auto result = entry.parse();
        REQUIRE_FALSE(result.has_value());
    }

    SECTION("parse empty content returns error") {
        BundledSpecEntry entry{
            .category = cat(99),
            .version = {1, 0},
            .json_content = "",
            .format = SpecFormat::AsterixJson
        };

        auto result = entry.parse();
        REQUIRE_FALSE(result.has_value());
    }

    SECTION("parse valid XML spec") {
        BundledSpecEntry entry{
            .category = cat(98),
            .version = {2, 1},
            .json_content = kTestSpecXml,
            .format = SpecFormat::AsterixXml
        };

        auto result = entry.parse();
        REQUIRE(result.has_value());

        auto& doc = *result;
        REQUIRE(doc.category == 98);
        REQUIRE(doc.title == "Test Category XML");
        REQUIRE(doc.edition.major == 2);
        REQUIRE(doc.edition.minor == 1);
        REQUIRE(doc.items.size() == 2);

        // Verify item 010 exists
        REQUIRE(doc.items.contains(10));
        REQUIRE(doc.items.at(10).title == "Data Source Identifier");
    }

    SECTION("parse malformed XML returns error") {
        BundledSpecEntry entry{
            .category = cat(98),
            .version = {1, 0},
            .json_content = kMalformedSpecXml,
            .format = SpecFormat::AsterixXml
        };

        auto result = entry.parse();
        REQUIRE_FALSE(result.has_value());
    }
}

// ============================================================================
// BundledSpecs Registry Tests (with empty registry)
// ============================================================================

TEST_CASE("BundledSpecs registry - empty state", "[bundled][spec]") {
    // These tests verify the registry works correctly when empty
    // (which is the default state when no specs are embedded)

    SECTION("all() returns valid span") {
        auto all = BundledSpecs::all();
        // May be empty or may have specs - just verify it doesn't crash
        // and returns a valid span
        REQUIRE((all.data() != nullptr || all.empty()));
    }

    SECTION("find non-existent category returns nullptr") {
        auto* entry = BundledSpecs::find(cat(255));
        REQUIRE(entry == nullptr);
    }

    SECTION("find with version returns nullptr for non-existent") {
        auto* entry = BundledSpecs::find(cat(255), Version{1, 0});
        REQUIRE(entry == nullptr);
    }

    SECTION("has() returns false for non-existent category") {
        REQUIRE_FALSE(BundledSpecs::has(cat(255)));
    }

    SECTION("has() with version returns false for non-existent") {
        REQUIRE_FALSE(BundledSpecs::has(cat(255), Version{1, 0}));
    }

    SECTION("categories() returns valid vector") {
        auto cats = BundledSpecs::categories();
        // Just verify it doesn't crash and returns a valid container
        REQUIRE(cats.size() >= 0);
    }

    SECTION("versions() returns empty for non-existent category") {
        auto vers = BundledSpecs::versions(cat(255));
        REQUIRE(vers.empty());
    }

    SECTION("latestVersion() returns nullopt for non-existent category") {
        auto ver = BundledSpecs::latestVersion(cat(255));
        REQUIRE_FALSE(ver.has_value());
    }
}

// ============================================================================
// Integration Test - Parse and Create Codec
// ============================================================================

TEST_CASE("BundledSpecEntry creates working codec", "[bundled][spec][integration]") {
    BundledSpecEntry entry{
        .category = cat(99),
        .version = {1, 0},
        .json_content = kTestSpecJson,
        .format = SpecFormat::AsterixJson
    };

    auto parse_result = entry.parse();
    REQUIRE(parse_result.has_value());

    // Create a GenericCodec from the parsed spec
    auto codec = std::make_unique<GenericCodec>(std::move(*parse_result));
    REQUIRE(codec != nullptr);
    REQUIRE(value(codec->category()) == 99);

    // Test decode with the codec
    // FSPEC 0xC0 = I099/010 and I099/020 present
    // I099/010: 2 bytes (SAC=0x01, SIC=0x02)
    // I099/020: 1 byte (VALUE=0x42)
    std::vector<uint8_t> record = {
        0xC0,       // FSPEC: items 1 and 2 present
        0x01, 0x02, // I099/010: SAC=1, SIC=2
        0x42        // I099/020: VALUE=66
    };

    auto decode_result = codec->decode(record);
    REQUIRE(decode_result.has_value());

    auto& msg = *decode_result;
    REQUIRE(value(msg.category()) == 99);

    // Verify I099/010 (Data Source Identifier)
    auto* item010 = msg.getItem(di(10));
    REQUIRE(item010 != nullptr);
    auto sac = item010->get<uint64_t>("SAC");
    auto sic = item010->get<uint64_t>("SIC");
    REQUIRE(sac.has_value());
    REQUIRE(sic.has_value());
    REQUIRE(*sac == 1);
    REQUIRE(*sic == 2);

    // Verify I099/020 (Group with VALUE field)
    auto* item020 = msg.getItem(di(20));
    REQUIRE(item020 != nullptr);
    auto val = item020->get<uint64_t>("VALUE");
    REQUIRE(val.has_value());
    REQUIRE(*val == 0x42);
}

TEST_CASE("BundledSpecEntry creates working codec from XML", "[bundled][spec][integration][xml]") {
    BundledSpecEntry entry{
        .category = cat(98),
        .version = {2, 1},
        .json_content = kTestSpecXml,
        .format = SpecFormat::AsterixXml
    };

    auto parse_result = entry.parse();
    REQUIRE(parse_result.has_value());

    // Create a GenericCodec from the parsed spec
    auto codec = std::make_unique<GenericCodec>(std::move(*parse_result));
    REQUIRE(codec != nullptr);
    REQUIRE(value(codec->category()) == 98);

    // Test decode with the codec
    // FSPEC 0xC0 = I098/010 and I098/020 present
    // I098/010: 2 bytes (SAC=0x10, SIC=0x20)
    // I098/020: 1 byte (VAL=0x55)
    std::vector<uint8_t> record = {
        0xC0,       // FSPEC: items 1 and 2 present
        0x10, 0x20, // I098/010: SAC=16, SIC=32
        0x55        // I098/020: VAL=85
    };

    auto decode_result = codec->decode(record);
    REQUIRE(decode_result.has_value());

    auto& msg = *decode_result;
    REQUIRE(value(msg.category()) == 98);

    // Verify I098/010 (Data Source Identifier)
    auto* item010 = msg.getItem(di(10));
    REQUIRE(item010 != nullptr);
    auto sac = item010->get<uint64_t>("SAC");
    auto sic = item010->get<uint64_t>("SIC");
    REQUIRE(sac.has_value());
    REQUIRE(sic.has_value());
    REQUIRE(*sac == 0x10);
    REQUIRE(*sic == 0x20);

    // Verify I098/020 (VAL field)
    auto* item020 = msg.getItem(di(20));
    REQUIRE(item020 != nullptr);
    auto val = item020->get<uint64_t>("VAL");
    REQUIRE(val.has_value());
    REQUIRE(*val == 0x55);
}
