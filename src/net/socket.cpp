// SPDX-License-Identifier: MIT
// SENTRIX - Socket Implementation

#include <sentrix/net/socket.hpp>
#include <sentrix/logging/logger.hpp>
#include <algorithm>
#include <cstring>
#include <format>
#include <limits>

#ifdef _WIN32
    #pragma comment(lib, "ws2_32.lib")
#else
    #include <errno.h>
    #include <poll.h>
#endif

namespace sentrix::net {

namespace {
    logging::CategoryLogger log("net");
}

// ============================================================================
// Platform Utilities
// ============================================================================

namespace utils {

int lastSocketError() {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

std::string socketErrorString(int error_code) {
#ifdef _WIN32
    // RAII wrapper for LocalFree to ensure cleanup even on exceptions
    struct LocalFreeGuard {
        char* ptr = nullptr;
        ~LocalFreeGuard() { if (ptr) LocalFree(ptr); }
    };

    LocalFreeGuard guard;
    FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM,
        nullptr, error_code, 0,
        reinterpret_cast<LPSTR>(&guard.ptr), 0, nullptr);
    std::string result = guard.ptr ? guard.ptr : "Unknown error";
    // Remove trailing newline
    while (!result.empty() && (result.back() == '\n' || result.back() == '\r')) {
        result.pop_back();
    }
    return result;
#else
    return strerror(error_code);
#endif
}

} // namespace utils

// ============================================================================
// SocketInitializer
// ============================================================================

SocketInitializer& SocketInitializer::instance() {
    static SocketInitializer instance;
    return instance;
}

SocketInitializer::SocketInitializer() {
#ifdef _WIN32
    WSADATA wsa_data;
    int result = WSAStartup(MAKEWORD(2, 2), &wsa_data);
    if (result != 0) {
        error_ = Error(ErrorCode::SocketError,
            std::format("WSAStartup failed: {}", utils::socketErrorString(result)));
        initialized_ = false;
        return;
    }
    log.debug("WinSock initialized");
#endif
    initialized_ = true;
}

SocketInitializer::~SocketInitializer() {
#ifdef _WIN32
    if (initialized_) {
        WSACleanup();
        log.debug("WinSock cleaned up");
    }
#endif
}

// ============================================================================
// Socket
// ============================================================================

Socket::Socket() = default;

Socket::~Socket() {
    close();
}

Socket Socket::fromAccepted(SocketHandle handle, const SocketAddress& remote_addr) {
    Socket sock;
    sock.handle_ = handle;
    sock.connected_.store(true, std::memory_order_release);
    sock.remote_address_ = remote_addr;
    return sock;
}

Socket::Socket(Socket&& other) noexcept
    : handle_(other.handle_)
    , connected_(other.connected_.load(std::memory_order_acquire))
    , remote_address_(std::move(other.remote_address_)) {
    other.handle_ = kInvalidSocket;
    other.connected_.store(false, std::memory_order_release);
}

Socket& Socket::operator=(Socket&& other) noexcept {
    if (this != &other) {
        close();
        handle_ = other.handle_;
        connected_.store(other.connected_.load(std::memory_order_acquire), std::memory_order_release);
        remote_address_ = std::move(other.remote_address_);
        other.handle_ = kInvalidSocket;
        other.connected_.store(false, std::memory_order_release);
    }
    return *this;
}

Result<void> Socket::create() {
    if (handle_ != kInvalidSocket) {
        close();
    }

    handle_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (handle_ == kInvalidSocket) {
        return std::unexpected(lastError("socket creation"));
    }

#ifndef _WIN32
    // Warn if fd numbers are getting high - indicates possible fd leak
    if (handle_ >= 512) {
        log.warnf("Socket created with high fd number: {} (may indicate fd leak)", handle_);
    }
#endif

    return {};
}

void Socket::close() {
    if (handle_ != kInvalidSocket) {
#ifdef _WIN32
        closesocket(handle_);
#else
        ::close(handle_);
#endif
        handle_ = kInvalidSocket;
    }
    connected_.store(false, std::memory_order_release);
}

Result<void> Socket::connect(std::string_view host, uint16_t port,
                             std::chrono::milliseconds timeout) {
    // Ensure socket subsystem is initialized
    if (!SocketInitializer::instance().isInitialized()) {
        return std::unexpected(SocketInitializer::instance().error());
    }

    // Create socket
    auto create_result = create();
    if (!create_result) {
        return create_result;
    }

    // Resolve hostname
    auto resolved = resolveHostname(host);
    if (!resolved) {
        close();
        return std::unexpected(resolved.error());
    }

    // Set up address
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, resolved->c_str(), &addr.sin_addr) != 1) {
        close();
        return std::unexpected(Error(ErrorCode::HostNotFound,
            std::format("Invalid IP address: {}", *resolved)));
    }

    // Set non-blocking for timeout support
    auto nb_result = setNonBlocking(true);
    if (!nb_result) {
        close();
        return nb_result;
    }

    // Initiate connection
    int result = ::connect(handle_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));

#ifdef _WIN32
    bool in_progress = (result == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK);
#else
    bool in_progress = (result == -1 && errno == EINPROGRESS);
#endif

    if (result == 0) {
        // Connected immediately
        connected_.store(true, std::memory_order_release);
    } else if (in_progress) {
        // Wait for connection with timeout
#ifdef _WIN32
        // Windows: use select (nfds parameter is ignored)
        fd_set write_fds;
        FD_ZERO(&write_fds);
        FD_SET(handle_, &write_fds);

        timeval tv;
        tv.tv_sec = static_cast<long>(timeout.count() / 1000);
        tv.tv_usec = static_cast<long>((timeout.count() % 1000) * 1000);

        result = select(0, nullptr, &write_fds, nullptr, &tv);
#else
        // Linux: use poll to avoid FD_SETSIZE limitation
        pollfd pfd;
        pfd.fd = handle_;
        pfd.events = POLLOUT;
        pfd.revents = 0;

        result = poll(&pfd, 1, static_cast<int>(timeout.count()));
#endif

        if (result == 0) {
            close();
            return std::unexpected(Error(ErrorCode::ConnectionTimeout,
                std::format("Connection to {}:{} timed out", host, port)));
        } else if (result < 0) {
#ifdef _WIN32
            auto err = lastError("select");
#else
            auto err = lastError("poll");
#endif
            close();
            return std::unexpected(err);
        }

        // Check for connection error
        int sock_error = 0;
        socklen_t len = sizeof(sock_error);
        int gso_result = getsockopt(handle_, SOL_SOCKET, SO_ERROR,
                                     reinterpret_cast<char*>(&sock_error), &len);

        if (gso_result != 0) {
            auto err = lastError("getsockopt");
            close();
            return std::unexpected(err);
        }

        if (sock_error != 0) {
            close();
            return std::unexpected(Error(ErrorCode::ConnectionRefused,
                std::format("Connection failed: {}", utils::socketErrorString(sock_error))));
        }

        connected_.store(true, std::memory_order_release);
    } else {
        auto err = lastError("connect");
        close();
        return std::unexpected(err);
    }

    // Set back to blocking
    auto block_result = setNonBlocking(false);
    if (!block_result) {
        close();
        return block_result;
    }

    remote_address_ = {std::string(host), port};
    log.infof("Connected to {}:{}", host, port);

    return {};
}

Result<void> Socket::connect(const SocketAddress& address,
                             std::chrono::milliseconds timeout) {
    return connect(address.host, address.port, timeout);
}

void Socket::disconnect() {
    if (connected_.load(std::memory_order_acquire)) {
        log.debugf("Disconnecting from {}", remote_address_.toString());
    }
    close();
}

Result<size_t> Socket::send(std::span<const uint8_t> data) {
    if (!connected_.load(std::memory_order_acquire)) {
        return std::unexpected(Error(ErrorCode::InvalidState, "Socket not connected"));
    }

#ifdef _WIN32
    // Windows send() takes int for length; cap at INT_MAX to prevent overflow
    constexpr size_t kMaxChunkSize = static_cast<size_t>(std::numeric_limits<int>::max());
    int send_size = static_cast<int>(std::min(data.size(), kMaxChunkSize));
    int sent = ::send(handle_, reinterpret_cast<const char*>(data.data()),
                      send_size, 0);
#else
    ssize_t sent = ::send(handle_, data.data(), data.size(), MSG_NOSIGNAL);
#endif

    if (sent < 0) {
        connected_.store(false, std::memory_order_release);
        return std::unexpected(lastError("send"));
    }

    return static_cast<size_t>(sent);
}

Result<void> Socket::sendAll(std::span<const uint8_t> data) {
    size_t total_sent = 0;
    while (total_sent < data.size()) {
        auto result = send(data.subspan(total_sent));
        if (!result) {
            return std::unexpected(result.error());
        }
        total_sent += *result;
    }
    return {};
}

Result<size_t> Socket::receive(std::span<uint8_t> buffer) {
    if (!connected_.load(std::memory_order_acquire)) {
        return std::unexpected(Error(ErrorCode::InvalidState, "Socket not connected"));
    }

#ifdef _WIN32
    // Windows recv() takes int for length; cap at INT_MAX to prevent overflow
    constexpr size_t kMaxChunkSize = static_cast<size_t>(std::numeric_limits<int>::max());
    int recv_size = static_cast<int>(std::min(buffer.size(), kMaxChunkSize));
    int received = ::recv(handle_, reinterpret_cast<char*>(buffer.data()),
                          recv_size, 0);
#else
    ssize_t received = ::recv(handle_, buffer.data(), buffer.size(), 0);
#endif

    if (received < 0) {
        int err = utils::lastSocketError();
#ifdef _WIN32
        if (err == WSAETIMEDOUT) {
            return std::unexpected(Error(ErrorCode::Timeout, "Receive timed out"));
        }
#else
        // Note: On most platforms EAGAIN == EWOULDBLOCK, but we check both for portability
        if (err == EAGAIN
#if EAGAIN != EWOULDBLOCK
            || err == EWOULDBLOCK
#endif
           ) {
            return std::unexpected(Error(ErrorCode::Timeout, "Receive timed out"));
        }
#endif
        connected_.store(false, std::memory_order_release);
        return std::unexpected(lastError("recv"));
    }

    if (received == 0) {
        // Connection closed by peer - return 0 as valid result
        // per POSIX recv() semantics. Caller should handle this case.
        connected_.store(false, std::memory_order_release);
    }

    return static_cast<size_t>(received);
}

Result<size_t> Socket::receive(std::span<uint8_t> buffer,
                               std::chrono::milliseconds timeout) {
    // Temporarily set receive timeout
    auto old_result = setReceiveTimeout(timeout);
    if (!old_result) {
        return std::unexpected(old_result.error());
    }

    auto result = receive(buffer);

    // Reset timeout (best effort)
    (void)setReceiveTimeout(std::chrono::milliseconds{0});

    return result;
}

Result<bool> Socket::hasData(std::chrono::milliseconds timeout) {
    if (!connected_.load(std::memory_order_acquire)) {
        return std::unexpected(Error(ErrorCode::InvalidState, "Socket not connected"));
    }

#ifdef _WIN32
    // Windows: use select (nfds parameter is ignored)
    fd_set read_fds;
    FD_ZERO(&read_fds);
    FD_SET(handle_, &read_fds);

    timeval tv;
    tv.tv_sec = static_cast<long>(timeout.count() / 1000);
    tv.tv_usec = static_cast<long>((timeout.count() % 1000) * 1000);

    int result = select(0, &read_fds, nullptr, nullptr, &tv);
#else
    // Linux: use poll to avoid FD_SETSIZE limitation
    pollfd pfd;
    pfd.fd = handle_;
    pfd.events = POLLIN;
    pfd.revents = 0;

    int result = poll(&pfd, 1, static_cast<int>(timeout.count()));
#endif

    if (result < 0) {
#ifdef _WIN32
        return std::unexpected(lastError("select"));
#else
        return std::unexpected(lastError("poll"));
#endif
    }

    return result > 0;
}

Result<void> Socket::setOptions(const SocketOptions& options) {
    if (handle_ == kInvalidSocket) {
        return std::unexpected(Error(ErrorCode::InvalidState, "Socket not created"));
    }

    // TCP_NODELAY
    int nodelay = options.tcp_nodelay ? 1 : 0;
    if (setsockopt(handle_, IPPROTO_TCP, TCP_NODELAY,
                   reinterpret_cast<const char*>(&nodelay), sizeof(nodelay)) < 0) {
        return std::unexpected(lastError("setsockopt TCP_NODELAY"));
    }

    // SO_REUSEADDR
    int reuse = options.reuse_address ? 1 : 0;
    if (setsockopt(handle_, SOL_SOCKET, SO_REUSEADDR,
                   reinterpret_cast<const char*>(&reuse), sizeof(reuse)) < 0) {
        return std::unexpected(lastError("setsockopt SO_REUSEADDR"));
    }

    // SO_KEEPALIVE
    int keepalive = options.keep_alive ? 1 : 0;
    if (setsockopt(handle_, SOL_SOCKET, SO_KEEPALIVE,
                   reinterpret_cast<const char*>(&keepalive), sizeof(keepalive)) < 0) {
        return std::unexpected(lastError("setsockopt SO_KEEPALIVE"));
    }

    // Buffer sizes (capped at INT_MAX to prevent overflow)
    constexpr size_t kMaxBufferSize = static_cast<size_t>(std::numeric_limits<int>::max());
    if (options.receive_buffer_size > 0) {
        int size = static_cast<int>(std::min(options.receive_buffer_size, kMaxBufferSize));
        if (setsockopt(handle_, SOL_SOCKET, SO_RCVBUF,
                       reinterpret_cast<const char*>(&size), sizeof(size)) < 0) {
            return std::unexpected(lastError("setsockopt SO_RCVBUF"));
        }
    }

    if (options.send_buffer_size > 0) {
        int size = static_cast<int>(std::min(options.send_buffer_size, kMaxBufferSize));
        if (setsockopt(handle_, SOL_SOCKET, SO_SNDBUF,
                       reinterpret_cast<const char*>(&size), sizeof(size)) < 0) {
            return std::unexpected(lastError("setsockopt SO_SNDBUF"));
        }
    }

    // Timeouts
    if (options.receive_timeout.count() > 0) {
        auto result = setReceiveTimeout(options.receive_timeout);
        if (!result) return result;
    }

    if (options.send_timeout.count() > 0) {
        auto result = setSendTimeout(options.send_timeout);
        if (!result) return result;
    }

    return {};
}

Result<void> Socket::setNonBlocking(bool non_blocking) {
#ifdef _WIN32
    u_long mode = non_blocking ? 1 : 0;
    if (ioctlsocket(handle_, FIONBIO, &mode) != 0) {
        return std::unexpected(lastError("ioctlsocket"));
    }
#else
    int flags = fcntl(handle_, F_GETFL, 0);
    if (flags < 0) {
        return std::unexpected(lastError("fcntl F_GETFL"));
    }
    if (non_blocking) {
        flags |= O_NONBLOCK;
    } else {
        flags &= ~O_NONBLOCK;
    }
    if (fcntl(handle_, F_SETFL, flags) < 0) {
        return std::unexpected(lastError("fcntl F_SETFL"));
    }
#endif
    return {};
}

Result<void> Socket::setReceiveTimeout(std::chrono::milliseconds timeout) {
#ifdef _WIN32
    DWORD tv = static_cast<DWORD>(timeout.count());
#else
    timeval tv;
    tv.tv_sec = static_cast<decltype(tv.tv_sec)>(timeout.count() / 1000);
    tv.tv_usec = static_cast<decltype(tv.tv_usec)>((timeout.count() % 1000) * 1000);
#endif

    if (setsockopt(handle_, SOL_SOCKET, SO_RCVTIMEO,
                   reinterpret_cast<const char*>(&tv), sizeof(tv)) < 0) {
        return std::unexpected(lastError("setsockopt SO_RCVTIMEO"));
    }
    return {};
}

Result<void> Socket::setSendTimeout(std::chrono::milliseconds timeout) {
#ifdef _WIN32
    DWORD tv = static_cast<DWORD>(timeout.count());
#else
    timeval tv;
    tv.tv_sec = static_cast<decltype(tv.tv_sec)>(timeout.count() / 1000);
    tv.tv_usec = static_cast<decltype(tv.tv_usec)>((timeout.count() % 1000) * 1000);
#endif

    if (setsockopt(handle_, SOL_SOCKET, SO_SNDTIMEO,
                   reinterpret_cast<const char*>(&tv), sizeof(tv)) < 0) {
        return std::unexpected(lastError("setsockopt SO_SNDTIMEO"));
    }
    return {};
}

SocketAddress Socket::localAddress() const {
    sockaddr_in addr{};
    socklen_t len = sizeof(addr);
    if (getsockname(handle_, reinterpret_cast<sockaddr*>(&addr), &len) == 0) {
        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &addr.sin_addr, ip, sizeof(ip));
        return {ip, ntohs(addr.sin_port)};
    }
    return {};
}

SocketAddress Socket::remoteAddress() const {
    return remote_address_;
}

Error Socket::lastError(std::string_view context) {
    int err = utils::lastSocketError();
    std::string msg = utils::socketErrorString(err);

    ErrorCode code = ErrorCode::SocketError;

#ifdef _WIN32
    switch (err) {
        case WSAECONNREFUSED: code = ErrorCode::ConnectionRefused; break;
        case WSAETIMEDOUT: code = ErrorCode::ConnectionTimeout; break;
        case WSAECONNRESET: code = ErrorCode::ConnectionReset; break;
        case WSAEHOSTUNREACH:
        case WSAENETUNREACH: code = ErrorCode::NetworkUnreachable; break;
    }
#else
    switch (err) {
        case ECONNREFUSED: code = ErrorCode::ConnectionRefused; break;
        case ETIMEDOUT: code = ErrorCode::ConnectionTimeout; break;
        case ECONNRESET: code = ErrorCode::ConnectionReset; break;
        case EHOSTUNREACH:
        case ENETUNREACH: code = ErrorCode::NetworkUnreachable; break;
    }
#endif

    return Error(code, std::format("{}: {} ({})", context, msg, err));
}

// ============================================================================
// Hostname Resolution
// ============================================================================

Result<std::string> resolveHostname(std::string_view hostname) {
    // Check if already an IP address
    in_addr addr;
    if (inet_pton(AF_INET, std::string(hostname).c_str(), &addr) == 1) {
        return std::string(hostname);
    }

    // Resolve hostname
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* result = nullptr;
    int status = getaddrinfo(std::string(hostname).c_str(), nullptr, &hints, &result);

    if (status != 0) {
        return std::unexpected(Error(ErrorCode::HostNotFound,
            std::format("Failed to resolve hostname '{}': {}",
                        hostname, gai_strerror(status))));
    }

    // Validate result before using
    if (!result || !result->ai_addr) {
        if (result) freeaddrinfo(result);
        return std::unexpected(Error(ErrorCode::HostNotFound,
            std::format("No address found for hostname '{}'", hostname)));
    }

    // Get first IPv4 address
    char ip[INET_ADDRSTRLEN];
    auto* sockaddr_in_ptr = reinterpret_cast<sockaddr_in*>(result->ai_addr);
    const char* ntop_result = inet_ntop(AF_INET, &sockaddr_in_ptr->sin_addr, ip, sizeof(ip));

    freeaddrinfo(result);

    if (!ntop_result) {
        return std::unexpected(Error(ErrorCode::HostNotFound,
            std::format("Failed to convert address for hostname '{}'", hostname)));
    }

    return std::string(ip);
}

} // namespace sentrix::net
