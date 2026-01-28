// SPDX-License-Identifier: MIT
// SENTRIX - Field-Based Encoding Tests

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <sentrix/spec/spec_loader.hpp>
#include <sentrix/spec/generic_codec.hpp>
#include <sentrix/core/transceiver.hpp>
#include <sentrix/framing/frame.hpp>

using namespace sentrix;
using namespace sentrix::spec;
using namespace sentrix::codec;
using Catch::Approx;

// ============================================================================
// Test Specifications
// ============================================================================

// Spec with compound item for testing field-based encoding
constexpr std::string_view kCompoundSpec = R"json({
    "categories": [{
        "number": 220,
        "title": "Compound Encoding Test",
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
                "name": "110",
                "title": "Compound Test",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Compound",
                        "contents": [
                            {
                                "tag": "Item",
                                "contents": {
                                    "name": "TIS",
                                    "rule": {
                                        "tag": "ContextFree",
                                        "contents": {
                                            "tag": "Group",
                                            "contents": [
                                                {"tag": "Item", "contents": {"name": "NAV", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 1}}}}},
                                                {"tag": "Item", "contents": {"name": "NVB", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 1}}}}},
                                                {"tag": "Spare", "contents": 6}
                                            ]
                                        }
                                    }
                                }
                            },
                            {
                                "tag": "Item",
                                "contents": {
                                    "name": "TID",
                                    "rule": {
                                        "tag": "ContextFree",
                                        "contents": {
                                            "tag": "Group",
                                            "contents": [
                                                {"tag": "Item", "contents": {"name": "TCA", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 1}}}}},
                                                {"tag": "Item", "contents": {"name": "NC", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 1}}}}},
                                                {"tag": "Item", "contents": {"name": "TCP", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 6}}}}}
                                            ]
                                        }
                                    }
                                }
                            }
                        ]
                    }
                }
            }
        ],
        "uap": {"tag": "Uap", "contents": ["010", "110"]}
    }]
})json";

// Spec with repetitive item for testing field-based encoding
constexpr std::string_view kRepetitiveSpec = R"json({
    "categories": [{
        "number": 221,
        "title": "Repetitive Encoding Test",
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
                "name": "610",
                "title": "Range Data",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Repetitive",
                        "contents": {
                            "type": {"tag": "RepetitiveRegular", "contents": {"byteSize": 1}},
                            "variation": {
                                "tag": "Group",
                                "contents": [
                                    {"tag": "Item", "contents": {"name": "TYPE", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 4}}}}},
                                    {"tag": "Item", "contents": {"name": "RGD", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 12, "rule": {"tag": "ContextFree", "contents": {"tag": "ContentQuantity", "contents": {"lsb": 0.5, "unit": "NM", "signedness": {"tag": "Unsigned"}}}}}}}}}
                                ]
                            }
                        }
                    }
                }
            }
        ],
        "uap": {"tag": "Uap", "contents": ["010", "610"]}
    }]
})json";

// ============================================================================
// Helper Functions
// ============================================================================

namespace {

std::unique_ptr<GenericCodec> createTestCodec(std::string_view spec_json) {
    auto result = SpecLoader::loadString(spec_json, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());
    REQUIRE(!result->empty());
    return std::make_unique<GenericCodec>(std::move((*result)[0]));
}

} // namespace

// ============================================================================
// Compound Encoding Tests
// ============================================================================

TEST_CASE("encodeCompound from fields", "[codec][encode][compound]") {
    auto codec = createTestCodec(kCompoundSpec);

    SECTION("single subfield") {
        // Build message with single compound subfield using field API
        MessageBuilder builder(cat(220));
        builder.setDataSource(25, 100);
        builder.setSubfield(di(110), "TIS", "NAV", static_cast<uint64_t>(1));
        builder.setSubfield(di(110), "TIS", "NVB", static_cast<uint64_t>(0));

        auto build_result = builder.build();
        REQUIRE(build_result.has_value());

        // Encode the message
        auto encode_result = codec->encode(*build_result);
        REQUIRE(encode_result.has_value());

        // Verify: FSPEC + I010 + I110 with TIS subfield
        // FSPEC: 0xC0 (FRN 1 and 2)
        // I010: 25, 100
        // I110: sub-FSPEC (0x80 = TIS present) + TIS data (NAV=1, NVB=0, spare=0 = 0x80)
        REQUIRE(encode_result->size() >= 5);
        REQUIRE((*encode_result)[0] == 0xC0);  // FSPEC
        REQUIRE((*encode_result)[1] == 25);    // SAC
        REQUIRE((*encode_result)[2] == 100);   // SIC
        // I110 sub-FSPEC starts at [3]
    }

    SECTION("multiple subfields") {
        MessageBuilder builder(cat(220));
        builder.setDataSource(25, 100);
        builder.setSubfield(di(110), "TIS", "NAV", static_cast<uint64_t>(1));
        builder.setSubfield(di(110), "TIS", "NVB", static_cast<uint64_t>(1));
        builder.setSubfield(di(110), "TID", "TCA", static_cast<uint64_t>(1));
        builder.setSubfield(di(110), "TID", "NC", static_cast<uint64_t>(0));
        builder.setSubfield(di(110), "TID", "TCP", static_cast<uint64_t>(15));

        auto build_result = builder.build();
        REQUIRE(build_result.has_value());

        auto encode_result = codec->encode(*build_result);
        REQUIRE(encode_result.has_value());

        // Both TIS and TID should be present
        // sub-FSPEC: 0xC0 (TIS at bit 7, TID at bit 6, FX=0)
        REQUIRE(encode_result->size() >= 6);
    }

    SECTION("API-only encoding with multiple subfields") {
        // Build message using only the API
        MessageBuilder builder(cat(220));
        builder.setDataSource(25, 100);

        // TIS subfield with NAV=1, NVB=1
        builder.setSubfield(di(110), "TIS", "NAV", static_cast<uint64_t>(1));
        builder.setSubfield(di(110), "TIS", "NVB", static_cast<uint64_t>(1));

        auto build_result = builder.build();
        REQUIRE(build_result.has_value());

        auto encode_result = codec->encode(*build_result);
        REQUIRE(encode_result.has_value());

        // FSPEC (1) + I010 (2) + I110 compound = 5+ bytes
        REQUIRE(encode_result->size() >= 5);
    }
}

// ============================================================================
// Repetitive Encoding Tests
// ============================================================================

TEST_CASE("encodeRepetitive from fields", "[codec][encode][repetitive]") {
    auto codec = createTestCodec(kRepetitiveSpec);

    SECTION("regular with counter") {
        MessageBuilder builder(cat(221));
        builder.setDataSource(25, 100);
        builder.setRepetitionCount(di(610), 2);
        builder.setRepetition(di(610), 0, "TYPE", static_cast<uint64_t>(1));
        builder.setRepetition(di(610), 0, "RGD", 50.0);  // 50.0 NM -> raw 100
        builder.setRepetition(di(610), 1, "TYPE", static_cast<uint64_t>(2));
        builder.setRepetition(di(610), 1, "RGD", 75.0);  // 75.0 NM -> raw 150

        auto build_result = builder.build();
        REQUIRE(build_result.has_value());

        auto encode_result = codec->encode(*build_result);
        REQUIRE(encode_result.has_value());

        // FSPEC: 0xC0 (FRN 1 and 2)
        // I010: 25, 100
        // I610: REP=2, then 2x(TYPE+RGD)
        REQUIRE(encode_result->size() >= 7);
        REQUIRE((*encode_result)[0] == 0xC0);  // FSPEC
    }

    SECTION("zero repetitions") {
        MessageBuilder builder(cat(221));
        builder.setDataSource(25, 100);
        builder.setRepetitionCount(di(610), 0);

        auto build_result = builder.build();
        REQUIRE(build_result.has_value());

        auto encode_result = codec->encode(*build_result);
        REQUIRE(encode_result.has_value());

        // Should encode with REP=0
        REQUIRE(encode_result->size() >= 4);
    }

    SECTION("API-based encoding with multiple repetitions") {
        // Use MessageBuilder API for everything
        MessageBuilder builder(cat(221));
        builder.setDataSource(25, 100);

        // Add 3 repetitions to I610
        builder.setRepetitionCount(di(610), 3);
        builder.setRepetition(di(610), 0, "TYPE", static_cast<uint64_t>(1));
        builder.setRepetition(di(610), 0, "RGD", 50.0);
        builder.setRepetition(di(610), 1, "TYPE", static_cast<uint64_t>(2));
        builder.setRepetition(di(610), 1, "RGD", 75.0);
        builder.setRepetition(di(610), 2, "TYPE", static_cast<uint64_t>(3));
        builder.setRepetition(di(610), 2, "RGD", 100.0);

        auto build_result = builder.build();
        REQUIRE(build_result.has_value());

        auto encode_result = codec->encode(*build_result);
        REQUIRE(encode_result.has_value());

        // Should have 3 repetitions encoded
        REQUIRE(encode_result->size() >= 9);  // FSPEC + I010(2) + REP(1) + 3*2
    }
}

// ============================================================================
// MessageBuilder API Tests
// ============================================================================

TEST_CASE("MessageBuilder compound API", "[builder][compound]") {
    SECTION("setSubfield creates FieldMap") {
        MessageBuilder builder(cat(220));
        builder.setSubfield(di(110), "TIS", "NAV", static_cast<uint64_t>(1));
        builder.setSubfield(di(110), "TIS", "NVB", static_cast<uint64_t>(0));

        auto result = builder.build();
        REQUIRE(result.has_value());

        // Check that the item has a FieldMap for TIS subfield
        auto it = result->items().find(di(110));
        REQUIRE(it != result->items().end());

        auto tis_value = it->second.fields.find(fieldId("TIS"));
        REQUIRE(tis_value != it->second.fields.end());

        auto* fm = tis_value->second.get<FieldMap>();
        REQUIRE(fm != nullptr);
        REQUIRE(fm->contains(fieldId("NAV")));
        REQUIRE(fm->contains(fieldId("NVB")));
    }

    SECTION("multiple subfields same item") {
        MessageBuilder builder(cat(220));
        builder.setSubfield(di(110), "TIS", "NAV", static_cast<uint64_t>(1));
        builder.setSubfield(di(110), "TID", "TCA", static_cast<uint64_t>(1));

        auto result = builder.build();
        REQUIRE(result.has_value());

        auto it = result->items().find(di(110));
        REQUIRE(it != result->items().end());

        // Both subfields should be present
        REQUIRE(it->second.fields.contains(fieldId("TIS")));
        REQUIRE(it->second.fields.contains(fieldId("TID")));
    }
}

TEST_CASE("MessageBuilder repetitive API", "[builder][repetitive]") {
    SECTION("setRepetition creates FieldArray") {
        MessageBuilder builder(cat(221));
        builder.setRepetition(di(610), 0, "TYPE", static_cast<uint64_t>(1));
        builder.setRepetition(di(610), 0, "RGD", 50.0);

        auto result = builder.build();
        REQUIRE(result.has_value());

        auto it = result->items().find(di(610));
        REQUIRE(it != result->items().end());

        auto reps_value = it->second.fields.find(fieldId("_repetitions"));
        REQUIRE(reps_value != it->second.fields.end());

        auto* arr = reps_value->second.get<FieldArray>();
        REQUIRE(arr != nullptr);
        REQUIRE(arr->size() >= 1);
    }

    SECTION("setRepetitionCount allocates array") {
        MessageBuilder builder(cat(221));
        builder.setRepetitionCount(di(610), 3);

        auto result = builder.build();
        REQUIRE(result.has_value());

        auto it = result->items().find(di(610));
        REQUIRE(it != result->items().end());

        auto reps_value = it->second.fields.find(fieldId("_repetitions"));
        REQUIRE(reps_value != it->second.fields.end());

        auto* arr = reps_value->second.get<FieldArray>();
        REQUIRE(arr != nullptr);
        REQUIRE(arr->size() == 3);

        // REP field should also be set
        auto rep_value = it->second.fields.find(fieldId("REP"));
        REQUIRE(rep_value != it->second.fields.end());
    }

    SECTION("setRepetition expands array") {
        MessageBuilder builder(cat(221));
        builder.setRepetition(di(610), 2, "TYPE", static_cast<uint64_t>(3));

        auto result = builder.build();
        REQUIRE(result.has_value());

        auto it = result->items().find(di(610));
        REQUIRE(it != result->items().end());

        auto reps_value = it->second.fields.find(fieldId("_repetitions"));
        auto* arr = reps_value->second.get<FieldArray>();
        REQUIRE(arr != nullptr);
        REQUIRE(arr->size() >= 3);  // Array expanded to fit index 2
    }
}
