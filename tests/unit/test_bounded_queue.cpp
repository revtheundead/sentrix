// SPDX-License-Identifier: MIT
// SENTRIX - BoundedQueue Unit Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/queue/bounded_queue.hpp>
#include <thread>
#include <vector>

using namespace sentrix::queue;

TEST_CASE("BoundedQueue basic operations", "[queue]") {
    BoundedQueue<int> queue(10);

    SECTION("push and pop") {
        REQUIRE(queue.push(42));
        auto val = queue.pop();
        REQUIRE(val.has_value());
        REQUIRE(*val == 42);
    }

    SECTION("tryPush and tryPop") {
        REQUIRE(queue.tryPush(1));
        REQUIRE(queue.tryPush(2));
        REQUIRE(queue.tryPush(3));

        REQUIRE(queue.tryPop() == 1);
        REQUIRE(queue.tryPop() == 2);
        REQUIRE(queue.tryPop() == 3);
        REQUIRE_FALSE(queue.tryPop().has_value());
    }

    SECTION("empty queue tryPop") {
        REQUIRE_FALSE(queue.tryPop().has_value());
    }

    SECTION("size and empty") {
        REQUIRE(queue.empty());
        REQUIRE(queue.size() == 0);

        queue.push(1);
        REQUIRE_FALSE(queue.empty());
        REQUIRE(queue.size() == 1);

        queue.push(2);
        REQUIRE(queue.size() == 2);

        queue.pop();
        REQUIRE(queue.size() == 1);
    }
}

TEST_CASE("BoundedQueue capacity and drop policy", "[queue]") {
    SECTION("DropOldest policy") {
        BoundedQueue<int> queue(3, DropPolicy::DropOldest);

        queue.push(1);
        queue.push(2);
        queue.push(3);
        REQUIRE(queue.full());

        // Push when full - should drop oldest (1)
        queue.push(4);
        REQUIRE(queue.size() == 3);

        REQUIRE(queue.pop() == 2);  // 1 was dropped
        REQUIRE(queue.pop() == 3);
        REQUIRE(queue.pop() == 4);
    }

    SECTION("DropNewest policy") {
        BoundedQueue<int> queue(3, DropPolicy::DropNewest);

        queue.push(1);
        queue.push(2);
        queue.push(3);

        // Push when full - should reject new item
        REQUIRE_FALSE(queue.tryPush(4));
        REQUIRE(queue.size() == 3);

        REQUIRE(queue.pop() == 1);
        REQUIRE(queue.pop() == 2);
        REQUIRE(queue.pop() == 3);
    }
}

TEST_CASE("BoundedQueue batch operations", "[queue]") {
    BoundedQueue<int> queue(10);

    for (int i = 1; i <= 5; ++i) {
        queue.push(i);
    }

    SECTION("popBatch partial") {
        auto batch = queue.popBatch(3);
        REQUIRE(batch.size() == 3);
        REQUIRE(batch[0] == 1);
        REQUIRE(batch[1] == 2);
        REQUIRE(batch[2] == 3);
        REQUIRE(queue.size() == 2);
    }

    SECTION("popBatch all") {
        auto batch = queue.popBatch(10);
        REQUIRE(batch.size() == 5);
        REQUIRE(queue.empty());
    }
}

TEST_CASE("BoundedQueue close behavior", "[queue]") {
    BoundedQueue<int> queue(10);

    queue.push(1);
    queue.push(2);

    SECTION("close prevents new pushes") {
        queue.close();
        REQUIRE(queue.isClosed());
        REQUIRE_FALSE(queue.push(3));
    }

    SECTION("close allows draining") {
        queue.close();
        REQUIRE(queue.pop() == 1);
        REQUIRE(queue.pop() == 2);
        REQUIRE_FALSE(queue.pop().has_value());  // Empty and closed
    }
}

TEST_CASE("BoundedQueue statistics", "[queue]") {
    BoundedQueue<int> queue(3, DropPolicy::DropOldest);

    queue.push(1);
    queue.push(2);
    queue.push(3);
    queue.push(4);  // Drops 1

    queue.pop();
    queue.pop();

    const auto& stats = queue.stats();
    REQUIRE(stats.enqueued.load() == 4);
    REQUIRE(stats.dequeued.load() == 2);
    REQUIRE(stats.dropped.load() == 1);
    REQUIRE(stats.peak_size.load() == 3);
}

TEST_CASE("BoundedQueue thread safety", "[queue][threading]") {
    // Use Block policy so no items are dropped
    BoundedQueue<int> queue(1000, DropPolicy::Block);
    const int num_items = 10000;
    std::atomic<int> sum{0};

    SECTION("concurrent producers and consumers") {
        std::thread producer([&]() {
            for (int i = 0; i < num_items; ++i) {
                queue.push(i);
            }
        });

        std::thread consumer([&]() {
            int local_sum = 0;
            int received = 0;
            while (received < num_items) {
                if (auto val = queue.popFor(std::chrono::milliseconds(100))) {
                    local_sum += *val;
                    ++received;
                }
            }
            sum = local_sum;
        });

        producer.join();
        consumer.join();

        // Sum of 0 to 9999 = 49995000
        REQUIRE(sum == (num_items - 1) * num_items / 2);
    }

    SECTION("multiple producers") {
        const int num_producers = 4;
        std::vector<std::thread> producers;

        for (int p = 0; p < num_producers; ++p) {
            producers.emplace_back([&, p]() {
                for (int i = 0; i < 100; ++i) {
                    queue.push(p * 100 + i);
                }
            });
        }

        for (auto& t : producers) {
            t.join();
        }

        REQUIRE(queue.size() == 400);
    }
}

TEST_CASE("BoundedQueue timeout operations", "[queue]") {
    BoundedQueue<int> queue(10);

    SECTION("popFor timeout on empty") {
        auto start = std::chrono::steady_clock::now();
        auto result = queue.popFor(std::chrono::milliseconds(50));
        auto elapsed = std::chrono::steady_clock::now() - start;

        REQUIRE_FALSE(result.has_value());
        REQUIRE(elapsed >= std::chrono::milliseconds(50));
    }

    SECTION("popFor success before timeout") {
        // Start a thread that will push after a short delay
        std::thread pusher([&]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            queue.push(42);
        });

        auto result = queue.popFor(std::chrono::milliseconds(100));
        pusher.join();

        REQUIRE(result.has_value());
        REQUIRE(*result == 42);
    }
}

// ============================================================================
// Edge Case Tests for Close Semantics
// ============================================================================

TEST_CASE("BoundedQueue close semantics edge cases", "[queue][edge_cases]") {
    SECTION("close unblocks waiting pop") {
        BoundedQueue<int> queue(10);
        std::atomic<bool> unblocked{false};

        std::thread waiter([&]() {
            auto result = queue.pop();  // Will block
            unblocked = true;
            REQUIRE_FALSE(result.has_value());  // Should return nullopt when closed
        });

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        REQUIRE_FALSE(unblocked.load());  // Should still be blocked

        queue.close();

        waiter.join();
        REQUIRE(unblocked.load());  // Should have unblocked
    }

    SECTION("close unblocks waiting push (Block policy)") {
        BoundedQueue<int> queue(1, DropPolicy::Block);
        queue.push(1);  // Fill the queue
        std::atomic<bool> unblocked{false};

        std::thread pusher([&]() {
            auto result = queue.push(2);  // Will block
            unblocked = true;
            REQUIRE_FALSE(result);  // Should return false when closed
        });

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        REQUIRE_FALSE(unblocked.load());

        queue.close();

        pusher.join();
        REQUIRE(unblocked.load());
    }

    SECTION("popBatch on closed empty queue returns empty") {
        BoundedQueue<int> queue(10);
        queue.close();

        auto batch = queue.popBatch(5);
        REQUIRE(batch.empty());
    }

    SECTION("popBatchFor on closed empty queue returns immediately") {
        BoundedQueue<int> queue(10);
        queue.close();

        auto start = std::chrono::steady_clock::now();
        auto batch = queue.popBatchFor(5, std::chrono::milliseconds(1000));
        auto elapsed = std::chrono::steady_clock::now() - start;

        REQUIRE(batch.empty());
        REQUIRE(elapsed < std::chrono::milliseconds(100));  // Should return quickly
    }

    SECTION("close then drain works correctly") {
        BoundedQueue<int> queue(10);
        for (int i = 1; i <= 5; ++i) {
            queue.push(i);
        }

        queue.close();

        // Should still be able to drain existing items
        std::vector<int> drained;
        while (auto val = queue.tryPop()) {
            drained.push_back(*val);
        }

        REQUIRE(drained.size() == 5);
        REQUIRE(drained[0] == 1);
        REQUIRE(drained[4] == 5);
    }

    SECTION("multiple close calls are safe") {
        BoundedQueue<int> queue(10);
        queue.push(1);

        queue.close();
        queue.close();  // Second close should be safe
        queue.close();  // Third close should be safe

        REQUIRE(queue.isClosed());
        REQUIRE(queue.pop() == 1);
    }
}

TEST_CASE("BoundedQueue multi-consumer edge cases", "[queue][threading][edge_cases]") {
    SECTION("multiple consumers waiting are all woken on close") {
        BoundedQueue<int> queue(10);
        std::atomic<int> woken_count{0};
        const int num_consumers = 4;

        std::vector<std::thread> consumers;
        for (int i = 0; i < num_consumers; ++i) {
            consumers.emplace_back([&]() {
                auto result = queue.pop();  // Will block
                woken_count.fetch_add(1);
            });
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        REQUIRE(woken_count.load() == 0);  // All should be blocked

        queue.close();

        for (auto& t : consumers) {
            t.join();
        }

        REQUIRE(woken_count.load() == num_consumers);
    }

    SECTION("items distributed among multiple consumers") {
        BoundedQueue<int> queue(100, DropPolicy::Block);
        std::atomic<int> total_received{0};
        const int num_items = 100;
        const int num_consumers = 4;

        // Push items first
        for (int i = 0; i < num_items; ++i) {
            queue.push(i);
        }
        queue.close();

        std::vector<std::thread> consumers;
        for (int i = 0; i < num_consumers; ++i) {
            consumers.emplace_back([&]() {
                while (auto val = queue.tryPop()) {
                    total_received.fetch_add(1);
                }
            });
        }

        for (auto& t : consumers) {
            t.join();
        }

        REQUIRE(total_received.load() == num_items);
    }
}
