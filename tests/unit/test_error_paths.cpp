// SPDX-License-Identifier: MIT
// SENTRIX - Error Path and Negative Tests
//
// Tests for malformed data, invalid inputs, error handling, and edge cases

#include <catch2/catch_test_macros.hpp>
#include <sentrix/sentrix.hpp>
#include <sentrix/codec/codec_builder.hpp>
#include <sentrix/framing/frame_assembler.hpp>
#include <sentrix/utils/bit_reader.hpp>
#include <vector>
#include <random>

using namespace sentrix;
using namespace sentrix::codec;
using namespace sentrix::framing;
using namespace sentrix::utils;

// Ensure codecs are registered
namespace {
    struct TestInit {
        TestInit() {
            sentrix::registerBuiltinCodecs();
        }
    };
    static TestInit test_init;
}

// ============================================================================
// Malformed Frame Tests
// ============================================================================

TEST_CASE("Malformed frame handling", "[error][frame]") {
    FrameAssembler assembler;

    SECTION("empty data") {
        std::vector<uint8_t> empty;
        size_t frames = assembler.feed(empty);
        REQUIRE(frames == 0);
        REQUIRE(assembler.pendingBytes() == 0);
    }

    SECTION("category zero is invalid") {
        // Category 0 is invalid in ASTERIX
        std::vector<uint8_t> data = {0x00, 0x00, 0x05, 0x80, 0x00};
        assembler.feed(data);
        // Should discard and try to resync
        REQUIRE(assembler.stats().parse_errors > 0);
    }

    SECTION("length field too small") {
        // Length = 2 (less than minimum 3)
        std::vector<uint8_t> data = {0x30, 0x00, 0x02};
        assembler.feed(data);
        REQUIRE(assembler.stats().parse_errors > 0);
    }

    SECTION("length field zero") {
        std::vector<uint8_t> data = {0x30, 0x00, 0x00, 0x80};
        assembler.feed(data);
        REQUIRE(assembler.stats().parse_errors > 0);
    }

    SECTION("truncated frame - missing data") {
        // Length says 10 bytes but only 5 provided
        std::vector<uint8_t> data = {0x30, 0x00, 0x0A, 0x80, 0x01};
        size_t frames = assembler.feed(data);
        REQUIRE(frames == 0);  // Incomplete, waiting for more data
        REQUIRE(assembler.pendingBytes() == 5);
    }

    SECTION("maximum length frame") {
        // Length = 65535 (maximum)
        std::vector<uint8_t> data = {0x30, 0xFF, 0xFF};
        size_t frames = assembler.feed(data);
        REQUIRE(frames == 0);  // Waiting for 65535 bytes
        REQUIRE(assembler.pendingBytes() == 3);
    }

    SECTION("garbage followed by valid frame") {
        std::vector<uint8_t> data = {
            0x00, 0x00, 0x00, 0x00,  // Garbage (cat 0 invalid)
            0x30, 0x00, 0x06,        // Valid CAT048 header
            0x80, 0x01, 0x02         // FSPEC + data
        };
        assembler.setErrorAction(FrameAssembler::ErrorAction::DiscardByte);
        size_t frames = assembler.feed(data);
        // Should resync and find the valid frame
        // Note: The assembler may find multiple "valid-looking" frames in garbage
        REQUIRE(frames >= 1);
        REQUIRE(assembler.stats().bytes_discarded > 0);
    }

    SECTION("interleaved garbage") {
        std::vector<uint8_t> valid_frame = {0x30, 0x00, 0x06, 0x80, 0x01, 0x02};
        std::vector<uint8_t> garbage = {0xFF, 0xFF, 0xFF};

        assembler.feed(valid_frame);
        REQUIRE(assembler.frameCount() == 1);
        [[maybe_unused]] auto frames = assembler.takeFrames();

        assembler.feed(garbage);
        assembler.feed(valid_frame);
        // Should recover after garbage
    }
}

// ============================================================================
// Malformed Record Tests
// ============================================================================

TEST_CASE("Malformed record handling", "[error][record]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("empty record") {
        std::vector<uint8_t> empty;
        auto result = codec->decode(empty);
        REQUIRE_FALSE(result.has_value());
    }

    SECTION("FSPEC only - no data") {
        std::vector<uint8_t> record = {0x80};  // I010 present but no data
        auto result = codec->decode(record);
        REQUIRE_FALSE(result.has_value());
    }

    SECTION("truncated fixed item") {
        std::vector<uint8_t> record = {0x80, 0x01};  // I010 needs 2 bytes, only 1 provided
        auto result = codec->decode(record);
        REQUIRE_FALSE(result.has_value());
    }

    SECTION("extended FSPEC with missing data") {
        // FSPEC indicates extension but runs out of data
        std::vector<uint8_t> record = {0x81};  // FX=1 but no more FSPEC bytes
        auto result = codec->decode(record);
        REQUIRE_FALSE(result.has_value());
    }

    SECTION("FSPEC all zeros") {
        std::vector<uint8_t> record = {0x00};  // No items present
        auto result = codec->decode(record);
        // Empty message is valid
        REQUIRE(result.has_value());
        REQUIRE(result->items().size() == 0);
    }

    SECTION("invalid FRN reference") {
        // FSPEC references items beyond what's defined
        std::vector<uint8_t> record = {
            0xFF, 0xFF, 0xFF, 0xFE  // Many FRNs set, most don't exist
        };
        // Codec should handle gracefully - either error or skip unknown
        auto result = codec->decode(record);
        // Result depends on implementation - just shouldn't crash
    }

    SECTION("repetitive item with zero count") {
        // Build a record with REP=0 for I250 (Mode S MB Data)
        std::vector<uint8_t> record = {
            0x80, 0x00, 0x01,  // FSPEC for FRN 8 (I250)
            0x00               // REP = 0
        };
        // Note: FSPEC 0x80 0x00 0x01 means FRN 8 is at bit position
        // This is simplified - actual FSPEC encoding varies
    }

    SECTION("repetitive item with excessive count") {
        // REP = 255 would require 255 * item_size bytes
        std::vector<uint8_t> record = {
            0x80, 0x01, 0x02,  // Basic valid header
        };
        // Adding excessive repetitive count would cause buffer underrun
    }
}

// ============================================================================
// BitReader Edge Cases
// ============================================================================

TEST_CASE("BitReader edge cases", "[error][bitreader]") {
    SECTION("read beyond buffer") {
        std::vector<uint8_t> data = {0xFF};
        BitReader reader(data);

        // Read 8 bits successfully
        auto val = reader.readBits(8);
        REQUIRE(val.has_value());

        // Next read should fail
        auto val2 = reader.readBits(1);
        REQUIRE_FALSE(val2.has_value());
    }

    SECTION("read zero bits") {
        std::vector<uint8_t> data = {0xFF};
        BitReader reader(data);

        auto val = reader.readBits(0);
        REQUIRE(val.has_value());
        REQUIRE(*val == 0);
    }

    SECTION("read maximum bits") {
        std::vector<uint8_t> data(8, 0xFF);  // 64 bits
        BitReader reader(data);

        auto val = reader.readBits(64);
        REQUIRE(val.has_value());
        REQUIRE(*val == 0xFFFFFFFFFFFFFFFFULL);
    }

    SECTION("signed value edge cases") {
        // Maximum negative value for 8 bits: -128
        std::vector<uint8_t> data = {0x80};
        BitReader reader(data);

        auto val = reader.readSignedBits(8);
        REQUIRE(val.has_value());
        REQUIRE(*val == -128);
    }

    SECTION("empty buffer") {
        std::vector<uint8_t> empty;
        BitReader reader(empty);

        REQUIRE(reader.remainingBits() == 0);
        REQUIRE_FALSE(reader.readBit().has_value());
    }

    SECTION("IA5 string truncation") {
        // IA5 string with fewer bytes than requested
        std::vector<uint8_t> data = {0x41, 0x42};  // Only 2 bytes
        BitReader reader(data);

        // Request 8 characters (48 bits) but only 16 bits available
        auto str = reader.readIA5String(8);
        REQUIRE_FALSE(str.has_value());
    }
}

// ============================================================================
// Queue Overflow Tests
// ============================================================================

TEST_CASE("Queue overflow behavior", "[error][queue]") {
    using namespace sentrix::queue;

    SECTION("DropOldest policy") {
        BoundedQueue<int> queue(3, DropPolicy::DropOldest);

        queue.tryPush(1);
        queue.tryPush(2);
        queue.tryPush(3);
        REQUIRE(queue.size() == 3);

        // Push 4th - should drop oldest (1)
        queue.tryPush(4);
        REQUIRE(queue.size() == 3);
        REQUIRE(queue.stats().dropped.load() == 1);

        auto val = queue.tryPop();
        REQUIRE(val.has_value());
        REQUIRE(*val == 2);  // 1 was dropped
    }

    SECTION("DropNewest policy") {
        BoundedQueue<int> queue(3, DropPolicy::DropNewest);

        queue.tryPush(1);
        queue.tryPush(2);
        queue.tryPush(3);

        // Push 4th - should reject it
        bool pushed = queue.tryPush(4);
        REQUIRE_FALSE(pushed);
        REQUIRE(queue.stats().dropped.load() == 1);

        auto val = queue.tryPop();
        REQUIRE(*val == 1);  // Original still there
    }

    SECTION("rapid overflow") {
        BoundedQueue<int> queue(10, DropPolicy::DropOldest);

        // Push 1000 items rapidly
        for (int i = 0; i < 1000; ++i) {
            queue.tryPush(i);
        }

        REQUIRE(queue.size() == 10);
        REQUIRE(queue.stats().dropped.load() == 990);

        // Should have last 10 items (990-999)
        auto val = queue.tryPop();
        REQUIRE(*val == 990);
    }

    SECTION("concurrent overflow") {
        BoundedQueue<int> queue(100, DropPolicy::DropOldest);
        std::atomic<int> push_count{0};

        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t) {
            threads.emplace_back([&queue, &push_count, t]() {
                for (int i = 0; i < 1000; ++i) {
                    queue.tryPush(t * 1000 + i);
                    push_count++;
                }
            });
        }

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(push_count == 4000);
        REQUIRE(queue.size() <= 100);
        REQUIRE(queue.stats().dropped.load() >= 3900);
    }
}

// ============================================================================
// Codec Error Cases
// ============================================================================

TEST_CASE("Codec error handling", "[error][codec]") {
    auto& registry = CategoryRegistry::instance();

    SECTION("unregistered category") {
        auto* codec = registry.getCodec(cat(199));  // Unlikely to be registered
        // May or may not exist depending on loaded specs
    }

    SECTION("decode with wrong category data") {
        auto* cat48_codec = registry.getCodec(cat(48));
        REQUIRE(cat48_codec != nullptr);

        // Try to decode CAT021 data with CAT048 codec
        // This should either fail or produce garbage
        std::vector<uint8_t> cat21_record = {
            0x80,        // FSPEC
            0x01, 0x02   // I010 for CAT021
        };

        auto result = cat48_codec->decode(cat21_record);
        // Should succeed since FSPEC + I010 is valid for both
        // but fields may differ
    }

    SECTION("encode with missing mandatory fields") {
        Message msg(cat(48));
        // Don't add any items

        auto* codec = registry.getCodec(cat(48));
        REQUIRE(codec != nullptr);

        auto result = codec->encode(msg);
        // Encoding empty message should work (empty FSPEC)
        // or fail if mandatory items required
    }

    SECTION("encode with invalid field values") {
        Message msg(cat(48));

        ParsedDataItem item;
        item.number = di(10);
        item.fields[fieldId("SAC")] = FieldValue(static_cast<uint64_t>(256));  // Max is 255
        msg.addItem(std::move(item));

        auto* codec = registry.getCodec(cat(48));
        auto result = codec->encode(msg);
        // Should either truncate or fail
    }
}

// ============================================================================
// Frame Builder Error Cases
// ============================================================================

TEST_CASE("FrameBuilder error cases", "[error][framebuilder]") {
    SECTION("empty frame") {
        FrameBuilder builder(cat(48));
        auto result = builder.build();
        // Empty frame (just header) should be valid
        REQUIRE(result.has_value());
        REQUIRE(result->length() == 3);  // CAT + LEN only
    }

    SECTION("oversized record") {
        FrameBuilder builder(cat(48));

        // Create a very large record data
        std::vector<uint8_t> large_data(70000, 0x00);  // Exceeds max frame size

        auto add_result = builder.addRecord(large_data);
        REQUIRE_FALSE(add_result.has_value());
    }

    SECTION("multiple records until overflow") {
        FrameBuilder builder(cat(48));

        std::vector<uint8_t> record_data(1000, 0x00);

        int count = 0;
        while (count < 100) {
            auto result = builder.addRecord(record_data);
            if (!result.has_value()) break;
            count++;
        }

        // Should have added some records before hitting limit
        REQUIRE(count > 0);
        REQUIRE(count < 100);
    }
}

// ============================================================================
// Transceiver Error Cases
// ============================================================================

TEST_CASE("Transceiver configuration errors", "[error][transceiver]") {
    SECTION("invalid host") {
        TransceiverConfig config;
        config.host = "";  // Empty host
        config.port = 12345;

        Transceiver transceiver(config);
        auto result = transceiver.start();
        REQUIRE_FALSE(result.has_value());
    }

    SECTION("invalid port") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;  // Invalid port

        Transceiver transceiver(config);
        auto result = transceiver.start();
        REQUIRE_FALSE(result.has_value());
    }

    SECTION("double start") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 65535;  // Unlikely to connect

        Transceiver transceiver(config);
        auto result1 = transceiver.start();
        // First start may fail due to connection, but state is set
        if (result1.has_value()) {
            auto result2 = transceiver.start();
            REQUIRE_FALSE(result2.has_value());  // Already running
        }
        transceiver.stop();
    }

    SECTION("operations on stopped transceiver") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 12345;

        Transceiver transceiver(config);
        // Don't start - try to send

        Message msg(cat(48));
        auto result = transceiver.send(std::move(msg));
        REQUIRE_FALSE(result.has_value());
    }
}

// ============================================================================
// Random Corruption Tests
// ============================================================================

TEST_CASE("Random data corruption handling", "[error][fuzz]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    std::mt19937 rng(42);  // Deterministic seed for reproducibility

    SECTION("random byte sequences") {
        for (int i = 0; i < 100; ++i) {
            std::vector<uint8_t> random_data(rng() % 100 + 1);
            for (auto& b : random_data) {
                b = static_cast<uint8_t>(rng() % 256);
            }

            // Should not crash
            auto result = codec->decode(random_data);
            // Result may or may not be valid
        }
    }

    SECTION("valid frame with corrupted bytes") {
        std::vector<uint8_t> valid_record = {
            0xC0,              // FSPEC: I010, I140
            0x01, 0x02,        // I010
            0x00, 0x10, 0x00   // I140
        };

        for (int i = 0; i < 50; ++i) {
            std::vector<uint8_t> corrupted = valid_record;
            // Corrupt 1-3 random bytes
            int num_corruptions = (rng() % 3) + 1;
            for (int c = 0; c < num_corruptions; ++c) {
                size_t pos = rng() % corrupted.size();
                corrupted[pos] = static_cast<uint8_t>(rng() % 256);
            }

            // Should not crash
            auto result = codec->decode(corrupted);
        }
    }

    SECTION("frame assembler with random data") {
        FrameAssembler assembler;
        assembler.setErrorAction(FrameAssembler::ErrorAction::DiscardByte);

        for (int i = 0; i < 100; ++i) {
            std::vector<uint8_t> random_data(rng() % 1000 + 1);
            for (auto& b : random_data) {
                b = static_cast<uint8_t>(rng() % 256);
            }

            // Should not crash
            assembler.feed(random_data);
        }
    }
}
