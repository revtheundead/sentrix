// SPDX-License-Identifier: MIT
// SENTRIX - Codec Cache Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/codec/codec_cache.hpp>
#include <sentrix/codec/registry.hpp>
#include <sentrix/codec/codec_base.hpp>
#include <sentrix/core/types.hpp>
#include <thread>
#include <vector>
#include <atomic>

using namespace sentrix;
using namespace sentrix::codec;

// ============================================================================
// Mock Codec for Testing
// ============================================================================

class CacheTestMockCodec : public ICategoryCodec {
public:
    explicit CacheTestMockCodec(Category cat) : category_(cat) {}

    [[nodiscard]] Category category() const noexcept override {
        return category_;
    }

    [[nodiscard]] Version edition() const noexcept override {
        return Version{1, 0};
    }

    [[nodiscard]] std::string_view name() const noexcept override {
        return "CacheTestMockCodec";
    }

    [[nodiscard]] std::string_view description() const noexcept override {
        return "Mock codec for testing";
    }

    [[nodiscard]] std::span<const DataItemDef> dataItemDefs() const override {
        return {};
    }

private:
    Category category_;
};

// ============================================================================
// Basic Cache Operations Tests
// ============================================================================

TEST_CASE("CodecCache basic operations", "[codec_cache]") {
    auto& registry = CategoryRegistry::instance();

    // Register a test codec
    auto mock_codec = std::make_unique<CacheTestMockCodec>(cat(230));
    registry.registerCodec(std::move(mock_codec));

    CodecCache cache(registry);

    SECTION("cache miss fetches from registry") {
        auto* codec = cache.get(cat(230));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->category() == cat(230));
    }

    SECTION("cache hit returns same pointer") {
        auto* codec1 = cache.get(cat(230));
        auto* codec2 = cache.get(cat(230));
        REQUIRE(codec1 == codec2);
    }

    SECTION("unknown category returns nullptr") {
        auto* codec = cache.get(cat(229));  // Not registered
        REQUIRE(codec == nullptr);
    }

    // Cleanup
    registry.unregisterCodec(cat(230));
}

TEST_CASE("CodecCache invalidation", "[codec_cache]") {
    auto& registry = CategoryRegistry::instance();

    // Register initial codec
    auto mock_codec1 = std::make_unique<CacheTestMockCodec>(cat(231));
    registry.registerCodec(std::move(mock_codec1));

    CodecCache cache(registry);

    SECTION("cache is invalidated when registry changes") {
        // Get cached codec
        auto* codec1 = cache.get(cat(231));
        REQUIRE(codec1 != nullptr);

        // Unregister and register a new one
        registry.unregisterCodec(cat(231));
        auto mock_codec2 = std::make_unique<CacheTestMockCodec>(cat(231));
        auto* new_codec_ptr = mock_codec2.get();
        registry.registerCodec(std::move(mock_codec2));

        // Cache should be invalidated, get should return new codec
        auto* codec2 = cache.get(cat(231));
        REQUIRE(codec2 == new_codec_ptr);
    }

    SECTION("explicit invalidation clears cache") {
        // Populate cache
        auto* codec1 = cache.get(cat(231));
        REQUIRE(codec1 != nullptr);

        // Invalidate
        cache.invalidateAll();

        // Re-fetch (should still work, just re-fetches from registry)
        auto* codec2 = cache.get(cat(231));
        REQUIRE(codec2 != nullptr);
    }

    // Cleanup
    registry.unregisterCodec(cat(231));
}

// ============================================================================
// Thread-Local Cache Tests
// ============================================================================

TEST_CASE("CodecCache thread-local behavior", "[codec_cache][concurrent]") {
    auto& registry = CategoryRegistry::instance();

    // Register test codec
    auto mock_codec = std::make_unique<CacheTestMockCodec>(cat(232));
    registry.registerCodec(std::move(mock_codec));

    CodecCache cache(registry);

    SECTION("each thread has independent cache") {
        std::atomic<int> success_count{0};
        std::vector<std::thread> threads;

        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&cache, &success_count]() {
                // Each thread gets its own thread-local cache entry
                for (int j = 0; j < 100; ++j) {
                    auto* codec = cache.get(cat(232));
                    if (codec != nullptr && codec->category() == cat(232)) {
                        success_count.fetch_add(1);
                    }
                }
            });
        }

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(success_count.load() == 400);
    }

    SECTION("invalidation affects all threads") {
        std::atomic<bool> ready{false};
        std::atomic<bool> invalidated{false};
        std::atomic<int> post_invalidation_hits{0};

        std::thread t1([&]() {
            // Populate cache
            (void)cache.get(cat(232));
            ready.store(true);

            // Wait for invalidation
            while (!invalidated.load()) {
                std::this_thread::yield();
            }

            // Re-fetch after invalidation
            auto* codec = cache.get(cat(232));
            if (codec != nullptr) {
                post_invalidation_hits.fetch_add(1);
            }
        });

        // Wait for t1 to populate cache
        while (!ready.load()) {
            std::this_thread::yield();
        }

        // Invalidate from main thread
        cache.invalidateAll();
        invalidated.store(true);

        t1.join();

        // t1 should still get the codec after invalidation (just refetched)
        REQUIRE(post_invalidation_hits.load() == 1);
    }

    // Cleanup
    registry.unregisterCodec(cat(232));
}

// ============================================================================
// Concurrent Access Tests
// ============================================================================

TEST_CASE("CodecCache concurrent access", "[codec_cache][concurrent]") {
    auto& registry = CategoryRegistry::instance();

    // Register multiple test codecs
    for (int i = 0; i < 10; ++i) {
        auto mock = std::make_unique<CacheTestMockCodec>(cat(static_cast<uint8_t>(240 + i)));
        registry.registerCodec(std::move(mock));
    }

    CodecCache cache(registry);

    SECTION("concurrent reads from multiple threads") {
        std::atomic<int> total_hits{0};
        std::vector<std::thread> threads;

        for (int t = 0; t < 8; ++t) {
            threads.emplace_back([&cache, &total_hits, t]() {
                for (int i = 0; i < 1000; ++i) {
                    Category cat_to_get = cat(static_cast<uint8_t>(240 + (t + i) % 10));
                    auto* codec = cache.get(cat_to_get);
                    if (codec != nullptr) {
                        total_hits.fetch_add(1);
                    }
                }
            });
        }

        for (auto& thread : threads) {
            thread.join();
        }

        REQUIRE(total_hits.load() == 8000);
    }

    SECTION("concurrent reads with periodic invalidation") {
        std::atomic<bool> stop{false};
        std::atomic<int> read_count{0};
        std::atomic<int> invalidation_count{0};

        // Reader threads
        std::vector<std::thread> readers;
        for (int t = 0; t < 4; ++t) {
            readers.emplace_back([&cache, &stop, &read_count]() {
                while (!stop.load()) {
                    for (int i = 0; i < 10; ++i) {
                        auto* codec = cache.get(cat(static_cast<uint8_t>(240 + i)));
                        if (codec != nullptr) {
                            read_count.fetch_add(1);
                        }
                    }
                }
            });
        }

        // Invalidator thread
        std::thread invalidator([&cache, &stop, &invalidation_count]() {
            while (!stop.load()) {
                cache.invalidateAll();
                invalidation_count.fetch_add(1);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        });

        // Run for a short time
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        stop.store(true);

        for (auto& r : readers) {
            r.join();
        }
        invalidator.join();

        // Should have many successful reads despite invalidations
        REQUIRE(read_count.load() > 0);
        REQUIRE(invalidation_count.load() > 0);
    }

    // Cleanup
    for (int i = 0; i < 10; ++i) {
        registry.unregisterCodec(cat(static_cast<uint8_t>(240 + i)));
    }
}

// ============================================================================
// Edge Cases
// ============================================================================

TEST_CASE("CodecCache edge cases", "[codec_cache]") {
    auto& registry = CategoryRegistry::instance();

    SECTION("get all 256 categories") {
        CodecCache cache(registry);

        // Most should return nullptr (not registered)
        int null_count = 0;
        for (int i = 0; i < 256; ++i) {
            auto* codec = cache.get(cat(static_cast<uint8_t>(i)));
            if (codec == nullptr) {
                null_count++;
            }
        }

        // Should have many nulls (most categories not registered)
        REQUIRE(null_count > 200);
    }

    SECTION("repeated invalidations are safe") {
        auto mock = std::make_unique<CacheTestMockCodec>(cat(250));
        registry.registerCodec(std::move(mock));

        CodecCache cache(registry);

        for (int i = 0; i < 100; ++i) {
            cache.invalidateAll();
        }

        // Should still work after many invalidations
        auto* codec = cache.get(cat(250));
        REQUIRE(codec != nullptr);

        registry.unregisterCodec(cat(250));
    }
}
