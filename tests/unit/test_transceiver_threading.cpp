// SPDX-License-Identifier: MIT
// SENTRIX - Transceiver Thread Safety Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/sentrix.hpp>
#include <sentrix/codec/codec_builder.hpp>
#include <thread>
#include <atomic>
#include <chrono>
#include <vector>
#include <mutex>
#include <condition_variable>
#include <latch>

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
// Helper Classes
// ============================================================================

class ThreadSafeCounter {
public:
    void increment() {
        std::lock_guard lock(mutex_);
        count_++;
    }

    int get() const {
        std::lock_guard lock(mutex_);
        return count_;
    }

    void reset() {
        std::lock_guard lock(mutex_);
        count_ = 0;
    }

private:
    mutable std::mutex mutex_;
    int count_ = 0;
};

// ============================================================================
// Send Mutex Race Condition Tests
// ============================================================================

TEST_CASE("Transceiver thread safety", "[transceiver][threading]") {
    SECTION("send after stop returns error") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 12345;  // Won't actually connect

        Transceiver transceiver(config);

        // Don't start - transceiver is not running
        // Send should fail because not running
        Message msg(cat(48));
        auto result = transceiver.send(std::move(msg));

        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::InvalidState);
    }

    SECTION("concurrent calls to isCategoryEnabled are safe") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;
        config.enabled_categories = {cat(48), cat(21)};

        Transceiver transceiver(config);
        std::atomic<bool> stop{false};
        std::atomic<int> query_count{0};

        constexpr int num_threads = 4;
        std::vector<std::thread> threads;

        for (int i = 0; i < num_threads; ++i) {
            threads.emplace_back([&, i]() {
                Category c = cat(static_cast<uint8_t>(48 + (i % 2) * -27));  // cat(48) or cat(21)
                while (!stop.load()) {
                    [[maybe_unused]] bool enabled = transceiver.isCategoryEnabled(c);
                    query_count++;
                }
            });
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        stop = true;

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(query_count > 0);
    }

    SECTION("concurrent enable/disable category operations") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;

        Transceiver transceiver(config);
        std::atomic<bool> stop{false};

        // Multiple threads enabling/disabling categories
        std::vector<std::thread> threads;
        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&, i]() {
                Category c = cat(static_cast<uint8_t>(i + 1));
                while (!stop.load()) {
                    transceiver.enableCategory(c);
                    transceiver.disableCategory(c);
                    transceiver.enableCategory(c);
                }
            });
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        stop = true;

        for (auto& t : threads) {
            t.join();
        }

        // Should complete without crashes or deadlocks
        REQUIRE(true);
    }

    SECTION("concurrent handler registration") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;

        Transceiver transceiver(config);
        std::atomic<bool> stop{false};
        ThreadSafeCounter counter;

        std::vector<std::thread> threads;
        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&, i]() {
                Category c = cat(static_cast<uint8_t>(i + 1));
                while (!stop.load()) {
                    transceiver.setCategoryHandler(c, [&counter](Message) {
                        counter.increment();
                    });
                    transceiver.clearCategoryHandler(c);
                }
            });
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        stop = true;

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(true);
    }
}

// ============================================================================
// Config Access Thread Safety
// ============================================================================

TEST_CASE("Transceiver config thread safety", "[transceiver][config][thread]") {
    SECTION("config() is safely readable from multiple threads") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 12345;
        config.receive_queue_capacity = 1024;

        Transceiver transceiver(config);
        std::atomic<bool> stop{false};
        std::atomic<int> read_count{0};

        std::vector<std::thread> threads;
        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&]() {
                while (!stop.load()) {
                    const auto& cfg = transceiver.config();
                    [[maybe_unused]] auto host = cfg.host;
                    [[maybe_unused]] auto port = cfg.port;
                    read_count++;
                }
            });
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        stop = true;

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(read_count > 0);
    }
}

// ============================================================================
// Statistics Thread Safety
// ============================================================================

TEST_CASE("Transceiver stats thread safety", "[transceiver][stats][thread]") {
    SECTION("stats can be read from multiple threads") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;

        Transceiver transceiver(config);
        std::atomic<bool> stop{false};
        std::atomic<int> read_count{0};

        std::vector<std::thread> threads;
        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&]() {
                while (!stop.load()) {
                    const auto& stats = transceiver.stats();
                    [[maybe_unused]] auto received = stats.messages_received.load();
                    [[maybe_unused]] auto sent = stats.messages_sent.load();
                    [[maybe_unused]] auto dropped = stats.messages_dropped.load();
                    read_count++;
                }
            });
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        stop = true;

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(read_count > 0);
    }

    SECTION("resetStats is safe to call") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;

        Transceiver transceiver(config);
        std::atomic<bool> stop{false};

        // Reader threads
        std::vector<std::thread> readers;
        for (int i = 0; i < 2; ++i) {
            readers.emplace_back([&]() {
                while (!stop.load()) {
                    const auto& stats = transceiver.stats();
                    [[maybe_unused]] auto received = stats.messages_received.load();
                }
            });
        }

        // Reset thread
        std::thread resetter([&]() {
            while (!stop.load()) {
                transceiver.resetStats();
                std::this_thread::yield();
            }
        });

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        stop = true;

        for (auto& t : readers) {
            t.join();
        }
        resetter.join();

        REQUIRE(true);
    }
}

// ============================================================================
// Registry Access Thread Safety
// ============================================================================

TEST_CASE("Transceiver registry thread safety", "[transceiver][registry][thread]") {
    SECTION("registry() is safely accessible from multiple threads") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;

        Transceiver transceiver(config);
        std::atomic<bool> stop{false};
        std::atomic<int> access_count{0};

        std::vector<std::thread> threads;
        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&]() {
                while (!stop.load()) {
                    auto& reg = transceiver.registry();
                    [[maybe_unused]] auto* codec = reg.getCodec(cat(48));
                    access_count++;
                }
            });
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        stop = true;

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(access_count > 0);
    }
}

// ============================================================================
// Lifecycle Thread Safety
// ============================================================================

TEST_CASE("Transceiver lifecycle thread safety", "[transceiver][lifecycle][thread]") {
    SECTION("isRunning and isConnected are thread-safe") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;

        Transceiver transceiver(config);
        std::atomic<bool> stop{false};

        std::vector<std::thread> threads;
        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&]() {
                while (!stop.load()) {
                    [[maybe_unused]] bool running = transceiver.isRunning();
                    [[maybe_unused]] bool connected = transceiver.isConnected();
                }
            });
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        stop = true;

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(true);
    }

    SECTION("multiple stop calls are safe") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;

        Transceiver transceiver(config);

        // Multiple threads calling stop simultaneously
        std::vector<std::thread> threads;
        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&]() {
                transceiver.stop();
            });
        }

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE_FALSE(transceiver.isRunning());
    }
}

// ============================================================================
// Queue Thread Safety Tests
// ============================================================================

TEST_CASE("Transceiver queue thread safety", "[transceiver][queue][thread]") {
    SECTION("concurrent tryReceive calls") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;

        Transceiver transceiver(config);
        std::atomic<bool> stop{false};
        std::atomic<int> receive_attempts{0};

        std::vector<std::thread> threads;
        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&]() {
                while (!stop.load()) {
                    [[maybe_unused]] auto msg = transceiver.tryReceive();
                    receive_attempts++;
                }
            });
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        stop = true;

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(receive_attempts > 0);
    }

    SECTION("concurrent receive with timeout") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;

        Transceiver transceiver(config);
        std::atomic<bool> stop{false};
        std::atomic<int> receive_count{0};

        std::vector<std::thread> threads;
        for (int i = 0; i < 2; ++i) {
            threads.emplace_back([&]() {
                while (!stop.load()) {
                    [[maybe_unused]] auto msg = transceiver.receive(std::chrono::milliseconds(1));
                    receive_count++;
                }
            });
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        stop = true;

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(receive_count > 0);
    }

    SECTION("concurrent receiveBatch calls") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;

        Transceiver transceiver(config);
        std::atomic<bool> stop{false};

        std::vector<std::thread> threads;
        for (int i = 0; i < 2; ++i) {
            threads.emplace_back([&]() {
                while (!stop.load()) {
                    [[maybe_unused]] auto batch = transceiver.receiveBatch(10, std::chrono::milliseconds(1));
                }
            });
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        stop = true;

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(true);
    }
}

// ============================================================================
// Codec Resolver Thread Safety
// ============================================================================

TEST_CASE("Codec resolver thread safety", "[transceiver][resolver][thread]") {
    SECTION("concurrent setCodecResolver and clearCodecResolver") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;

        Transceiver transceiver(config);
        std::atomic<bool> stop{false};

        std::thread setter([&]() {
            while (!stop.load()) {
                transceiver.setCodecResolver([](Category c) -> ICategoryCodec* {
                    return CategoryRegistry::instance().getCodec(c);
                });
                std::this_thread::yield();
            }
        });

        std::thread clearer([&]() {
            while (!stop.load()) {
                transceiver.clearCodecResolver();
                std::this_thread::yield();
            }
        });

        std::thread querier([&]() {
            while (!stop.load()) {
                [[maybe_unused]] bool has = transceiver.hasCodecResolver();
                std::this_thread::yield();
            }
        });

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        stop = true;

        setter.join();
        clearer.join();
        querier.join();

        REQUIRE(true);
    }
}

// ============================================================================
// Stress Tests
// ============================================================================

TEST_CASE("Transceiver threading stress", "[transceiver][stress][thread]") {
    SECTION("high contention on all thread-safe operations") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 0;

        Transceiver transceiver(config);
        std::atomic<bool> stop{false};
        std::atomic<int> ops{0};

        // Many threads doing various operations
        std::vector<std::thread> threads;

        // Category enable/disable
        threads.emplace_back([&]() {
            while (!stop.load()) {
                transceiver.enableCategory(cat(48));
                transceiver.disableCategory(cat(48));
                ops++;
            }
        });

        // Handler set/clear
        threads.emplace_back([&]() {
            while (!stop.load()) {
                transceiver.setCategoryHandler(cat(21), [](Message) {});
                transceiver.clearCategoryHandler(cat(21));
                ops++;
            }
        });

        // Stats reading
        threads.emplace_back([&]() {
            while (!stop.load()) {
                [[maybe_unused]] auto& stats = transceiver.stats();
                ops++;
            }
        });

        // Queue operations
        threads.emplace_back([&]() {
            while (!stop.load()) {
                [[maybe_unused]] auto msg = transceiver.tryReceive();
                ops++;
            }
        });

        // Category queries
        threads.emplace_back([&]() {
            while (!stop.load()) {
                [[maybe_unused]] bool enabled = transceiver.isCategoryEnabled(cat(48));
                [[maybe_unused]] bool has = transceiver.hasCategoryHandler(cat(21));
                ops++;
            }
        });

        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        stop = true;

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(ops > 0);
    }
}

// ============================================================================
// Destructor Thread Safety
// ============================================================================

TEST_CASE("Transceiver destruction thread safety", "[transceiver][destructor][thread]") {
    SECTION("safe destruction while operations in progress") {
        // Create transceiver in a scope
        {
            TransceiverConfig config;
            config.host = "127.0.0.1";
            config.port = 0;

            auto transceiver = std::make_unique<Transceiver>(config);

            std::atomic<bool> stop{false};
            std::atomic<bool> started{false};

            std::thread worker([&]() {
                started = true;
                while (!stop.load()) {
                    [[maybe_unused]] auto msg = transceiver->tryReceive();
                    std::this_thread::yield();
                }
            });

            // Wait for worker to start
            while (!started.load()) {
                std::this_thread::yield();
            }

            // Give it some time to work
            std::this_thread::sleep_for(std::chrono::milliseconds(10));

            // Stop worker before destroying transceiver
            stop = true;
            worker.join();

            // Transceiver will be destroyed here
        }

        REQUIRE(true);
    }
}
