// SPDX-License-Identifier: MIT
// SENTRIX - Platform Socket Abstraction

#pragma once

#include <sentrix/core/error.hpp>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

// Platform-specific includes handled in implementation
#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <winsock2.h>
    #include <ws2tcpip.h>
    using SocketHandle = SOCKET;
    constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <netinet/tcp.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #include <netdb.h>
    #include <fcntl.h>
    #include <poll.h>
    using SocketHandle = int;
    constexpr SocketHandle kInvalidSocket = -1;
#endif

namespace sentrix::net {

// ============================================================================
// Socket Initialization (required on Windows)
// ============================================================================

class SocketInitializer {
public:
    static SocketInitializer& instance();

    [[nodiscard]] bool isInitialized() const noexcept { return initialized_; }
    [[nodiscard]] const Error& error() const noexcept { return error_; }

private:
    SocketInitializer();
    ~SocketInitializer();

    bool initialized_ = false;
    Error error_;
};

// ============================================================================
// Address Information
// ============================================================================

struct SocketAddress {
    std::string host;
    uint16_t port = 0;

    [[nodiscard]] std::string toString() const {
        return host + ":" + std::to_string(port);
    }
};

// ============================================================================
// Socket Options
// ============================================================================

struct SocketOptions {
    bool tcp_nodelay = true;           // Disable Nagle's algorithm
    bool reuse_address = true;         // Allow address reuse
    bool keep_alive = true;            // Enable TCP keepalive
    size_t receive_buffer_size = 1048576;  // 1MB (0 = system default)
    size_t send_buffer_size = 1048576;     // 1MB (0 = system default)
    std::chrono::milliseconds receive_timeout{0};  // 0 = no timeout
    std::chrono::milliseconds send_timeout{0};     // 0 = no timeout
};

// ============================================================================
// Socket Class: Low-level TCP socket wrapper
// ============================================================================

class Socket {
public:
    Socket();
    ~Socket();

    // Non-copyable
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    // Movable
    Socket(Socket&& other) noexcept;
    Socket& operator=(Socket&& other) noexcept;

    // ========================================================================
    // Factory Methods
    // ========================================================================

    // Create a Socket from an already-accepted socket handle
    // Used by TcpServer to wrap accepted connections
    [[nodiscard]] static Socket fromAccepted(SocketHandle handle, const SocketAddress& remote_addr);

    // ========================================================================
    // Connection
    // ========================================================================

    // Connect to remote host
    [[nodiscard]] Result<void> connect(std::string_view host, uint16_t port,
                                       std::chrono::milliseconds timeout = std::chrono::milliseconds{5000});

    // Connect using SocketAddress
    [[nodiscard]] Result<void> connect(const SocketAddress& address,
                                       std::chrono::milliseconds timeout = std::chrono::milliseconds{5000});

    // Disconnect
    void disconnect();

    // Check connection state
    [[nodiscard]] bool isConnected() const noexcept { return connected_.load(std::memory_order_acquire); }

    // ========================================================================
    // Data Transfer
    // ========================================================================

    // Send data (blocking, with optional timeout)
    [[nodiscard]] Result<size_t> send(std::span<const uint8_t> data);

    // Send all data (loops until all sent or error)
    [[nodiscard]] Result<void> sendAll(std::span<const uint8_t> data);

    // Receive data (blocking, with optional timeout)
    // Returns number of bytes received.
    // A return value of 0 indicates the connection was gracefully closed by peer.
    // The caller should handle this case (e.g., initiate disconnect/reconnect).
    [[nodiscard]] Result<size_t> receive(std::span<uint8_t> buffer);

    // Receive with timeout override
    [[nodiscard]] Result<size_t> receive(std::span<uint8_t> buffer,
                                         std::chrono::milliseconds timeout);

    // Check if data is available without blocking
    [[nodiscard]] Result<bool> hasData(std::chrono::milliseconds timeout = std::chrono::milliseconds{0});

    // ========================================================================
    // Options
    // ========================================================================

    [[nodiscard]] Result<void> setOptions(const SocketOptions& options);
    [[nodiscard]] Result<void> setNonBlocking(bool non_blocking);
    [[nodiscard]] Result<void> setReceiveTimeout(std::chrono::milliseconds timeout);
    [[nodiscard]] Result<void> setSendTimeout(std::chrono::milliseconds timeout);

    // ========================================================================
    // Info
    // ========================================================================

    [[nodiscard]] SocketAddress localAddress() const;
    [[nodiscard]] SocketAddress remoteAddress() const;
    [[nodiscard]] SocketHandle handle() const noexcept { return handle_; }

    // ========================================================================
    // Error Handling
    // ========================================================================

    [[nodiscard]] static Error lastError(std::string_view context = "");

private:
    [[nodiscard]] Result<void> create();
    void close();

    SocketHandle handle_ = kInvalidSocket;
    std::atomic<bool> connected_{false};
    SocketAddress remote_address_;
};

// ============================================================================
// Resolve hostname to IP address
// ============================================================================

[[nodiscard]] Result<std::string> resolveHostname(std::string_view hostname);

// ============================================================================
// Socket utilities
// ============================================================================

namespace utils {

// Convert error code to string
[[nodiscard]] std::string socketErrorString(int error_code);

// Get last socket error code
[[nodiscard]] int lastSocketError();

} // namespace utils

} // namespace sentrix::net
