// SPDX-License-Identifier: MIT
// SENTRIX - FSPEC Unit Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/codec/fspec.hpp>
#include <vector>

using namespace sentrix;
using namespace sentrix::codec;

TEST_CASE("FSPEC parsing single octet", "[fspec]") {
    SECTION("all items present, no extension") {
        std::vector<uint8_t> data = {0xFE};  // 1111 1110 - items 1-7, FX=0
        auto result = Fspec::parse(data);

        REQUIRE(result.has_value());
        REQUIRE(result->isPresent(1));
        REQUIRE(result->isPresent(7));
        REQUIRE_FALSE(result->isPresent(8));  // Beyond first octet
        REQUIRE(result->presentCount() == 7);
        REQUIRE(result->byteLength() == 1);
    }

    SECTION("some items present") {
        std::vector<uint8_t> data = {0xA0};  // 1010 0000 - items 1 and 3
        auto result = Fspec::parse(data);

        REQUIRE(result.has_value());
        REQUIRE(result->isPresent(1));
        REQUIRE_FALSE(result->isPresent(2));
        REQUIRE(result->isPresent(3));
        REQUIRE_FALSE(result->isPresent(4));
        REQUIRE(result->presentCount() == 2);
    }

    SECTION("no items present") {
        std::vector<uint8_t> data = {0x00};  // All zeros
        auto result = Fspec::parse(data);

        REQUIRE(result.has_value());
        REQUIRE(result->presentCount() == 0);
    }
}

TEST_CASE("FSPEC parsing with extension", "[fspec]") {
    SECTION("two octets") {
        // First octet: 1111 1111 (items 1-7, FX=1)
        // Second octet: 1010 0000 (items 8 and 10, FX=0)
        std::vector<uint8_t> data = {0xFF, 0xA0};
        auto result = Fspec::parse(data);

        REQUIRE(result.has_value());
        REQUIRE(result->byteLength() == 2);
        REQUIRE(result->isPresent(1));
        REQUIRE(result->isPresent(7));
        REQUIRE(result->isPresent(8));
        REQUIRE_FALSE(result->isPresent(9));
        REQUIRE(result->isPresent(10));
        REQUIRE(result->presentCount() == 9);  // 7 + 2
    }

    SECTION("three octets") {
        std::vector<uint8_t> data = {0x81, 0x81, 0x80};
        // First: item 1, FX=1
        // Second: item 8, FX=1
        // Third: item 15, FX=0
        auto result = Fspec::parse(data);

        REQUIRE(result.has_value());
        REQUIRE(result->byteLength() == 3);
        REQUIRE(result->isPresent(1));
        REQUIRE(result->isPresent(8));
        REQUIRE(result->isPresent(15));
        REQUIRE(result->presentCount() == 3);
    }
}

TEST_CASE("FSPEC parsing errors", "[fspec]") {
    SECTION("empty data") {
        std::vector<uint8_t> data = {};
        auto result = Fspec::parse(data);

        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::BufferUnderrun);
    }

    SECTION("FX set but no more data") {
        std::vector<uint8_t> data = {0x01};  // FX=1 but no next octet
        auto result = Fspec::parse(data);

        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::MalformedFspec);
    }
}

TEST_CASE("FSPEC encoding", "[fspec]") {
    SECTION("encode single item") {
        Fspec fspec;
        fspec.setPresent(1);

        auto encoded = fspec.encode();
        REQUIRE(encoded.size() == 1);
        REQUIRE(encoded[0] == 0x80);  // 1000 0000
    }

    SECTION("encode multiple items first octet") {
        Fspec fspec;
        fspec.setPresent(1);
        fspec.setPresent(3);
        fspec.setPresent(7);

        auto encoded = fspec.encode();
        REQUIRE(encoded.size() == 1);
        REQUIRE(encoded[0] == 0xA2);  // 1010 0010
    }

    SECTION("encode items requiring extension") {
        Fspec fspec;
        fspec.setPresent(1);
        fspec.setPresent(8);

        auto encoded = fspec.encode();
        REQUIRE(encoded.size() == 2);
        REQUIRE(encoded[0] == 0x81);  // 1000 0001 (item 1, FX=1)
        REQUIRE(encoded[1] == 0x80);  // 1000 0000 (item 8, FX=0)
    }

    SECTION("encode empty fspec") {
        Fspec fspec;
        auto encoded = fspec.encode();
        REQUIRE(encoded.size() == 1);
        REQUIRE(encoded[0] == 0x00);
    }
}

TEST_CASE("FSPEC roundtrip", "[fspec]") {
    SECTION("roundtrip simple") {
        Fspec original;
        original.setPresent(1);
        original.setPresent(4);
        original.setPresent(6);

        auto encoded = original.encode();
        auto parsed = Fspec::parse(encoded);

        REQUIRE(parsed.has_value());
        REQUIRE(parsed->isPresent(1));
        REQUIRE(parsed->isPresent(4));
        REQUIRE(parsed->isPresent(6));
        REQUIRE(parsed->presentCount() == 3);
    }

    SECTION("roundtrip with extension") {
        Fspec original;
        original.setPresent(1);
        original.setPresent(8);
        original.setPresent(14);

        auto encoded = original.encode();
        auto parsed = Fspec::parse(encoded);

        REQUIRE(parsed.has_value());
        REQUIRE(parsed->isPresent(1));
        REQUIRE(parsed->isPresent(8));
        REQUIRE(parsed->isPresent(14));
        REQUIRE(parsed->presentCount() == 3);
    }
}

TEST_CASE("FSPEC iteration", "[fspec]") {
    Fspec fspec;
    fspec.setPresent(1);
    fspec.setPresent(3);
    fspec.setPresent(5);

    std::vector<uint8_t> present_frns;
    for (auto frn : fspec) {
        present_frns.push_back(value(frn));
    }

    REQUIRE(present_frns.size() == 3);
    REQUIRE(present_frns[0] == 1);
    REQUIRE(present_frns[1] == 3);
    REQUIRE(present_frns[2] == 5);
}

TEST_CASE("FspecBuilder", "[fspec]") {
    auto fspec = FspecBuilder()
        .set(frn(1))
        .set(frn(4))
        .set(frn(7))
        .build();

    REQUIRE(fspec.isPresent(1));
    REQUIRE(fspec.isPresent(4));
    REQUIRE(fspec.isPresent(7));
    REQUIRE_FALSE(fspec.isPresent(2));
}
