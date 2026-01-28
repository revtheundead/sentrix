// SPDX-License-Identifier: MIT
// SENTRIX - Atomic Statistics Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/core/atomic_stats.hpp>
#include <sentrix/core/types.hpp>
#include <thread>
#include <vector>
#include <atomic>

using namespace sentrix;

// ============================================================================
// AtomicCategoryStats Tests
// ============================================================================

TEST_CASE("AtomicCategoryStats basic operations", "[atomic_stats]") {
    SECTION("initial values are zero") {
        AtomicCategoryStats stats;

        REQUIRE(stats.get(cat(0)) == 0);
        REQUIRE(stats.get(cat(48)) == 0);
        REQUIRE(stats.get(cat(255)) == 0);
    }

    SECTION("single increment") {
        AtomicCategoryStats stats;

        stats.increment(cat(48));
        REQUIRE(stats.get(cat(48)) == 1);
        REQUIRE(stats.get(cat(0)) == 0);  // Other categories unchanged
    }

    SECTION("multiple increments same category") {
        AtomicCategoryStats stats;

        for (int i = 0; i < 100; ++i) {
            stats.increment(cat(21));
        }

        REQUIRE(stats.get(cat(21)) == 100);
    }

    SECTION("increments to different categories") {
        AtomicCategoryStats stats;

        stats.increment(cat(48));
        stats.increment(cat(48));
        stats.increment(cat(21));
        stats.increment(cat(7));
        stats.increment(cat(7));
        stats.increment(cat(7));

        REQUIRE(stats.get(cat(48)) == 2);
        REQUIRE(stats.get(cat(21)) == 1);
        REQUIRE(stats.get(cat(7)) == 3);
    }

    SECTION("reset clears all counters") {
        AtomicCategoryStats stats;

        stats.increment(cat(48));
        stats.increment(cat(21));
        stats.increment(cat(7));

        stats.reset();

        REQUIRE(stats.get(cat(48)) == 0);
        REQUIRE(stats.get(cat(21)) == 0);
        REQUIRE(stats.get(cat(7)) == 0);
    }
}

TEST_CASE("AtomicCategoryStats snapshot", "[atomic_stats]") {
    SECTION("empty stats produces empty snapshot") {
        AtomicCategoryStats stats;
        auto snapshot = stats.snapshot();
        REQUIRE(snapshot.empty());
    }

    SECTION("snapshot contains only non-zero categories") {
        AtomicCategoryStats stats;

        stats.increment(cat(48));
        stats.increment(cat(48));
        stats.increment(cat(21));

        auto snapshot = stats.snapshot();

        REQUIRE(snapshot.size() == 2);
        REQUIRE(snapshot[cat(48)] == 2);
        REQUIRE(snapshot[cat(21)] == 1);
        REQUIRE(snapshot.find(cat(7)) == snapshot.end());
    }

    SECTION("snapshot is a copy") {
        AtomicCategoryStats stats;

        stats.increment(cat(48));
        auto snapshot1 = stats.snapshot();

        stats.increment(cat(48));
        auto snapshot2 = stats.snapshot();

        REQUIRE(snapshot1[cat(48)] == 1);
        REQUIRE(snapshot2[cat(48)] == 2);
    }
}

TEST_CASE("AtomicCategoryStats concurrent access", "[atomic_stats][concurrent]") {
    SECTION("concurrent increments from multiple threads") {
        AtomicCategoryStats stats;
        constexpr int num_threads = 8;
        constexpr int increments_per_thread = 10000;

        std::vector<std::thread> threads;

        for (int t = 0; t < num_threads; ++t) {
            threads.emplace_back([&stats, t]() {
                Category cat_to_use = cat(static_cast<uint8_t>(t % 4));
                for (int i = 0; i < increments_per_thread; ++i) {
                    stats.increment(cat_to_use);
                }
            });
        }

        for (auto& thread : threads) {
            thread.join();
        }

        // Each of 4 categories should have 2 threads * 10000 increments
        uint64_t total = 0;
        for (int i = 0; i < 4; ++i) {
            total += stats.get(cat(static_cast<uint8_t>(i)));
        }

        REQUIRE(total == num_threads * increments_per_thread);
    }

    SECTION("concurrent increment and read") {
        AtomicCategoryStats stats;
        std::atomic<bool> running{true};
        std::atomic<uint64_t> read_count{0};

        // Writer thread
        std::thread writer([&]() {
            for (int i = 0; i < 100000; ++i) {
                stats.increment(cat(48));
            }
            running.store(false);
        });

        // Reader thread
        std::thread reader([&]() {
            while (running.load()) {
                uint64_t val = stats.get(cat(48));
                (void)val;  // Just read
                read_count.fetch_add(1);
            }
        });

        writer.join();
        reader.join();

        REQUIRE(stats.get(cat(48)) == 100000);
        REQUIRE(read_count.load() > 0);
    }
}

// ============================================================================
// AtomicTimestamp Tests
// ============================================================================

TEST_CASE("AtomicTimestamp basic operations", "[atomic_stats]") {
    SECTION("initial value") {
        AtomicTimestamp ts;
        auto initial = ts.get();
        // Initial time should be the epoch or very close to construction time
        REQUIRE(initial.time_since_epoch().count() >= 0);
    }

    SECTION("touch updates timestamp") {
        AtomicTimestamp ts;

        auto before = std::chrono::steady_clock::now();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        ts.touch();
        auto after = std::chrono::steady_clock::now();

        auto timestamp = ts.get();
        REQUIRE(timestamp >= before);
        REQUIRE(timestamp <= after);
    }

    SECTION("multiple touches update to latest") {
        AtomicTimestamp ts;

        ts.touch();
        auto first = ts.get();

        std::this_thread::sleep_for(std::chrono::milliseconds(10));

        ts.touch();
        auto second = ts.get();

        REQUIRE(second > first);
    }

    SECTION("reset sets to epoch") {
        AtomicTimestamp ts;

        ts.touch();
        ts.reset();

        auto after_reset = ts.get();
        REQUIRE(after_reset.time_since_epoch().count() == 0);
    }
}

TEST_CASE("AtomicTimestamp concurrent access", "[atomic_stats][concurrent]") {
    SECTION("concurrent touches from multiple threads") {
        AtomicTimestamp ts;
        constexpr int num_threads = 8;
        constexpr int touches_per_thread = 1000;

        std::vector<std::thread> threads;

        for (int t = 0; t < num_threads; ++t) {
            threads.emplace_back([&ts]() {
                for (int i = 0; i < touches_per_thread; ++i) {
                    ts.touch();
                    std::this_thread::yield();
                }
            });
        }

        for (auto& thread : threads) {
            thread.join();
        }

        // Timestamp should be recent
        auto now = std::chrono::steady_clock::now();
        auto timestamp = ts.get();
        auto diff = std::chrono::duration_cast<std::chrono::milliseconds>(now - timestamp);
        REQUIRE(diff.count() < 1000);  // Less than 1 second old
    }
}
