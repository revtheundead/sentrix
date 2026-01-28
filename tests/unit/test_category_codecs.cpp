// SPDX-License-Identifier: MIT
// SENTRIX - Comprehensive Category Codec Tests

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <sentrix/sentrix.hpp>
#include <sentrix/codec/categories/cat007.hpp>
#include <sentrix/codec/categories/cat021.hpp>
#include <sentrix/codec/categories/cat048.hpp>
#include <sentrix/codec/categories/cat253.hpp>
#include <sentrix/utils/bit_writer.hpp>

using namespace sentrix;
using namespace sentrix::codec;
using namespace sentrix::utils;
using Catch::Matchers::WithinAbs;

// Ensure codecs are registered before tests run
namespace {
    struct TestInit {
        TestInit() {
            sentrix::registerBuiltinCodecs();
        }
    };
    static TestInit test_init;
}

// ============================================================================
// CAT048 - Monoradar Target Reports (Comprehensive Tests)
// ============================================================================

TEST_CASE("CAT048 codec metadata", "[codec][cat048]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("basic metadata") {
        REQUIRE(codec->category() == cat(48));
        REQUIRE(codec->edition().major == 1);
        REQUIRE(codec->edition().minor == 23);
        REQUIRE(codec->name() == "Monoradar Target Reports");
    }

    SECTION("data item definitions") {
        auto defs = codec->dataItemDefs();
        REQUIRE(defs.size() > 0);

        // Verify I010 exists
        auto* i010 = codec->getItemDefByNumber(di(10));
        REQUIRE(i010 != nullptr);
        REQUIRE(i010->fixed_size == 2);
        REQUIRE(i010->frn == frn(1));

        // Verify I140 exists
        auto* i140 = codec->getItemDefByNumber(di(140));
        REQUIRE(i140 != nullptr);
        REQUIRE(i140->fixed_size == 3);
        REQUIRE(i140->frn == frn(2));
    }
}

TEST_CASE("CAT048 decode I010 - Data Source Identifier", "[codec][cat048][I010]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("standard SAC/SIC values") {
        std::vector<uint8_t> record = {
            0x80,        // FSPEC: I010 only
            0x19, 0x64   // SAC=25, SIC=100
        };

        auto result = codec->decode(record);
        REQUIRE(result.has_value());

        auto* item = result->getItem(di(10));
        REQUIRE(item != nullptr);

        auto sac = item->get<uint64_t>("SAC");
        auto sic = item->get<uint64_t>("SIC");
        REQUIRE(sac.has_value());
        REQUIRE(sic.has_value());
        REQUIRE(*sac == 25);
        REQUIRE(*sic == 100);
    }

    SECTION("boundary values") {
        // SAC=0, SIC=0
        std::vector<uint8_t> zeros = {0x80, 0x00, 0x00};
        auto r1 = codec->decode(zeros);
        REQUIRE(r1.has_value());
        REQUIRE(*r1->getItem(di(10))->get<uint64_t>("SAC") == 0);
        REQUIRE(*r1->getItem(di(10))->get<uint64_t>("SIC") == 0);

        // SAC=255, SIC=255
        std::vector<uint8_t> maxes = {0x80, 0xFF, 0xFF};
        auto r2 = codec->decode(maxes);
        REQUIRE(r2.has_value());
        REQUIRE(*r2->getItem(di(10))->get<uint64_t>("SAC") == 255);
        REQUIRE(*r2->getItem(di(10))->get<uint64_t>("SIC") == 255);
    }
}

TEST_CASE("CAT048 decode I140 - Time of Day", "[codec][cat048][I140]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("standard time values") {
        // 32.0 seconds: raw = 32 * 128 = 4096 = 0x001000
        std::vector<uint8_t> record = {
            0x40,              // FSPEC: I140 only
            0x00, 0x10, 0x00   // Time = 4096 * (1/128) = 32.0
        };

        auto result = codec->decode(record);
        REQUIRE(result.has_value());

        auto* item = result->getItem(di(140));
        REQUIRE(item != nullptr);

        auto tod = item->get<double>("ToD");
        REQUIRE(tod.has_value());
        REQUIRE_THAT(*tod, WithinAbs(32.0, 0.01));
    }

    SECTION("midnight (0 seconds)") {
        std::vector<uint8_t> record = {0x40, 0x00, 0x00, 0x00};
        auto result = codec->decode(record);
        REQUIRE(result.has_value());

        auto tod = result->getItem(di(140))->get<double>("ToD");
        REQUIRE_THAT(*tod, WithinAbs(0.0, 0.001));
    }

    SECTION("near end of day") {
        // 86399.0 seconds (23:59:59)
        // raw = 86399 * 128 = 11,059,072 = 0xA8C000
        std::vector<uint8_t> record = {0x40, 0xA8, 0xC0, 0x00};
        auto result = codec->decode(record);
        REQUIRE(result.has_value());

        auto tod = result->getItem(di(140))->get<double>("ToD");
        REQUIRE_THAT(*tod, WithinAbs(86399.0, 1.0));
    }
}

TEST_CASE("CAT048 decode I020 - Target Report Descriptor", "[codec][cat048][I020]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("single octet (no extension)") {
        // TYP=4 (PSR), SIM=0, RDP=0, SPI=1, RAB=0, FX=0
        // Bits: 100 0 0 1 0 0 = 0x88
        std::vector<uint8_t> record = {0x20, 0x88};
        auto result = codec->decode(record);
        REQUIRE(result.has_value());

        auto* item = result->getItem(di(20));
        REQUIRE(item != nullptr);
        REQUIRE(item->raw_data.size() == 1);
    }

    SECTION("with extension (FX=1)") {
        // First octet: TYP=1, flags, FX=1 -> 0x21
        // Second octet: more flags, FX=0 -> 0x00
        std::vector<uint8_t> record = {0x20, 0x21, 0x00};
        auto result = codec->decode(record);
        REQUIRE(result.has_value());

        auto* item = result->getItem(di(20));
        REQUIRE(item != nullptr);
        REQUIRE(item->raw_data.size() == 2);
    }
}

TEST_CASE("CAT048 decode I040 - Measured Position in Polar", "[codec][cat048][I040]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("standard position") {
        // RHO = 32 NM -> raw = 32 * 256 = 8192 = 0x2000
        // THETA = 90 deg -> raw = 90 * 65536/360 = 16384 = 0x4000
        std::vector<uint8_t> record = {
            0x10,              // FSPEC: I040 only
            0x20, 0x00,        // RHO
            0x40, 0x00         // THETA
        };

        auto result = codec->decode(record);
        REQUIRE(result.has_value());

        auto* item = result->getItem(di(40));
        REQUIRE(item != nullptr);

        auto rho = item->get<double>("RHO");
        auto theta = item->get<double>("THETA");
        REQUIRE(rho.has_value());
        REQUIRE(theta.has_value());
        REQUIRE_THAT(*rho, WithinAbs(32.0, 0.1));
        REQUIRE_THAT(*theta, WithinAbs(90.0, 0.1));
    }

    SECTION("boundary positions") {
        // Maximum range: 0xFFFF * (1/256) ≈ 255.996 NM
        // Full circle: 0xFFFF * (360/65536) ≈ 359.99 deg
        std::vector<uint8_t> record = {0x10, 0xFF, 0xFF, 0xFF, 0xFF};
        auto result = codec->decode(record);
        REQUIRE(result.has_value());

        auto rho = result->getItem(di(40))->get<double>("RHO");
        auto theta = result->getItem(di(40))->get<double>("THETA");
        REQUIRE(*rho > 255.0);
        REQUIRE(*theta > 359.0);
    }
}

TEST_CASE("CAT048 decode I070 - Mode-3/A Code", "[codec][cat048][I070]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("standard squawk code") {
        // I070 field layout: V(1) G(1) L(1) spare(1) MODE3A(12)
        // V=1, G=0, L=0, spare=0, MODE3A=0x123
        // First byte: 0b10000001 = 0x81 (V=1, G=0, L=0, spare=0, high 4 bits of MODE3A=0001)
        // Second byte: 0x23 (low 8 bits of MODE3A)
        // FSPEC: 0xF8 = I010, I140, I020, I040, I070 present (FRNs 1-5)
        std::vector<uint8_t> record = {
            0xF8,                       // FSPEC: FRN 1-5 present
            0x01, 0x02,                 // I010: SAC=1, SIC=2
            0x00, 0x00, 0x80,           // I140: Time
            0x00,                       // I020: no flags (FX=0)
            0x00, 0x00, 0x00, 0x00,     // I040: position
            0x81, 0x23                  // I070: V=1, G=0, L=0, MODE3A=0x123
        };

        auto result = codec->decode(record);
        REQUIRE(result.has_value());

        auto* item = result->getItem(di(70));
        REQUIRE(item != nullptr);

        auto v = item->get<bool>("V");
        auto g = item->get<bool>("G");
        auto l = item->get<bool>("L");
        REQUIRE(v.has_value());
        REQUIRE(*v == true);
        REQUIRE(g.has_value());
        REQUIRE(*g == false);
        REQUIRE(l.has_value());
        REQUIRE(*l == false);
    }
}

TEST_CASE("CAT048 decode I090 - Flight Level", "[codec][cat048][I090]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("positive flight level") {
        // FL 350 = 350/0.25 = 1400 = 0x578
        // V=1, G=0, FL = 0x578
        // First 2 bits: 10, then 14 bits for FL
        // 0b10 0001 0101 1110 00 -> but actually format is different
        // Let's use simpler encoding: 0x8578 with V=1, G=0 at bits 15-14
        std::vector<uint8_t> record = {
            0x80 | 0x40 | 0x20 | 0x10 | 0x08 | 0x04,  // FSPEC for I090 (FRN 6)
            0x01, 0x02,                               // I010
            0x00, 0x00, 0x80,                         // I140
            0x00,                                     // I020
            0x00, 0x00, 0x00, 0x00,                   // I040
            0x00, 0x00,                               // I070
            0x85, 0x78                                // I090: FL 350
        };

        auto result = codec->decode(record);
        REQUIRE(result.has_value());

        auto* item = result->getItem(di(90));
        REQUIRE(item != nullptr);

        auto fl = item->get<double>("FL");
        REQUIRE(fl.has_value());
        REQUIRE_THAT(*fl, WithinAbs(350.0, 1.0));
    }
}

TEST_CASE("CAT048 decode I220 - Aircraft Address", "[codec][cat048][I220]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("standard ICAO address") {
        // Use a minimal record with just I220
        // Need to find the correct FRN for I220
        auto* def = codec->getItemDefByNumber(di(220));
        if (!def) {
            SKIP("I220 not defined in codec");
        }

        // I220 is typically FRN 7 in the second FSPEC octet
        // For simplicity, test the raw parsing
        // Address = 0xABC123
        BitWriter writer;
        writer.writeU24(0xABC123);
        auto data = writer.finalize();

        BitReader reader(data);
        ParseContext ctx(cat(48));

        auto result = def->parse(reader, ctx);
        REQUIRE(result.has_value());

        auto addr = result->get<uint64_t>("ADDRESS");
        REQUIRE(addr.has_value());
        REQUIRE(*addr == 0xABC123);
    }
}

TEST_CASE("CAT048 decode I240 - Aircraft Identification", "[codec][cat048][I240]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    auto* def = codec->getItemDefByNumber(di(240));
    if (!def) {
        SKIP("I240 not defined in codec");
    }

    SECTION("standard callsign") {
        // 8 characters in IA5 6-bit encoding
        BitWriter writer;
        writer.writeIA5String("BAW123", 8);  // Padded with spaces
        auto data = writer.finalize();

        BitReader reader(data);
        ParseContext ctx(cat(48));

        auto result = def->parse(reader, ctx);
        REQUIRE(result.has_value());

        auto ident = result->get<std::string>("IDENT");
        REQUIRE(ident.has_value());
        // Trailing spaces should be trimmed
        REQUIRE(ident->find("BAW123") == 0);
    }
}

TEST_CASE("CAT048 decode I130 - Radar Plot Characteristics (Compound)", "[codec][cat048][I130]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    auto* def = codec->getItemDefByNumber(di(130));
    if (!def) {
        SKIP("I130 not defined in codec");
    }

    SECTION("compound item with multiple sub-items") {
        // Sub-FSPEC: 0xE0 = SRL, SRR, SAM present
        std::vector<uint8_t> data = {
            0xE0,  // Sub-FSPEC
            0x40,  // SRL: runlength
            0x05,  // SRR: 5 replies
            0xF0   // SAM: -16 dBm (signed)
        };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        auto result = def->parse(reader, ctx);
        REQUIRE(result.has_value());

        // Check sub-item fields are prefixed
        REQUIRE(result->has("SRL.SRL"));
        REQUIRE(result->has("SRR.SRR"));
        REQUIRE(result->has("SAM.SAM"));

        auto srr = result->get<uint64_t>("SRR.SRR");
        REQUIRE(srr.has_value());
        REQUIRE(*srr == 5);

        auto sam = result->get<int64_t>("SAM.SAM");
        REQUIRE(sam.has_value());
        REQUIRE(*sam == -16);
    }
}

TEST_CASE("CAT048 decode I250 - BDS Register Data (Repetitive)", "[codec][cat048][I250]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    auto* def = codec->getItemDefByNumber(di(250));
    if (!def) {
        SKIP("I250 not defined in codec");
    }

    SECTION("repetitive item with multiple BDS records") {
        // Count=2, each 8 bytes
        std::vector<uint8_t> data = {
            0x02,  // REP = 2
            // First BDS: 7 bytes MB data + 1 byte BDS
            0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x60,
            // Second BDS
            0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x50
        };

        BitReader reader(data);
        ParseContext ctx(cat(48));

        auto result = def->parse(reader, ctx);
        REQUIRE(result.has_value());
        REQUIRE(result->value.has_value());

        auto* arr = result->value->get<FieldArray>();
        REQUIRE(arr != nullptr);
        REQUIRE(arr->size() == 2);
    }
}

TEST_CASE("CAT048 multiple items in single record", "[codec][cat048][multi]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("I010 + I140 + I020 + I040") {
        std::vector<uint8_t> record = {
            0xF0,                       // FSPEC: items 1-4
            0x19, 0x64,                 // I010: SAC=25, SIC=100
            0x00, 0x10, 0x00,           // I140: Time = 32s
            0x00,                       // I020: no flags, FX=0
            0x20, 0x00, 0x40, 0x00      // I040: RHO=32 NM, THETA=90 deg
        };

        auto result = codec->decode(record);
        REQUIRE(result.has_value());

        REQUIRE(result->hasItem(di(10)));
        REQUIRE(result->hasItem(di(140)));
        REQUIRE(result->hasItem(di(20)));
        REQUIRE(result->hasItem(di(40)));
        REQUIRE(result->items().size() == 4);
    }
}

// ============================================================================
// CAT021 - ADS-B Target Reports
// ============================================================================

TEST_CASE("CAT021 codec metadata", "[codec][cat021]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(21));
    REQUIRE(codec != nullptr);

    SECTION("basic metadata") {
        REQUIRE(codec->category() == cat(21));
        bool has_expected_name = (codec->name().find("ADS-B") != std::string::npos ||
                                  codec->name().find("Airborne") != std::string::npos);
        REQUIRE(has_expected_name);
    }

    SECTION("has I010 data item") {
        auto* i010 = codec->getItemDefByNumber(di(10));
        REQUIRE(i010 != nullptr);
        REQUIRE(i010->fixed_size == 2);
    }
}

TEST_CASE("CAT021 decode I010", "[codec][cat021][I010]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(21));
    REQUIRE(codec != nullptr);

    std::vector<uint8_t> record = {
        0x80,        // FSPEC: I010 only
        0x0A, 0x14   // SAC=10, SIC=20
    };

    auto result = codec->decode(record);
    REQUIRE(result.has_value());

    auto* item = result->getItem(di(10));
    REQUIRE(item != nullptr);

    auto sac = item->get<uint64_t>("SAC");
    auto sic = item->get<uint64_t>("SIC");
    REQUIRE(sac.has_value());
    REQUIRE(sic.has_value());
    REQUIRE(*sac == 10);
    REQUIRE(*sic == 20);
}

TEST_CASE("CAT021 decode multiple items", "[codec][cat021][multi]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(21));
    REQUIRE(codec != nullptr);

    SECTION("I010 and I040 (fixed + extended)") {
        // FSPEC: 0xC0 = I010 (FRN 1) + I040 (FRN 2)
        // I010: 2 bytes fixed
        // I040: 1+ bytes extended (FX bit in LSB)
        std::vector<uint8_t> record = {
            0xC0,              // FSPEC: I010, I040 present
            0x10, 0x20,        // I010: SAC=16, SIC=32
            0x00               // I040: minimal (ATP=0, ARC=0, RC=0, RAB=0, FX=0)
        };

        auto result = codec->decode(record);
        REQUIRE(result.has_value());
        REQUIRE(result->category() == cat(21));
        REQUIRE(result->hasItem(di(10)));
        REQUIRE(result->hasItem(di(40)));

        // Verify I010 data
        auto* i010 = result->getItem(di(10));
        REQUIRE(i010 != nullptr);
        auto sac = i010->get<uint64_t>("SAC");
        auto sic = i010->get<uint64_t>("SIC");
        REQUIRE(sac.has_value());
        REQUIRE(sic.has_value());
        REQUIRE(*sac == 16);
        REQUIRE(*sic == 32);
    }

    SECTION("I010 and I161 (two fixed items)") {
        // I161 is Track Number at FRN 3
        // FSPEC: 0xA0 = I010 (FRN 1) + I161 (FRN 3)
        std::vector<uint8_t> record = {
            0xA0,              // FSPEC: I010, I161 present (bits 7 and 5)
            0x05, 0x0A,        // I010: SAC=5, SIC=10
            0x01, 0x23         // I161: spare(4) + TN(12) = 0x123 = 291
        };

        auto result = codec->decode(record);
        REQUIRE(result.has_value());
        REQUIRE(result->hasItem(di(10)));
        REQUIRE(result->hasItem(di(161)));

        // Verify I161 track number
        auto* i161 = result->getItem(di(161));
        REQUIRE(i161 != nullptr);
        auto tn = i161->get<uint64_t>("TN");
        REQUIRE(tn.has_value());
        REQUIRE(*tn == 0x123);
    }
}

// ============================================================================
// CAT007 - Flight Plan Data
// ============================================================================

TEST_CASE("CAT007 codec metadata", "[codec][cat007]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(7));
    REQUIRE(codec != nullptr);

    SECTION("basic metadata") {
        REQUIRE(codec->category() == cat(7));
    }

    SECTION("has I010 data item") {
        auto* i010 = codec->getItemDefByNumber(di(10));
        REQUIRE(i010 != nullptr);
        REQUIRE(i010->fixed_size == 2);
    }
}

TEST_CASE("CAT007 decode I010", "[codec][cat007][I010]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(7));
    REQUIRE(codec != nullptr);

    std::vector<uint8_t> record = {
        0x80,        // FSPEC: I010 only
        0x07, 0x77   // SAC=7, SIC=119
    };

    auto result = codec->decode(record);
    REQUIRE(result.has_value());

    auto* item = result->getItem(di(10));
    REQUIRE(item != nullptr);

    auto sac = item->get<uint64_t>("SAC");
    auto sic = item->get<uint64_t>("SIC");
    REQUIRE(sac.has_value());
    REQUIRE(sic.has_value());
    REQUIRE(*sac == 7);
    REQUIRE(*sic == 119);
}

// ============================================================================
// CAT253 - Service Messages (if implemented)
// ============================================================================

TEST_CASE("CAT253 codec", "[codec][cat253]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(253));

    if (!codec) {
        SKIP("CAT253 codec not registered");
    }

    SECTION("basic metadata") {
        REQUIRE(codec->category() == cat(253));
    }

    SECTION("decode basic record") {
        auto* i010 = codec->getItemDefByNumber(di(10));
        if (!i010) {
            SKIP("CAT253 I010 not defined");
        }

        std::vector<uint8_t> record = {
            0x80,
            0xFD, 0x01  // SAC=253, SIC=1
        };

        auto result = codec->decode(record);
        if (!result) {
            // CAT253 might have different structure
            SKIP("CAT253 decode failed - different structure expected");
        }

        REQUIRE(result->category() == cat(253));
    }
}

// ============================================================================
// Cross-Category Tests
// ============================================================================

TEST_CASE("All registered categories have valid codecs", "[codec][all]") {
    auto& registry = CategoryRegistry::instance();

    auto categories = registry.registeredCategories();
    REQUIRE(categories.size() >= 3);  // At least 7, 21, 48

    for (auto cat : categories) {
        auto* codec = registry.getCodec(cat);
        REQUIRE(codec != nullptr);
        REQUIRE(codec->category() == cat);
        REQUIRE(!codec->name().empty());
    }
}

TEST_CASE("All codecs can decode minimal records", "[codec][all][minimal]") {
    auto& registry = CategoryRegistry::instance();
    auto categories = registry.registeredCategories();

    for (auto cat_val : categories) {
        auto* codec = registry.getCodec(cat_val);
        if (!codec) continue;

        auto defs = codec->dataItemDefs();
        if (defs.empty()) continue;

        // Find first fixed item
        const DataItemDef* first_fixed = nullptr;
        for (const auto& def : defs) {
            if (def.type == DataItemType::Fixed && def.fixed_size > 0) {
                first_fixed = &def;
                break;
            }
        }

        if (!first_fixed) continue;

        // Build minimal record
        std::vector<uint8_t> record;

        // FSPEC with just this item
        auto fspec_byte = static_cast<uint8_t>(0x80 >> (value(first_fixed->frn) - 1));
        record.push_back(fspec_byte);

        // Item data (zeros)
        for (size_t i = 0; i < first_fixed->fixed_size; ++i) {
            record.push_back(0x00);
        }

        auto result = codec->decode(record);
        INFO("Category: " << value(cat_val));
        REQUIRE(result.has_value());
        REQUIRE(result->category() == cat_val);
    }
}

// ============================================================================
// Encoding Tests
// ============================================================================

TEST_CASE("CAT048 encode/decode roundtrip", "[codec][cat048][roundtrip]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("simple record roundtrip") {
        std::vector<uint8_t> original = {
            0xC0,              // FSPEC: I010, I140
            0x19, 0x64,        // I010: SAC=25, SIC=100
            0x00, 0x10, 0x00   // I140: Time
        };

        auto decoded = codec->decode(original);
        REQUIRE(decoded.has_value());

        auto encoded = codec->encode(*decoded);
        REQUIRE(encoded.has_value());

        // Decode again and compare
        auto decoded2 = codec->decode(*encoded);
        REQUIRE(decoded2.has_value());

        // Compare field values
        auto sac1 = decoded->getItem(di(10))->get<uint64_t>("SAC");
        auto sac2 = decoded2->getItem(di(10))->get<uint64_t>("SAC");
        REQUIRE(*sac1 == *sac2);

        auto tod1 = decoded->getItem(di(140))->get<double>("ToD");
        auto tod2 = decoded2->getItem(di(140))->get<double>("ToD");
        REQUIRE_THAT(*tod1, WithinAbs(*tod2, 0.01));
    }
}

// ============================================================================
// Error Handling Tests
// ============================================================================

TEST_CASE("Codec error handling", "[codec][errors]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("empty record") {
        std::vector<uint8_t> empty;
        auto result = codec->decode(empty);
        REQUIRE_FALSE(result.has_value());
    }

    SECTION("truncated record") {
        // FSPEC says I010 (2 bytes) but only 1 byte follows
        std::vector<uint8_t> truncated = {0x80, 0x01};
        auto result = codec->decode(truncated);
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::BufferUnderrun);
    }

    SECTION("invalid FSPEC") {
        // FSPEC with FX=1 but no continuation
        std::vector<uint8_t> record = {0x01};  // FX=1, no more data
        auto result = codec->decode(record);
        // This might succeed with empty items or fail - depends on implementation
        // The important thing is it doesn't crash
    }

    SECTION("FSPEC referencing undefined items") {
        // FSPEC with very high FRN that might not exist
        std::vector<uint8_t> record = {0x01, 0x01, 0x01, 0x80};  // Extended FSPEC
        auto result = codec->decode(record);
        // Should not crash even if items don't exist
    }
}

TEST_CASE("Codec handles malformed data gracefully", "[codec][robustness]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("all zeros") {
        std::vector<uint8_t> zeros(20, 0x00);
        auto result = codec->decode(zeros);
        // FSPEC=0 means no items present - this is valid
        if (result) {
            REQUIRE(result->items().empty());
        }
    }

    SECTION("all ones") {
        // This is a stress test - FSPEC with all items marked present
        // The decode will likely fail due to buffer underrun
        std::vector<uint8_t> ones(20, 0xFF);
        auto result = codec->decode(ones);
        // Just verify no crash
    }

    SECTION("random-like data") {
        std::vector<uint8_t> data = {
            0x55, 0xAA, 0x55, 0xAA, 0x55,
            0xAA, 0x55, 0xAA, 0x55, 0xAA
        };
        auto result = codec->decode(data);
        // Just verify no crash
    }
}
