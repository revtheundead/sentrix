// SPDX-License-Identifier: MIT
// SENTRIX - Documentation Use Case Integration Tests
//
// These tests validate the use cases described in DOCUMENTATION.md

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <sentrix/sentrix.hpp>
#include <sentrix/codec/codec_builder.hpp>
#include <sentrix/codec/custom_registry.hpp>
#include <sentrix/framing/frame_builder.hpp>
#include <sentrix/framing/frame_assembler.hpp>
#include <thread>
#include <atomic>
#include <chrono>
#include <map>

using namespace sentrix;
using namespace sentrix::codec;
using namespace sentrix::framing;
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
// Use Case 1: Basic ASTERIX Receiver (Message Handler Interface)
// ============================================================================

// Simple handler that collects messages
class TestMessageHandler : public IMessageHandler {
public:
    std::vector<Message> messages;
    std::vector<Error> errors;
    std::atomic<int> message_count{0};
    std::mutex mutex;

    void onMessage(const Message& message) override {
        std::lock_guard lock(mutex);
        messages.push_back(message);  // Copy since we're storing
        message_count++;
    }

    void onConnectionStateChange(
        net::ConnectionState /*old_state*/,
        net::ConnectionState /*new_state*/) override {
        // Not testing network in this file
    }

    void onError(const Error& error) override {
        std::lock_guard lock(mutex);
        errors.push_back(error);
    }
};

TEST_CASE("Use Case: Message handler receives decoded messages", "[usecase][handler]") {
    auto& registry = CategoryRegistry::instance();

    SECTION("handler receives CAT048 message") {
        // Build a CAT048 frame
        std::vector<uint8_t> record = {
            0xC0,                   // FSPEC: I010, I140 present
            0x01, 0x02,             // I010: SAC=1, SIC=2
            0x00, 0x10, 0x00        // I140: Time of Day
        };

        auto* codec = registry.getCodec(cat(48));
        REQUIRE(codec != nullptr);

        auto result = codec->decode(record);
        REQUIRE(result.has_value());

        // Simulate handler
        TestMessageHandler handler;
        handler.onMessage(std::move(*result));

        REQUIRE(handler.messages.size() == 1);
        REQUIRE(handler.messages[0].category() == cat(48));

        // Verify data access patterns from documentation
        auto& msg = handler.messages[0];
        auto* item = msg.getItem(di(10));
        REQUIRE(item != nullptr);

        auto sac = item->get<uint64_t>("SAC");
        REQUIRE(sac.has_value());
        REQUIRE(*sac == 1);
    }
}

// ============================================================================
// Use Case 2: Category Filtering
// ============================================================================

TEST_CASE("Use Case: Category filtering", "[usecase][filtering]") {
    // Simulate enabled_categories filter logic
    std::set<Category> enabled_categories = {cat(48), cat(21)};

    auto isEnabled = [&](Category c) {
        return enabled_categories.empty() || enabled_categories.contains(c);
    };

    SECTION("enabled categories pass through") {
        REQUIRE(isEnabled(cat(48)));
        REQUIRE(isEnabled(cat(21)));
    }

    SECTION("disabled categories are filtered") {
        REQUIRE_FALSE(isEnabled(cat(7)));
        REQUIRE_FALSE(isEnabled(cat(253)));
    }

    SECTION("empty filter allows all") {
        enabled_categories.clear();
        REQUIRE(isEnabled(cat(48)));
        REQUIRE(isEnabled(cat(7)));
        REQUIRE(isEnabled(cat(253)));
    }
}

// ============================================================================
// Use Case 3: Multi-Source Aggregation
// ============================================================================

TEST_CASE("Use Case: Multi-source message aggregation", "[usecase][aggregation]") {
    // Simulate aggregating messages from multiple sources
    std::mutex mutex;
    std::vector<Message> aggregated;

    auto aggregateMessage = [&](Message msg) {
        std::lock_guard lock(mutex);
        aggregated.push_back(std::move(msg));
    };

    // Simulate messages from different sources
    for (int source = 0; source < 3; ++source) {
        for (int i = 0; i < 5; ++i) {
            Message msg(cat(48));
            msg.setDataSourceId({static_cast<uint8_t>(source), static_cast<uint8_t>(i)});
            aggregateMessage(std::move(msg));
        }
    }

    REQUIRE(aggregated.size() == 15);

    // Verify sources are distinguishable
    std::map<uint8_t, int> source_counts;
    for (const auto& msg : aggregated) {
        auto dsid = msg.dataSourceId();
        if (dsid) {
            source_counts[dsid->sac]++;
        }
    }

    REQUIRE(source_counts.size() == 3);
    for (const auto& [sac, count] : source_counts) {
        REQUIRE(count == 5);
    }
}

// ============================================================================
// Use Case 4: Message Transformation (Relay)
// ============================================================================

TEST_CASE("Use Case: Message transformation for relay", "[usecase][relay]") {
    auto& registry = CategoryRegistry::instance();
    auto* codec = registry.getCodec(cat(48));
    REQUIRE(codec != nullptr);

    // Decode original message
    std::vector<uint8_t> original_record = {
        0xC0,
        0x01, 0x02,
        0x00, 0x10, 0x00
    };

    auto decode_result = codec->decode(original_record);
    REQUIRE(decode_result.has_value());

    // Transform: update timestamp
    auto now = std::chrono::system_clock::now();
    decode_result->setTimestamp(now);

    // Verify transformation
    REQUIRE(decode_result->timestamp() == now);
    REQUIRE(decode_result->category() == cat(48));  // Category preserved
}

// ============================================================================
// Use Case 5: Custom Category Implementation
// ============================================================================

inline constexpr std::array<FieldDef, 2> Custom199_I010_Fields {{
    { "SAC", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "System Area Code" },
    { "SIC", 8, 8, FieldType::Unsigned, 1.0, 0.0, "", "System ID Code" }
}};

inline constexpr std::array<FieldDef, 1> Custom199_I020_Fields {{
    { "DATA", 0, 32, FieldType::Unsigned, 1.0, 0.0, "", "Custom Data" }
}};

TEST_CASE("Use Case: Custom category implementation", "[usecase][custom]") {
    SECTION("create custom category codec") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Custom Category 199")
            .withDescription("Proprietary surveillance data")
            .addFixedItem(di(10), frn(1), "Data Source Identifier", 2, Custom199_I010_Fields)
            .addFixedItem(di(20), frn(2), "Custom Data", 4, Custom199_I020_Fields)
            .build();

        REQUIRE(result.has_value());
        auto& custom = *result;
        REQUIRE(custom->category() == cat(199));
        REQUIRE(custom->edition().major == 1);
        REQUIRE(custom->dataItemDefs().size() == 2);
    }

    SECTION("decode custom category message") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Custom Category 199")
            .addFixedItem(di(10), frn(1), "Data Source ID", 2, Custom199_I010_Fields)
            .addFixedItem(di(20), frn(2), "Custom Data", 4, Custom199_I020_Fields)
            .build();

        REQUIRE(result.has_value());
        auto& custom = *result;

        // FSPEC=0xC0 (I010 and I020 present)
        std::vector<uint8_t> record = {
            0xC0,
            0x10, 0x20,                     // I010: SAC=16, SIC=32
            0x00, 0x00, 0x12, 0x34          // I020: DATA=0x1234
        };

        auto decode_result = custom->decode(record);
        REQUIRE(decode_result.has_value());
        REQUIRE(decode_result->category() == cat(199));

        auto* i010 = decode_result->getItem(di(10));
        REQUIRE(i010 != nullptr);
        auto sac = i010->get<uint64_t>("SAC");
        REQUIRE(sac.has_value());
        REQUIRE(*sac == 16);
    }

    SECTION("register custom codec in CustomRegistry") {
        CustomRegistry registry;

        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Custom 199")
            .addFixedItem(di(10), frn(1), "Data Source ID", 2, Custom199_I010_Fields)
            .build();
        REQUIRE(result.has_value());

        auto profile = std::make_unique<CodecProfile>("custom-mode");
        profile->registerCustomCodec(std::move(*result));
        registry.addProfile(std::move(profile));
        registry.setActiveProfile("custom-mode");

        auto* codec = registry.getCodec(cat(199));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->name() == "Custom 199");

        // Base codecs should still be accessible
        auto* cat48 = registry.getCodec(cat(48));
        REQUIRE(cat48 != nullptr);
    }
}

// ============================================================================
// Use Case 6: Extending Existing Category
// ============================================================================

inline constexpr std::array<FieldDef, 2> Extension_Fields {{
    { "VENDOR_ID", 0, 16, FieldType::Unsigned, 1.0, 0.0, "", "Vendor" },
    { "EXT_DATA", 16, 48, FieldType::Raw, 1.0, 0.0, "", "Extension" }
}};

TEST_CASE("Use Case: Extending existing category", "[usecase][extend]") {
    auto& base_registry = CategoryRegistry::instance();
    auto* base48 = base_registry.getCodec(cat(48));
    REQUIRE(base48 != nullptr);

    SECTION("extend with new item") {
        // Use a high FRN that won't conflict with existing CAT048 items
        auto result = CodecBuilder::extend(*base48)
            .withName("Extended CAT048 v2.1")
            .addFixedItem(di(500), frn(56), "Vendor Extension", 8, Extension_Fields)
            .build();

        REQUIRE(result.has_value());
        auto& extended = *result;
        REQUIRE(extended->category() == cat(48));
        REQUIRE(extended->name() == "Extended CAT048 v2.1");

        // Should have all base items plus the new one
        auto base_count = base48->dataItemDefs().size();
        auto ext_count = extended->dataItemDefs().size();
        REQUIRE(ext_count == base_count + 1);

        // New item should be accessible
        auto* ext_def = extended->getItemDefByNumber(di(500));
        REQUIRE(ext_def != nullptr);
        REQUIRE(ext_def->fixed_size == 8);
    }

    SECTION("extend and remove item") {
        auto base_count = base48->dataItemDefs().size();

        auto result = CodecBuilder::extend(*base48)
            .removeItem(di(140))  // Remove Time of Day
            .build();

        REQUIRE(result.has_value());
        REQUIRE((*result)->dataItemDefs().size() == base_count - 1);
        REQUIRE((*result)->getItemDefByNumber(di(140)) == nullptr);
    }

    SECTION("extend and make item mandatory") {
        auto result = CodecBuilder::extend(*base48)
            .setMandatory(di(10), true)
            .build();

        REQUIRE(result.has_value());
        auto* def = (*result)->getItemDefByNumber(di(10));
        REQUIRE(def != nullptr);
        REQUIRE(def->mandatory);
    }
}

// ============================================================================
// Use Case 7: Profile-Based Configuration Switching
// ============================================================================

TEST_CASE("Use Case: Profile-based configuration", "[usecase][profiles]") {
    CustomRegistry registry;

    // Create multiple profiles
    auto prod = std::make_unique<CodecProfile>("production");
    registry.addProfile(std::move(prod));

    auto test = std::make_unique<CodecProfile>("test");
    test->disableCategory(cat(253));  // Disable service messages in test
    registry.addProfile(std::move(test));

    SECTION("switch between profiles") {
        registry.setActiveProfile("production");
        REQUIRE(registry.activeProfileName() == "production");
        REQUIRE_FALSE(registry.isCategoryDisabled(cat(253)));

        registry.setActiveProfile("test");
        REQUIRE(registry.activeProfileName() == "test");
        REQUIRE(registry.isCategoryDisabled(cat(253)));

        registry.clearActiveProfile();
        REQUIRE_FALSE(registry.hasActiveProfile());
    }

    SECTION("scoped profile switching") {
        registry.setActiveProfile("production");

        {
            CustomRegistry::ScopedProfile scope(registry, "test");
            REQUIRE(registry.activeProfileName() == "test");
            REQUIRE(registry.isCategoryDisabled(cat(253)));
        }

        // Should be restored to production
        REQUIRE(registry.activeProfileName() == "production");
        REQUIRE_FALSE(registry.isCategoryDisabled(cat(253)));
    }

    SECTION("nested scoped profiles") {
        {
            CustomRegistry::ScopedProfile outer(registry, "production");
            REQUIRE(registry.activeProfileName() == "production");

            {
                CustomRegistry::ScopedProfile inner(registry, "test");
                REQUIRE(registry.activeProfileName() == "test");
            }

            REQUIRE(registry.activeProfileName() == "production");
        }

        REQUIRE_FALSE(registry.hasActiveProfile());
    }
}

// ============================================================================
// Use Case 8: Offline Message Processing
// ============================================================================

TEST_CASE("Use Case: Offline message processing", "[usecase][offline]") {
    // Simulate processing recorded ASTERIX data from a file

    // Build test "file" data: multiple frames
    std::vector<uint8_t> file_data;

    // Frame 1: CAT048
    {
        FrameBuilder builder(cat(48));
        std::vector<uint8_t> rec = {0x80, 0x01, 0x02};  // I010 only
        builder.addRecord(rec);
        auto frame = builder.buildBytes();
        REQUIRE(frame.has_value());
        file_data.insert(file_data.end(), frame->begin(), frame->end());
    }

    // Frame 2: CAT021
    {
        FrameBuilder builder(cat(21));
        std::vector<uint8_t> rec = {0x80, 0x03, 0x04};
        builder.addRecord(rec);
        auto frame = builder.buildBytes();
        REQUIRE(frame.has_value());
        file_data.insert(file_data.end(), frame->begin(), frame->end());
    }

    // Frame 3: CAT048 again
    {
        FrameBuilder builder(cat(48));
        std::vector<uint8_t> rec = {0x80, 0x05, 0x06};
        builder.addRecord(rec);
        auto frame = builder.buildBytes();
        REQUIRE(frame.has_value());
        file_data.insert(file_data.end(), frame->begin(), frame->end());
    }

    // Process frames
    FrameAssembler assembler;
    std::vector<DataBlock> frames;

    assembler.setFrameCallback([&](DataBlock block) {
        frames.push_back(std::move(block));
    });

    assembler.feed(file_data);

    REQUIRE(frames.size() == 3);
    REQUIRE(frames[0].category() == cat(48));
    REQUIRE(frames[1].category() == cat(21));
    REQUIRE(frames[2].category() == cat(48));

    // Decode each frame
    auto& registry = CategoryRegistry::instance();
    int total_messages = 0;

    for (const auto& frame : frames) {
        auto* codec = registry.getCodec(frame.category());
        if (codec) {
            auto messages = codec->decodeBlock(frame);
            if (messages) {
                total_messages += static_cast<int>(messages->size());
            }
        }
    }

    REQUIRE(total_messages == 3);
}

// ============================================================================
// Use Case 9: Statistics and Monitoring
// ============================================================================

TEST_CASE("Use Case: Message statistics tracking", "[usecase][stats]") {
    // Simulate tracking statistics manually
    struct MessageStats {
        std::atomic<uint64_t> messages_received{0};
        std::atomic<uint64_t> decode_errors{0};
        std::map<Category, std::atomic<uint64_t>> messages_per_category;
        std::mutex cat_mutex;

        void recordMessage(Category cat) {
            messages_received++;
            std::lock_guard lock(cat_mutex);
            messages_per_category[cat]++;
        }

        void recordError() {
            decode_errors++;
        }
    };

    MessageStats stats;

    // Simulate receiving messages
    for (int i = 0; i < 100; ++i) {
        if (i % 3 == 0) {
            stats.recordMessage(cat(48));
        } else if (i % 3 == 1) {
            stats.recordMessage(cat(21));
        } else {
            stats.recordError();
        }
    }

    REQUIRE(stats.messages_received == 67);  // ~66.7 messages
    REQUIRE(stats.decode_errors == 33);
    REQUIRE(stats.messages_per_category[cat(48)] == 34);
    REQUIRE(stats.messages_per_category[cat(21)] == 33);
}

// ============================================================================
// Use Case 10: CodecResolver Integration
// ============================================================================

TEST_CASE("Use Case: CodecResolver for flexible codec lookup", "[usecase][resolver]") {
    CustomRegistry registry;

    // Add custom codec
    auto result = CodecBuilder::create(cat(199), {1, 0})
        .withName("Resolver Test Codec")
        .addFixedItem(di(10), frn(1), "Data Source ID", 2, Custom199_I010_Fields)
        .build();
    REQUIRE(result.has_value());

    auto profile = std::make_unique<CodecProfile>("resolver-profile");
    profile->registerCustomCodec(std::move(*result));
    registry.addProfile(std::move(profile));
    registry.setActiveProfile("resolver-profile");

    SECTION("resolver with active profile") {
        auto resolver = registry.createResolver();

        // Custom codec available
        auto* c199 = resolver(cat(199));
        REQUIRE(c199 != nullptr);
        REQUIRE(c199->name() == "Resolver Test Codec");

        // Base codecs still work
        auto* c48 = resolver(cat(48));
        REQUIRE(c48 != nullptr);
    }

    SECTION("resolver for specific profile") {
        registry.clearActiveProfile();

        auto resolver = registry.createResolver("resolver-profile");

        auto* c199 = resolver(cat(199));
        REQUIRE(c199 != nullptr);
    }

    SECTION("resolver falls back to base registry") {
        registry.clearActiveProfile();

        auto resolver = registry.createResolver();

        // No active profile, so custom codec not available
        auto* c199 = resolver(cat(199));
        REQUIRE(c199 == nullptr);

        // But base codecs still work
        auto* c48 = resolver(cat(48));
        REQUIRE(c48 != nullptr);
    }
}

// ============================================================================
// Profile Inheritance Tests
// ============================================================================

TEST_CASE("Use Case: Profile inheritance", "[usecase][inheritance]") {
    CustomRegistry registry;

    // Parent profile with custom codec
    auto parent = std::make_unique<CodecProfile>("parent");
    auto result = CodecBuilder::create(cat(199), {1, 0})
        .withName("Parent Custom Codec")
        .addFixedItem(di(10), frn(1), "Data Source ID", 2, Custom199_I010_Fields)
        .build();
    REQUIRE(result.has_value());
    parent->registerCustomCodec(std::move(*result));
    registry.addProfile(std::move(parent));

    // Child profile that inherits from parent
    auto child = std::make_unique<CodecProfile>("child");
    child->setParent("parent");
    child->disableCategory(cat(7));  // Child-specific modification
    registry.addProfile(std::move(child));

    registry.setActiveProfile("child");

    SECTION("child inherits parent's custom codec") {
        auto* c199 = registry.getCodec(cat(199));
        REQUIRE(c199 != nullptr);
        REQUIRE(c199->name() == "Parent Custom Codec");
    }

    SECTION("child has its own modifications") {
        REQUIRE(registry.isCategoryDisabled(cat(7)));
    }

    SECTION("base codecs still available") {
        auto* c48 = registry.getCodec(cat(48));
        REQUIRE(c48 != nullptr);
    }
}

// ============================================================================
// Thread-Local Profile Tests
// ============================================================================

TEST_CASE("Use Case: Thread-local profile override", "[usecase][thread-local]") {
    CustomRegistry registry;

    auto prod = std::make_unique<CodecProfile>("production");
    registry.addProfile(std::move(prod));

    auto test = std::make_unique<CodecProfile>("test");
    test->disableCategory(cat(253));
    registry.addProfile(std::move(test));

    registry.setActiveProfile("production");

    SECTION("thread-local overrides active profile") {
        // Set thread-local profile
        CustomRegistry::setThreadProfile("test");

        // Thread-local should take precedence
        REQUIRE(registry.isCategoryDisabled(cat(253)));

        // Clear thread-local
        CustomRegistry::clearThreadProfile();

        // Back to active profile
        REQUIRE_FALSE(registry.isCategoryDisabled(cat(253)));
    }

    SECTION("multiple threads with different profiles") {
        std::atomic<int> thread1_result{0};
        std::atomic<int> thread2_result{0};

        std::thread t1([&]() {
            CustomRegistry::setThreadProfile("test");
            thread1_result = registry.isCategoryDisabled(cat(253)) ? 1 : 0;
            CustomRegistry::clearThreadProfile();
        });

        std::thread t2([&]() {
            // No thread-local profile, uses active
            thread2_result = registry.isCategoryDisabled(cat(253)) ? 1 : 0;
        });

        t1.join();
        t2.join();

        REQUIRE(thread1_result == 1);  // Thread 1 used "test" profile
        REQUIRE(thread2_result == 0);  // Thread 2 used "production" profile
    }
}

// ============================================================================
// Frame Building and Encoding Tests
// ============================================================================

TEST_CASE("Use Case: Build and encode ASTERIX frames", "[usecase][encoding]") {
    SECTION("build frame with single record") {
        FrameBuilder builder(cat(48));

        std::vector<uint8_t> record = {
            0x80,        // FSPEC: I010 only
            0x01, 0x02   // I010: SAC=1, SIC=2
        };
        builder.addRecord(record);

        auto frame = builder.buildBytes();
        REQUIRE(frame.has_value());

        // Verify frame structure
        REQUIRE(frame->size() >= 3);  // At least CAT + LEN
        REQUIRE((*frame)[0] == 48);   // Category

        // Parse it back
        FrameAssembler assembler;
        std::vector<DataBlock> received;
        assembler.setFrameCallback([&](DataBlock block) {
            received.push_back(std::move(block));
        });
        assembler.feed(*frame);

        REQUIRE(received.size() == 1);
        REQUIRE(received[0].category() == cat(48));
    }

    SECTION("build frame with multiple records") {
        FrameBuilder builder(cat(48));

        for (int i = 0; i < 5; ++i) {
            std::vector<uint8_t> record = {
                0x80,
                static_cast<uint8_t>(i + 1),
                static_cast<uint8_t>((i + 1) * 10)
            };
            builder.addRecord(record);
        }

        auto frame = builder.buildBytes();
        REQUIRE(frame.has_value());

        // Decode and verify
        auto& registry = CategoryRegistry::instance();
        auto* codec = registry.getCodec(cat(48));
        REQUIRE(codec != nullptr);

        auto block = DataBlock::fromBytes(*frame);
        REQUIRE(block.has_value());

        auto messages = codec->decodeBlock(*block);
        REQUIRE(messages.has_value());
        REQUIRE(messages->size() == 5);
    }
}

// ============================================================================
// BoundedQueue Usage Tests
// ============================================================================

TEST_CASE("Use Case: BoundedQueue for message buffering", "[usecase][queue]") {
    using namespace sentrix::queue;

    SECTION("basic push and pop") {
        BoundedQueue<Message> queue(10);

        Message msg(cat(48));
        REQUIRE(queue.tryPush(std::move(msg)));

        auto popped = queue.tryPop();
        REQUIRE(popped.has_value());
        REQUIRE(popped->category() == cat(48));
    }

    SECTION("drop policy: DropOldest") {
        BoundedQueue<int> queue(3, DropPolicy::DropOldest);

        queue.tryPush(1);
        queue.tryPush(2);
        queue.tryPush(3);
        queue.tryPush(4);  // Should drop 1

        REQUIRE(queue.size() == 3);
        REQUIRE(*queue.tryPop() == 2);
        REQUIRE(*queue.tryPop() == 3);
        REQUIRE(*queue.tryPop() == 4);
    }

    SECTION("drop policy: DropNewest") {
        BoundedQueue<int> queue(3, DropPolicy::DropNewest);

        queue.tryPush(1);
        queue.tryPush(2);
        queue.tryPush(3);
        bool pushed = queue.tryPush(4);  // Should fail

        REQUIRE_FALSE(pushed);
        REQUIRE(queue.size() == 3);
        REQUIRE(*queue.tryPop() == 1);
    }

    SECTION("blocking operations with timeout") {
        BoundedQueue<int> queue(10);

        // Pop with timeout on empty queue
        auto result = queue.popFor(std::chrono::milliseconds(10));
        REQUIRE_FALSE(result.has_value());

        // Push and pop
        queue.tryPush(42);
        result = queue.popFor(std::chrono::milliseconds(100));
        REQUIRE(result.has_value());
        REQUIRE(*result == 42);
    }
}
