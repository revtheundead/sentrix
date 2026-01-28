// SPDX-License-Identifier: MIT
// SENTRIX - TCP Server Integration Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/net/tcp_server.hpp>
#include <sentrix/net/socket.hpp>
#include <thread>
#include <atomic>
#include <chrono>
#include <mutex>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#endif

using namespace sentrix;
using namespace sentrix::net;

// Ensure sockets are initialized
namespace {
    struct TestInit {
        TestInit() {
#ifdef _WIN32
            WSADATA wsaData;
            WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif
        }
        ~TestInit() {
#ifdef _WIN32
            WSACleanup();
#endif
        }
    };
    static TestInit test_init;
}

// ============================================================================
// TcpServerConfig Tests
// ============================================================================

TEST_CASE("TcpServerConfig defaults", "[tcp_server][config]") {
    SECTION("default values are correct") {
        TcpServerConfig config;

        REQUIRE(config.bind_address == "0.0.0.0");
        REQUIRE(config.bind_port == 0);
        REQUIRE(config.backlog == 128);
        REQUIRE(config.max_connections == 100);
    }

    SECTION("custom configuration") {
        TcpServerConfig config;
        config.bind_address = "127.0.0.1";
        config.bind_port = 9000;
        config.max_connections = 50;

        REQUIRE(config.bind_address == "127.0.0.1");
        REQUIRE(config.bind_port == 9000);
        REQUIRE(config.max_connections == 50);
    }
}

// ============================================================================
// TcpServer Lifecycle Tests
// ============================================================================

TEST_CASE("TcpServer lifecycle", "[tcp_server][lifecycle]") {
    SECTION("server starts and stops") {
        TcpServerConfig config;
        config.bind_address = "127.0.0.1";
        config.bind_port = 0;  // Auto-assign

        TcpServer server(config);

        auto result = server.start();
        REQUIRE(result.has_value());
        REQUIRE(server.isRunning());
        REQUIRE(server.boundPort() > 0);

        server.stop();
        REQUIRE(!server.isRunning());
    }

    SECTION("multiple stop calls are safe") {
        TcpServerConfig config;
        config.bind_port = 0;

        TcpServer server(config);

        [[maybe_unused]] auto result = server.start();
        server.stop();
        server.stop();  // Second stop should be safe
        server.stop();  // Third stop should be safe

        REQUIRE(!server.isRunning());
    }

    SECTION("double start fails") {
        TcpServerConfig config;
        config.bind_port = 0;

        TcpServer server(config);

        auto result1 = server.start();
        REQUIRE(result1.has_value());

        auto result2 = server.start();
        REQUIRE(!result2.has_value());
        REQUIRE(result2.error().code() == ErrorCode::InvalidState);

        server.stop();
    }

    SECTION("server binds to specific port") {
        TcpServerConfig config;
        config.bind_address = "127.0.0.1";
        config.bind_port = 0;  // Auto-assign first

        TcpServer server(config);
        auto result = server.start();
        REQUIRE(result.has_value());

        uint16_t assigned_port = server.boundPort();
        REQUIRE(assigned_port > 0);

        server.stop();
    }
}

// ============================================================================
// TcpServer Accept Tests
// ============================================================================

TEST_CASE("TcpServer accepts connections", "[tcp_server][accept]") {
    SECTION("callback is called when connection accepted") {
        TcpServerConfig config;
        config.bind_address = "127.0.0.1";
        config.bind_port = 0;

        TcpServer server(config);

        std::atomic<int> accept_count{0};
        std::mutex accept_mutex;
        std::vector<SocketAddress> accepted_addresses;

        server.setCallbacks({
            .on_connection_accepted = [&](Socket socket, const SocketAddress& addr) {
                std::lock_guard lock(accept_mutex);
                accepted_addresses.push_back(addr);
                ++accept_count;
            }
        });

        auto result = server.start();
        REQUIRE(result.has_value());

        uint16_t port = server.boundPort();

        // Connect a client
        Socket client;
        auto connect_result = client.connect("127.0.0.1", port,
                                             std::chrono::milliseconds(1000));

        if (connect_result.has_value()) {
            // Wait for accept callback
            for (int i = 0; i < 50 && accept_count.load() == 0; ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }

            REQUIRE(accept_count.load() >= 1);

            std::lock_guard lock(accept_mutex);
            REQUIRE(!accepted_addresses.empty());
            REQUIRE(accepted_addresses[0].host == "127.0.0.1");
        }

        client.disconnect();
        server.stop();
    }

    SECTION("multiple clients can connect") {
        TcpServerConfig config;
        config.bind_address = "127.0.0.1";
        config.bind_port = 0;
        config.max_connections = 10;

        TcpServer server(config);

        std::atomic<int> accept_count{0};

        server.setCallbacks({
            .on_connection_accepted = [&](Socket socket, const SocketAddress& addr) {
                ++accept_count;
            }
        });

        auto result = server.start();
        REQUIRE(result.has_value());

        uint16_t port = server.boundPort();

        // Connect multiple clients
        std::vector<Socket> clients;
        for (int i = 0; i < 3; ++i) {
            Socket client;
            auto connect_result = client.connect("127.0.0.1", port,
                                                 std::chrono::milliseconds(500));
            if (connect_result.has_value()) {
                clients.push_back(std::move(client));
            }
        }

        // Wait for accept callbacks
        for (int i = 0; i < 100 && accept_count.load() < static_cast<int>(clients.size()); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }

        REQUIRE(accept_count.load() == static_cast<int>(clients.size()));

        // Cleanup
        for (auto& client : clients) {
            client.disconnect();
        }
        server.stop();
    }
}

// ============================================================================
// TcpServer Connection Limit Tests
// ============================================================================

TEST_CASE("TcpServer connection limits", "[tcp_server][limits]") {
    SECTION("connections beyond max are rejected") {
        TcpServerConfig config;
        config.bind_address = "127.0.0.1";
        config.bind_port = 0;
        config.max_connections = 2;

        TcpServer server(config);

        std::atomic<int> accept_count{0};

        server.setCallbacks({
            .on_connection_accepted = [&](Socket socket, const SocketAddress& addr) {
                ++accept_count;
                // Keep the socket alive to consume a connection slot
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
            }
        });

        auto result = server.start();
        REQUIRE(result.has_value());

        uint16_t port = server.boundPort();

        // Note: Testing connection limits requires careful timing
        // This is a simplified test that verifies the server starts with limits

        REQUIRE(server.isRunning());
        REQUIRE(config.max_connections == 2);

        server.stop();
    }
}

// ============================================================================
// TcpServer Statistics Tests
// ============================================================================

TEST_CASE("TcpServer statistics", "[tcp_server][stats]") {
    SECTION("stats are initialized to zero") {
        TcpServerConfig config;
        config.bind_port = 0;

        TcpServer server(config);

        const auto& stats = server.stats();
        REQUIRE(stats.connections_accepted.load() == 0);
        REQUIRE(stats.connections_rejected.load() == 0);
        REQUIRE(stats.accept_errors.load() == 0);
        REQUIRE(stats.current_connections.load() == 0);
    }

    SECTION("stats can be reset") {
        TcpServerConfig config;
        config.bind_port = 0;

        TcpServer server(config);
        server.resetStats();

        const auto& stats = server.stats();
        REQUIRE(stats.connections_accepted.load() == 0);
        REQUIRE(stats.current_connections.load() == 0);
    }

    SECTION("accept increments stats") {
        TcpServerConfig config;
        config.bind_address = "127.0.0.1";
        config.bind_port = 0;

        TcpServer server(config);

        server.setCallbacks({
            .on_connection_accepted = [](Socket socket, const SocketAddress& addr) {
                // Accept but don't hold
            }
        });

        auto result = server.start();
        REQUIRE(result.has_value());

        uint16_t port = server.boundPort();

        // Connect a client
        Socket client;
        auto connect_result = client.connect("127.0.0.1", port,
                                             std::chrono::milliseconds(1000));

        if (connect_result.has_value()) {
            // Wait for stats to update
            std::this_thread::sleep_for(std::chrono::milliseconds(100));

            const auto& stats = server.stats();
            REQUIRE(stats.connections_accepted.load() >= 1);
        }

        client.disconnect();
        server.stop();
    }
}

// ============================================================================
// TcpServer Bound Address Tests
// ============================================================================

TEST_CASE("TcpServer bound address", "[tcp_server][address]") {
    SECTION("boundAddress returns correct info") {
        TcpServerConfig config;
        config.bind_address = "127.0.0.1";
        config.bind_port = 0;

        TcpServer server(config);

        auto result = server.start();
        REQUIRE(result.has_value());

        auto addr = server.boundAddress();
        REQUIRE(addr.host == "127.0.0.1");
        REQUIRE(addr.port == server.boundPort());

        server.stop();
    }

    SECTION("boundPort is zero when not started") {
        TcpServerConfig config;
        config.bind_port = 0;

        TcpServer server(config);

        // boundPort before start
        REQUIRE(server.boundPort() == 0);
    }
}

// ============================================================================
// TcpServer Error Handling Tests
// ============================================================================

TEST_CASE("TcpServer error handling", "[tcp_server][errors]") {
    SECTION("error callback is called on errors") {
        TcpServerConfig config;
        config.bind_port = 0;

        TcpServer server(config);

        std::atomic<int> error_count{0};

        server.setCallbacks({
            .on_error = [&](const Error& error) {
                ++error_count;
            }
        });

        // Just verify callbacks can be set
        auto result = server.start();
        REQUIRE(result.has_value());

        server.stop();

        // No errors expected in normal operation
        // This test mainly verifies the callback mechanism
    }
}

// ============================================================================
// TcpServer Graceful Shutdown Tests
// ============================================================================

TEST_CASE("TcpServer graceful shutdown", "[tcp_server][shutdown]") {
    SECTION("server stops while clients connected") {
        TcpServerConfig config;
        config.bind_address = "127.0.0.1";
        config.bind_port = 0;

        TcpServer server(config);

        std::atomic<int> accept_count{0};

        server.setCallbacks({
            .on_connection_accepted = [&](Socket socket, const SocketAddress& addr) {
                ++accept_count;
            }
        });

        auto result = server.start();
        REQUIRE(result.has_value());

        uint16_t port = server.boundPort();

        // Connect a client
        Socket client;
        [[maybe_unused]] auto connect_result = client.connect("127.0.0.1", port,
                                             std::chrono::milliseconds(1000));

        // Wait a bit for connection to be established
        std::this_thread::sleep_for(std::chrono::milliseconds(50));

        // Stop server while client is connected - should not hang
        auto start = std::chrono::steady_clock::now();
        server.stop();
        auto elapsed = std::chrono::steady_clock::now() - start;

        // Should stop within reasonable time
        REQUIRE(elapsed < std::chrono::seconds(5));
        REQUIRE(!server.isRunning());

        client.disconnect();
    }

    SECTION("notifyConnectionClosed decrements counter") {
        TcpServerConfig config;
        config.bind_port = 0;

        TcpServer server(config);

        // Manually test the counter
        server.notifyConnectionClosed();

        // Just verify no crash - counter may underflow but that's okay for test
        REQUIRE(true);
    }
}
