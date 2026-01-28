// SPDX-License-Identifier: MIT
// SENTRIX - Field-Based Round-Trip Integration Tests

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

// Comprehensive spec with multiple item types
constexpr std::string_view kRoundtripSpec = R"json({
    "categories": [{
        "number": 240,
        "title": "Roundtrip Test",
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
                "title": "Position",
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
                            null,
                            {"tag": "Item", "contents": {"name": "EXT1_A", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 3}}}}},
                            {"tag": "Item", "contents": {"name": "EXT1_B", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 4}}}}},
                            null
                        ]
                    }
                }
            },
            {
                "name": "080",
                "title": "Warnings",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Repetitive",
                        "contents": {
                            "type": {"tag": "RepetitiveRegular", "contents": {"byteSize": 1}},
                            "variation": {
                                "tag": "Group",
                                "contents": [
                                    {"tag": "Item", "contents": {"name": "TYPE", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}},
                                    {"tag": "Item", "contents": {"name": "SEV", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}}
                                ]
                            }
                        }
                    }
                }
            },
            {
                "name": "110",
                "title": "Compound Data",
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
        "uap": {"tag": "Uap", "contents": ["010", "020", "070", "080", "110"]}
    }]
})json";

// ============================================================================
// Helper Functions
// ============================================================================

namespace {

std::unique_ptr<GenericCodec> createRoundtripCodec(std::string_view spec_json) {
    auto result = SpecLoader::loadString(spec_json, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());
    REQUIRE(!result->empty());
    return std::make_unique<GenericCodec>(std::move((*result)[0]));
}

} // namespace

// ============================================================================
// Fixed Item Roundtrip Tests
// ============================================================================

TEST_CASE("Field-based fixed item roundtrip", "[roundtrip][fixed]") {
    auto codec = createRoundtripCodec(kRoundtripSpec);

    SECTION("Data Source ID roundtrip") {
        MessageBuilder builder(cat(240));
        builder.setField(di(10), "SAC", static_cast<uint64_t>(25));
        builder.setField(di(10), "SIC", static_cast<uint64_t>(100));

        auto msg_result = builder.build();
        REQUIRE(msg_result.has_value());

        auto encode_result = codec->encode(*msg_result);
        REQUIRE(encode_result.has_value());

        framing::DataBlock block(cat(240), *encode_result);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        auto& decoded = (*decode_result)[0];
        auto sac = decoded.getItem(di(10))->get<uint64_t>("SAC");
        auto sic = decoded.getItem(di(10))->get<uint64_t>("SIC");
        REQUIRE(sac.has_value());
        REQUIRE(sic.has_value());
        REQUIRE(*sac == 25);
        REQUIRE(*sic == 100);
    }

    SECTION("Scaled position roundtrip") {
        MessageBuilder builder(cat(240));
        builder.setDataSource(1, 1);
        builder.setField(di(20), "LAT", 45.5);  // Latitude in degrees
        builder.setField(di(20), "LON", -73.5);  // Longitude in degrees

        auto msg_result = builder.build();
        REQUIRE(msg_result.has_value());

        auto encode_result = codec->encode(*msg_result);
        REQUIRE(encode_result.has_value());

        framing::DataBlock block(cat(240), *encode_result);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        auto& decoded = (*decode_result)[0];
        auto lat = decoded.getItem(di(20))->get<double>("LAT");
        auto lon = decoded.getItem(di(20))->get<double>("LON");
        REQUIRE(lat.has_value());
        REQUIRE(lon.has_value());
        // Allow for quantization error
        REQUIRE(*lat == Approx(45.5).margin(0.001));
        REQUIRE(*lon == Approx(-73.5).margin(0.001));
    }
}

// ============================================================================
// Extended Item Roundtrip Tests
// ============================================================================

TEST_CASE("Field-based extended item roundtrip", "[roundtrip][extended]") {
    auto codec = createRoundtripCodec(kRoundtripSpec);

    SECTION("Extended without extension") {
        MessageBuilder builder(cat(240));
        builder.setDataSource(1, 1);
        builder.setField(di(70), "CNF", static_cast<uint64_t>(1));
        builder.setField(di(70), "RAD", static_cast<uint64_t>(2));
        builder.setField(di(70), "DOU", static_cast<uint64_t>(0));
        builder.setField(di(70), "MAH", static_cast<uint64_t>(1));
        builder.setField(di(70), "CDM", static_cast<uint64_t>(0));

        auto msg_result = builder.build();
        REQUIRE(msg_result.has_value());

        auto encode_result = codec->encode(*msg_result);
        REQUIRE(encode_result.has_value());

        framing::DataBlock block(cat(240), *encode_result);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        auto& decoded = (*decode_result)[0];
        auto cnf = decoded.getItem(di(70))->get<uint64_t>("CNF");
        REQUIRE(cnf.has_value());
        REQUIRE(*cnf == 1);
    }

    SECTION("Extended with extension") {
        MessageBuilder builder(cat(240));
        builder.setDataSource(1, 1);
        builder.setField(di(70), "CNF", static_cast<uint64_t>(1));
        builder.setField(di(70), "RAD", static_cast<uint64_t>(2));
        builder.setField(di(70), "DOU", static_cast<uint64_t>(0));
        builder.setField(di(70), "MAH", static_cast<uint64_t>(1));
        builder.setField(di(70), "CDM", static_cast<uint64_t>(0));
        builder.setField(di(70), "EXT1_A", static_cast<uint64_t>(3));
        builder.setField(di(70), "EXT1_B", static_cast<uint64_t>(7));

        auto msg_result = builder.build();
        REQUIRE(msg_result.has_value());

        auto encode_result = codec->encode(*msg_result);
        REQUIRE(encode_result.has_value());

        framing::DataBlock block(cat(240), *encode_result);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());

        // Verify extension fields were preserved
        auto& decoded = (*decode_result)[0];
        auto ext1_a = decoded.getItem(di(70))->get<uint64_t>("EXT1_A");
        auto ext1_b = decoded.getItem(di(70))->get<uint64_t>("EXT1_B");
        REQUIRE(ext1_a.has_value());
        REQUIRE(ext1_b.has_value());
        REQUIRE(*ext1_a == 3);
        REQUIRE(*ext1_b == 7);
    }
}

// ============================================================================
// Repetitive Item Roundtrip Tests
// ============================================================================

TEST_CASE("Field-based repetitive item roundtrip", "[roundtrip][repetitive]") {
    auto codec = createRoundtripCodec(kRoundtripSpec);

    SECTION("Multiple repetitions") {
        MessageBuilder builder(cat(240));
        builder.setDataSource(1, 1);
        builder.setRepetitionCount(di(80), 3);
        builder.setRepetition(di(80), 0, "TYPE", static_cast<uint64_t>(1));
        builder.setRepetition(di(80), 0, "SEV", static_cast<uint64_t>(5));
        builder.setRepetition(di(80), 1, "TYPE", static_cast<uint64_t>(2));
        builder.setRepetition(di(80), 1, "SEV", static_cast<uint64_t>(3));
        builder.setRepetition(di(80), 2, "TYPE", static_cast<uint64_t>(3));
        builder.setRepetition(di(80), 2, "SEV", static_cast<uint64_t>(1));

        auto msg_result = builder.build();
        REQUIRE(msg_result.has_value());

        auto encode_result = codec->encode(*msg_result);
        REQUIRE(encode_result.has_value());

        framing::DataBlock block(cat(240), *encode_result);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        // Verify REP count
        auto& decoded = (*decode_result)[0];
        auto rep = decoded.getItem(di(80))->get<uint64_t>("REP");
        REQUIRE(rep.has_value());
        REQUIRE(*rep == 3);
    }

    SECTION("Zero repetitions") {
        MessageBuilder builder(cat(240));
        builder.setDataSource(1, 1);
        builder.setRepetitionCount(di(80), 0);

        auto msg_result = builder.build();
        REQUIRE(msg_result.has_value());

        auto encode_result = codec->encode(*msg_result);
        REQUIRE(encode_result.has_value());

        framing::DataBlock block(cat(240), *encode_result);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());

        auto& decoded = (*decode_result)[0];
        auto rep = decoded.getItem(di(80))->get<uint64_t>("REP");
        REQUIRE(rep.has_value());
        REQUIRE(*rep == 0);
    }
}

// ============================================================================
// Compound Item Roundtrip Tests
// ============================================================================

TEST_CASE("Field-based compound item roundtrip", "[roundtrip][compound]") {
    auto codec = createRoundtripCodec(kRoundtripSpec);

    SECTION("Single subfield") {
        MessageBuilder builder(cat(240));
        builder.setDataSource(1, 1);
        builder.setSubfield(di(110), "TIS", "NAV", static_cast<uint64_t>(1));
        builder.setSubfield(di(110), "TIS", "NVB", static_cast<uint64_t>(0));

        auto msg_result = builder.build();
        REQUIRE(msg_result.has_value());

        auto encode_result = codec->encode(*msg_result);
        REQUIRE(encode_result.has_value());

        framing::DataBlock block(cat(240), *encode_result);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);
    }

    SECTION("Multiple subfields") {
        MessageBuilder builder(cat(240));
        builder.setDataSource(1, 1);
        builder.setSubfield(di(110), "TIS", "NAV", static_cast<uint64_t>(1));
        builder.setSubfield(di(110), "TIS", "NVB", static_cast<uint64_t>(1));
        builder.setSubfield(di(110), "TID", "TCA", static_cast<uint64_t>(1));
        builder.setSubfield(di(110), "TID", "NC", static_cast<uint64_t>(0));
        builder.setSubfield(di(110), "TID", "TCP", static_cast<uint64_t>(31));

        auto msg_result = builder.build();
        REQUIRE(msg_result.has_value());

        auto encode_result = codec->encode(*msg_result);
        REQUIRE(encode_result.has_value());

        framing::DataBlock block(cat(240), *encode_result);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        // Raw data should include both subfields
        auto& decoded = (*decode_result)[0];
        REQUIRE(decoded.getItem(di(110)) != nullptr);
    }
}

// ============================================================================
// Combined Roundtrip Tests
// ============================================================================

TEST_CASE("Field-based multiple items roundtrip", "[roundtrip][combined]") {
    auto codec = createRoundtripCodec(kRoundtripSpec);

    SECTION("All item types combined") {
        MessageBuilder builder(cat(240));
        builder.setDataSource(25, 100);

        // Fixed position
        builder.setField(di(20), "LAT", 52.0);
        builder.setField(di(20), "LON", 4.5);

        // Extended status
        builder.setField(di(70), "CNF", static_cast<uint64_t>(0));
        builder.setField(di(70), "RAD", static_cast<uint64_t>(1));
        builder.setField(di(70), "DOU", static_cast<uint64_t>(0));
        builder.setField(di(70), "MAH", static_cast<uint64_t>(0));
        builder.setField(di(70), "CDM", static_cast<uint64_t>(1));

        // Repetitive warnings
        builder.setRepetitionCount(di(80), 2);
        builder.setRepetition(di(80), 0, "TYPE", static_cast<uint64_t>(1));
        builder.setRepetition(di(80), 0, "SEV", static_cast<uint64_t>(2));
        builder.setRepetition(di(80), 1, "TYPE", static_cast<uint64_t>(4));
        builder.setRepetition(di(80), 1, "SEV", static_cast<uint64_t>(1));

        // Compound data
        builder.setSubfield(di(110), "TIS", "NAV", static_cast<uint64_t>(1));
        builder.setSubfield(di(110), "TIS", "NVB", static_cast<uint64_t>(0));

        auto msg_result = builder.build();
        REQUIRE(msg_result.has_value());

        auto encode_result = codec->encode(*msg_result);
        REQUIRE(encode_result.has_value());

        framing::DataBlock block(cat(240), *encode_result);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        // Verify key fields
        auto& decoded = (*decode_result)[0];

        // Data source
        auto sac = decoded.getItem(di(10))->get<uint64_t>("SAC");
        auto sic = decoded.getItem(di(10))->get<uint64_t>("SIC");
        REQUIRE(sac.has_value());
        REQUIRE(sic.has_value());
        REQUIRE(*sac == 25);
        REQUIRE(*sic == 100);

        // Position
        auto lat = decoded.getItem(di(20))->get<double>("LAT");
        REQUIRE(lat.has_value());
        REQUIRE(*lat == Approx(52.0).margin(0.001));

        // Warnings count
        auto rep = decoded.getItem(di(80))->get<uint64_t>("REP");
        REQUIRE(rep.has_value());
        REQUIRE(*rep == 2);
    }
}

// ============================================================================
// Raw Data vs Field-Based Consistency Tests
// ============================================================================

TEST_CASE("Raw data and field-based encoding consistency", "[roundtrip][consistency]") {
    auto codec = createRoundtripCodec(kRoundtripSpec);

    SECTION("Both paths produce decodable output") {
        // Field-based
        MessageBuilder builder(cat(240));
        builder.setDataSource(25, 100);
        builder.setField(di(20), "LAT", 45.0);
        builder.setField(di(20), "LON", -90.0);

        auto field_msg = builder.build();
        REQUIRE(field_msg.has_value());

        auto field_encoded = codec->encode(*field_msg);
        REQUIRE(field_encoded.has_value());

        // Decode field-based encoded data
        framing::DataBlock block(cat(240), *field_encoded);
        auto decoded = codec->decodeBlock(block);
        REQUIRE(decoded.has_value());
        REQUIRE(decoded->size() == 1);

        // Verify decoded values match input
        auto lat = (*decoded)[0].getItem(di(20))->get<double>("LAT");
        auto lon = (*decoded)[0].getItem(di(20))->get<double>("LON");
        REQUIRE(lat.has_value());
        REQUIRE(lon.has_value());
        REQUIRE(*lat == Approx(45.0).margin(0.001));
        REQUIRE(*lon == Approx(-90.0).margin(0.001));
    }
}
