// SPDX-License-Identifier: MIT
// SENTRIX - Generic Codec Unit Tests

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <sentrix/spec/spec_loader.hpp>
#include <sentrix/spec/generic_codec.hpp>
#include <sentrix/spec/spec_document.hpp>
#include <sentrix/codec/data_item.hpp>
#include <sentrix/framing/frame.hpp>
#include <sentrix/utils/bit_reader.hpp>
#include <sentrix/utils/bit_writer.hpp>

using namespace sentrix;
using namespace sentrix::spec;
using namespace sentrix::codec;
using Catch::Approx;

// ============================================================================
// Test Specifications (ASTERIX JSON format)
// ============================================================================

// Simple spec with fixed items for basic encode/decode testing
constexpr std::string_view kSimpleCodecSpec = R"json({
    "categories": [{
        "number": 210,
        "title": "Simple Codec Test",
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
                "title": "Time of Day",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Group",
                        "contents": [
                            {"tag": "Item", "contents": {"name": "ToD", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 24, "rule": {"tag": "ContextFree", "contents": {"tag": "ContentQuantity", "contents": {"lsb": {"tag": "NumDiv", "contents": {"numerator": 1, "denominator": 128}}, "unit": "s", "signedness": {"tag": "Unsigned"}}}}}}}}}
                        ]
                    }
                }
            },
            {
                "name": "030",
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
                "name": "040",
                "title": "Altitude",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Group",
                        "contents": [
                            {"tag": "Item", "contents": {"name": "V", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 1}}}}},
                            {"tag": "Item", "contents": {"name": "G", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 1}}}}},
                            {"tag": "Item", "contents": {"name": "FL", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 14, "rule": {"tag": "ContextFree", "contents": {"tag": "ContentQuantity", "contents": {"lsb": 0.25, "unit": "FL", "signedness": {"tag": "Signed"}}}}}}}}}
                        ]
                    }
                }
            }
        ],
        "uap": {"tag": "Uap", "contents": ["010", "020", "030", "040"]}
    }]
})json";

// Spec with extended item
constexpr std::string_view kExtendedCodecSpec = R"json({
    "categories": [{
        "number": 211,
        "title": "Extended Item Test",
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
                            null,
                            {"tag": "Item", "contents": {"name": "EXT1_DATA", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 7}}}}},
                            null
                        ]
                    }
                }
            }
        ],
        "uap": {"tag": "Uap", "contents": ["010", "070"]}
    }]
})json";

// Spec with repetitive item
constexpr std::string_view kRepetitiveCodecSpec = R"json({
    "categories": [{
        "number": 212,
        "title": "Repetitive Item Test",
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
            }
        ],
        "uap": {"tag": "Uap", "contents": ["010", "080"]}
    }]
})json";

// Spec with 2-byte repetitive counter (up to 65535 repetitions)
constexpr std::string_view kRepetitive2ByteCodecSpec = R"json({
    "categories": [{
        "number": 213,
        "title": "Repetitive 2-Byte Counter Test",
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
                "name": "090",
                "title": "Large Repetitive Data",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Repetitive",
                        "contents": {
                            "type": {"tag": "RepetitiveRegular", "contents": {"byteSize": 2}},
                            "variation": {
                                "tag": "Group",
                                "contents": [
                                    {"tag": "Item", "contents": {"name": "ID", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 16}}}}},
                                    {"tag": "Item", "contents": {"name": "VAL", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 16}}}}}
                                ]
                            }
                        }
                    }
                }
            }
        ],
        "uap": {"tag": "Uap", "contents": ["010", "090"]}
    }]
})json";

// Spec with FX-based repetition (RepetitiveFx, no counter prefix)
constexpr std::string_view kRepetitiveFxCodecSpec = R"json({
    "categories": [{
        "number": 214,
        "title": "RepetitiveFx Test",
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
                "name": "080",
                "title": "FX-Based Repetitive Data",
                "rule": {
                    "tag": "ContextFree",
                    "contents": {
                        "tag": "Repetitive",
                        "contents": {
                            "type": {"tag": "RepetitiveFx", "contents": []},
                            "variation": {
                                "tag": "Element",
                                "contents": {"bitSize": 8}
                            }
                        }
                    }
                }
            }
        ],
        "uap": {"tag": "Uap", "contents": ["010", "080"]}
    }]
})json";

// ============================================================================
// Helper Functions
// ============================================================================

std::unique_ptr<GenericCodec> createTestCodec(std::string_view spec_json) {
    auto result = SpecLoader::loadString(spec_json, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());
    REQUIRE(!result->empty());
    return std::make_unique<GenericCodec>(std::move((*result)[0]));
}

// ============================================================================
// GenericCodec Creation Tests
// ============================================================================

TEST_CASE("GenericCodec creation", "[spec][codec][creation]") {
    SECTION("creates codec from SpecDocument") {
        auto result = SpecLoader::loadString(kSimpleCodecSpec, SpecFormat::AsterixJson);
        REQUIRE(result.has_value());
        REQUIRE(!result->empty());

        GenericCodec codec(std::move((*result)[0]));

        REQUIRE(value(codec.category()) == 210);
        REQUIRE(codec.edition().major == 1);
        REQUIRE(codec.edition().minor == 0);
    }

    SECTION("creates codec from shared SpecDocument") {
        auto result = SpecLoader::loadString(kSimpleCodecSpec, SpecFormat::AsterixJson);
        REQUIRE(result.has_value());
        REQUIRE(!result->empty());

        auto shared_spec = std::make_shared<const SpecDocument>(std::move((*result)[0]));
        GenericCodec codec(shared_spec);

        REQUIRE(value(codec.category()) == 210);
    }

    SECTION("returns correct data item definitions") {
        auto codec = createTestCodec(kSimpleCodecSpec);

        auto defs = codec->dataItemDefs();
        REQUIRE_FALSE(defs.empty());

        // Should have 4 items defined
        REQUIRE(defs.size() >= 4);
    }
}

// ============================================================================
// Fixed Item Decoding Tests
// ============================================================================

TEST_CASE("GenericCodec decodes fixed items", "[spec][codec][decode][fixed]") {
    auto codec = createTestCodec(kSimpleCodecSpec);

    SECTION("decodes Data Source ID (I010)") {
        // FSPEC: 0x80 (only FRN 1 present) + I010: SAC=25, SIC=100
        std::vector<uint8_t> data = {0x80, 25, 100};

        framing::DataBlock block(cat(210), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& msg = (*result)[0];
        REQUIRE(msg.items().size() == 1);

        // Check item 10
        auto it = msg.items().find(di(10));
        REQUIRE(it != msg.items().end());

        const auto& item = it->second;
        auto sac = item.get<uint64_t>("SAC");
        auto sic = item.get<uint64_t>("SIC");

        REQUIRE(sac.has_value());
        REQUIRE(sic.has_value());
        REQUIRE(*sac == 25);
        REQUIRE(*sic == 100);
    }

    SECTION("decodes Time of Day (I020) with scaling") {
        // FSPEC: 0x40 (FRN 2) + I020: 24-bit ToD
        // ToD = 0x00E100 = 57600 -> 57600/128 = 450.0 seconds
        std::vector<uint8_t> data = {0x40, 0x00, 0xE1, 0x00};

        framing::DataBlock block(cat(210), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& msg = (*result)[0];
        auto it = msg.items().find(di(20));
        REQUIRE(it != msg.items().end());

        auto tod = it->second.get<double>("ToD");
        REQUIRE(tod.has_value());
        REQUIRE(*tod == Approx(450.0).margin(0.01));
    }

    SECTION("decodes Position (I030) with signed scaling") {
        // FSPEC: 0x20 (FRN 3) + I030: LAT + LON (24 bits each)
        // LAT = 0x3FFFFF -> positive max ≈ 89.99997 deg
        // LON = 0xC00001 -> negative (sign extended) ≈ -89.99997 deg
        std::vector<uint8_t> data = {
            0x20,
            0x3F, 0xFF, 0xFF,  // LAT (positive)
            0xC0, 0x00, 0x01   // LON (negative, MSB set)
        };

        framing::DataBlock block(cat(210), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& msg = (*result)[0];
        auto it = msg.items().find(di(30));
        REQUIRE(it != msg.items().end());

        auto lat = it->second.get<double>("LAT");
        auto lon = it->second.get<double>("LON");

        REQUIRE(lat.has_value());
        REQUIRE(lon.has_value());
        REQUIRE(*lat > 0);  // Positive latitude
        REQUIRE(*lon < 0);  // Negative longitude
    }

    SECTION("decodes multiple items") {
        // FSPEC: 0xC0 (FRN 1 and 2) + I010 + I020
        std::vector<uint8_t> data = {
            0xC0,              // FSPEC: FRN 1 + 2
            25, 100,           // I010: SAC=25, SIC=100
            0x00, 0x00, 0x80   // I020: ToD = 128 -> 1.0 second
        };

        framing::DataBlock block(cat(210), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& msg = (*result)[0];
        REQUIRE(msg.items().size() == 2);
        REQUIRE(msg.items().contains(di(10)));
        REQUIRE(msg.items().contains(di(20)));
    }
}

// ============================================================================
// Extended Item Decoding Tests
// ============================================================================

TEST_CASE("GenericCodec decodes extended items", "[spec][codec][decode][extended]") {
    auto codec = createTestCodec(kExtendedCodecSpec);

    SECTION("decodes extended item without extension") {
        // FSPEC: 0x40 (FRN 2) + I070: single octet with FX=0
        // CNF=1, RAD=2, DOU=0, MAH=1, CDM=0, FX=0
        // Binary: 01 10 0 1 0 0 = 0x64
        std::vector<uint8_t> data = {0x40, 0x64};

        framing::DataBlock block(cat(211), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& msg = (*result)[0];
        auto it = msg.items().find(di(70));
        REQUIRE(it != msg.items().end());
    }

    SECTION("decodes extended item with one extension") {
        // FSPEC: 0x40 (FRN 2) + I070: primary with FX=1, then extension with FX=0
        // Primary: CNF=1, RAD=2, DOU=0, MAH=1, CDM=0, FX=1 = 0x65
        // Extension: some data with FX=0 = 0x00
        std::vector<uint8_t> data = {0x40, 0x65, 0x00};

        framing::DataBlock block(cat(211), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& msg = (*result)[0];
        auto it = msg.items().find(di(70));
        REQUIRE(it != msg.items().end());

        // Raw data should include both octets
        REQUIRE(it->second.raw_data.size() == 2);
    }
}

// ============================================================================
// Repetitive Item Decoding Tests
// ============================================================================

TEST_CASE("GenericCodec decodes repetitive items", "[spec][codec][decode][repetitive]") {
    auto codec = createTestCodec(kRepetitiveCodecSpec);

    SECTION("decodes repetitive item with zero repetitions") {
        // FSPEC: 0x40 (FRN 2) + I080: REP=0
        std::vector<uint8_t> data = {0x40, 0x00};

        framing::DataBlock block(cat(212), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& msg = (*result)[0];
        auto it = msg.items().find(di(80));
        REQUIRE(it != msg.items().end());

        auto rep = it->second.get<uint64_t>("REP");
        REQUIRE(rep.has_value());
        REQUIRE(*rep == 0);
    }

    SECTION("decodes repetitive item with multiple repetitions") {
        // FSPEC: 0x40 (FRN 2) + I080: REP=3 + 3x(TYPE, SEV)
        std::vector<uint8_t> data = {
            0x40,
            0x03,           // REP = 3
            0x01, 0x05,     // Warning 1: TYPE=1, SEV=5
            0x02, 0x03,     // Warning 2: TYPE=2, SEV=3
            0x03, 0x01      // Warning 3: TYPE=3, SEV=1
        };

        framing::DataBlock block(cat(212), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& msg = (*result)[0];
        auto it = msg.items().find(di(80));
        REQUIRE(it != msg.items().end());

        auto rep = it->second.get<uint64_t>("REP");
        REQUIRE(rep.has_value());
        REQUIRE(*rep == 3);

        // Raw data should include REP byte + 6 bytes of warnings
        REQUIRE(it->second.raw_data.size() == 7);
    }
}

TEST_CASE("GenericCodec decodes 2-byte counter repetitive items", "[spec][codec][decode][repetitive]") {
    auto codec = createTestCodec(kRepetitive2ByteCodecSpec);

    SECTION("decodes with zero repetitions") {
        // FSPEC: 0x40 (FRN 2) + I090: REP=0x0000 (2 bytes)
        std::vector<uint8_t> data = {0x40, 0x00, 0x00};

        framing::DataBlock block(cat(213), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& msg = (*result)[0];
        auto it = msg.items().find(di(90));
        REQUIRE(it != msg.items().end());

        auto rep = it->second.get<uint64_t>("REP");
        REQUIRE(rep.has_value());
        REQUIRE(*rep == 0);
    }

    SECTION("decodes with small count (fits in 1 byte)") {
        // FSPEC: 0x40 (FRN 2) + I090: REP=0x0003 + 3x(ID:2, VAL:2)
        std::vector<uint8_t> data = {
            0x40,
            0x00, 0x03,         // REP = 3 (big endian)
            0x00, 0x01, 0x00, 0x10,  // Item 1: ID=1, VAL=16
            0x00, 0x02, 0x00, 0x20,  // Item 2: ID=2, VAL=32
            0x00, 0x03, 0x00, 0x30   // Item 3: ID=3, VAL=48
        };

        framing::DataBlock block(cat(213), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& msg = (*result)[0];
        auto it = msg.items().find(di(90));
        REQUIRE(it != msg.items().end());

        auto rep = it->second.get<uint64_t>("REP");
        REQUIRE(rep.has_value());
        REQUIRE(*rep == 3);

        // Raw data: 2-byte counter + 12 bytes of data (3 * 4 bytes each)
        REQUIRE(it->second.raw_data.size() == 14);
    }

    SECTION("decodes with count > 255 (requires 2-byte counter)") {
        // REP = 300 (0x012C) - exceeds 1-byte max of 255
        std::vector<uint8_t> data = {0x40, 0x01, 0x2C};  // FSPEC + REP=300

        // Add 300 repetitions of 4-byte items (ID:2 + VAL:2)
        for (int i = 0; i < 300; ++i) {
            uint16_t id = static_cast<uint16_t>(i + 1);
            uint16_t val = static_cast<uint16_t>(i * 10);
            data.push_back(static_cast<uint8_t>(id >> 8));
            data.push_back(static_cast<uint8_t>(id & 0xFF));
            data.push_back(static_cast<uint8_t>(val >> 8));
            data.push_back(static_cast<uint8_t>(val & 0xFF));
        }

        framing::DataBlock block(cat(213), data);
        auto result = codec->decodeBlock(block);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& msg = (*result)[0];
        auto it = msg.items().find(di(90));
        REQUIRE(it != msg.items().end());

        auto rep = it->second.get<uint64_t>("REP");
        REQUIRE(rep.has_value());
        REQUIRE(*rep == 300);

        // Raw data: 2-byte counter + 1200 bytes of data (300 * 4 bytes)
        REQUIRE(it->second.raw_data.size() == 1202);
    }
}

TEST_CASE("GenericCodec encodes 2-byte counter repetitive items", "[spec][codec][encode][repetitive]") {
    auto codec = createTestCodec(kRepetitive2ByteCodecSpec);

    SECTION("encodes with count > 255 using _repetitions") {
        Message msg;
        msg.setCategory(cat(213));

        ParsedDataItem item;
        item.number = di(90);

        // Build 300 repetitions
        FieldArray reps;
        for (int i = 0; i < 300; ++i) {
            FieldMap rep_fields;
            rep_fields[fieldId("ID")] = FieldValue(static_cast<uint64_t>(i + 1));
            rep_fields[fieldId("VAL")] = FieldValue(static_cast<uint64_t>(i * 10));
            reps.push_back(FieldValue(std::move(rep_fields)));
        }
        item.fields[fieldId("_repetitions")] = FieldValue(std::move(reps));

        msg.addItem(std::move(item));

        auto result = codec->encode(msg);
        REQUIRE(result.has_value());

        // Should produce FSPEC(1) + REP(2) + 300*4 bytes = 1203 bytes
        REQUIRE(result->size() == 1203);
        REQUIRE((*result)[0] == 0x40);  // FSPEC with FRN 2
        REQUIRE((*result)[1] == 0x01);  // REP high byte (300 = 0x012C)
        REQUIRE((*result)[2] == 0x2C);  // REP low byte
    }

    SECTION("rejects count exceeding 2-byte max") {
        Message msg;
        msg.setCategory(cat(213));

        ParsedDataItem item;
        item.number = di(90);

        // Build 65536 repetitions (exceeds 16-bit max of 65535)
        FieldArray reps;
        for (int i = 0; i < 65536; ++i) {
            FieldMap rep_fields;
            rep_fields[fieldId("ID")] = FieldValue(static_cast<uint64_t>(1));
            rep_fields[fieldId("VAL")] = FieldValue(static_cast<uint64_t>(1));
            reps.push_back(FieldValue(std::move(rep_fields)));
        }
        item.fields[fieldId("_repetitions")] = FieldValue(std::move(reps));

        msg.addItem(std::move(item));

        auto result = codec->encode(msg);
        REQUIRE_FALSE(result.has_value());
        // Should fail with encoding error about exceeding max count
    }
}

TEST_CASE("GenericCodec decodes RepetitiveFx items", "[spec][codec][decode][repetitive][fx]") {
    auto codec = createTestCodec(kRepetitiveFxCodecSpec);

    SECTION("decodes single repetition (FX=0)") {
        // FSPEC: 0x40 (FRN 2) + I080: 0xAA with FX=0 (last octet)
        // RepetitiveFx format: each octet has 7 data bits + 1 FX bit
        // 0xAA = 10101010, bit 0 (FX) = 0, so this is the last octet
        std::vector<uint8_t> data = {0x40, 0xAA};

        framing::DataBlock block(cat(214), data);
        auto result = codec->decodeBlock(block);
        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& msg = (*result)[0];
        auto it = msg.items().find(di(80));
        REQUIRE(it != msg.items().end());
        // Should have raw data of 1 octet
        REQUIRE(it->second.raw_data.size() == 1);
        REQUIRE(it->second.raw_data[0] == 0xAA);
    }

    SECTION("decodes multiple repetitions (FX=1, FX=1, FX=0)") {
        // FSPEC: 0x40 (FRN 2) + I080: 3 octets with FX chain
        // 0x55 = 01010101, FX=1 (continue)
        // 0x57 = 01010111, FX=1 (continue)
        // 0x54 = 01010100, FX=0 (last)
        std::vector<uint8_t> data = {0x40, 0x55, 0x57, 0x54};

        framing::DataBlock block(cat(214), data);
        auto result = codec->decodeBlock(block);
        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& msg = (*result)[0];
        auto it = msg.items().find(di(80));
        REQUIRE(it != msg.items().end());
        // Should have raw data of 3 octets
        REQUIRE(it->second.raw_data.size() == 3);
        REQUIRE(it->second.raw_data[0] == 0x55);
        REQUIRE(it->second.raw_data[1] == 0x57);
        REQUIRE(it->second.raw_data[2] == 0x54);
    }

    SECTION("decodes long FX chain") {
        // 10 octets: first 9 with FX=1, last with FX=0
        std::vector<uint8_t> data = {0x40};  // FSPEC
        for (int i = 0; i < 9; ++i) {
            data.push_back(0x01);  // Data=0, FX=1 (continue)
        }
        data.push_back(0x00);  // Data=0, FX=0 (last)

        framing::DataBlock block(cat(214), data);
        auto result = codec->decodeBlock(block);
        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        const auto& msg = (*result)[0];
        auto it = msg.items().find(di(80));
        REQUIRE(it != msg.items().end());
        REQUIRE(it->second.raw_data.size() == 10);
    }
}

TEST_CASE("GenericCodec encodes RepetitiveFx items", "[spec][codec][encode][repetitive][fx]") {
    auto codec = createTestCodec(kRepetitiveFxCodecSpec);

    SECTION("encodes single repetition") {
        Message msg;
        msg.setCategory(cat(214));

        ParsedDataItem item;
        item.number = di(80);

        // Build 1 repetition with data value
        FieldArray reps;
        FieldMap rep_fields;
        rep_fields[fieldId("")] = FieldValue(static_cast<uint64_t>(0x54));  // 01010100, will get FX=0
        reps.push_back(FieldValue(std::move(rep_fields)));
        item.fields[fieldId("_repetitions")] = FieldValue(std::move(reps));

        msg.addItem(std::move(item));

        auto result = codec->encode(msg);
        REQUIRE(result.has_value());

        // Should produce FSPEC(1) + 1 octet with FX=0
        REQUIRE(result->size() == 2);
        REQUIRE((*result)[0] == 0x40);  // FSPEC with FRN 2
        // Last octet should have FX=0
        REQUIRE(((*result)[1] & 0x01) == 0);
    }

    SECTION("encodes multiple repetitions with FX chain") {
        Message msg;
        msg.setCategory(cat(214));

        ParsedDataItem item;
        item.number = di(80);

        // Build 3 repetitions
        FieldArray reps;
        for (int i = 0; i < 3; ++i) {
            FieldMap rep_fields;
            rep_fields[fieldId("")] = FieldValue(static_cast<uint64_t>(0x10 * i));
            reps.push_back(FieldValue(std::move(rep_fields)));
        }
        item.fields[fieldId("_repetitions")] = FieldValue(std::move(reps));

        msg.addItem(std::move(item));

        auto result = codec->encode(msg);
        REQUIRE(result.has_value());

        // Should produce FSPEC(1) + 3 octets
        REQUIRE(result->size() == 4);
        REQUIRE((*result)[0] == 0x40);  // FSPEC with FRN 2
        // First two octets should have FX=1, last should have FX=0
        REQUIRE(((*result)[1] & 0x01) == 1);
        REQUIRE(((*result)[2] & 0x01) == 1);
        REQUIRE(((*result)[3] & 0x01) == 0);
    }
}

// ============================================================================
// Encoding Tests
// ============================================================================

TEST_CASE("GenericCodec encodes fixed items", "[spec][codec][encode][fixed]") {
    auto codec = createTestCodec(kSimpleCodecSpec);

    SECTION("encodes Data Source ID from fields") {
        Message msg;
        msg.setCategory(cat(210));

        ParsedDataItem item;
        item.number = di(10);
        // Use fields (API approach) instead of raw_data
        item.fields[fieldId("SAC")] = FieldValue(static_cast<uint64_t>(25));
        item.fields[fieldId("SIC")] = FieldValue(static_cast<uint64_t>(100));

        msg.addItem(std::move(item));

        auto result = codec->encode(msg);
        REQUIRE(result.has_value());

        // Should produce FSPEC + I010
        REQUIRE(result->size() >= 3);
        REQUIRE((*result)[0] == 0x80);  // FSPEC with only FRN 1
        REQUIRE((*result)[1] == 25);    // SAC
        REQUIRE((*result)[2] == 100);   // SIC
    }
}

// ============================================================================
// Roundtrip Tests
// ============================================================================

TEST_CASE("GenericCodec roundtrip encode/decode", "[spec][codec][roundtrip]") {
    auto codec = createTestCodec(kSimpleCodecSpec);

    SECTION("roundtrip Data Source ID") {
        // Original data
        std::vector<uint8_t> original = {0x80, 25, 100};

        framing::DataBlock block(cat(210), original);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        // Re-encode
        auto encode_result = codec->encode((*decode_result)[0]);
        REQUIRE(encode_result.has_value());

        // Compare (should match original)
        REQUIRE(*encode_result == original);
    }

    SECTION("roundtrip multiple items") {
        // Original: FSPEC + I010 + I020
        std::vector<uint8_t> original = {
            0xC0,              // FSPEC
            25, 100,           // I010
            0x00, 0x00, 0x80   // I020
        };

        framing::DataBlock block(cat(210), original);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());

        auto encode_result = codec->encode((*decode_result)[0]);
        REQUIRE(encode_result.has_value());

        REQUIRE(*encode_result == original);
    }
}

// ============================================================================
// Error Handling Tests
// ============================================================================

TEST_CASE("GenericCodec error handling", "[spec][codec][error]") {
    auto codec = createTestCodec(kSimpleCodecSpec);

    SECTION("handles empty data block") {
        std::vector<uint8_t> data = {};
        framing::DataBlock block(cat(210), data);

        auto result = codec->decodeBlock(block);
        // Should return error or empty result
        if (result.has_value()) {
            REQUIRE(result->empty());
        }
    }

    SECTION("handles truncated data gracefully") {
        // FSPEC says FRN 1 is present, but data is missing
        std::vector<uint8_t> data = {0x80};  // FSPEC only, no I010 data

        framing::DataBlock block(cat(210), data);
        auto result = codec->decodeBlock(block);

        // Codec handles truncated data gracefully - returns a result without crashing
        // May return empty or partial results depending on implementation
        REQUIRE(result.has_value());
    }

    SECTION("handles wrong category") {
        std::vector<uint8_t> data = {0x80, 25, 100};
        framing::DataBlock block(cat(99), data);  // Wrong category

        auto result = codec->decodeBlock(block);
        // Codec should reject mismatched category
        REQUIRE_FALSE(result.has_value());
    }
}

// ============================================================================
// Metadata Tests
// ============================================================================

TEST_CASE("GenericCodec metadata", "[spec][codec][metadata]") {
    auto codec = createTestCodec(kSimpleCodecSpec);

    SECTION("returns correct category") {
        REQUIRE(value(codec->category()) == 210);
    }

    SECTION("returns correct edition") {
        REQUIRE(codec->edition().major == 1);
        REQUIRE(codec->edition().minor == 0);
    }

    SECTION("returns name") {
        auto name = codec->name();
        REQUIRE_FALSE(name.empty());
    }

    SECTION("provides data item definitions") {
        auto defs = codec->dataItemDefs();
        REQUIRE_FALSE(defs.empty());

        // Check that I010 definition exists
        bool found_i010 = false;
        for (const auto& def : defs) {
            if (value(def.number) == 10) {
                found_i010 = true;
                REQUIRE(def.frn == frn(1));
                break;
            }
        }
        REQUIRE(found_i010);
    }

    SECTION("provides access to underlying spec") {
        const auto& spec = codec->spec();
        REQUIRE(spec.category == 210);
        REQUIRE(spec.hasItem(10));
        REQUIRE(spec.hasItem(20));
        REQUIRE(spec.hasItem(30));
        REQUIRE(spec.hasItem(40));
    }
}

// ============================================================================
// UAP Selection Tests
// ============================================================================

// Spec with ByteEquals UAP condition
constexpr std::string_view kByteEqualsUapSpec = R"json({
    "categories": [{
        "number": 240,
        "title": "ByteEquals UAP Test",
        "edition": {"major": 1, "minor": 0},
        "catalogue": [
            {
                "name": "010",
                "rule": {"tag": "ContextFree", "contents": {"tag": "Group", "contents": [
                    {"tag": "Item", "contents": {"name": "SAC", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}},
                    {"tag": "Item", "contents": {"name": "SIC", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}}
                ]}}
            },
            {
                "name": "000",
                "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}
            },
            {
                "name": "020",
                "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 16}}}
            },
            {
                "name": "030",
                "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 24}}}
            }
        ],
        "uap": {"tag": "Uap", "contents": ["010", "000", "020", null]}
    }]
})json";

TEST_CASE("GenericCodec UAP selection ByteEquals", "[spec][codec][uap]") {
    // Load spec and manually add a conditional UAP for testing
    auto result = SpecLoader::loadString(kByteEqualsUapSpec, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());
    REQUIRE(!result->empty());

    auto& spec = (*result)[0];

    // Add a conditional UAP that uses ByteEquals
    // Condition: byte 4 (the MsgType byte after FSPEC + I010) equals 2
    std::vector<UapEntry> alt_entries;
    alt_entries.push_back({1, 10});   // FRN 1 -> I010
    alt_entries.push_back({2, 0});    // FRN 2 -> I000
    alt_entries.push_back({3, 30});   // FRN 3 -> I030 (different from default I020!)

    auto condition = UapCondition::byteEquals(4, 2);
    spec.conditional_uaps.emplace_back(condition, std::move(alt_entries));

    auto codec = std::make_unique<GenericCodec>(std::move(spec));

    SECTION("uses default UAP when condition not met") {
        // FSPEC: 0xE0 (FRN 1,2,3) + I010: SAC=1,SIC=2 + I000: MsgType=1 + I020: 2 bytes
        std::vector<uint8_t> data = {0xE0, 0x01, 0x02, 0x01, 0xAA, 0xBB};

        framing::DataBlock block(cat(240), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        const auto& msg = (*decode_result)[0];
        REQUIRE(msg.hasItem(di(10)));
        REQUIRE(msg.hasItem(di(0)));
        REQUIRE(msg.hasItem(di(20)));  // Default UAP has I020
        REQUIRE_FALSE(msg.hasItem(di(30)));  // Alt UAP has I030
    }

    SECTION("uses conditional UAP when condition met") {
        // FSPEC: 0xE0 (FRN 1,2,3) + I010: SAC=1,SIC=2 + I000: MsgType=2 + I030: 3 bytes
        std::vector<uint8_t> data = {0xE0, 0x01, 0x02, 0x02, 0xAA, 0xBB, 0xCC};

        framing::DataBlock block(cat(240), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        const auto& msg = (*decode_result)[0];
        REQUIRE(msg.hasItem(di(10)));
        REQUIRE(msg.hasItem(di(0)));
        REQUIRE_FALSE(msg.hasItem(di(20)));  // Default UAP has I020
        REQUIRE(msg.hasItem(di(30)));  // Alt UAP has I030
    }
}

TEST_CASE("GenericCodec UAP selection ByteEquals with mask", "[spec][codec][uap]") {
    auto result = SpecLoader::loadString(kByteEqualsUapSpec, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());

    auto& spec = (*result)[0];

    // Add conditional UAP with masked byte comparison
    // Condition: (byte 4 & 0x07) == 3
    std::vector<UapEntry> alt_entries;
    alt_entries.push_back({1, 10});
    alt_entries.push_back({2, 0});
    alt_entries.push_back({3, 30});

    auto condition = UapCondition::byteEquals(4, 3, 0x07);
    spec.conditional_uaps.emplace_back(condition, std::move(alt_entries));

    auto codec = std::make_unique<GenericCodec>(std::move(spec));

    SECTION("mask applied correctly - matches") {
        // MsgType = 0x0B (binary: 00001011, masked with 0x07 = 011 = 3)
        std::vector<uint8_t> data = {0xE0, 0x01, 0x02, 0x0B, 0xAA, 0xBB, 0xCC};

        framing::DataBlock block(cat(240), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        const auto& msg = (*decode_result)[0];
        REQUIRE(msg.hasItem(di(30)));  // Alt UAP
    }

    SECTION("mask applied correctly - no match") {
        // MsgType = 0x04 (binary: 00000100, masked with 0x07 = 100 = 4, not 3)
        std::vector<uint8_t> data = {0xE0, 0x01, 0x02, 0x04, 0xAA, 0xBB};

        framing::DataBlock block(cat(240), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        const auto& msg = (*decode_result)[0];
        REQUIRE(msg.hasItem(di(20)));  // Default UAP
    }
}

TEST_CASE("GenericCodec UAP selection ItemEquals", "[spec][codec][uap]") {
    auto result = SpecLoader::loadString(kByteEqualsUapSpec, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());

    auto& spec = (*result)[0];

    // Modify item 000 directly in the items map
    // The Element needs proper fields for ItemEquals to work
    if (spec.items.contains(0)) {
        auto& item000 = spec.items[0];
        item000.variation.fields.clear();
        FieldSpec field_spec;
        field_spec.name = "MsgType";
        field_spec.bit_size = 8;
        field_spec.content = FieldContent::unsigned_int();
        item000.variation.fields.push_back(std::move(field_spec));
    }

    // Add conditional UAP with ItemEquals condition
    std::vector<UapEntry> alt_entries;
    alt_entries.push_back({1, 10});
    alt_entries.push_back({2, 0});
    alt_entries.push_back({3, 30});

    auto condition = UapCondition::itemEquals(0, "MsgType", 5);
    spec.conditional_uaps.emplace_back(condition, std::move(alt_entries));

    auto codec = std::make_unique<GenericCodec>(std::move(spec));

    SECTION("ItemEquals condition matches") {
        // FSPEC: 0xE0 + I010 + I000: MsgType=5 + I030
        std::vector<uint8_t> data = {0xE0, 0x01, 0x02, 0x05, 0xAA, 0xBB, 0xCC};

        framing::DataBlock block(cat(240), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        const auto& msg = (*decode_result)[0];
        REQUIRE(msg.hasItem(di(30)));  // Alt UAP selected
    }

    SECTION("ItemEquals condition does not match") {
        // FSPEC: 0xE0 + I010 + I000: MsgType=1 + I020
        std::vector<uint8_t> data = {0xE0, 0x01, 0x02, 0x01, 0xAA, 0xBB};

        framing::DataBlock block(cat(240), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        const auto& msg = (*decode_result)[0];
        REQUIRE(msg.hasItem(di(20)));  // Default UAP selected
    }
}

TEST_CASE("GenericCodec UAP selection default fallback", "[spec][codec][uap]") {
    auto result = SpecLoader::loadString(kByteEqualsUapSpec, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());

    auto& spec = (*result)[0];

    // Add multiple conditional UAPs, none matching
    std::vector<UapEntry> alt1;
    alt1.push_back({1, 10});
    alt1.push_back({2, 0});
    alt1.push_back({3, 30});
    spec.conditional_uaps.emplace_back(UapCondition::byteEquals(4, 100), std::move(alt1));

    std::vector<UapEntry> alt2;
    alt2.push_back({1, 10});
    alt2.push_back({2, 0});
    alt2.push_back({3, 30});
    spec.conditional_uaps.emplace_back(UapCondition::byteEquals(4, 200), std::move(alt2));

    auto codec = std::make_unique<GenericCodec>(std::move(spec));

    SECTION("falls back to default when no condition matches") {
        // MsgType = 50, doesn't match 100 or 200
        std::vector<uint8_t> data = {0xE0, 0x01, 0x02, 50, 0xAA, 0xBB};

        framing::DataBlock block(cat(240), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        const auto& msg = (*decode_result)[0];
        REQUIRE(msg.hasItem(di(20)));  // Default UAP
        REQUIRE_FALSE(msg.hasItem(di(30)));
    }
}

TEST_CASE("GenericCodec UAP selection BitSet", "[spec][codec][uap]") {
    auto result = SpecLoader::loadString(kByteEqualsUapSpec, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());

    auto& spec = (*result)[0];

    // Add conditional UAP with BitSet condition
    // Condition: FRN 3 is present in FSPEC
    std::vector<UapEntry> alt_entries;
    alt_entries.push_back({1, 10});   // FRN 1 -> I010
    alt_entries.push_back({2, 0});    // FRN 2 -> I000
    alt_entries.push_back({3, 30});   // FRN 3 -> I030 (different from default I020!)

    auto condition = UapCondition::bitSet(3);
    spec.conditional_uaps.emplace_back(condition, std::move(alt_entries));

    auto codec = std::make_unique<GenericCodec>(std::move(spec));

    SECTION("BitSet condition matches when FRN is present") {
        // FSPEC: 0xE0 (FRN 1,2,3 all set) + I010 + I000 + I030
        std::vector<uint8_t> data = {0xE0, 0x01, 0x02, 0x05, 0xAA, 0xBB, 0xCC};

        framing::DataBlock block(cat(240), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        const auto& msg = (*decode_result)[0];
        REQUIRE(msg.hasItem(di(30)));  // Alt UAP selected (has I030)
    }

    SECTION("BitSet condition does not match when FRN is absent") {
        // FSPEC: 0xC0 (FRN 1,2 set, FRN 3 NOT set) + I010 + I000
        // When FRN 3 is not set, the BitSet condition fails, so default UAP is used.
        // But since FRN 3 is not in FSPEC, neither I020 (default) nor I030 (alt) is present.
        std::vector<uint8_t> data = {0xC0, 0x01, 0x02, 0x05};

        framing::DataBlock block(cat(240), data);
        auto decode_result = codec->decodeBlock(block);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->size() == 1);

        const auto& msg = (*decode_result)[0];
        // Verify decode succeeded with items present per FSPEC
        REQUIRE(msg.hasItem(di(10)));  // FRN 1 is set
        REQUIRE(msg.hasItem(di(0)));   // FRN 2 is set
        // FRN 3 is not set, so neither I020 nor I030 should be present
        REQUIRE_FALSE(msg.hasItem(di(20)));
        REQUIRE_FALSE(msg.hasItem(di(30)));
    }
}
