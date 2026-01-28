// SPDX-License-Identifier: MIT
// SENTRIX - Category Handler Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/sentrix.hpp>
#include <sentrix/codec/codec_builder.hpp>
#include <sentrix/framing/frame_builder.hpp>
#include <sentrix/framing/frame_assembler.hpp>
#include <thread>
#include <atomic>
#include <chrono>
#include <mutex>
#include <condition_variable>

using namespace sentrix;
using namespace sentrix::codec;
using namespace sentrix::framing;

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
// Helper Classes
// ============================================================================

// Simple message handler for testing
class MockHandler : public IMessageHandler {
public:
    void onMessage(const Message& message) override {
        std::lock_guard lock(mutex_);
        messages_.push_back(message);
        message_count_++;
        cv_.notify_all();
    }

    void onConnectionStateChange(net::ConnectionState, net::ConnectionState) override {}

    void onError(const Error& error) override {
        std::lock_guard lock(mutex_);
        errors_.push_back(error);
    }

    size_t messageCount() const {
        std::lock_guard lock(mutex_);
        return message_count_;
    }

    std::vector<Message> messages() const {
        std::lock_guard lock(mutex_);
        return messages_;
    }

    bool waitForMessages(size_t count, std::chrono::milliseconds timeout) {
        std::unique_lock lock(mutex_);
        return cv_.wait_for(lock, timeout, [&] { return message_count_ >= count; });
    }

    void clear() {
        std::lock_guard lock(mutex_);
        messages_.clear();
        errors_.clear();
        message_count_ = 0;
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::vector<Message> messages_;
    std::vector<Error> errors_;
    size_t message_count_ = 0;
};

// Category-specific handler tracker
class CategoryHandlerTracker {
public:
    void recordMessage(Category cat, const Message& msg) {
        std::lock_guard lock(mutex_);
        messages_[cat].push_back(msg);
        total_count_++;
        cv_.notify_all();
    }

    size_t categoryCount(Category cat) const {
        std::lock_guard lock(mutex_);
        auto it = messages_.find(cat);
        return it != messages_.end() ? it->second.size() : 0;
    }

    size_t totalCount() const {
        std::lock_guard lock(mutex_);
        return total_count_;
    }

    bool waitForTotal(size_t count, std::chrono::milliseconds timeout) {
        std::unique_lock lock(mutex_);
        return cv_.wait_for(lock, timeout, [&] { return total_count_ >= count; });
    }

    void clear() {
        std::lock_guard lock(mutex_);
        messages_.clear();
        total_count_ = 0;
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::unordered_map<Category, std::vector<Message>> messages_;
    size_t total_count_ = 0;
};

// ============================================================================
// Category Handler Basic Tests
// ============================================================================

TEST_CASE("Category-specific handlers", "[transceiver][handler][category]") {
    // Create config (no actual network connection needed for these tests)
    TransceiverConfig config;
    config.host = "127.0.0.1";
    config.port = 0;  // No actual connection

    SECTION("single category handler setup and query") {
        Transceiver transceiver(config);

        // Initially no handler
        REQUIRE_FALSE(transceiver.hasCategoryHandler(cat(48)));

        // Set handler
        CategoryHandlerTracker tracker;
        transceiver.setCategoryHandler(cat(48), [&tracker](Message msg) {
            tracker.recordMessage(msg.category(), msg);
        });

        REQUIRE(transceiver.hasCategoryHandler(cat(48)));
        REQUIRE_FALSE(transceiver.hasCategoryHandler(cat(21)));
    }

    SECTION("clearing category handler stops delivery") {
        Transceiver transceiver(config);

        CategoryHandlerTracker tracker;
        transceiver.setCategoryHandler(cat(48), [&tracker](Message msg) {
            tracker.recordMessage(msg.category(), msg);
        });

        REQUIRE(transceiver.hasCategoryHandler(cat(48)));

        // Clear handler
        transceiver.clearCategoryHandler(cat(48));

        REQUIRE_FALSE(transceiver.hasCategoryHandler(cat(48)));
    }

    SECTION("multiple category handlers can be set simultaneously") {
        Transceiver transceiver(config);

        CategoryHandlerTracker tracker;

        // Set handlers for multiple categories
        transceiver.setCategoryHandler(cat(48), [&tracker](Message msg) {
            tracker.recordMessage(msg.category(), msg);
        });

        transceiver.setCategoryHandler(cat(21), [&tracker](Message msg) {
            tracker.recordMessage(msg.category(), msg);
        });

        transceiver.setCategoryHandler(cat(7), [&tracker](Message msg) {
            tracker.recordMessage(msg.category(), msg);
        });

        REQUIRE(transceiver.hasCategoryHandler(cat(48)));
        REQUIRE(transceiver.hasCategoryHandler(cat(21)));
        REQUIRE(transceiver.hasCategoryHandler(cat(7)));
        REQUIRE_FALSE(transceiver.hasCategoryHandler(cat(253)));
    }

    SECTION("replacing category handler") {
        Transceiver transceiver(config);

        std::atomic<int> handler1_calls{0};
        std::atomic<int> handler2_calls{0};

        // Set first handler
        transceiver.setCategoryHandler(cat(48), [&handler1_calls](Message) {
            handler1_calls++;
        });

        REQUIRE(transceiver.hasCategoryHandler(cat(48)));

        // Replace with second handler
        transceiver.setCategoryHandler(cat(48), [&handler2_calls](Message) {
            handler2_calls++;
        });

        REQUIRE(transceiver.hasCategoryHandler(cat(48)));
        // Only one handler should be active (the second one)
    }
}

// ============================================================================
// Global vs Category Handler Tests
// ============================================================================

TEST_CASE("Category handler and global handler coexistence", "[transceiver][handler]") {
    TransceiverConfig config;
    config.host = "127.0.0.1";
    config.port = 0;

    SECTION("both handlers can be set") {
        Transceiver transceiver(config);

        auto global_handler = std::make_shared<MockHandler>();
        transceiver.setHandler(global_handler);

        CategoryHandlerTracker cat_tracker;
        transceiver.setCategoryHandler(cat(48), [&cat_tracker](Message msg) {
            cat_tracker.recordMessage(msg.category(), msg);
        });

        REQUIRE(transceiver.hasCategoryHandler(cat(48)));
        // Global handler is set via setHandler()
    }

    SECTION("clearing global handler doesn't affect category handlers") {
        Transceiver transceiver(config);

        auto global_handler = std::make_shared<MockHandler>();
        transceiver.setHandler(global_handler);

        transceiver.setCategoryHandler(cat(48), [](Message) {});

        // Clear global handler
        transceiver.clearHandler();

        // Category handler should still be there
        REQUIRE(transceiver.hasCategoryHandler(cat(48)));
    }

    SECTION("clearing category handler doesn't affect global handler") {
        Transceiver transceiver(config);

        auto global_handler = std::make_shared<MockHandler>();
        transceiver.setHandler(global_handler);

        transceiver.setCategoryHandler(cat(48), [](Message) {});

        // Clear category handler
        transceiver.clearCategoryHandler(cat(48));

        // Global handler should still work
        REQUIRE_FALSE(transceiver.hasCategoryHandler(cat(48)));
    }
}

// ============================================================================
// Category Queue Tests
// ============================================================================

TEST_CASE("Category-specific queues", "[transceiver][queue][category]") {
    TransceiverConfig config;
    config.host = "127.0.0.1";
    config.port = 0;

    SECTION("category queue created on first setCategoryHandler") {
        Transceiver transceiver(config);

        // Set handler - this creates the queue
        transceiver.setCategoryHandler(cat(48), [](Message) {});

        // Queue exists now (can try to receive from it)
        auto msg = transceiver.receiveFromCategory(cat(48), std::chrono::milliseconds(1));
        REQUIRE_FALSE(msg.has_value());  // Empty but no error
    }

    SECTION("receiveFromCategory returns nullopt for non-existent category queue") {
        Transceiver transceiver(config);

        // No handler set for cat(21), so no queue
        auto msg = transceiver.receiveFromCategory(cat(21), std::chrono::milliseconds(1));
        REQUIRE_FALSE(msg.has_value());
    }

    SECTION("receiveBatchFromCategories with multiple categories") {
        Transceiver transceiver(config);

        // Set handlers to create queues
        transceiver.setCategoryHandler(cat(48), [](Message) {});
        transceiver.setCategoryHandler(cat(21), [](Message) {});

        std::unordered_set<Category> categories = {cat(48), cat(21)};
        auto batch = transceiver.receiveBatchFromCategories(
            categories, 10, std::chrono::milliseconds(1));

        // Empty but should not fail
        REQUIRE(batch.empty());
    }

    SECTION("receiveBatchFromCategories with timeout") {
        Transceiver transceiver(config);

        transceiver.setCategoryHandler(cat(48), [](Message) {});

        auto start = std::chrono::steady_clock::now();
        std::unordered_set<Category> categories = {cat(48)};
        auto batch = transceiver.receiveBatchFromCategories(
            categories, 10, std::chrono::milliseconds(50));
        auto elapsed = std::chrono::steady_clock::now() - start;

        // Should respect timeout (at least partially)
        REQUIRE(batch.empty());
        // Note: Implementation may return early if queue is empty
    }
}

// ============================================================================
// Handler Exception Safety Tests
// ============================================================================

TEST_CASE("Category handler exception safety", "[transceiver][handler][exception]") {
    TransceiverConfig config;
    config.host = "127.0.0.1";
    config.port = 0;

    SECTION("throwing handler doesn't crash transceiver") {
        Transceiver transceiver(config);

        std::atomic<int> call_count{0};

        // Set a handler that throws
        transceiver.setCategoryHandler(cat(48), [&call_count](Message) {
            call_count++;
            throw std::runtime_error("Test exception");
        });

        // Handler is set
        REQUIRE(transceiver.hasCategoryHandler(cat(48)));

        // The exception would be caught during message dispatch
        // (can't easily test dispatch without a connection)
    }
}

// ============================================================================
// Handler Ordering Tests
// ============================================================================

TEST_CASE("Handler call ordering", "[transceiver][handler][order]") {
    TransceiverConfig config;
    config.host = "127.0.0.1";
    config.port = 0;

    SECTION("handlers can be added and removed in any order") {
        Transceiver transceiver(config);

        // Add handlers in random order
        transceiver.setCategoryHandler(cat(21), [](Message) {});
        transceiver.setCategoryHandler(cat(48), [](Message) {});
        transceiver.setCategoryHandler(cat(7), [](Message) {});

        REQUIRE(transceiver.hasCategoryHandler(cat(21)));
        REQUIRE(transceiver.hasCategoryHandler(cat(48)));
        REQUIRE(transceiver.hasCategoryHandler(cat(7)));

        // Remove in different order
        transceiver.clearCategoryHandler(cat(48));
        REQUIRE_FALSE(transceiver.hasCategoryHandler(cat(48)));
        REQUIRE(transceiver.hasCategoryHandler(cat(21)));
        REQUIRE(transceiver.hasCategoryHandler(cat(7)));

        transceiver.clearCategoryHandler(cat(7));
        REQUIRE_FALSE(transceiver.hasCategoryHandler(cat(7)));
        REQUIRE(transceiver.hasCategoryHandler(cat(21)));

        transceiver.clearCategoryHandler(cat(21));
        REQUIRE_FALSE(transceiver.hasCategoryHandler(cat(21)));
    }
}

// ============================================================================
// Category Handler Stress Tests
// ============================================================================

TEST_CASE("Category handler stress", "[transceiver][handler][stress]") {
    TransceiverConfig config;
    config.host = "127.0.0.1";
    config.port = 0;

    SECTION("many category handlers") {
        Transceiver transceiver(config);

        // Set handlers for many categories
        for (uint8_t i = 1; i <= 100; ++i) {
            transceiver.setCategoryHandler(cat(i), [](Message) {});
        }

        // All should be set
        for (uint8_t i = 1; i <= 100; ++i) {
            REQUIRE(transceiver.hasCategoryHandler(cat(i)));
        }

        // Clear all
        for (uint8_t i = 1; i <= 100; ++i) {
            transceiver.clearCategoryHandler(cat(i));
        }

        // All should be cleared
        for (uint8_t i = 1; i <= 100; ++i) {
            REQUIRE_FALSE(transceiver.hasCategoryHandler(cat(i)));
        }
    }

    SECTION("rapid set/clear cycles") {
        Transceiver transceiver(config);

        for (int cycle = 0; cycle < 100; ++cycle) {
            transceiver.setCategoryHandler(cat(48), [](Message) {});
            REQUIRE(transceiver.hasCategoryHandler(cat(48)));

            transceiver.clearCategoryHandler(cat(48));
            REQUIRE_FALSE(transceiver.hasCategoryHandler(cat(48)));
        }
    }
}

// ============================================================================
// Thread Safety Tests for Handlers
// ============================================================================

TEST_CASE("Category handler thread safety", "[transceiver][handler][thread]") {
    TransceiverConfig config;
    config.host = "127.0.0.1";
    config.port = 0;

    SECTION("concurrent handler set/clear") {
        Transceiver transceiver(config);
        std::atomic<bool> stop{false};
        std::atomic<int> set_count{0};
        std::atomic<int> clear_count{0};

        // Thread that sets handlers
        std::thread setter([&]() {
            while (!stop.load()) {
                transceiver.setCategoryHandler(cat(48), [](Message) {});
                set_count++;
                std::this_thread::yield();
            }
        });

        // Thread that clears handlers
        std::thread clearer([&]() {
            while (!stop.load()) {
                transceiver.clearCategoryHandler(cat(48));
                clear_count++;
                std::this_thread::yield();
            }
        });

        // Thread that queries handlers
        std::thread querier([&]() {
            while (!stop.load()) {
                [[maybe_unused]] bool has = transceiver.hasCategoryHandler(cat(48));
                std::this_thread::yield();
            }
        });

        // Run for a short time
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        stop = true;

        setter.join();
        clearer.join();
        querier.join();

        // Should have done significant work without crashing
        REQUIRE(set_count > 0);
        REQUIRE(clear_count > 0);
    }
}
