// SPDX-License-Identifier: MIT
// SENTRIX - TCP Server for Accepting Incoming Connections

#pragma once

#include <sentrix/core/error.hpp>
#include <sentrix/net/socket.hpp>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace sentrix::net {

// ============================================================================
// TCP Server Configuration
// ============================================================================

struct TcpServerConfig {
    // Bind address (default: all interfaces)
    std::string bind_address = "0.0.0.0";

    // Port to listen on (0 = auto-assign)
    uint16_t bind_port = 0;

    // Listen backlog
    int backlog = 128;

    // Maximum number of concurrent connections
    size_t max_connections = 100;

    // Socket options for accepted connections
    SocketOptions socket_options;
};

// ============================================================================
// TCP Server Statistics
// ============================================================================

struct TcpServerStats {
    std::atomic<uint64_t> connections_accepted{0};
    std::atomic<uint64_t> connections_rejected{0};  // Due to max limit
    std::atomic<uint64_t> accept_errors{0};
    std::atomic<uint64_t> current_connections{0};

    void reset() {
        connections_accepted.store(0, std::memory_order_relaxed);
        connections_rejected.store(0, std::memory_order_relaxed);
        accept_errors.store(0, std::memory_order_relaxed);
        current_connections.store(0, std::memory_order_relaxed);
    }
};

// ============================================================================
// TCP Server Callbacks
// ============================================================================

struct TcpServerCallbacks {
    // Called when a new connection is accepted
    // The callback receives a connected Socket that can be moved to a client handler
    std::function<void(Socket socket, const SocketAddress& remote_addr)> on_connection_accepted;

    // Called on errors
    std::function<void(const Error&)> on_error;
};

// ============================================================================
// TcpServer: Accepts incoming TCP connections
//
// Features:
// - Background accept thread
// - Connection limit enforcement
// - Graceful shutdown
// ============================================================================

class TcpServer {
public:
    explicit TcpServer(TcpServerConfig config);
    ~TcpServer();

    // Non-copyable, non-movable (owns thread)
    TcpServer(const TcpServer&) = delete;
    TcpServer& operator=(const TcpServer&) = delete;

    // ========================================================================
    // Lifecycle
    // ========================================================================

    // Start listening and accepting connections
    [[nodiscard]] Result<void> start();

    // Stop accepting connections and close the listen socket
    void stop();

    // Check if server is running
    [[nodiscard]] bool isRunning() const noexcept { return running_.load(); }

    // ========================================================================
    // Callbacks
    // ========================================================================

    void setCallbacks(TcpServerCallbacks callbacks) {
        std::lock_guard<std::mutex> lock(callbacks_mutex_);
        callbacks_ = std::move(callbacks);
    }

    // ========================================================================
    // Info
    // ========================================================================

    // Get the actual bound port (useful when bind_port was 0)
    [[nodiscard]] uint16_t boundPort() const noexcept { return bound_port_; }

    // Get local address the server is bound to
    [[nodiscard]] SocketAddress boundAddress() const;

    // ========================================================================
    // Configuration
    // ========================================================================

    [[nodiscard]] const TcpServerConfig& config() const noexcept { return config_; }

    // ========================================================================
    // Statistics
    // ========================================================================

    [[nodiscard]] const TcpServerStats& stats() const noexcept { return stats_; }
    void resetStats() { stats_.reset(); }

    // ========================================================================
    // Connection Tracking
    // ========================================================================

    // Called by external code when a connection is closed
    void notifyConnectionClosed() {
        stats_.current_connections.fetch_sub(1, std::memory_order_relaxed);
    }

private:
    // Accept thread entry point
    void acceptThreadFunc();

    // Create and bind the listen socket
    [[nodiscard]] Result<void> createListenSocket();

    // Configuration
    TcpServerConfig config_;
    TcpServerCallbacks callbacks_;
    mutable std::mutex callbacks_mutex_;

    // Listen socket
    SocketHandle listen_socket_ = kInvalidSocket;
    uint16_t bound_port_ = 0;

    // Threading
    std::thread accept_thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};

    // Statistics
    TcpServerStats stats_;
};

} // namespace sentrix::net
