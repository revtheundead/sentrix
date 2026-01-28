// SPDX-License-Identifier: MIT
// SENTRIX - BitReader Unit Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/utils/bit_reader.hpp>
#include <vector>

using namespace sentrix::utils;

TEST_CASE("BitReader basic byte reading", "[bit_reader]") {
    std::vector<uint8_t> data = {0x12, 0x34, 0x56, 0x78};
    BitReader reader(data);

    SECTION("readU8") {
        auto val = reader.readU8();
        REQUIRE(val.has_value());
        REQUIRE(*val == 0x12);

        val = reader.readU8();
        REQUIRE(val.has_value());
        REQUIRE(*val == 0x34);
    }

    SECTION("readU16") {
        auto val = reader.readU16();
        REQUIRE(val.has_value());
        REQUIRE(*val == 0x1234);
    }

    SECTION("readU32") {
        auto val = reader.readU32();
        REQUIRE(val.has_value());
        REQUIRE(*val == 0x12345678);
    }
}

TEST_CASE("BitReader big-endian 24-bit reading", "[bit_reader]") {
    std::vector<uint8_t> data = {0xAB, 0xCD, 0xEF};
    BitReader reader(data);

    SECTION("readU24") {
        auto val = reader.readU24();
        REQUIRE(val.has_value());
        REQUIRE(*val == 0xABCDEF);
    }

    SECTION("readI24 positive") {
        std::vector<uint8_t> pos_data = {0x7F, 0xFF, 0xFF};
        BitReader pos_reader(pos_data);
        auto val = pos_reader.readI24();
        REQUIRE(val.has_value());
        REQUIRE(*val == 0x7FFFFF);
    }

    SECTION("readI24 negative") {
        std::vector<uint8_t> neg_data = {0xFF, 0xFF, 0xFF};
        BitReader neg_reader(neg_data);
        auto val = neg_reader.readI24();
        REQUIRE(val.has_value());
        REQUIRE(*val == -1);
    }
}

TEST_CASE("BitReader bit-level reading", "[bit_reader]") {
    // 0xA5 = 1010 0101
    std::vector<uint8_t> data = {0xA5, 0x5A};
    BitReader reader(data);

    SECTION("readBit") {
        REQUIRE(reader.readBit() == 1);  // bit 8
        REQUIRE(reader.readBit() == 0);  // bit 7
        REQUIRE(reader.readBit() == 1);  // bit 6
        REQUIRE(reader.readBit() == 0);  // bit 5
        REQUIRE(reader.readBit() == 0);  // bit 4
        REQUIRE(reader.readBit() == 1);  // bit 3
        REQUIRE(reader.readBit() == 0);  // bit 2
        REQUIRE(reader.readBit() == 1);  // bit 1
    }

    SECTION("readBits") {
        auto val = reader.readBits(4);
        REQUIRE(val.has_value());
        REQUIRE(*val == 0xA);  // 1010

        val = reader.readBits(4);
        REQUIRE(val.has_value());
        REQUIRE(*val == 0x5);  // 0101
    }

    SECTION("readBits across byte boundary") {
        (void)reader.readBits(4);  // Skip first nibble
        auto val = reader.readBits(8);  // Read across boundary
        REQUIRE(val.has_value());
        REQUIRE(*val == 0x55);  // 0101 0101
    }
}

TEST_CASE("BitReader signed bit reading", "[bit_reader]") {
    std::vector<uint8_t> data = {0xFF, 0x80};  // -1 in 8 bits, -128 in 8 bits
    BitReader reader(data);

    SECTION("readSignedBits 8-bit -1") {
        auto val = reader.readSignedBits(8);
        REQUIRE(val.has_value());
        REQUIRE(*val == -1);
    }

    SECTION("readSignedBits 4-bit") {
        auto val = reader.readSignedBits(4);  // 1111 = -1 in 4 bits
        REQUIRE(val.has_value());
        REQUIRE(*val == -1);
    }
}

TEST_CASE("BitReader remaining data", "[bit_reader]") {
    std::vector<uint8_t> data = {0x01, 0x02, 0x03, 0x04};
    BitReader reader(data);

    REQUIRE(reader.remainingBytes() == 4);
    REQUIRE(reader.remainingBits() == 32);

    (void)reader.readU16();
    REQUIRE(reader.remainingBytes() == 2);
    REQUIRE(reader.remainingBits() == 16);

    (void)reader.readBits(4);
    REQUIRE(reader.remainingBytes() == 1);
    REQUIRE(reader.remainingBits() == 12);
}

TEST_CASE("BitReader IA5 string", "[bit_reader]") {
    // "HELLO" in IA5 (6-bit): each char = ASCII - 32
    // H=72-32=40, E=69-32=37, L=76-32=44, L=44, O=79-32=47
    // Binary: 101000 100101 101100 101100 101111
    // Packed: 10100010 01011011 00101100 10111100
    std::vector<uint8_t> data = {0xA2, 0x5B, 0x2C, 0xBC};
    BitReader reader(data);

    auto str = reader.readIA5String(5);
    REQUIRE(str.has_value());
    REQUIRE(*str == "HELLO");
}

TEST_CASE("BitReader buffer underrun", "[bit_reader]") {
    std::vector<uint8_t> data = {0x01};
    BitReader reader(data);

    // Should succeed
    REQUIRE(reader.readU8().has_value());

    // Should fail - no more data
    REQUIRE_FALSE(reader.readU8().has_value());
    REQUIRE_FALSE(reader.readBit().has_value());
}

TEST_CASE("BitReader alignment", "[bit_reader]") {
    std::vector<uint8_t> data = {0xAB, 0xCD};
    BitReader reader(data);

    REQUIRE(reader.isByteAligned());

    (void)reader.readBits(3);
    REQUIRE_FALSE(reader.isByteAligned());

    reader.alignToByte();
    REQUIRE(reader.isByteAligned());
    REQUIRE(reader.bytePosition() == 1);
}

// ============================================================================
// Edge Case Tests for Sign Extension
// ============================================================================

TEST_CASE("BitReader signed bits edge cases", "[bit_reader][edge_cases]") {
    SECTION("readSignedBits with 0 bits returns 0") {
        std::vector<uint8_t> data = {0xFF};
        BitReader reader(data);
        auto val = reader.readSignedBits(0);
        REQUIRE(val.has_value());
        REQUIRE(*val == 0);
    }

    SECTION("readSignedBits 63-bit positive value") {
        // Maximum positive 63-bit value: 0x7FFFFFFFFFFFFFFF >> 1 = 0x3FFFFFFFFFFFFFFF
        // In bytes: 0x3F, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFE (shifted left 1 bit)
        std::vector<uint8_t> data = {0x7F, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFE};
        BitReader reader(data);
        auto val = reader.readSignedBits(63);
        REQUIRE(val.has_value());
        REQUIRE(*val == 0x3FFFFFFFFFFFFFFFLL);
    }

    SECTION("readSignedBits 63-bit negative value") {
        // All 1s in 63 bits = -1
        std::vector<uint8_t> data = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFE};
        BitReader reader(data);
        auto val = reader.readSignedBits(63);
        REQUIRE(val.has_value());
        REQUIRE(*val == -1);
    }

    SECTION("readSignedBits 64-bit value (no sign extension needed)") {
        // 64 bits covers full int64_t range
        // Test with -1 (all 1s)
        std::vector<uint8_t> data = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
        BitReader reader(data);
        auto val = reader.readSignedBits(64);
        REQUIRE(val.has_value());
        REQUIRE(*val == -1);
    }

    SECTION("readSignedBits 64-bit minimum value") {
        // INT64_MIN = 0x8000000000000000
        std::vector<uint8_t> data = {0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        BitReader reader(data);
        auto val = reader.readSignedBits(64);
        REQUIRE(val.has_value());
        REQUIRE(*val == INT64_MIN);
    }

    SECTION("readSignedBits 64-bit maximum value") {
        // INT64_MAX = 0x7FFFFFFFFFFFFFFF
        std::vector<uint8_t> data = {0x7F, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
        BitReader reader(data);
        auto val = reader.readSignedBits(64);
        REQUIRE(val.has_value());
        REQUIRE(*val == INT64_MAX);
    }

    SECTION("readSignedBits small values") {
        // 4-bit signed: -8 to 7
        std::vector<uint8_t> data = {0x80};  // 1000 in first 4 bits = -8
        BitReader reader(data);
        auto val = reader.readSignedBits(4);
        REQUIRE(val.has_value());
        REQUIRE(*val == -8);
    }

    SECTION("readSignedBits 1-bit values") {
        std::vector<uint8_t> data = {0x80};  // First bit is 1
        BitReader reader(data);
        auto val = reader.readSignedBits(1);
        REQUIRE(val.has_value());
        REQUIRE(*val == -1);  // 1 bit with value 1 sign-extends to -1
    }
}

TEST_CASE("BitReader remaining calculations", "[bit_reader][edge_cases]") {
    SECTION("remainingBytes with partial byte consumed") {
        std::vector<uint8_t> data = {0x01, 0x02, 0x03, 0x04, 0x05};
        BitReader reader(data);

        REQUIRE(reader.remainingBytes() == 5);
        REQUIRE(reader.remainingBits() == 40);

        // Read 1 bit - now we're in the middle of byte 0
        (void)reader.readBit();
        REQUIRE(reader.remainingBytes() == 4);  // 4 complete bytes remain
        REQUIRE(reader.remainingBits() == 39);  // 39 bits remain

        // Read 7 more bits to complete byte 0
        (void)reader.readBits(7);
        REQUIRE(reader.remainingBytes() == 4);
        REQUIRE(reader.remainingBits() == 32);
    }

    SECTION("remainingBytes at exact byte boundary") {
        std::vector<uint8_t> data = {0x01, 0x02, 0x03};
        BitReader reader(data);

        (void)reader.readU8();  // Read 1 byte
        REQUIRE(reader.remainingBytes() == 2);
        REQUIRE(reader.remainingBits() == 16);
        REQUIRE(reader.isByteAligned());
    }
}
