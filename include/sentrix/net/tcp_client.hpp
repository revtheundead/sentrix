// SPDX-License-Identifier: MIT
// SENTRIX - TCP Client

#pragma once

#include <sentrix/core/error.hpp>
#include <sentrix/framing/frame.hpp>
#include <sentrix/framing/frame_assembler.hpp>
#include <sentrix/net/socket.hpp>
#include <sentrix/queue/bounded_queue.hpp>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace sentrix::net {

// ============================================================================
// Connection State
// ============================================================================

enum class ConnectionState {
    Disconnected,
    Connecting,
    Connected,
    Reconnecting,
    Closing,
    Closed
};

[[nodiscard]] constexpr std::string_view connectionStateToString(ConnectionState state) {
    switch (state) {
        case ConnectionState::Disconnected: return "Disconnected";
        case ConnectionState::Connecting:   return "Connecting";
        case ConnectionState::Connected:    return "Connected";
        case ConnectionState::Reconnecting: return "Reconnecting";
        case ConnectionState::Closing:      return "Closing";
        case ConnectionState::Closed:       return "Closed";
    }
    return "Unknown";
}

// ============================================================================
// TCP Client Configuration
// ============================================================================

struct TcpClientConfig {
    // Connection settings
    std::string host;
    uint16_t port = 0;
    std::chrono::milliseconds connect_timeout{5000};
    std::chrono::milliseconds read_timeout{1000};

    // Reconnection settings
    bool auto_reconnect = true;
    std::chrono::milliseconds reconnect_initial_delay{1000};
    std::chrono::milliseconds reconnect_max_delay{60000};
    double reconnect_backoff_multiplier = 2.0;
    double reconnect_jitter = 0.1;  // ±10%

    // Buffer settings (application-level buffers)
    // For high throughput (>50K msg/sec), increase these values
    size_t receive_buffer_size = 65536;  // 64KB default (was 8KB)
    size_t send_buffer_size = 65536;     // 64KB default (was 8KB)

    // Socket options (OS-level settings)
    // For high throughput, set socket_options.receive_buffer_size to 1MB+
    SocketOptions socket_options;
};

// ============================================================================
// TCP Client Statistics
// ============================================================================

struct TcpClientStats {
    std::atomic<uint64_t> bytes_received{0};
    std::atomic<uint64_t> bytes_sent{0};
    std::atomic<uint64_t> frames_received{0};
    std::atomic<uint64_t> frames_sent{0};
    std::atomic<uint64_t> connection_attempts{0};
    std::atomic<uint64_t> connection_failures{0};
    std::atomic<uint64_t> disconnections{0};
    std::atomic<uint64_t> callback_errors{0};  // Exceptions in user callbacks

    // Lock-free accessors for time_point fields using atomic int64_t storage.
    // This is critical for performance in the hot path (called on every frame).
    void setLastReceiveTime(std::chrono::steady_clock::time_point t) {
        last_receive_ticks_.store(t.time_since_epoch().count(), std::memory_order_relaxed);
    }

    [[nodiscard]] std::chrono::steady_clock::time_point lastReceiveTime() const {
        auto ticks = last_receive_ticks_.load(std::memory_order_relaxed);
        return std::chrono::steady_clock::time_point(
            std::chrono::steady_clock::duration(ticks));
    }

    void setConnectedSince(std::chrono::steady_clock::time_point t) {
        connected_since_ticks_.store(t.time_since_epoch().count(), std::memory_order_relaxed);
    }

    [[nodiscard]] std::chrono::steady_clock::time_point connectedSince() const {
        auto ticks = connected_since_ticks_.load(std::memory_order_relaxed);
        return std::chrono::steady_clock::time_point(
            std::chrono::steady_clock::duration(ticks));
    }

    void reset() {
        bytes_received.store(0, std::memory_order_relaxed);
        bytes_sent.store(0, std::memory_order_relaxed);
        frames_received.store(0, std::memory_order_relaxed);
        frames_sent.store(0, std::memory_order_relaxed);
        connection_attempts.store(0, std::memory_order_relaxed);
        connection_failures.store(0, std::memory_order_relaxed);
        disconnections.store(0, std::memory_order_relaxed);
        callback_errors.store(0, std::memory_order_relaxed);
        last_receive_ticks_.store(0, std::memory_order_relaxed);
        connected_since_ticks_.store(0, std::memory_order_relaxed);
    }

private:
    // Store time_points as tick counts for lock-free atomic access.
    // steady_clock::duration::rep is typically int64_t.
    using TickCount = std::chrono::steady_clock::duration::rep;
    std::atomic<TickCount> last_receive_ticks_{0};
    std::atomic<TickCount> connected_since_ticks_{0};
};

// ============================================================================
// TCP Client Callbacks
// ============================================================================

struct TcpClientCallbacks {
    // Called when connection state changes
    std::function<void(ConnectionState old_state, ConnectionState new_state)> on_state_change;

    // Called when a complete frame is received
    std::function<void(framing::DataBlock)> on_frame_received;

    // Called on errors
    std::function<void(const Error&)> on_error;
};

// ============================================================================
// TcpClient: Manages TCP connection with automatic reconnection
//
// Features:
// - Automatic frame assembly from TCP stream
// - Background I/O thread
// - Automatic reconnection with exponential backoff
// - Thread-safe send queue
// ============================================================================

class TcpClient {
public:
    explicit TcpClient(TcpClientConfig config);
    ~TcpClient();

    // Non-copyable, non-movable (owns thread)
    TcpClient(const TcpClient&) = delete;
    TcpClient& operator=(const TcpClient&) = delete;

    // ========================================================================
    // Lifecycle
    // ========================================================================

    // Start the client (begins connection attempt)
    [[nodiscard]] Result<void> start();

    // Stop the client (disconnects and stops I/O thread)
    void stop();

    // Check if running
    [[nodiscard]] bool isRunning() const noexcept { return running_.load(); }

    // Get current connection state
    [[nodiscard]] ConnectionState state() const noexcept { return state_.load(); }

    // Check if connected
    [[nodiscard]] bool isConnected() const noexcept {
        return state_.load() == ConnectionState::Connected;
    }

    // ========================================================================
    // Data Transfer
    // ========================================================================

    // Queue a frame for sending (non-blocking)
    [[nodiscard]] Result<void> send(framing::DataBlock frame);

    // Queue raw bytes for sending
    [[nodiscard]] Result<void> sendRaw(std::vector<uint8_t> data);

    // Get received frames (alternative to callback)
    [[nodiscard]] std::optional<framing::DataBlock> tryReceive();
    [[nodiscard]] std::optional<framing::DataBlock> receive(std::chrono::milliseconds timeout);
    [[nodiscard]] std::vector<framing::DataBlock> receiveBatch(size_t max_count);

    // ========================================================================
    // Callbacks
    // ========================================================================

    void setCallbacks(TcpClientCallbacks callbacks) {
        std::lock_guard<std::mutex> lock(callbacks_mutex_);
        callbacks_ = std::move(callbacks);
    }

    // ========================================================================
    // Configuration
    // ========================================================================

    [[nodiscard]] const TcpClientConfig& config() const noexcept { return config_; }

    // Update config (only some fields can be changed while running)
    void setAutoReconnect(bool enabled) { config_.auto_reconnect = enabled; }

    // ========================================================================
    // Statistics
    // ========================================================================

    [[nodiscard]] const TcpClientStats& stats() const noexcept { return stats_; }
    void resetStats() { stats_.reset(); }

    // ========================================================================
    // Connection Management
    // ========================================================================

    // Force reconnection
    void reconnect();

    // Force disconnect (without stopping)
    void disconnect();

private:
    // I/O thread entry point
    void ioThreadFunc();

    // Connection management
    [[nodiscard]] Result<void> tryConnect();
    void handleDisconnect();
    std::chrono::milliseconds calculateReconnectDelay();

    // Data handling
    void processReceive();
    void processSend();

    // State management
    void setState(ConnectionState new_state);

    // Configuration
    TcpClientConfig config_;
    TcpClientCallbacks callbacks_;
    mutable std::mutex callbacks_mutex_;

    // Socket
    Socket socket_;

    // Threading
    std::thread io_thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};
    std::atomic<ConnectionState> state_{ConnectionState::Disconnected};

    // Frame assembly
    framing::FrameAssembler frame_assembler_;

    // Queues
    queue::BoundedQueue<framing::DataBlock> receive_queue_;
    queue::BoundedQueue<std::vector<uint8_t>> send_queue_;

    // Reconnection state
    size_t reconnect_attempts_ = 0;
    std::chrono::steady_clock::time_point last_reconnect_attempt_;

    // Buffers
    std::vector<uint8_t> receive_buffer_;
    std::vector<uint8_t> pending_send_;  // Data awaiting retry after send failure

    // Statistics
    TcpClientStats stats_;
};

} // namespace sentrix::net
