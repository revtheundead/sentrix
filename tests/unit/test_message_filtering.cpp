// SPDX-License-Identifier: MIT
// SENTRIX - Message Filtering Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/sentrix.hpp>
#include <sentrix/codec/codec_builder.hpp>
#include <vector>
#include <set>

using namespace sentrix;
using namespace sentrix::codec;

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
// Category Filtering Configuration Tests
// ============================================================================

TEST_CASE("Message filtering", "[transceiver][filtering]") {
    SECTION("enabled_categories filters at config time") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;
        config.enabled_categories = {cat(48), cat(21)};  // Only these two

        Transceiver transceiver(config);

        // Configured categories should be enabled
        REQUIRE(transceiver.isCategoryEnabled(cat(48)));
        REQUIRE(transceiver.isCategoryEnabled(cat(21)));

        // Others should be disabled
        REQUIRE_FALSE(transceiver.isCategoryEnabled(cat(7)));
        REQUIRE_FALSE(transceiver.isCategoryEnabled(cat(253)));
    }

    SECTION("empty enabled_categories accepts all registered") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;
        config.enabled_categories = {};  // Empty = all registered enabled

        Transceiver transceiver(config);

        // When enabled_categories is empty, all REGISTERED categories are enabled
        // Built-in categories like CAT048 should be enabled
        REQUIRE(transceiver.isCategoryEnabled(cat(48)));

        // Non-registered categories may not be enabled - depends on registry state
        // The transceiver enables all registered categories when config is empty
    }

    SECTION("enableCategory runtime changes") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;
        config.enabled_categories = {cat(48)};  // Start with just CAT048

        Transceiver transceiver(config);

        REQUIRE(transceiver.isCategoryEnabled(cat(48)));
        REQUIRE_FALSE(transceiver.isCategoryEnabled(cat(21)));

        // Enable CAT021 at runtime
        transceiver.enableCategory(cat(21));

        REQUIRE(transceiver.isCategoryEnabled(cat(48)));
        REQUIRE(transceiver.isCategoryEnabled(cat(21)));
    }

    SECTION("disableCategory runtime changes") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;
        config.enabled_categories = {cat(48), cat(21), cat(7)};

        Transceiver transceiver(config);

        REQUIRE(transceiver.isCategoryEnabled(cat(48)));
        REQUIRE(transceiver.isCategoryEnabled(cat(21)));
        REQUIRE(transceiver.isCategoryEnabled(cat(7)));

        // Disable CAT021 at runtime
        transceiver.disableCategory(cat(21));

        REQUIRE(transceiver.isCategoryEnabled(cat(48)));
        REQUIRE_FALSE(transceiver.isCategoryEnabled(cat(21)));
        REQUIRE(transceiver.isCategoryEnabled(cat(7)));
    }

    SECTION("enable then disable same category") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;
        config.enabled_categories = {cat(48)};

        Transceiver transceiver(config);

        // Enable CAT021
        transceiver.enableCategory(cat(21));
        REQUIRE(transceiver.isCategoryEnabled(cat(21)));

        // Disable it again
        transceiver.disableCategory(cat(21));
        REQUIRE_FALSE(transceiver.isCategoryEnabled(cat(21)));

        // Original category still enabled
        REQUIRE(transceiver.isCategoryEnabled(cat(48)));
    }
}

// ============================================================================
// Filtering Logic Isolation Tests
// ============================================================================

TEST_CASE("Category filtering logic", "[filtering][logic]") {
    // Test the filtering logic in isolation

    SECTION("explicit category list filters correctly") {
        std::set<Category> enabled_categories = {cat(48), cat(21)};

        auto isEnabled = [&](Category c) {
            return enabled_categories.empty() || enabled_categories.contains(c);
        };

        REQUIRE(isEnabled(cat(48)));
        REQUIRE(isEnabled(cat(21)));
        REQUIRE_FALSE(isEnabled(cat(7)));
        REQUIRE_FALSE(isEnabled(cat(1)));
    }

    SECTION("empty set enables all") {
        std::set<Category> enabled_categories = {};

        auto isEnabled = [&](Category c) {
            return enabled_categories.empty() || enabled_categories.contains(c);
        };

        REQUIRE(isEnabled(cat(48)));
        REQUIRE(isEnabled(cat(21)));
        REQUIRE(isEnabled(cat(7)));
        REQUIRE(isEnabled(cat(1)));
        REQUIRE(isEnabled(cat(255)));
    }

    SECTION("single category restriction") {
        std::set<Category> enabled_categories = {cat(48)};

        auto isEnabled = [&](Category c) {
            return enabled_categories.empty() || enabled_categories.contains(c);
        };

        REQUIRE(isEnabled(cat(48)));
        REQUIRE_FALSE(isEnabled(cat(21)));
        REQUIRE_FALSE(isEnabled(cat(7)));
    }
}

// ============================================================================
// Filter Boundary Tests
// ============================================================================

TEST_CASE("Category filtering edge cases", "[filtering][edge]") {
    SECTION("category 0") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;
        config.enabled_categories = {cat(0)};

        Transceiver transceiver(config);

        REQUIRE(transceiver.isCategoryEnabled(cat(0)));
        REQUIRE_FALSE(transceiver.isCategoryEnabled(cat(1)));
    }

    SECTION("category 255") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;
        config.enabled_categories = {cat(255)};

        Transceiver transceiver(config);

        REQUIRE(transceiver.isCategoryEnabled(cat(255)));
        REQUIRE_FALSE(transceiver.isCategoryEnabled(cat(254)));
    }

    SECTION("all standard ASTERIX categories") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;
        // Enable common ASTERIX categories
        config.enabled_categories = {
            cat(1), cat(2), cat(7), cat(8), cat(10),
            cat(19), cat(20), cat(21), cat(23), cat(34),
            cat(48), cat(62), cat(63), cat(65), cat(240),
            cat(247), cat(252), cat(253)
        };

        Transceiver transceiver(config);

        for (auto c : config.enabled_categories) {
            REQUIRE(transceiver.isCategoryEnabled(c));
        }

        // Some not in the list
        REQUIRE_FALSE(transceiver.isCategoryEnabled(cat(100)));
        REQUIRE_FALSE(transceiver.isCategoryEnabled(cat(200)));
    }
}

// ============================================================================
// Filter Interaction with Handlers Tests
// ============================================================================

TEST_CASE("Filtering interaction with handlers", "[filtering][handler]") {
    SECTION("disabled category can still have handler") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;
        config.enabled_categories = {cat(48)};  // Only CAT048 enabled

        Transceiver transceiver(config);

        // CAT021 is disabled but we can still set a handler
        transceiver.setCategoryHandler(cat(21), [](Message) {});

        REQUIRE(transceiver.hasCategoryHandler(cat(21)));
        REQUIRE_FALSE(transceiver.isCategoryEnabled(cat(21)));

        // Note: In actual operation, messages for disabled categories
        // would not be decoded and handlers wouldn't be called
    }

    SECTION("enabling category doesn't auto-create handler") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;
        config.enabled_categories = {};

        Transceiver transceiver(config);

        // All categories enabled but no handlers set
        REQUIRE(transceiver.isCategoryEnabled(cat(48)));
        REQUIRE_FALSE(transceiver.hasCategoryHandler(cat(48)));

        transceiver.enableCategory(cat(21));
        REQUIRE(transceiver.isCategoryEnabled(cat(21)));
        REQUIRE_FALSE(transceiver.hasCategoryHandler(cat(21)));
    }
}

// ============================================================================
// Filter Thread Safety Tests
// ============================================================================

TEST_CASE("Category filtering thread safety", "[filtering][thread]") {
    TransceiverConfig config;
    config.host = "127.0.0.1";
    config.port = 0;
    config.enabled_categories = {cat(48)};

    Transceiver transceiver(config);
    std::atomic<bool> stop{false};
    std::atomic<int> enable_count{0};
    std::atomic<int> disable_count{0};
    std::atomic<int> query_count{0};

    SECTION("concurrent enable/disable/query") {
        // Thread that enables categories
        std::thread enabler([&]() {
            while (!stop.load()) {
                transceiver.enableCategory(cat(21));
                enable_count++;
                std::this_thread::yield();
            }
        });

        // Thread that disables categories
        std::thread disabler([&]() {
            while (!stop.load()) {
                transceiver.disableCategory(cat(21));
                disable_count++;
                std::this_thread::yield();
            }
        });

        // Thread that queries
        std::thread querier([&]() {
            while (!stop.load()) {
                [[maybe_unused]] bool enabled = transceiver.isCategoryEnabled(cat(21));
                query_count++;
                std::this_thread::yield();
            }
        });

        // Run for a short time
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        stop = true;

        enabler.join();
        disabler.join();
        querier.join();

        REQUIRE(enable_count > 0);
        REQUIRE(disable_count > 0);
        REQUIRE(query_count > 0);
    }
}

// ============================================================================
// Filter Performance Tests
// ============================================================================

TEST_CASE("Category filtering performance", "[filtering][performance]") {
    SECTION("many categories enabled") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;

        // Enable 50 categories
        for (uint8_t i = 1; i <= 50; ++i) {
            config.enabled_categories.push_back(cat(i));
        }

        Transceiver transceiver(config);

        // Query each category multiple times
        for (int iter = 0; iter < 1000; ++iter) {
            for (uint8_t i = 1; i <= 100; ++i) {
                [[maybe_unused]] bool enabled = transceiver.isCategoryEnabled(cat(i));
            }
        }

        // If we get here without timeout, performance is acceptable
        REQUIRE(true);
    }

    SECTION("rapid enable/disable cycles") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;

        Transceiver transceiver(config);

        for (int i = 0; i < 1000; ++i) {
            transceiver.enableCategory(cat(48));
            transceiver.disableCategory(cat(48));
        }

        REQUIRE(true);
    }
}

// ============================================================================
// Config-Based Filtering Tests
// ============================================================================

TEST_CASE("TransceiverConfig filtering options", "[config][filtering]") {
    SECTION("default config enables all registered categories") {
        TransceiverConfig config;
        // Don't set enabled_categories

        Transceiver transceiver(config);

        // With empty enabled_categories, all REGISTERED categories are enabled
        // CAT048 is a built-in registered category
        REQUIRE(transceiver.isCategoryEnabled(cat(48)));

        // Categories that are not registered may not be enabled
        // The behavior depends on which codecs are registered
    }

    SECTION("config with single category") {
        TransceiverConfig config;
        config.enabled_categories = {cat(48)};

        Transceiver transceiver(config);

        REQUIRE(transceiver.isCategoryEnabled(cat(48)));
        REQUIRE_FALSE(transceiver.isCategoryEnabled(cat(1)));
        REQUIRE_FALSE(transceiver.isCategoryEnabled(cat(21)));
    }

    SECTION("config with multiple categories") {
        TransceiverConfig config;
        config.enabled_categories = {cat(1), cat(2), cat(7), cat(21), cat(48)};

        Transceiver transceiver(config);

        for (auto c : config.enabled_categories) {
            REQUIRE(transceiver.isCategoryEnabled(c));
        }

        REQUIRE_FALSE(transceiver.isCategoryEnabled(cat(3)));
        REQUIRE_FALSE(transceiver.isCategoryEnabled(cat(100)));
    }
}
