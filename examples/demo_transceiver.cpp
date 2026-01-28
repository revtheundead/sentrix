// SPDX-License-Identifier: MIT
// SENTRIX - Demonstration Application
// Shows how to use the library for receiving and sending ASTERIX messages

#include <sentrix/sentrix.hpp>
#include <sentrix/codec/custom_registry.hpp>
#include <sentrix/codec/codec_builder.hpp>
#include <csignal>
#include <iostream>
#include <iomanip>
#include <thread>
#include <map>
#include <mutex>

using namespace sentrix;
using namespace sentrix::logging;
using namespace sentrix::codec;

// Global flag for clean shutdown
std::atomic<bool> g_running{true};

void signalHandler(int) {
    g_running = false;
}

// ============================================================================
// Demo 1: Building Messages Programmatically
// ============================================================================

void demoMessageBuilding() {
    std::cout << "\n=== Demo 1: Building ASTERIX Messages ===\n\n";

    // Build a CAT048 message
    MessageBuilder builder(cat(48));

    // Add Data Source Identifier (I010)
    builder.setField(di(10), "SAC", uint64_t(25));
    builder.setField(di(10), "SIC", uint64_t(100));

    // Add Time of Day (I140) - current time in seconds since midnight
    auto now = std::chrono::system_clock::now();
    auto midnight = std::chrono::floor<std::chrono::days>(now);
    auto time_since_midnight = now - midnight;
    double tod = std::chrono::duration<double>(time_since_midnight).count();

    builder.setField(di(140), "ToD", tod);

    // Add Measured Position (I040)
    builder.setField(di(40), "RHO", 50.0);     // 50 NM range
    builder.setField(di(40), "THETA", 45.0);  // 45 degrees azimuth

    // Add Mode-3/A Code (I070)
    builder.setField(di(70), "V", false);        // Validated
    builder.setField(di(70), "G", false);        // Not garbled
    builder.setField(di(70), "L", false);        // Smoothed
    builder.setField(di(70), "MODE3A", uint64_t(07123));  // Squawk code

    // Add Flight Level (I090)
    builder.setField(di(90), "V", false);
    builder.setField(di(90), "G", false);
    builder.setField(di(90), "FL", 350.0);  // FL350

    // Add Aircraft Address (I220)
    builder.setField(di(220), "ADDRESS", uint64_t(0xABCDEF));  // ICAO address

    // Add Aircraft Identification (I240)
    builder.setField(di(240), "IDENT", std::string("UAL1234 "));  // Callsign (8 chars)

    // Add Track Number (I161)
    builder.setField(di(161), "TRN", uint64_t(1234));

    auto result = builder.build();
    if (!result) {
        std::cout << "  Failed to build message: " << result.error().message() << "\n\n";
        return;
    }
    auto& message = *result;

    std::cout << "Built CAT048 message with " << message.items().size() << " items:\n";
    std::cout << "  - SAC/SIC: " << message.dataSourceId()->sac << "/"
              << message.dataSourceId()->sic << "\n";

    if (auto* di140 = message.getItem(di(140))) {
        if (auto tod_val = di140->get<double>("ToD")) {
            std::cout << "  - Time of Day: " << std::fixed << std::setprecision(3)
                      << *tod_val << "s\n";
        }
    }

    if (auto* di040 = message.getItem(di(40))) {
        if (auto rho = di040->get<double>("RHO")) {
            if (auto theta = di040->get<double>("THETA")) {
                std::cout << "  - Position: " << *rho << " NM @ " << *theta << " deg\n";
            }
        }
    }

    if (auto* di090 = message.getItem(di(90))) {
        if (auto fl = di090->get<double>("FL")) {
            std::cout << "  - Flight Level: FL" << static_cast<int>(*fl) << "\n";
        }
    }

    if (auto* di220 = message.getItem(di(220))) {
        if (auto addr = di220->get<uint64_t>("ADDRESS")) {
            std::cout << "  - ICAO Address: " << std::hex << std::uppercase
                      << *addr << std::dec << "\n";
        }
    }

    std::cout << "\n";
}

// ============================================================================
// Demo 2: Encoding and Decoding Roundtrip
// ============================================================================

void demoEncodingRoundtrip() {
    std::cout << "=== Demo 2: Encoding/Decoding Roundtrip ===\n\n";

    // Get the codec registry
    auto& registry = CategoryRegistry::instance();

    // Build a simple message
    MessageBuilder builder(cat(48));
    builder.setField(di(10), "SAC", uint64_t(1));
    builder.setField(di(10), "SIC", uint64_t(2));
    builder.setField(di(140), "ToD", 43200.0);  // Noon

    auto build_result = builder.build();
    if (!build_result) {
        std::cout << "  Failed to build message: " << build_result.error().message() << "\n\n";
        return;
    }
    auto& original = *build_result;
    std::cout << "Original message: CAT" << value(original.category())
              << " with " << original.items().size() << " items\n";

    // Get the codec for CAT048
    auto* codec = registry.getCodec(original.category());
    if (!codec) {
        std::cout << "  No codec for CAT048\n\n";
        return;
    }

    // Encode the message
    auto encode_result = codec->encode(original);
    if (!encode_result) {
        std::cout << "  Encoding failed: " << encode_result.error().message() << "\n\n";
        return;
    }

    auto& record_bytes = *encode_result;
    std::cout << "  Encoded to " << record_bytes.size() << " bytes: ";
    for (size_t i = 0; i < std::min(size_t(16), record_bytes.size()); ++i) {
        std::cout << std::hex << std::setw(2) << std::setfill('0')
                  << static_cast<int>(record_bytes[i]) << " ";
    }
    if (record_bytes.size() > 16) std::cout << "...";
    std::cout << std::dec << "\n";

    // Build a DataBlock from the encoded bytes
    framing::DataBlock block(cat(48), record_bytes);

    // Decode the block back
    auto decode_result = registry.decodeBlock(block);
    if (!decode_result) {
        std::cout << "  Decoding failed: " << decode_result.error().message() << "\n\n";
        return;
    }

    auto& messages = *decode_result;
    std::cout << "  Decoded " << messages.size() << " message(s)\n";

    if (!messages.empty()) {
        auto& decoded = messages[0];
        std::cout << "  Roundtrip successful!\n";

        // Verify fields
        if (auto* di010 = decoded.getItem(di(10))) {
            auto sac = di010->template get<uint64_t>("SAC");
            auto sic = di010->template get<uint64_t>("SIC");
            if (sac && sic) {
                std::cout << "  - SAC/SIC: " << *sac << "/" << *sic << "\n";
            }
        }
        if (auto* di140 = decoded.getItem(di(140))) {
            if (auto tod = di140->template get<double>("ToD")) {
                std::cout << "  - Time of Day: " << std::fixed << std::setprecision(3)
                          << *tod << "s\n";
            }
        }
    }

    std::cout << "\n";
}

// ============================================================================
// Demo 3: Frame Building
// ============================================================================

void demoFrameBuilding() {
    std::cout << "=== Demo 3: Frame Building ===\n\n";

    // Use FrameBuilder to create a complete ASTERIX frame
    framing::FrameBuilder frame_builder(cat(48));

    // Add multiple records to the frame
    for (int i = 0; i < 3; ++i) {
        MessageBuilder msg_builder(cat(48));
        msg_builder.setField(di(10), "SAC", uint64_t(1));
        msg_builder.setField(di(10), "SIC", uint64_t(i + 1));
        msg_builder.setField(di(140), "ToD", 43200.0 + i);
        msg_builder.setField(di(161), "TRN", uint64_t(1000 + i));

        auto msg_result = msg_builder.build();
        if (!msg_result) {
            std::cout << "  Failed to build message " << (i + 1) << "\n";
            continue;
        }
        auto& msg = *msg_result;

        // Encode the message
        auto& registry = CategoryRegistry::instance();
        auto* cat_codec = registry.getCodec(msg.category());
        auto encoded = cat_codec ? cat_codec->encodeBlock(std::span(&msg, 1)) : std::unexpected(Error(ErrorCode::CodecNotRegistered, "No codec"));
        if (encoded) {
            auto record_data = encoded->takeData();
            // Skip the CAT and LEN header (3 bytes) to get just the record
            if (record_data.size() > 3) {
                std::vector<uint8_t> record(record_data.begin() + 3, record_data.end());
                auto result = frame_builder.addRecord(record);
                if (result) {
                    std::cout << "  Added record " << (i + 1) << " (" << record.size() << " bytes)\n";
                }
            }
        }
    }

    // Build the final frame
    auto frame = frame_builder.build();
    if (frame) {
        std::cout << "  Built frame with " << frame->data().size() << " bytes\n";
        std::cout << "  Frame header: CAT=" << static_cast<int>(frame->data()[0])
                  << ", LEN=" << ((frame->data()[1] << 8) | frame->data()[2]) << "\n";
    }

    std::cout << "\n";
}

// ============================================================================
// Demo 4: TCP Client Configuration
// ============================================================================

void demoTcpClientConfig() {
    std::cout << "=== Demo 4: TCP Client Configuration ===\n\n";

    // Show how to configure the TCP client
    net::TcpClientConfig config;

    // Connection settings
    config.host = "192.168.1.100";
    config.port = 8600;
    config.connect_timeout = std::chrono::milliseconds{5000};
    config.read_timeout = std::chrono::milliseconds{100};

    // Auto-reconnect settings
    config.auto_reconnect = true;
    config.reconnect_initial_delay = std::chrono::milliseconds{1000};
    config.reconnect_max_delay = std::chrono::milliseconds{30000};
    config.reconnect_backoff_multiplier = 1.5;
    config.reconnect_jitter = 0.1;

    // Socket options
    config.socket_options.tcp_nodelay = true;
    config.socket_options.keep_alive = true;
    config.socket_options.receive_buffer_size = 65536;

    // Buffer settings
    config.receive_buffer_size = 8192;

    std::cout << "TCP Client Configuration:\n";
    std::cout << "  Host: " << config.host << ":" << config.port << "\n";
    std::cout << "  Connect timeout: " << config.connect_timeout.count() << "ms\n";
    std::cout << "  Read timeout: " << config.read_timeout.count() << "ms\n";
    std::cout << "  Auto-reconnect: " << (config.auto_reconnect ? "enabled" : "disabled") << "\n";
    std::cout << "  Reconnect delay: " << config.reconnect_initial_delay.count()
              << "ms - " << config.reconnect_max_delay.count() << "ms\n";
    std::cout << "  TCP_NODELAY: " << (config.socket_options.tcp_nodelay ? "enabled" : "disabled") << "\n";
    std::cout << "  Keep-alive: " << (config.socket_options.keep_alive ? "enabled" : "disabled") << "\n";

    std::cout << "\n";
}

// ============================================================================
// Demo 5: Transceiver API Overview
// ============================================================================

void demoTransceiverApi() {
    std::cout << "=== Demo 5: Transceiver API Overview ===\n\n";

    std::cout << "The Transceiver class provides:\n\n";

    std::cout << "1. Configuration:\n";
    std::cout << "   TransceiverConfig config;\n";
    std::cout << "   config.host = \"192.168.1.100\";\n";
    std::cout << "   config.port = 8600;\n";
    std::cout << "   config.auto_reconnect = true;\n\n";

    std::cout << "2. Creating and starting:\n";
    std::cout << "   Transceiver transceiver(config);\n";
    std::cout << "   transceiver.start();\n\n";

    std::cout << "3. Receiving messages (pull-based):\n";
    std::cout << "   while (auto msg = transceiver.tryReceive()) {\n";
    std::cout << "       // Process message\n";
    std::cout << "   }\n\n";

    std::cout << "4. Receiving messages (push-based):\n";
    std::cout << "   class MyHandler : public IMessageHandler {\n";
    std::cout << "       void onMessage(const codec::Message& msg) override;\n";
    std::cout << "       void onError(const Error& err) override;\n";
    std::cout << "   };\n";
    std::cout << "   transceiver.setHandler(handler);\n\n";

    std::cout << "5. Sending messages:\n";
    std::cout << "   MessageBuilder builder(cat(48));\n";
    std::cout << "   builder.setField(di(10), \"SAC\", 1);\n";
    std::cout << "   builder.setField(di(10), \"SIC\", 2);\n";
    std::cout << "   transceiver.send(*builder.build());\n\n";

    std::cout << "6. Monitoring:\n";
    std::cout << "   auto& stats = transceiver.stats();\n";
    std::cout << "   std::cout << stats.messages_received << \" received\\n\";\n";
    std::cout << "   std::cout << stats.decode_errors << \" errors\\n\";\n\n";

    std::cout << "7. Cleanup:\n";
    std::cout << "   transceiver.stop();\n\n";
}

// ============================================================================
// Demo 6: Category Codec Information
// ============================================================================

void demoCategoryInfo() {
    std::cout << "=== Demo 6: Supported Categories ===\n\n";

    auto& registry = CategoryRegistry::instance();

    std::cout << "Registered category codecs:\n";

    // Check which categories are registered
    for (int cat_num : {7, 21, 48, 253}) {
        auto* codec = registry.getCodec(cat(static_cast<uint8_t>(cat_num)));
        if (codec) {
            auto ver = codec->edition();
            std::cout << "  CAT" << std::setw(3) << std::setfill('0') << cat_num
                      << ": " << codec->name()
                      << " (v" << static_cast<int>(ver.major) << "."
                      << static_cast<int>(ver.minor) << ")\n";
            std::cout << "         " << codec->description() << "\n";
        }
    }

    std::cout << "\n";
}

// ============================================================================
// Demo 7: Error Handling
// ============================================================================

void demoErrorHandling() {
    std::cout << "=== Demo 7: Error Handling ===\n\n";

    std::cout << "The library uses Result<T> (std::expected) for error handling:\n\n";

    // Example of error handling
    auto& registry = CategoryRegistry::instance();

    // Try to decode an invalid block
    std::vector<uint8_t> invalid_data = {0xFF, 0x00, 0x03};  // Invalid category
    framing::DataBlock invalid_block(cat(255), invalid_data);

    auto result = registry.decodeBlock(invalid_block);
    if (!result) {
        std::cout << "  Error code: " << static_cast<int>(result.error().code()) << "\n";
        std::cout << "  Error message: " << result.error().message() << "\n";
        std::cout << "  Is recoverable: " << (result.error().isRecoverable() ? "yes" : "no") << "\n";
    }

    std::cout << "\nCommon error codes:\n";
    std::cout << "  - ConnectionRefused: Server not available\n";
    std::cout << "  - ConnectionTimeout: Connection timed out\n";
    std::cout << "  - DecodingFailed: Invalid message format\n";
    std::cout << "  - BufferUnderrun: Not enough data\n";
    std::cout << "  - InvalidCategory: Unknown ASTERIX category\n";

    std::cout << "\n";
}

// ============================================================================
// Demo 8: Custom Extension System
// ============================================================================

// Example custom codec for a proprietary category
class CustomCat199 : public CategoryCodecBase<199, 1, 0> {
public:
    std::string_view name() const noexcept override { return "Custom CAT199"; }
    std::string_view description() const noexcept override {
        return "Proprietary category for custom telemetry";
    }
    std::span<const DataItemDef> dataItemDefs() const override { return {}; }
};

void demoCustomExtensions() {
    std::cout << "=== Demo 8: Custom Extension System ===\n\n";

    // Create a CustomRegistry (wraps the base registry)
    CustomRegistry registry;

    std::cout << "1. Creating custom codec profiles:\n\n";

    // Create a profile for relay mode
    auto relayProfile = std::make_unique<CodecProfile>("relay-mode");
    relayProfile->setDescription("Profile for relay applications");

    // Register a custom category codec
    relayProfile->registerCustomCodec<CustomCat199>();

    // Extend CAT048 with modifications
    auto* baseCat48 = registry.baseRegistry().getCodec(cat(48));
    if (baseCat48) {
        auto result = CodecBuilder::extend(*baseCat48)
            .withName("Extended CAT048 for Relay")
            .withDescription("CAT048 with relay-specific modifications")
            .build();
        if (result) {
            relayProfile->registerOverride(std::move(*result));
        }
    }

    // Disable a category
    relayProfile->disableCategory(cat(253));

    std::cout << "   Created 'relay-mode' profile:\n";
    std::cout << "   - Custom codec: CAT199\n";
    std::cout << "   - Override codec: Extended CAT048\n";
    std::cout << "   - Disabled: CAT253\n\n";

    // Add profile to registry
    registry.addProfile(std::move(relayProfile));

    std::cout << "2. Profile-based codec resolution:\n\n";

    // Without active profile - uses base registry
    std::cout << "   Without active profile:\n";
    auto* cat48_noProfile = registry.getCodec(cat(48));
    if (cat48_noProfile) {
        std::cout << "   - CAT048: " << cat48_noProfile->name() << "\n";
    }
    std::cout << "   - CAT199: " << (registry.hasCodec(cat(199)) ? "available" : "not available") << "\n\n";

    // With active profile
    registry.setActiveProfile("relay-mode");
    std::cout << "   With 'relay-mode' profile active:\n";
    auto* cat48_relay = registry.getCodec(cat(48));
    if (cat48_relay) {
        std::cout << "   - CAT048: " << cat48_relay->name() << "\n";
    }
    auto* cat199 = registry.getCodec(cat(199));
    if (cat199) {
        std::cout << "   - CAT199: " << cat199->name() << "\n";
    }
    std::cout << "   - CAT253: " << (registry.isCategoryDisabled(cat(253)) ? "disabled" : "enabled") << "\n\n";

    std::cout << "3. Scoped profile switching (RAII):\n\n";

    // Create another profile
    auto testProfile = std::make_unique<CodecProfile>("test-mode");
    testProfile->setDescription("Profile for testing");
    registry.addProfile(std::move(testProfile));

    std::cout << "   Current profile: " << registry.activeProfileName().value_or("none") << "\n";
    {
        CustomRegistry::ScopedProfile scope(registry, "test-mode");
        std::cout << "   Inside scope: " << registry.activeProfileName().value_or("none") << "\n";
    }
    std::cout << "   After scope: " << registry.activeProfileName().value_or("none") << "\n\n";

    std::cout << "4. Creating a CodecResolver:\n\n";

    auto resolver = registry.createResolver("relay-mode");
    std::cout << "   Resolver for 'relay-mode' profile:\n";
    auto* resolved48 = resolver(cat(48));
    if (resolved48) {
        std::cout << "   - CAT048 resolved: " << resolved48->name() << "\n";
    }
    auto* resolved199 = resolver(cat(199));
    if (resolved199) {
        std::cout << "   - CAT199 resolved: " << resolved199->name() << "\n";
    }

    std::cout << "\n5. Profile inheritance:\n\n";

    // Create a child profile that inherits from relay-mode
    auto childProfile = std::make_unique<CodecProfile>("relay-test");
    childProfile->setParent("relay-mode");
    childProfile->setDescription("Testing profile inheriting from relay-mode");
    registry.addProfile(std::move(childProfile));

    registry.setActiveProfile("relay-test");
    std::cout << "   'relay-test' inherits from 'relay-mode':\n";
    auto* inherited199 = registry.getCodec(cat(199));
    if (inherited199) {
        std::cout << "   - CAT199 (from parent): " << inherited199->name() << "\n";
    }

    registry.clearActiveProfile();
    std::cout << "\n";
}

// ============================================================================
// Demo 9: Category Handlers and Filtering
// ============================================================================

void demoCategoryHandlers() {
    std::cout << "=== Demo 9: Category Handlers and Filtering ===\n\n";

    std::cout << "The Transceiver supports category-specific message handling:\n\n";

    // Create a transceiver for demonstration (won't actually connect)
    TransceiverConfig config;
    config.host = "127.0.0.1";
    config.port = 12345;

    // Configure enabled categories at startup
    config.enabled_categories = {cat(48), cat(21), cat(7)};

    Transceiver transceiver(config);

    std::cout << "1. Category filtering at config time:\n";
    std::cout << "   config.enabled_categories = {cat(48), cat(21), cat(7)};\n\n";

    // Check what's enabled
    std::cout << "   Enabled categories:\n";
    std::cout << "   - CAT048: " << (transceiver.isCategoryEnabled(cat(48)) ? "yes" : "no") << "\n";
    std::cout << "   - CAT021: " << (transceiver.isCategoryEnabled(cat(21)) ? "yes" : "no") << "\n";
    std::cout << "   - CAT007: " << (transceiver.isCategoryEnabled(cat(7)) ? "yes" : "no") << "\n";
    std::cout << "   - CAT253: " << (transceiver.isCategoryEnabled(cat(253)) ? "yes" : "no") << " (not in list)\n\n";

    std::cout << "2. Runtime category enable/disable:\n";
    std::cout << "   transceiver.enableCategory(cat(253));\n";
    transceiver.enableCategory(cat(253));
    std::cout << "   - CAT253 now: " << (transceiver.isCategoryEnabled(cat(253)) ? "enabled" : "disabled") << "\n";

    std::cout << "   transceiver.disableCategory(cat(7));\n";
    transceiver.disableCategory(cat(7));
    std::cout << "   - CAT007 now: " << (transceiver.isCategoryEnabled(cat(7)) ? "enabled" : "disabled") << "\n\n";

    std::cout << "3. Category-specific handlers (per-category callbacks):\n\n";
    std::cout << R"(   // Lambda handler for CAT048
   transceiver.setCategoryHandler(cat(48), [](codec::Message msg) {
       std::cout << "CAT048: " << msg.items().size() << " items\n";
       // Process radar target reports...
   });

   // Lambda handler for CAT021
   transceiver.setCategoryHandler(cat(21), [](codec::Message msg) {
       std::cout << "CAT021: ADS-B report\n";
       // Process ADS-B data...
   });

   // Check and clear handlers
   bool has48 = transceiver.hasCategoryHandler(cat(48)); // true
   transceiver.clearCategoryHandler(cat(48));            // remove handler
)";

    // Actually set up handlers for demonstration
    transceiver.setCategoryHandler(cat(48), [](codec::Message) {
        // Handler for CAT048
    });
    transceiver.setCategoryHandler(cat(21), [](codec::Message) {
        // Handler for CAT021
    });

    std::cout << "\n   Current handler status:\n";
    std::cout << "   - CAT048 handler: " << (transceiver.hasCategoryHandler(cat(48)) ? "set" : "not set") << "\n";
    std::cout << "   - CAT021 handler: " << (transceiver.hasCategoryHandler(cat(21)) ? "set" : "not set") << "\n";
    std::cout << "   - CAT007 handler: " << (transceiver.hasCategoryHandler(cat(7)) ? "set" : "not set") << "\n\n";

    std::cout << "4. Benefits of category handlers:\n";
    std::cout << "   - Decouple processing logic by category\n";
    std::cout << "   - Both category handler AND global handler receive messages\n";
    std::cout << "   - Exceptions in handlers are caught and logged\n";
    std::cout << "   - Create separate queues per category for pull-based access\n\n";
}

// ============================================================================
// Demo 10: Pull-Based Receiving Patterns
// ============================================================================

void demoPullBasedReceiving() {
    std::cout << "=== Demo 10: Pull-Based Receiving Patterns ===\n\n";

    std::cout << "The Transceiver supports multiple pull-based receiving methods:\n\n";

    std::cout << "1. Simple non-blocking receive:\n";
    std::cout << R"(   if (auto msg = transceiver.tryReceive()) {
       processMessage(*msg);
   }
)";

    std::cout << "\n2. Blocking receive with timeout:\n";
    std::cout << R"(   auto msg = transceiver.receive(std::chrono::milliseconds(100));
   if (msg) {
       processMessage(*msg);
   }
)";

    std::cout << "\n3. Batch receive (efficient for high throughput):\n";
    std::cout << R"(   auto batch = transceiver.receiveBatch(100, std::chrono::milliseconds(50));
   for (auto& msg : batch) {
       processMessage(msg);
   }
)";

    std::cout << "\n4. Category-specific receive (requires setCategoryHandler first):\n";
    std::cout << R"(   // First, set up a handler to create the queue
   transceiver.setCategoryHandler(cat(48), [](codec::Message) {});

   // Then pull from the category-specific queue
   auto msg = transceiver.receiveFromCategory(cat(48), std::chrono::milliseconds(100));
   if (msg) {
       // This message is guaranteed to be CAT048
       processRadarTarget(*msg);
   }
)";

    std::cout << "\n5. Multi-category batch receive:\n";
    std::cout << R"(   std::unordered_set<Category> cats = {cat(48), cat(21)};
   auto batch = transceiver.receiveBatchFromCategories(cats, 50, std::chrono::milliseconds(100));
   for (auto& msg : batch) {
       switch (value(msg.category())) {
           case 48: processRadar(msg); break;
           case 21: processAdsb(msg); break;
       }
   }
)";

    std::cout << "\n6. Recommended patterns:\n";
    std::cout << "   - Use tryReceive() in tight loops with other work\n";
    std::cout << "   - Use receive(timeout) when you need to wait for data\n";
    std::cout << "   - Use receiveBatch() for high-throughput scenarios\n";
    std::cout << "   - Use receiveFromCategory() when processing categories separately\n\n";
}

// ============================================================================
// Demo 11: IMessageHandler Implementation
// ============================================================================

// Example of a full IMessageHandler implementation
class DemoMessageHandler : public IMessageHandler {
public:
    void onMessage(const codec::Message& message) override {
        message_count_++;

        // Process based on category
        switch (value(message.category())) {
            case 48:
                processRadarTarget(message);
                break;
            case 21:
                processAdsb(message);
                break;
            default:
                // Handle other categories
                break;
        }
    }

    void onConnectionStateChange(net::ConnectionState old_state,
                                 net::ConnectionState new_state) override {
        std::cout << "Connection: "
                  << net::connectionStateToString(old_state) << " -> "
                  << net::connectionStateToString(new_state) << "\n";

        if (new_state == net::ConnectionState::Connected) {
            connection_count_++;
        } else if (new_state == net::ConnectionState::Disconnected) {
            // Could trigger reconnection logic here
        }
    }

    void onError(const Error& error) override {
        error_count_++;

        if (error.isRecoverable()) {
            // Log and continue
            std::cerr << "Recoverable error: " << error.formatShort() << "\n";
        } else {
            // More serious error
            std::cerr << "Error: " << error.format() << "\n";
        }
    }

    uint64_t messageCount() const { return message_count_; }
    uint64_t errorCount() const { return error_count_; }
    uint64_t connectionCount() const { return connection_count_; }

private:
    void processRadarTarget(const codec::Message& msg) {
        // Extract position from CAT048
        if (auto* di040 = msg.getItem(di(40))) {
            auto rho = di040->get<double>("RHO");
            auto theta = di040->get<double>("THETA");
            if (rho && theta) {
                // Convert polar to cartesian, update track, etc.
            }
        }
    }

    void processAdsb(const codec::Message& msg) {
        // Extract ADS-B data from CAT021
        if (auto* di080 = msg.getItem(di(80))) {
            auto addr = di080->get<uint64_t>("ADDRESS");
            if (addr) {
                // Process aircraft address
            }
        }
    }

    std::atomic<uint64_t> message_count_{0};
    std::atomic<uint64_t> error_count_{0};
    std::atomic<uint64_t> connection_count_{0};
};

void demoMessageHandler() {
    std::cout << "=== Demo 11: IMessageHandler Implementation ===\n\n";

    std::cout << "Complete IMessageHandler example:\n\n";

    std::cout << R"(class MyHandler : public IMessageHandler {
public:
    void onMessage(const codec::Message& message) override {
        // Called for each decoded message
        // Thread-safe: may be called from multiple worker threads
        // in Parallel processing mode

        auto cat = message.category();

        // Access data items
        if (auto* item = message.getItem(di(10))) {
            auto sac = item->get<uint64_t>("SAC");
            auto sic = item->get<uint64_t>("SIC");
        }

        // Access by field name with subfields
        if (auto* di130 = message.getItem(di(130))) {
            // Compound item with subfields
            auto srl = di130->get<double>("SRL.SRL");
        }
    }

    void onConnectionStateChange(net::ConnectionState old_state,
                                 net::ConnectionState new_state) override {
        // Called when TCP connection state changes
        // States: Disconnected, Connecting, Connected, Reconnecting, Closing, Closed

        if (new_state == net::ConnectionState::Connected) {
            std::cout << "Connected!\n";
        } else if (new_state == net::ConnectionState::Reconnecting) {
            std::cout << "Reconnecting...\n";
        }
    }

    void onError(const Error& error) override {
        // Called for decode errors, connection errors, etc.

        if (error.isRecoverable()) {
            // e.g., malformed message - continue processing
        } else {
            // e.g., connection lost - may need to handle
        }
    }
};
)";

    std::cout << "\nUsage:\n";
    std::cout << R"(   auto handler = std::make_shared<MyHandler>();
   transceiver.setHandler(handler);
   transceiver.start();

   // Handler receives messages automatically
   // ...

   transceiver.stop();
   std::cout << "Processed " << handler->messageCount() << " messages\n";
)";
    std::cout << "\n";
}

// ============================================================================
// Demo 12: Spec Loading
// ============================================================================

void demoSpecLoading() {
    std::cout << "=== Demo 12: Spec Loading from Files ===\n\n";

    std::cout << "Load ASTERIX specifications from JSON or XML files:\n\n";

    std::cout << "1. Load from JSON file:\n";
    std::cout << R"(   auto spec = spec::loadFromJsonFile("cat048_v1.23.json");
   if (spec) {
       auto codec = spec::GenericCodec::fromSpec(*spec);
       // Use codec...
   }
)";

    std::cout << "\n2. Load from XML file:\n";
    std::cout << R"(   auto spec = spec::loadFromXmlFile("asterix_cat048.xml");
   if (spec) {
       auto codec = spec::GenericCodec::fromSpec(*spec);
       // Use codec...
   }
)";

    std::cout << "\n3. Load multiple categories:\n";
    std::cout << R"(   auto specs = spec::loadMultipleFromJsonFile("all_categories.json");
   for (auto& spec : *specs) {
       auto codec = spec::GenericCodec::fromSpec(spec);
       registry.registerCodec(std::move(codec));
   }
)";

    std::cout << "\n4. Use bundled specs:\n";
    std::cout << R"(   // Some specs are bundled with the library
   auto bundled = spec::getBundledSpec(cat(48));
   if (bundled) {
       // Use the bundled specification
   }
)";

    std::cout << "\n";
}

// ============================================================================
// Demo 13: Statistics and Monitoring
// ============================================================================

void demoStatistics() {
    std::cout << "=== Demo 13: Statistics and Monitoring ===\n\n";

    TransceiverConfig config;
    config.host = "127.0.0.1";
    config.port = 12345;

    Transceiver transceiver(config);

    std::cout << "1. Transceiver statistics:\n";
    std::cout << R"(   const auto& stats = transceiver.stats();

   // Message counters (atomic, thread-safe)
   uint64_t received = stats.messages_received.load();
   uint64_t sent = stats.messages_sent.load();
   uint64_t dropped = stats.messages_dropped.load();
   uint64_t decode_errors = stats.decode_errors.load();
   uint64_t encode_errors = stats.encode_errors.load();
   uint64_t connection_errors = stats.connection_errors.load();

   // Per-category statistics
   uint64_t cat48_count = stats.getCategoryCount(cat(48));

   // Timing
   auto uptime = stats.uptime();
   auto last_msg = stats.lastMessageTime(cat(48));
)";

    std::cout << "\n2. Network statistics:\n";
    std::cout << R"(   const auto& net_stats = transceiver.networkStats();

   uint64_t bytes_rx = net_stats.bytes_received.load();
   uint64_t bytes_tx = net_stats.bytes_sent.load();
)";

    std::cout << "\n3. Queue statistics:\n";
    std::cout << R"(   const auto& queue_stats = transceiver.receiveQueueStats();

   size_t current_size = queue_stats.current_size;
   size_t max_size = queue_stats.max_size;
   uint64_t total_pushed = queue_stats.total_pushed;
   uint64_t total_dropped = queue_stats.total_dropped;
)";

    std::cout << "\n4. Reset statistics:\n";
    std::cout << R"(   transceiver.resetStats();  // Reset all counters to zero
)";

    std::cout << "\n5. Example monitoring loop:\n";
    std::cout << R"(   while (running) {
       auto& s = transceiver.stats();
       std::cout << "RX: " << s.messages_received.load()
                 << " | Errors: " << s.decode_errors.load()
                 << " | Dropped: " << s.messages_dropped.load()
                 << "\n";
       std::this_thread::sleep_for(std::chrono::seconds(1));
   }
)";

    std::cout << "\n";
}

// ============================================================================
// Main
// ============================================================================

int main(int argc, char* argv[]) {
    // Initialize library
    sentrix::initialize();
    log().setLevel(Level::Info);

    std::cout << "============================================\n";
    std::cout << "  SENTRIX Library Demo\n";
    std::cout << "  Version: " << sentrix::version() << "\n";
    std::cout << "============================================\n";

    // Run demos
    demoMessageBuilding();
    demoEncodingRoundtrip();
    demoFrameBuilding();
    demoTcpClientConfig();
    demoTransceiverApi();
    demoCategoryInfo();
    demoErrorHandling();
    demoCustomExtensions();
    demoCategoryHandlers();
    demoPullBasedReceiving();
    demoMessageHandler();
    demoSpecLoading();
    demoStatistics();

    // Check if user wants to run live connection demo
    if (argc >= 3) {
        std::string host = argv[1];
        uint16_t port = static_cast<uint16_t>(std::stoi(argv[2]));

        std::cout << "=== Live Connection Demo ===\n\n";
        std::cout << "Connecting to " << host << ":" << port << "\n";
        std::cout << "Press Ctrl+C to stop\n\n";

        std::signal(SIGINT, signalHandler);
        std::signal(SIGTERM, signalHandler);

        TransceiverConfig config;
        config.host = host;
        config.port = port;
        config.auto_reconnect = true;

        Transceiver transceiver(config);

        // Set up a global message handler
        auto handler = std::make_shared<DemoMessageHandler>();
        transceiver.setHandler(handler);

        // Set up category-specific handlers for detailed logging
        std::map<Category, uint64_t> category_counts;
        std::mutex counts_mutex;

        transceiver.setCategoryHandler(cat(48), [&](codec::Message msg) {
            std::lock_guard lock(counts_mutex);
            category_counts[msg.category()]++;
        });

        transceiver.setCategoryHandler(cat(21), [&](codec::Message msg) {
            std::lock_guard lock(counts_mutex);
            category_counts[msg.category()]++;
        });

        auto result = transceiver.start();
        if (!result) {
            std::cerr << "Failed to start: " << result.error().message() << "\n";
            return 1;
        }

        auto last_stats_time = std::chrono::steady_clock::now();
        const auto stats_interval = std::chrono::seconds(5);

        while (g_running) {
            // Demonstrate pull-based receiving alongside push-based handler
            if (auto msg = transceiver.tryReceive()) {
                auto cat_val = value(msg->category());
                std::cout << "[" << std::setw(6) << transceiver.stats().messages_received.load()
                          << "] CAT" << std::setw(3) << std::setfill('0') << cat_val
                          << " - " << msg->items().size() << " items";

                if (auto ds = msg->dataSourceId()) {
                    std::cout << " (SAC:" << ds->sac << " SIC:" << ds->sic << ")";
                }
                std::cout << std::setfill(' ') << "\n";
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }

            // Periodic statistics output
            auto now = std::chrono::steady_clock::now();
            if (now - last_stats_time >= stats_interval) {
                last_stats_time = now;

                const auto& stats = transceiver.stats();
                std::cout << "\n--- Statistics ---\n";
                std::cout << "  Messages: " << stats.messages_received.load()
                          << " RX, " << stats.messages_sent.load() << " TX\n";
                std::cout << "  Errors: " << stats.decode_errors.load()
                          << " decode, " << stats.connection_errors.load() << " connection\n";
                std::cout << "  Dropped: " << stats.messages_dropped.load() << "\n";

                {
                    std::lock_guard lock(counts_mutex);
                    std::cout << "  Per-category:\n";
                    for (const auto& [c, count] : category_counts) {
                        std::cout << "    CAT" << std::setw(3) << std::setfill('0')
                                  << value(c) << ": " << count << "\n";
                    }
                    std::cout << std::setfill(' ');
                }
                std::cout << "---\n\n";
            }
        }

        transceiver.stop();

        std::cout << "\n=== Final Statistics ===\n";
        const auto& stats = transceiver.stats();
        std::cout << "Total messages received: " << stats.messages_received.load() << "\n";
        std::cout << "Handler message count: " << handler->messageCount() << "\n";
        std::cout << "Decode errors: " << stats.decode_errors.load() << "\n";
        std::cout << "Dropped messages: " << stats.messages_dropped.load() << "\n";
    } else {
        std::cout << "=== Live Connection Demo ===\n\n";
        std::cout << "To test live connection, run:\n";
        std::cout << "  " << argv[0] << " <host> <port>\n\n";
        std::cout << "Example:\n";
        std::cout << "  " << argv[0] << " 192.168.1.100 8600\n\n";
    }

    std::cout << "Demo complete!\n";
    return 0;
}
