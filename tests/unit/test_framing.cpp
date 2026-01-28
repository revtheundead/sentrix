// SPDX-License-Identifier: MIT
// SENTRIX - Framing Unit Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/framing/frame.hpp>
#include <sentrix/framing/frame_assembler.hpp>
#include <sentrix/framing/frame_builder.hpp>
#include <sentrix/utils/endian.hpp>
#include <vector>

using namespace sentrix;
using namespace sentrix::framing;
using namespace sentrix::utils;

// Helper to build a valid ASTERIX frame
std::vector<uint8_t> makeFrame(uint8_t cat, std::initializer_list<uint8_t> records) {
    std::vector<uint8_t> frame;
    uint16_t len = static_cast<uint16_t>(3 + records.size());

    frame.push_back(cat);
    frame.push_back(static_cast<uint8_t>(len >> 8));
    frame.push_back(static_cast<uint8_t>(len & 0xFF));
    frame.insert(frame.end(), records.begin(), records.end());

    return frame;
}

// Overload for span/vector
std::vector<uint8_t> makeFrame(uint8_t cat, const std::vector<uint8_t>& records) {
    std::vector<uint8_t> frame;
    uint16_t len = static_cast<uint16_t>(3 + records.size());

    frame.push_back(cat);
    frame.push_back(static_cast<uint8_t>(len >> 8));
    frame.push_back(static_cast<uint8_t>(len & 0xFF));
    frame.insert(frame.end(), records.begin(), records.end());

    return frame;
}

TEST_CASE("DataBlock creation from bytes", "[framing]") {
    SECTION("valid minimal frame") {
        std::vector<uint8_t> data = {0x30, 0x00, 0x03};  // CAT48, LEN=3
        auto block = DataBlock::fromBytes(data);

        REQUIRE(block.has_value());
        REQUIRE(value(block->category()) == 48);
        REQUIRE(block->length() == 3);
        REQUIRE(block->recordsLength() == 0);
    }

    SECTION("valid frame with records") {
        std::vector<uint8_t> records = {0xF0, 0x01, 0x02, 0x03, 0x04};
        auto frame = makeFrame(48, records);
        auto block = DataBlock::fromBytes(frame);

        REQUIRE(block.has_value());
        REQUIRE(value(block->category()) == 48);
        REQUIRE(block->length() == 8);
        REQUIRE(block->recordsLength() == 5);

        auto rec_span = block->records();
        REQUIRE(rec_span.size() == 5);
        REQUIRE(rec_span[0] == 0xF0);
    }

    SECTION("invalid frame - too short") {
        std::vector<uint8_t> data = {0x30, 0x00};  // Only 2 bytes
        auto block = DataBlock::fromBytes(data);
        REQUIRE_FALSE(block.has_value());
    }

    SECTION("invalid frame - length mismatch") {
        std::vector<uint8_t> data = {0x30, 0x00, 0x10, 0x01};  // Claims 16 bytes, only 4
        auto block = DataBlock::fromBytes(data);
        REQUIRE_FALSE(block.has_value());
    }
}

TEST_CASE("DataBlock construction", "[framing]") {
    std::vector<uint8_t> records = {0x80, 0x01, 0x02};
    DataBlock block(cat(21), records);

    REQUIRE(value(block.category()) == 21);
    REQUIRE(block.length() == 6);  // 3 header + 3 records
    REQUIRE(block.recordsLength() == 3);

    // Verify header
    auto data = block.data();
    REQUIRE(data[0] == 21);  // CAT
    REQUIRE(readU16BE(data.subspan(1, 2)) == 6);  // LEN
}

TEST_CASE("FrameAssembler complete frames", "[framing]") {
    FrameAssembler assembler;
    std::vector<DataBlock> received;

    assembler.setFrameCallback([&](DataBlock block) {
        received.push_back(std::move(block));
    });

    SECTION("single complete frame") {
        auto frame = makeFrame(48, {0x80, 0x01, 0x02});
        assembler.feed(frame);

        REQUIRE(received.size() == 1);
        REQUIRE(value(received[0].category()) == 48);
    }

    SECTION("multiple frames in one feed") {
        auto frame1 = makeFrame(48, {0x80, 0x01});
        auto frame2 = makeFrame(21, {0x40, 0x02});

        std::vector<uint8_t> combined;
        combined.insert(combined.end(), frame1.begin(), frame1.end());
        combined.insert(combined.end(), frame2.begin(), frame2.end());

        assembler.feed(combined);

        REQUIRE(received.size() == 2);
        REQUIRE(value(received[0].category()) == 48);
        REQUIRE(value(received[1].category()) == 21);
    }
}

TEST_CASE("FrameAssembler fragmented frames", "[framing]") {
    FrameAssembler assembler;
    std::vector<DataBlock> received;

    assembler.setFrameCallback([&](DataBlock block) {
        received.push_back(std::move(block));
    });

    auto frame = makeFrame(48, {0x80, 0x01, 0x02, 0x03, 0x04});  // 8 bytes total

    SECTION("split in middle") {
        std::span first(frame.data(), 4);
        std::span second(frame.data() + 4, 4);

        assembler.feed(first);
        REQUIRE(received.empty());
        REQUIRE(assembler.pendingBytes() == 4);

        assembler.feed(second);
        REQUIRE(received.size() == 1);
        REQUIRE(assembler.pendingBytes() == 0);
    }

    SECTION("byte by byte") {
        for (size_t i = 0; i < frame.size(); ++i) {
            assembler.feed(std::span(&frame[i], 1));
        }

        REQUIRE(received.size() == 1);
    }
}

TEST_CASE("FrameAssembler statistics", "[framing]") {
    FrameAssembler assembler;
    assembler.setFrameCallback([](DataBlock) {});

    auto frame1 = makeFrame(48, {0x80});
    auto frame2 = makeFrame(21, {0x40});

    assembler.feed(frame1);
    assembler.feed(frame2);

    const auto& stats = assembler.stats();
    REQUIRE(stats.bytes_received == frame1.size() + frame2.size());
    REQUIRE(stats.frames_assembled == 2);
    REQUIRE(stats.parse_errors == 0);
}

TEST_CASE("FrameBuilder basic usage", "[framing]") {
    FrameBuilder builder(cat(48));

    SECTION("build empty frame") {
        auto result = builder.build();
        REQUIRE(result.has_value());
        REQUIRE(result->recordsLength() == 0);
    }

    SECTION("build with one record") {
        std::vector<uint8_t> record = {0x80, 0x01, 0x02};
        auto add_result = builder.addRecord(record);
        REQUIRE(add_result.has_value());

        auto result = builder.build();
        REQUIRE(result.has_value());
        REQUIRE(result->recordsLength() == 3);
        REQUIRE(builder.recordCount() == 1);
    }

    SECTION("build with multiple records") {
        std::vector<uint8_t> r1 = {0x80, 0x01};
        std::vector<uint8_t> r2 = {0x40, 0x02};
        std::vector<uint8_t> r3 = {0x20, 0x03};
        builder.addRecord(r1);
        builder.addRecord(r2);
        builder.addRecord(r3);

        auto result = builder.build();
        REQUIRE(result.has_value());
        REQUIRE(result->recordsLength() == 6);
    }
}

TEST_CASE("FrameBuilder reset", "[framing]") {
    FrameBuilder builder(cat(48));
    std::vector<uint8_t> record = {0x80, 0x01};
    builder.addRecord(record);

    SECTION("reset keeps category") {
        builder.reset();
        REQUIRE(value(builder.category()) == 48);
        REQUIRE(builder.recordCount() == 0);
    }

    SECTION("reset with new category") {
        builder.reset(cat(21));
        REQUIRE(value(builder.category()) == 21);
        REQUIRE(builder.recordCount() == 0);
    }
}

TEST_CASE("FrameAssembler category zero handling", "[framing]") {
    FrameAssembler assembler;
    std::vector<DataBlock> received;

    assembler.setFrameCallback([&](DataBlock block) {
        received.push_back(std::move(block));
    });

    SECTION("category zero rejected by default") {
        // Category 0 frame (CAT=0, LEN=4, 1 byte record)
        std::vector<uint8_t> frame = {0x00, 0x00, 0x04, 0x80};

        // Default behavior rejects category 0
        REQUIRE_FALSE(assembler.allowsCategoryZero());

        assembler.feed(frame);

        // Frame should be rejected
        REQUIRE(received.empty());
        REQUIRE(assembler.stats().parse_errors > 0);
    }

    SECTION("category zero accepted when enabled") {
        received.clear();
        FrameAssembler acceptZeroAssembler;
        acceptZeroAssembler.setFrameCallback([&](DataBlock block) {
            received.push_back(std::move(block));
        });

        // Enable category 0
        acceptZeroAssembler.setAllowCategoryZero(true);
        REQUIRE(acceptZeroAssembler.allowsCategoryZero());

        // Category 0 frame
        std::vector<uint8_t> frame = {0x00, 0x00, 0x04, 0x80};

        acceptZeroAssembler.feed(frame);

        // Frame should be accepted
        REQUIRE(received.size() == 1);
        REQUIRE(value(received[0].category()) == 0);
    }

    SECTION("toggling category zero setting") {
        received.clear();
        FrameAssembler toggleAssembler;
        toggleAssembler.setFrameCallback([&](DataBlock block) {
            received.push_back(std::move(block));
        });

        std::vector<uint8_t> catZeroFrame = {0x00, 0x00, 0x04, 0x80};
        std::vector<uint8_t> cat48Frame = makeFrame(48, {0x80});

        // Default: reject category 0
        toggleAssembler.feed(catZeroFrame);
        REQUIRE(received.empty());

        // Enable category 0
        toggleAssembler.setAllowCategoryZero(true);
        toggleAssembler.reset();  // Clear any pending data

        toggleAssembler.feed(catZeroFrame);
        REQUIRE(received.size() == 1);

        // Other categories still work
        toggleAssembler.feed(cat48Frame);
        REQUIRE(received.size() == 2);
        REQUIRE(value(received[1].category()) == 48);

        // Disable category 0 again
        received.clear();
        toggleAssembler.setAllowCategoryZero(false);
        toggleAssembler.reset();

        toggleAssembler.feed(catZeroFrame);
        REQUIRE(received.empty());
    }
}

TEST_CASE("FrameAssembler and FrameBuilder roundtrip", "[framing]") {
    // Build a frame
    FrameBuilder builder(cat(48));
    std::vector<uint8_t> rec1 = {0xF0, 0x01, 0x02, 0x03, 0x04};
    std::vector<uint8_t> rec2 = {0x80, 0x05, 0x06};
    builder.addRecord(rec1);
    builder.addRecord(rec2);

    auto build_result = builder.buildBytes();
    REQUIRE(build_result.has_value());

    // Parse it back
    FrameAssembler assembler;
    std::vector<DataBlock> received;
    assembler.setFrameCallback([&](DataBlock block) {
        received.push_back(std::move(block));
    });

    assembler.feed(*build_result);

    REQUIRE(received.size() == 1);
    REQUIRE(value(received[0].category()) == 48);

    // Verify content matches
    REQUIRE(received[0].data().size() == build_result->size());
    for (size_t i = 0; i < build_result->size(); ++i) {
        REQUIRE(received[0].data()[i] == (*build_result)[i]);
    }
}
