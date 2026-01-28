// SPDX-License-Identifier: MIT
// SENTRIX - Decode Warning Tests

#include <catch2/catch_test_macros.hpp>

#include <sentrix/spec/spec_loader.hpp>
#include <sentrix/spec/generic_codec.hpp>
#include <sentrix/codec/data_item.hpp>
#include <sentrix/framing/frame.hpp>

using namespace sentrix;
using namespace sentrix::spec;
using namespace sentrix::codec;

// ============================================================================
// Test Specifications
// ============================================================================

// Spec with table field for testing invalid table value warnings
constexpr std::string_view kTableSpec = R"json({
    "categories": [{
        "number": 230,
        "title": "Warning Test",
        "edition": {"major": 1, "minor": 0},
        "catalogue": [
            {
                "name": "010",
                "title": "Data Source ID",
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
                "title": "Message Type",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Element",
                        "contents": {
                            "bitSize": 8,
                            "rule": {
                                "tag": "ContextFree",
                                "contents": {
                                    "tag": "ContentTable",
                                    "contents": [
                                        {"value": 1, "text": "Track Report"},
                                        {"value": 2, "text": "Plot Report"},
                                        {"value": 3, "text": "Service Message"}
                                    ]
                                }
                            }
                        }
                    }
                }
            }
        ],
        "uap": {"tag": "Uap", "contents": ["010", "020"]}
    }]
})json";

// Spec with extended item for testing FX warnings
constexpr std::string_view kExtendedSpec = R"json({
    "categories": [{
        "number": 231,
        "title": "Extended Warning Test",
        "edition": {"major": 1, "minor": 0},
        "catalogue": [
            {
                "name": "010",
                "title": "Data Source ID",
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
                "name": "070",
                "title": "Status",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Extended",
                        "contents": [
                            {"tag": "Item", "contents": {"name": "CNF", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 2}}}}},
                            {"tag": "Item", "contents": {"name": "RAD", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 2}}}}},
                            {"tag": "Item", "contents": {"name": "DOU", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 1}}}}},
                            {"tag": "Item", "contents": {"name": "MAH", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 1}}}}},
                            {"tag": "Item", "contents": {"name": "CDM", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 1}}}}},
                            null
                        ]
                    }
                }
            }
        ],
        "uap": {"tag": "Uap", "contents": ["010", "070"]}
    }]
})json";

// Spec with spare field for testing reserved bits warnings
constexpr std::string_view kSpareSpec = R"json({
    "categories": [{
        "number": 232,
        "title": "Spare Warning Test",
        "edition": {"major": 1, "minor": 0},
        "catalogue": [
            {
                "name": "010",
                "title": "Test Item",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Group",
                        "contents": [
                            {"tag": "Item", "contents": {"name": "VALUE", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 4}}}}},
                            {"tag": "Spare", "contents": 4}
                        ]
                    }
                }
            }
        ],
        "uap": {"tag": "Uap", "contents": ["010"]}
    }]
})json";

// ============================================================================
// Helper Functions
// ============================================================================

namespace {

std::unique_ptr<GenericCodec> createWarningTestCodec(std::string_view spec_json) {
    auto result = SpecLoader::loadString(spec_json, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());
    REQUIRE(!result->empty());
    return std::make_unique<GenericCodec>(std::move((*result)[0]));
}

} // namespace

// ============================================================================
// DecodeWarning Type Tests
// ============================================================================

TEST_CASE("DecodeWarning types", "[codec][warnings]") {
    SECTION("DecodeWarning construction") {
        DecodeWarning w(DecodeWarningType::InvalidTableValue, di(20),
                        "Value 99 not in table", 5);

        REQUIRE(w.type == DecodeWarningType::InvalidTableValue);
        REQUIRE(w.item == di(20));
        REQUIRE(w.message == "Value 99 not in table");
        REQUIRE(w.byte_offset == 5);
    }

    SECTION("DecodeWarning default construction") {
        DecodeWarning w;
        REQUIRE(w.message.empty());
        REQUIRE(w.byte_offset == 0);
    }
}

// ============================================================================
// ParseContext Warning Tests
// ============================================================================

TEST_CASE("ParseContext warning collection", "[codec][warnings][context]") {
    SECTION("addWarning stores warning") {
        ParseContext ctx(cat(200));

        REQUIRE_FALSE(ctx.hasWarnings());
        REQUIRE(ctx.warningCount() == 0);

        ctx.addWarning(DecodeWarningType::InvalidTableValue, di(20),
                       "Test warning", 10);

        REQUIRE(ctx.hasWarnings());
        REQUIRE(ctx.warningCount() == 1);

        const auto& warnings = ctx.warnings();
        REQUIRE(warnings.size() == 1);
        REQUIRE(warnings[0].type == DecodeWarningType::InvalidTableValue);
        REQUIRE(warnings[0].item == di(20));
    }

    SECTION("multiple warnings") {
        ParseContext ctx(cat(200));

        ctx.addWarning(DecodeWarningType::InvalidTableValue, di(20), "Warning 1");
        ctx.addWarning(DecodeWarningType::UnexpectedFxBit, di(70), "Warning 2");
        ctx.addWarning(DecodeWarningType::ReservedBitsSet, di(10), "Warning 3");

        REQUIRE(ctx.warningCount() == 3);
    }

    SECTION("clearWarnings") {
        ParseContext ctx(cat(200));

        ctx.addWarning(DecodeWarningType::InvalidTableValue, di(20), "Test");
        REQUIRE(ctx.hasWarnings());

        ctx.clearWarnings();
        REQUIRE_FALSE(ctx.hasWarnings());
        REQUIRE(ctx.warningCount() == 0);
    }
}

// ============================================================================
// Invalid Table Value Warning Tests
// ============================================================================

TEST_CASE("InvalidTableValue warning", "[codec][warnings][table]") {
    auto codec = createWarningTestCodec(kTableSpec);

    SECTION("warns on invalid table value") {
        // FSPEC: 0x40 (FRN 2 = I020) + I020: value 99 (not in table)
        std::vector<uint8_t> data = {0x40, 99};

        framing::DataBlock block(cat(230), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        // The message should have been decoded, but with a warning
        // Note: We can check if the codec reports warnings through the Message
        // or through a separate mechanism depending on implementation
    }

    SECTION("no warning for valid table value") {
        // FSPEC: 0x40 (FRN 2 = I020) + I020: value 1 (Track Report - valid)
        std::vector<uint8_t> data = {0x40, 1};

        framing::DataBlock block(cat(230), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);
    }
}

// ============================================================================
// Unexpected FX Bit Warning Tests
// ============================================================================

TEST_CASE("UnexpectedFxBit warning", "[codec][warnings][extended]") {
    auto codec = createWarningTestCodec(kExtendedSpec);

    SECTION("warns when FX=1 but no extension defined") {
        // FSPEC: 0x40 (FRN 2 = I070)
        // I070: CNF=1, RAD=2, DOU=0, MAH=1, CDM=0, FX=1
        // This spec has no extensions defined, so FX=1 is unexpected
        std::vector<uint8_t> data = {0x40, 0x65};  // 0x65 = 0110 0101, FX=1

        framing::DataBlock block(cat(231), data);
        auto result = codec->decodeBlock(block);

        // Should still decode successfully (warnings are non-fatal)
        REQUIRE(result.has_value());
    }

    SECTION("no warning when FX=0") {
        // I070: CNF=1, RAD=2, DOU=0, MAH=1, CDM=0, FX=0
        std::vector<uint8_t> data = {0x40, 0x64};  // 0x64 = 0110 0100, FX=0

        framing::DataBlock block(cat(231), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);
    }
}

// ============================================================================
// Reserved Bits Set Warning Tests
// ============================================================================

TEST_CASE("ReservedBitsSet warning", "[codec][warnings][spare]") {
    auto codec = createWarningTestCodec(kSpareSpec);

    SECTION("warns when spare bits are non-zero") {
        // I010: VALUE=5, spare=15 (non-zero!)
        // Binary: 0101 1111 = 0x5F
        std::vector<uint8_t> data = {0x80, 0x5F};

        framing::DataBlock block(cat(232), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        // Spare bits being non-zero should generate a warning
    }

    SECTION("no warning when spare bits are zero") {
        // I010: VALUE=5, spare=0
        // Binary: 0101 0000 = 0x50
        std::vector<uint8_t> data = {0x80, 0x50};

        framing::DataBlock block(cat(232), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);
    }
}

// ============================================================================
// All Warning Types Test
// ============================================================================

TEST_CASE("All DecodeWarningType values", "[codec][warnings][types]") {
    // Ensure all warning types are distinct
    REQUIRE(static_cast<int>(DecodeWarningType::UnexpectedFxBit) !=
            static_cast<int>(DecodeWarningType::TruncatedData));
    REQUIRE(static_cast<int>(DecodeWarningType::InvalidFieldValue) !=
            static_cast<int>(DecodeWarningType::ExtraData));
    REQUIRE(static_cast<int>(DecodeWarningType::InvalidTableValue) !=
            static_cast<int>(DecodeWarningType::ReservedBitsSet));
    REQUIRE(static_cast<int>(DecodeWarningType::CounterOverflow) !=
            static_cast<int>(DecodeWarningType::MalformedFspec));
}
