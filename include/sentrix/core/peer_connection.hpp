// SPDX-License-Identifier: MIT
// SENTRIX - Per-Peer Connection Wrapper

#pragma once

#include <sentrix/core/error.hpp>
#include <sentrix/core/peer_id.hpp>
#include <sentrix/framing/frame.hpp>
#include <sentrix/framing/frame_assembler.hpp>
#include <sentrix/net/socket.hpp>
#include <sentrix/net/tcp_client.hpp>
#include <sentrix/queue/bounded_queue.hpp>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace sentrix {

// Forward declaration
struct PeerConfig;

// ============================================================================
// Peer State
// ============================================================================

struct PeerState {
    PeerId id;
    net::ConnectionState connection_state = net::ConnectionState::Disconnected;
    std::chrono::steady_clock::time_point connected_since;
    std::atomic<uint64_t> messages_received{0};
    std::atomic<uint64_t> messages_sent{0};
    std::atomic<uint64_t> bytes_received{0};
    std::atomic<uint64_t> bytes_sent{0};

    void reset() {
        connection_state = net::ConnectionState::Disconnected;
        messages_received.store(0, std::memory_order_relaxed);
        messages_sent.store(0, std::memory_order_relaxed);
        bytes_received.store(0, std::memory_order_relaxed);
        bytes_sent.store(0, std::memory_order_relaxed);
    }
};

// ============================================================================
// Peer Connection Callbacks
// ============================================================================

struct PeerConnectionCallbacks {
    // Called when a complete frame is received
    std::function<void(const PeerId&, framing::DataBlock)> on_frame_received;

    // Called when connection state changes
    std::function<void(const PeerId&, net::ConnectionState old_state, net::ConnectionState new_state)> on_state_change;

    // Called on errors
    std::function<void(const PeerId&, const Error&)> on_error;
};

// ============================================================================
// Peer Connection Configuration (for outbound peers)
// ============================================================================

struct PeerConfig {
    std::string name;            // Required: unique peer name
    std::string host;            // Required: remote host
    uint16_t port = 0;           // Required: remote port
    std::string encode_profile;  // Optional: codec profile for sending
    std::string decode_profile;  // Optional: codec profile for receiving

    // Connection settings
    std::chrono::milliseconds connect_timeout{5000};
    std::chrono::milliseconds read_timeout{1000};
    bool auto_reconnect = true;
    std::chrono::milliseconds reconnect_initial_delay{1000};
    std::chrono::milliseconds reconnect_max_delay{60000};
};

// ============================================================================
// PeerConnection: Manages a single peer's TCP connection
//
// Supports two modes:
// 1. Outbound (client): Connects to a remote peer using TcpClient
// 2. Inbound (server): Wraps an already-accepted Socket
// ============================================================================

class PeerConnection {
public:
    // Create from configuration (outbound/client mode)
    explicit PeerConnection(const PeerConfig& config);

    // Create from accepted socket (inbound/server mode)
    PeerConnection(net::Socket accepted_socket, const net::SocketAddress& remote_addr);

    ~PeerConnection();

    // Non-copyable
    PeerConnection(const PeerConnection&) = delete;
    PeerConnection& operator=(const PeerConnection&) = delete;

    // ========================================================================
    // Lifecycle
    // ========================================================================

    // Start the connection (for outbound: initiates connect, for inbound: starts I/O)
    [[nodiscard]] Result<void> start();

    // Stop the connection
    void stop();

    // ========================================================================
    // Properties
    // ========================================================================

    [[nodiscard]] const PeerId& id() const noexcept { return id_; }
    [[nodiscard]] const PeerState& state() const noexcept { return state_; }
    [[nodiscard]] bool isConnected() const noexcept;
    [[nodiscard]] bool isOutbound() const noexcept { return is_outbound_; }

    // Get endpoint info
    [[nodiscard]] const std::string& name() const noexcept { return id_.name(); }
    [[nodiscard]] const std::string& endpoint() const noexcept { return id_.endpoint(); }

    // Codec profiles
    [[nodiscard]] const std::string& encodeProfile() const noexcept { return encode_profile_; }
    [[nodiscard]] const std::string& decodeProfile() const noexcept { return decode_profile_; }

    // ========================================================================
    // Data Transfer
    // ========================================================================

    // Send a data block to this peer
    [[nodiscard]] Result<void> send(framing::DataBlock block);

    // Send raw bytes
    [[nodiscard]] Result<void> sendRaw(std::vector<uint8_t> data);

    // ========================================================================
    // Callbacks
    // ========================================================================

    void setCallbacks(PeerConnectionCallbacks callbacks);

private:
    // For outbound connections using TcpClient
    void setupTcpClientCallbacks();

    // For inbound connections with direct socket
    void ioThreadFunc();
    void processReceive();
    void processSend();

    // Common helpers
    void setState(net::ConnectionState new_state);
    void notifyStateChange(net::ConnectionState old_state, net::ConnectionState new_state);
    void notifyError(const Error& error);
    void notifyFrameReceived(framing::DataBlock block);

    // Identification
    PeerId id_;
    bool is_outbound_;

    // Codec profiles
    std::string encode_profile_;
    std::string decode_profile_;

    // State
    PeerState state_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};

    // Callbacks
    PeerConnectionCallbacks callbacks_;
    mutable std::mutex callbacks_mutex_;

    // For outbound mode: uses TcpClient
    std::unique_ptr<net::TcpClient> tcp_client_;
    PeerConfig config_;

    // For inbound mode: direct socket management
    net::Socket accepted_socket_;
    std::thread io_thread_;
    framing::FrameAssembler frame_assembler_;
    queue::BoundedQueue<std::vector<uint8_t>> send_queue_;
    std::vector<uint8_t> receive_buffer_;
};

} // namespace sentrix
