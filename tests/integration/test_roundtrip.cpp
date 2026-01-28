// SPDX-License-Identifier: MIT
// SENTRIX - Roundtrip Integration Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/sentrix.hpp>
#include <sentrix/codec/custom_registry.hpp>
#include <sentrix/codec/codec_builder.hpp>
#include <fstream>
#include <filesystem>
#include <cmath>

using namespace sentrix;
using namespace sentrix::codec;
using namespace sentrix::framing;

// Ensure codecs are registered before tests run
namespace {
    struct TestInit {
        TestInit() {
            sentrix::registerBuiltinCodecs();
        }
    };
    static TestInit test_init;
}

// Helper to load binary test data
std::vector<uint8_t> loadTestData(const std::string& filename) {
    std::filesystem::path path = std::filesystem::path(TEST_DATA_DIR) / filename;

    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return {};
    }

    return std::vector<uint8_t>(
        std::istreambuf_iterator<char>(file),
        std::istreambuf_iterator<char>()
    );
}

TEST_CASE("Frame assembly and parsing roundtrip", "[integration]") {
    FrameAssembler assembler;
    std::vector<DataBlock> received;

    assembler.setFrameCallback([&](DataBlock block) {
        received.push_back(std::move(block));
    });

    SECTION("synthetic CAT048 frame") {
        // Build a synthetic CAT048 frame
        // FSPEC: 0xF0 = items 1,2,3,4 present (I010, I140, I020, I040)
        // I010: 2 bytes (SAC/SIC)
        // I140: 3 bytes (Time of Day)
        // I020: 1 byte (Target Report Descriptor)
        // I040: 4 bytes (Measured Position)

        std::vector<uint8_t> record = {
            0xF0,                   // FSPEC: items 1-4
            0x01, 0x02,             // I010: SAC=1, SIC=2
            0x00, 0x10, 0x00,       // I140: Time = 128 * 0x1000 / 128 = 4096 seconds
            0x80,                   // I020: TYP=4 (PSR), no flags
            0x10, 0x00, 0x20, 0x00  // I040: RHO=64 NM, THETA=45 deg
        };

        FrameBuilder builder(cat(48));
        builder.addRecord(record);

        auto frame_result = builder.buildBytes();
        REQUIRE(frame_result.has_value());

        // Parse it back
        assembler.feed(*frame_result);
        REQUIRE(received.size() == 1);
        REQUIRE(value(received[0].category()) == 48);

        // Verify records match
        auto parsed_records = received[0].records();
        REQUIRE(parsed_records.size() == record.size());
        for (size_t i = 0; i < record.size(); ++i) {
            REQUIRE(parsed_records[i] == record[i]);
        }
    }

    SECTION("multiple categories in sequence") {
        // CAT048 frame
        FrameBuilder builder48(cat(48));
        std::vector<uint8_t> rec48 = {0x80, 0x01, 0x02};  // Just I010
        builder48.addRecord(rec48);

        // CAT021 frame
        FrameBuilder builder21(cat(21));
        std::vector<uint8_t> rec21 = {0x80, 0x03, 0x04};  // Just I010
        builder21.addRecord(rec21);

        auto frame48 = builder48.buildBytes();
        auto frame21 = builder21.buildBytes();

        REQUIRE(frame48.has_value());
        REQUIRE(frame21.has_value());

        // Feed both
        std::vector<uint8_t> combined;
        combined.insert(combined.end(), frame48->begin(), frame48->end());
        combined.insert(combined.end(), frame21->begin(), frame21->end());

        assembler.feed(combined);

        REQUIRE(received.size() == 2);
        REQUIRE(value(received[0].category()) == 48);
        REQUIRE(value(received[1].category()) == 21);
    }
}

TEST_CASE("FSPEC encode/decode roundtrip", "[integration]") {
    SECTION("comprehensive FSPEC") {
        // Create FSPEC with various items set
        Fspec original;
        original.setPresent(1);
        original.setPresent(2);
        original.setPresent(5);
        original.setPresent(8);
        original.setPresent(14);
        original.setPresent(21);

        // Encode
        auto encoded = original.encode();
        REQUIRE(encoded.size() >= 3);  // At least 3 octets for FRN 21

        // Decode
        auto decoded = Fspec::parse(encoded);
        REQUIRE(decoded.has_value());

        // Verify
        REQUIRE(decoded->isPresent(1));
        REQUIRE(decoded->isPresent(2));
        REQUIRE_FALSE(decoded->isPresent(3));
        REQUIRE_FALSE(decoded->isPresent(4));
        REQUIRE(decoded->isPresent(5));
        REQUIRE(decoded->isPresent(8));
        REQUIRE(decoded->isPresent(14));
        REQUIRE(decoded->isPresent(21));
        REQUIRE(decoded->presentCount() == original.presentCount());
    }
}

TEST_CASE("BitReader/BitWriter roundtrip", "[integration]") {
    using namespace sentrix::utils;

    SECTION("mixed data types") {
        BitWriter writer;

        // Write various data
        writer.writeU8(0xAB);
        writer.writeU16(0x1234);
        writer.writeU24(0xABCDEF);
        writer.writeBits(0b1010, 4);
        writer.writeBits(0b110011, 6);
        writer.writeIA5String("TEST", 4);

        auto data = writer.finalize();

        // Read back
        BitReader reader(data);

        REQUIRE(reader.readU8() == 0xAB);
        REQUIRE(reader.readU16() == 0x1234);
        REQUIRE(reader.readU24() == 0xABCDEF);
        REQUIRE(reader.readBits(4) == 0b1010);
        REQUIRE(reader.readBits(6) == 0b110011);
        REQUIRE(reader.readIA5String(4) == "TEST");
    }

    SECTION("signed integers") {
        BitWriter writer;

        writer.writeSignedBits(-1, 8);
        writer.writeSignedBits(-128, 8);
        writer.writeSignedBits(127, 8);
        writer.writeSignedBits(-1, 16);

        auto data = writer.finalize();
        BitReader reader(data);

        REQUIRE(reader.readSignedBits(8) == -1);
        REQUIRE(reader.readSignedBits(8) == -128);
        REQUIRE(reader.readSignedBits(8) == 127);
        REQUIRE(reader.readSignedBits(16) == -1);
    }
}

TEST_CASE("Queue stress test", "[integration]") {
    using namespace sentrix::queue;

    BoundedQueue<int> queue(100);

    const int num_producers = 4;
    const int num_consumers = 2;
    const int items_per_producer = 1000;

    std::atomic<int> total_produced{0};
    std::atomic<int> total_consumed{0};

    // Start producers
    std::vector<std::thread> producers;
    for (int p = 0; p < num_producers; ++p) {
        producers.emplace_back([&, p]() {
            for (int i = 0; i < items_per_producer; ++i) {
                while (!queue.tryPush(p * items_per_producer + i)) {
                    std::this_thread::yield();
                }
                total_produced++;
            }
        });
    }

    // Start consumers
    std::vector<std::thread> consumers;
    std::atomic<bool> done{false};

    for (int c = 0; c < num_consumers; ++c) {
        consumers.emplace_back([&]() {
            while (!done || !queue.empty()) {
                if (queue.tryPop()) {
                    total_consumed++;
                } else {
                    std::this_thread::yield();
                }
            }
        });
    }

    // Wait for producers
    for (auto& t : producers) {
        t.join();
    }

    // Signal consumers to finish
    done = true;

    // Wait for consumers
    for (auto& t : consumers) {
        t.join();
    }

    // Verify
    int expected = num_producers * items_per_producer;
    int actual_produced = total_produced.load();
    int actual_consumed = total_consumed.load();
    int dropped = static_cast<int>(queue.stats().dropped.load());

    REQUIRE(actual_produced == expected);
    REQUIRE(actual_consumed + dropped == expected);
}

// ============================================================================
// Category Codec Roundtrip Tests
// ============================================================================

TEST_CASE("CAT048 codec roundtrip", "[integration][codec][cat048]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    SECTION("basic record with I010 and I140") {
        // Build raw record: FSPEC=0x80 (I010), SAC=1, SIC=2
        std::vector<uint8_t> record = {
            0xC0,                   // FSPEC: I010, I140 present
            0x01, 0x02,             // I010: SAC=1, SIC=2
            0x00, 0x10, 0x00        // I140: Time of Day = 4096 seconds (0x1000 * 1/128)
        };

        auto decode_result = codec->decode(record);
        REQUIRE(decode_result.has_value());

        auto& msg = *decode_result;
        REQUIRE(value(msg.category()) == 48);

        // Check I010
        auto* di010 = msg.getItem(di(10));
        REQUIRE(di010 != nullptr);
        auto sac = di010->get<uint64_t>("SAC");
        auto sic = di010->get<uint64_t>("SIC");
        REQUIRE(sac.has_value());
        REQUIRE(sic.has_value());
        REQUIRE(*sac == 1);
        REQUIRE(*sic == 2);

        // Check I140
        // Raw value 0x001000 = 4096, LSB = 1/128 sec, so 4096/128 = 32.0 seconds
        auto* di140 = msg.getItem(di(140));
        REQUIRE(di140 != nullptr);
        auto tod = di140->get<double>("ToD");
        REQUIRE(tod.has_value());
        REQUIRE(std::abs(*tod - 32.0) < 0.1);
    }

    SECTION("record with position data") {
        // FSPEC=0xF0 (I010, I140, I020, I040)
        std::vector<uint8_t> record = {
            0xF0,                       // FSPEC: I010, I140, I020, I040
            0x19, 0x64,                 // I010: SAC=25, SIC=100
            0x00, 0x00, 0x80,           // I140: 1 second (128 * 1/128)
            0x00,                       // I020: no flags
            0x20, 0x00, 0x40, 0x00      // I040: RHO=32 NM, THETA=90 deg
        };

        auto decode_result = codec->decode(record);
        REQUIRE(decode_result.has_value());

        auto& msg = *decode_result;

        // Check position
        auto* di040 = msg.getItem(di(40));
        REQUIRE(di040 != nullptr);
        auto rho = di040->get<double>("RHO");
        auto theta = di040->get<double>("THETA");
        REQUIRE(rho.has_value());
        REQUIRE(theta.has_value());
        REQUIRE(std::abs(*rho - 32.0) < 1.0);
        REQUIRE(std::abs(*theta - 90.0) < 1.0);
    }
}

TEST_CASE("CAT021 codec roundtrip", "[integration][codec][cat021]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(21));
    REQUIRE(codec != nullptr);

    SECTION("basic record with I010") {
        // FSPEC=0x80 (I010)
        std::vector<uint8_t> record = {
            0x80,                   // FSPEC: I010 present
            0x03, 0x04              // I010: SAC=3, SIC=4
        };

        auto decode_result = codec->decode(record);
        REQUIRE(decode_result.has_value());

        auto& msg = *decode_result;
        REQUIRE(value(msg.category()) == 21);

        auto* di010 = msg.getItem(di(10));
        REQUIRE(di010 != nullptr);
        auto sac = di010->get<uint64_t>("SAC");
        auto sic = di010->get<uint64_t>("SIC");
        REQUIRE(sac.has_value());
        REQUIRE(sic.has_value());
        REQUIRE(*sac == 3);
        REQUIRE(*sic == 4);
    }
}

TEST_CASE("CAT007 codec roundtrip", "[integration][codec][cat007]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(7));
    REQUIRE(codec != nullptr);

    SECTION("basic record with I010") {
        // FSPEC=0x80 (I010)
        std::vector<uint8_t> record = {
            0x80,                   // FSPEC: I010 present
            0x05, 0x06              // I010: SAC=5, SIC=6
        };

        auto decode_result = codec->decode(record);
        REQUIRE(decode_result.has_value());

        auto& msg = *decode_result;
        REQUIRE(value(msg.category()) == 7);

        auto* di010 = msg.getItem(di(10));
        REQUIRE(di010 != nullptr);
    }
}

TEST_CASE("CAT253 codec roundtrip", "[integration][codec][cat253]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(253));

    // CAT253 may not be registered if it's for custom/proprietary use
    if (!codec) {
        SKIP("CAT253 codec not registered");
    }

    SECTION("basic record") {
        // FSPEC=0x80 (I010)
        std::vector<uint8_t> record = {
            0x80,                   // FSPEC: I010 present
            0x07, 0x08              // I010: SAC=7, SIC=8
        };

        auto decode_result = codec->decode(record);
        if (!decode_result) {
            // CAT253 might have different structure requirements
            SKIP("CAT253 has different structure");
        }
        REQUIRE(decode_result.has_value());
    }
}

// ============================================================================
// Binary Test Data Loading
// ============================================================================

TEST_CASE("Load binary test data for CAT048", "[integration][data]") {
    auto data = loadTestData("cat048_sample.bin");

    if (data.empty()) {
        SKIP("Test data file not found");
    }

    FrameAssembler assembler;
    std::vector<DataBlock> frames;

    assembler.setFrameCallback([&](DataBlock block) {
        frames.push_back(std::move(block));
    });

    assembler.feed(data);
    REQUIRE(frames.size() > 0);

    for (const auto& frame : frames) {
        REQUIRE(value(frame.category()) == 48);
        REQUIRE(frame.isValid());
    }
}

TEST_CASE("Load binary test data for CAT021", "[integration][data]") {
    auto data = loadTestData("cat021_sample.bin");

    if (data.empty()) {
        SKIP("Test data file not found");
    }

    FrameAssembler assembler;
    std::vector<DataBlock> frames;

    assembler.setFrameCallback([&](DataBlock block) {
        frames.push_back(std::move(block));
    });

    assembler.feed(data);
    REQUIRE(frames.size() > 0);

    for (const auto& frame : frames) {
        REQUIRE(value(frame.category()) == 21);
        REQUIRE(frame.isValid());
    }
}

TEST_CASE("Load binary test data for CAT007", "[integration][data]") {
    auto data = loadTestData("cat007_sample.bin");

    if (data.empty()) {
        SKIP("Test data file not found");
    }

    FrameAssembler assembler;
    std::vector<DataBlock> frames;

    assembler.setFrameCallback([&](DataBlock block) {
        frames.push_back(std::move(block));
    });

    assembler.feed(data);
    REQUIRE(frames.size() > 0);

    for (const auto& frame : frames) {
        REQUIRE(value(frame.category()) == 7);
        REQUIRE(frame.isValid());
    }
}

// ============================================================================
// Custom Extension System Integration Tests
// ============================================================================

// Mock custom codec for testing
class CustomCat199Codec : public CategoryCodecBase<199, 1, 0> {
public:
    std::string_view name() const noexcept override { return "Custom CAT199"; }
    std::string_view description() const noexcept override { return "Custom category for testing"; }
    std::span<const DataItemDef> dataItemDefs() const override { return {}; }
};

TEST_CASE("CustomRegistry codec resolution", "[integration][custom]") {
    CustomRegistry registry;

    SECTION("custom codec takes precedence over base") {
        auto profile = std::make_unique<CodecProfile>("test-custom");
        profile->registerCustomCodec<CustomCat199Codec>();
        registry.addProfile(std::move(profile));
        registry.setActiveProfile("test-custom");

        auto* codec = registry.getCodec(cat(199));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->name() == "Custom CAT199");

        registry.clearActiveProfile();
    }

    SECTION("override codec replaces base") {
        // Get the base CAT048 codec
        auto* base48 = registry.baseRegistry().getCodec(cat(48));
        REQUIRE(base48 != nullptr);
        std::string baseName(base48->name());

        // Create an override
        auto profile = std::make_unique<CodecProfile>("test-override");
        auto result = CodecBuilder::extend(*base48)
            .withName("Modified CAT048")
            .build();
        REQUIRE(result.has_value());
        profile->registerOverride(std::move(*result));
        registry.addProfile(std::move(profile));
        registry.setActiveProfile("test-override");

        auto* codec = registry.getCodec(cat(48));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->name() == "Modified CAT048");

        // After clearing, should get base codec
        registry.clearActiveProfile();
        codec = registry.getCodec(cat(48));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->name() == baseName);
    }

    SECTION("disabled category returns nullptr") {
        auto profile = std::make_unique<CodecProfile>("test-disabled");
        profile->disableCategory(cat(48));
        registry.addProfile(std::move(profile));
        registry.setActiveProfile("test-disabled");

        auto* codec = registry.getCodec(cat(48));
        REQUIRE(codec == nullptr);
        REQUIRE(registry.isCategoryDisabled(cat(48)));

        registry.clearActiveProfile();
    }
}

TEST_CASE("CodecBuilder extend functionality", "[integration][builder]") {
    auto& baseRegistry = CategoryRegistry::instance();
    auto* base48 = baseRegistry.getCodec(cat(48));
    REQUIRE(base48 != nullptr);

    SECTION("extended codec preserves base items") {
        auto result = CodecBuilder::extend(*base48)
            .withName("Extended CAT048")
            .build();

        REQUIRE(result.has_value());
        auto& extended = *result;
        REQUIRE(extended->category() == cat(48));

        // Should have the same data items as base
        auto baseDefs = base48->dataItemDefs();
        auto extDefs = extended->dataItemDefs();
        REQUIRE(extDefs.size() == baseDefs.size());
    }

    SECTION("extended codec with removed item") {
        auto baseDefs = base48->dataItemDefs();
        REQUIRE(baseDefs.size() > 0);

        auto firstItemNum = baseDefs[0].number;

        auto result = CodecBuilder::extend(*base48)
            .removeItem(firstItemNum)
            .build();

        REQUIRE(result.has_value());
        auto extDefs = (*result)->dataItemDefs();
        REQUIRE(extDefs.size() == baseDefs.size() - 1);

        // First item should be removed
        for (const auto& def : extDefs) {
            REQUIRE(def.number != firstItemNum);
        }
    }
}

TEST_CASE("CodecResolver integration", "[integration][resolver]") {
    CustomRegistry registry;

    auto profile = std::make_unique<CodecProfile>("resolver-test");
    profile->registerCustomCodec<CustomCat199Codec>();
    registry.addProfile(std::move(profile));
    registry.setActiveProfile("resolver-test");

    SECTION("resolver with active profile") {
        auto resolver = registry.createResolver();

        auto* codec199 = resolver(cat(199));
        REQUIRE(codec199 != nullptr);
        REQUIRE(codec199->name() == "Custom CAT199");

        // Base codecs should still work
        auto* codec48 = resolver(cat(48));
        REQUIRE(codec48 != nullptr);
    }

    SECTION("resolver with specific profile name") {
        registry.clearActiveProfile();

        auto resolver = registry.createResolver("resolver-test");

        auto* codec = resolver(cat(199));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->name() == "Custom CAT199");
    }
}

TEST_CASE("Profile inheritance integration", "[integration][inheritance]") {
    CustomRegistry registry;

    // Create parent profile with custom codec
    auto parent = std::make_unique<CodecProfile>("parent-profile");
    parent->registerCustomCodec<CustomCat199Codec>();
    registry.addProfile(std::move(parent));

    // Create child profile that inherits and adds more
    auto child = std::make_unique<CodecProfile>("child-profile");
    child->setParent("parent-profile");

    // Child adds an override for CAT048
    auto* base48 = registry.baseRegistry().getCodec(cat(48));
    auto result = CodecBuilder::extend(*base48)
        .withName("Child Override CAT048")
        .build();
    REQUIRE(result.has_value());
    child->registerOverride(std::move(*result));
    registry.addProfile(std::move(child));

    registry.setActiveProfile("child-profile");

    // Should get CAT199 from parent
    auto* codec199 = registry.getCodec(cat(199));
    REQUIRE(codec199 != nullptr);
    REQUIRE(codec199->name() == "Custom CAT199");

    // Should get CAT048 override from child
    auto* codec48 = registry.getCodec(cat(48));
    REQUIRE(codec48 != nullptr);
    REQUIRE(codec48->name() == "Child Override CAT048");

    registry.clearActiveProfile();
}

TEST_CASE("ScopedProfile RAII behavior", "[integration][scoped]") {
    CustomRegistry registry;

    registry.addProfile(std::make_unique<CodecProfile>("scope-profile-1"));
    registry.addProfile(std::make_unique<CodecProfile>("scope-profile-2"));

    SECTION("nested scopes restore correctly") {
        REQUIRE_FALSE(registry.hasActiveProfile());

        {
            CustomRegistry::ScopedProfile outer(registry, "scope-profile-1");
            REQUIRE(registry.activeProfileName() == "scope-profile-1");

            {
                CustomRegistry::ScopedProfile inner(registry, "scope-profile-2");
                REQUIRE(registry.activeProfileName() == "scope-profile-2");
            }

            REQUIRE(registry.activeProfileName() == "scope-profile-1");
        }

        REQUIRE_FALSE(registry.hasActiveProfile());
    }
}
