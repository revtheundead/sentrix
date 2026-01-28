// SPDX-License-Identifier: MIT
// SENTRIX - Simple Receiver Example
//
// This example demonstrates:
// - Basic ASTERIX message reception using IMessageHandler
// - Category-specific handlers for per-category processing
// - Runtime category filtering (enable/disable)
// - Pull-based receiving with receiveFromCategory()
// - Multiple handler patterns

#include <sentrix/sentrix.hpp>
#include <csignal>
#include <iostream>
#include <iomanip>
#include <map>
#include <sstream>

using namespace sentrix;
using namespace sentrix::logging;

// Global flag for clean shutdown
std::atomic<bool> running{true};

void signalHandler(int) {
    running = false;
}

// ============================================================================
// Handler Patterns
// ============================================================================

// Pattern 1: Simple logging handler that receives ALL messages
class GlobalLoggingHandler : public IMessageHandler {
public:
    void onMessage(const codec::Message& message) override {
        auto cat = value(message.category());
        log().infof("Received CAT{:03d} message with {} items",
                    cat, message.items().size());

        // Log some common fields
        if (auto* di010 = message.getItem(di(10))) {
            if (auto sac = di010->get<uint64_t>("SAC")) {
                if (auto sic = di010->get<uint64_t>("SIC")) {
                    log().debugf("  Data Source: {}/{}", *sac, *sic);
                }
            }
        }

        if (auto* di140 = message.getItem(di(140))) {
            if (auto tod = di140->get<double>("ToD")) {
                log().debugf("  Time of Day: {:.3f}s", *tod);
            }
        }

        ++message_count_;
    }

    void onConnectionStateChange(net::ConnectionState old_state,
                                 net::ConnectionState new_state) override {
        log().infof("Connection state: {} -> {}",
                    net::connectionStateToString(old_state),
                    net::connectionStateToString(new_state));
    }

    void onError(const Error& error) override {
        if (error.isRecoverable()) {
            log().warnf("Recoverable error: {}", error.formatShort());
        } else {
            log().errorf("Error: {}", error.format());
        }
    }

    uint64_t messageCount() const { return message_count_; }

private:
    std::atomic<uint64_t> message_count_{0};
};

// Pattern 2: Category-specific statistics tracker
class CategoryStatsTracker {
public:
    void recordMessage(Category cat, [[maybe_unused]] const codec::Message& msg) {
        std::lock_guard lock(mutex_);
        stats_[cat].message_count++;
        stats_[cat].last_received = std::chrono::steady_clock::now();
    }

    void printStats() const {
        std::lock_guard lock(mutex_);
        log().info("=== Category Statistics ===");
        for (const auto& [cat, stat] : stats_) {
            auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - stat.last_received);
            log().infof("  CAT{:03d}: {} messages (last: {}s ago)",
                        value(cat), stat.message_count, elapsed.count());
        }
    }

private:
    struct Stats {
        uint64_t message_count = 0;
        std::chrono::steady_clock::time_point last_received;
    };

    mutable std::mutex mutex_;
    std::map<Category, Stats> stats_;
};

// ============================================================================
// Mode Selection
// ============================================================================

enum class ReceiverMode {
    GlobalHandler,      // Use single global handler
    CategoryHandlers,   // Use category-specific handlers
    PullBased,          // Use pull-based receiving
    Hybrid              // Combine push and pull modes
};

void printUsage(const char* program) {
    std::cout << "Usage: " << program << " [options] [host] [port]\n"
              << "\n"
              << "Options:\n"
              << "  --mode <mode>     Receiver mode: global|category|pull|hybrid (default: global)\n"
              << "  --categories <c>  Comma-separated categories to enable (e.g., 48,21,7)\n"
              << "  --help            Show this help\n"
              << "\n"
              << "Examples:\n"
              << "  " << program << " 127.0.0.1 8600\n"
              << "  " << program << " --mode category --categories 48,21 127.0.0.1 8600\n"
              << "  " << program << " --mode pull 192.168.1.100 5000\n";
}

std::vector<Category> parseCategories(const std::string& arg) {
    std::vector<Category> categories;
    std::stringstream ss(arg);
    std::string token;
    while (std::getline(ss, token, ',')) {
        try {
            int val = std::stoi(token);
            if (val >= 0 && val <= 255) {
                categories.push_back(cat(static_cast<uint8_t>(val)));
            }
        } catch (...) {
            // Skip invalid values
        }
    }
    return categories;
}

// ============================================================================
// Main
// ============================================================================

int main(int argc, char* argv[]) {
    // Parse arguments
    std::string host = "127.0.0.1";
    uint16_t port = 8600;
    ReceiverMode mode = ReceiverMode::GlobalHandler;
    std::vector<Category> enabled_categories;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "--mode" && i + 1 < argc) {
            std::string mode_str = argv[++i];
            if (mode_str == "global") mode = ReceiverMode::GlobalHandler;
            else if (mode_str == "category") mode = ReceiverMode::CategoryHandlers;
            else if (mode_str == "pull") mode = ReceiverMode::PullBased;
            else if (mode_str == "hybrid") mode = ReceiverMode::Hybrid;
            else {
                std::cerr << "Unknown mode: " << mode_str << "\n";
                return 1;
            }
        } else if (arg == "--categories" && i + 1 < argc) {
            enabled_categories = parseCategories(argv[++i]);
        } else if (arg[0] != '-') {
            // Positional arguments: host and port
            if (host == "127.0.0.1" && arg.find('.') != std::string::npos) {
                host = arg;
            } else {
                try {
                    port = static_cast<uint16_t>(std::stoi(arg));
                } catch (...) {
                    host = arg;  // Might be a hostname
                }
            }
        }
    }

    // Initialize library
    sentrix::initialize();
    log().setLevel(Level::Debug);

    log().info("ASTERIX Simple Receiver Example");
    log().infof("Connecting to {}:{}", host, port);

    // Set up signal handler for clean shutdown
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);

    // Configure transceiver
    TransceiverConfig config;
    config.host = host;
    config.port = port;
    config.auto_reconnect = true;
    config.reconnect_initial_delay = std::chrono::milliseconds{1000};
    config.reconnect_max_delay = std::chrono::milliseconds{30000};

    // Apply category filter if specified
    if (!enabled_categories.empty()) {
        config.enabled_categories = enabled_categories;
        log().info("Category filter enabled:");
        for (auto c : enabled_categories) {
            log().infof("  - CAT{:03d}", value(c));
        }
    }

    // Create transceiver
    Transceiver transceiver(config);

    // Set up handlers based on mode
    auto global_handler = std::make_shared<GlobalLoggingHandler>();
    CategoryStatsTracker stats_tracker;

    switch (mode) {
        case ReceiverMode::GlobalHandler:
            log().info("Mode: Global Handler (all messages to single handler)");
            transceiver.setHandler(global_handler);
            break;

        case ReceiverMode::CategoryHandlers:
            log().info("Mode: Category Handlers (per-category processing)");
            // Set up category-specific handlers
            transceiver.setCategoryHandler(cat(48), [&stats_tracker](codec::Message msg) {
                stats_tracker.recordMessage(msg.category(), msg);
                log().debugf("CAT048: Monoradar target report received");
            });

            transceiver.setCategoryHandler(cat(21), [&stats_tracker](codec::Message msg) {
                stats_tracker.recordMessage(msg.category(), msg);
                log().debugf("CAT021: ADS-B target report received");
            });

            transceiver.setCategoryHandler(cat(7), [&stats_tracker](codec::Message msg) {
                stats_tracker.recordMessage(msg.category(), msg);
                log().debugf("CAT007: System status received");
            });

            // Also set global handler for uncategorized messages
            transceiver.setHandler(global_handler);
            break;

        case ReceiverMode::PullBased:
            log().info("Mode: Pull-Based (manual queue polling)");
            // Set up category handlers to create queues
            transceiver.setCategoryHandler(cat(48), [](codec::Message) {});
            transceiver.setCategoryHandler(cat(21), [](codec::Message) {});
            break;

        case ReceiverMode::Hybrid:
            log().info("Mode: Hybrid (push handlers + pull queues)");
            // Global handler for logging
            transceiver.setHandler(global_handler);
            // Category handlers for specific processing + queue population
            transceiver.setCategoryHandler(cat(48), [&stats_tracker](codec::Message msg) {
                stats_tracker.recordMessage(msg.category(), msg);
            });
            transceiver.setCategoryHandler(cat(21), [&stats_tracker](codec::Message msg) {
                stats_tracker.recordMessage(msg.category(), msg);
            });
            break;
    }

    // Start transceiver
    auto result = transceiver.start();
    if (!result) {
        log().errorf("Failed to start transceiver: {}", result.error().format());
        return 1;
    }

    log().info("Transceiver started. Press Ctrl+C to stop.");

    // Main loop
    auto last_stats_time = std::chrono::steady_clock::now();
    constexpr auto stats_interval = std::chrono::seconds(10);

    while (running) {
        switch (mode) {
            case ReceiverMode::PullBased: {
                // Pull-based mode: manually poll category queues
                auto msg48 = transceiver.receiveFromCategory(cat(48), std::chrono::milliseconds(100));
                if (msg48) {
                    stats_tracker.recordMessage(msg48->category(), *msg48);
                    log().debugf("Pulled CAT048 message from queue");
                }

                auto msg21 = transceiver.receiveFromCategory(cat(21), std::chrono::milliseconds(100));
                if (msg21) {
                    stats_tracker.recordMessage(msg21->category(), *msg21);
                    log().debugf("Pulled CAT021 message from queue");
                }
                break;
            }

            case ReceiverMode::Hybrid: {
                // Hybrid mode: pull additional processing from queues
                std::unordered_set<Category> cats = {cat(48), cat(21)};
                auto batch = transceiver.receiveBatchFromCategories(cats, 10, std::chrono::milliseconds(100));
                for (const auto& msg : batch) {
                    log().debugf("Hybrid pull: processed CAT{:03d} from queue", value(msg.category()));
                }
                break;
            }

            default:
                // Push-based modes: just wait
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                break;
        }

        // Periodic status output
        auto now = std::chrono::steady_clock::now();
        if (now - last_stats_time >= stats_interval) {
            last_stats_time = now;

            if (transceiver.isConnected()) {
                auto& stats = transceiver.stats();
                log().infof("Status: {} msgs received, {} dropped, {} errors",
                            stats.messages_received.load(),
                            stats.messages_dropped.load(),
                            stats.decode_errors.load());

                if (mode == ReceiverMode::CategoryHandlers || mode == ReceiverMode::Hybrid) {
                    stats_tracker.printStats();
                }
            } else {
                log().warn("Not connected, waiting for reconnect...");
            }

            // Demonstrate runtime filtering: toggle a category every stats interval
            static bool cat7_enabled = true;
            if (cat7_enabled) {
                transceiver.disableCategory(cat(7));
                log().debug("Disabled CAT007 (demonstration of runtime filtering)");
            } else {
                transceiver.enableCategory(cat(7));
                log().debug("Enabled CAT007 (demonstration of runtime filtering)");
            }
            cat7_enabled = !cat7_enabled;
        }
    }

    // Shutdown
    log().info("Shutting down...");
    transceiver.stop();

    log().infof("Total messages received: {}", global_handler->messageCount());
    stats_tracker.printStats();
    log().info("Goodbye!");

    return 0;
}
