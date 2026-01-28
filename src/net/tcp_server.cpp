// SPDX-License-Identifier: MIT
// SENTRIX - TCP Server Implementation

#include <sentrix/net/tcp_server.hpp>
#include <sentrix/logging/logger.hpp>
#include <format>
#include <cstring>

#ifdef _WIN32
    #pragma comment(lib, "ws2_32.lib")
#else
    #include <errno.h>
    #include <poll.h>
    #include <unistd.h>
#endif

namespace sentrix::net {

namespace {
    logging::CategoryLogger log("net.server");
}

// ============================================================================
// TcpServer Implementation
// ============================================================================

TcpServer::TcpServer(TcpServerConfig config)
    : config_(std::move(config)) {
}

TcpServer::~TcpServer() {
    stop();
}

Result<void> TcpServer::start() {
    // Ensure sockets are initialized
    auto& init = SocketInitializer::instance();
    if (!init.isInitialized()) {
        return std::unexpected(init.error());
    }

    // Prevent double start
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true)) {
        return std::unexpected(Error(ErrorCode::InvalidState,
            "Server is already running"));
    }

    // Create and bind listen socket
    auto bind_result = createListenSocket();
    if (!bind_result) {
        running_.store(false);
        return bind_result;
    }

    stop_requested_.store(false);

    // Start accept thread
    accept_thread_ = std::thread(&TcpServer::acceptThreadFunc, this);

    log.infof("TCP server started on {}:{}", config_.bind_address, bound_port_);

    return {};
}

void TcpServer::stop() {
    // Prevent double stop
    bool expected = true;
    if (!running_.compare_exchange_strong(expected, false)) {
        return;
    }

    log.info("Stopping TCP server...");

    stop_requested_.store(true);

    // Close listen socket to unblock accept
    if (listen_socket_ != kInvalidSocket) {
#ifdef _WIN32
        closesocket(listen_socket_);
#else
        close(listen_socket_);
#endif
        listen_socket_ = kInvalidSocket;
    }

    // Wait for accept thread
    if (accept_thread_.joinable()) {
        accept_thread_.join();
    }

    log.info("TCP server stopped");
}

Result<void> TcpServer::createListenSocket() {
    // Create socket
    listen_socket_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listen_socket_ == kInvalidSocket) {
        return std::unexpected(Socket::lastError("socket creation"));
    }

    // Set socket options
    int opt = 1;
#ifdef _WIN32
    setsockopt(listen_socket_, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&opt), sizeof(opt));
#else
    setsockopt(listen_socket_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#endif

    // Bind to address
    sockaddr_in bind_addr{};
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_port = htons(config_.bind_port);

    if (config_.bind_address == "0.0.0.0" || config_.bind_address.empty()) {
        bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    } else {
        if (inet_pton(AF_INET, config_.bind_address.c_str(), &bind_addr.sin_addr) != 1) {
            auto err = Socket::lastError("inet_pton");
#ifdef _WIN32
            closesocket(listen_socket_);
#else
            close(listen_socket_);
#endif
            listen_socket_ = kInvalidSocket;
            return std::unexpected(Error(ErrorCode::InvalidArgument,
                std::format("Invalid bind address: {}", config_.bind_address)));
        }
    }

    if (bind(listen_socket_, reinterpret_cast<sockaddr*>(&bind_addr),
             sizeof(bind_addr)) != 0) {
        auto err = Socket::lastError("bind");
#ifdef _WIN32
        closesocket(listen_socket_);
#else
        close(listen_socket_);
#endif
        listen_socket_ = kInvalidSocket;
        return std::unexpected(err);
    }

    // Get actual bound port
    sockaddr_in bound_addr{};
    socklen_t addr_len = sizeof(bound_addr);
    if (getsockname(listen_socket_, reinterpret_cast<sockaddr*>(&bound_addr),
                    &addr_len) == 0) {
        bound_port_ = ntohs(bound_addr.sin_port);
    }

    // Start listening
    if (listen(listen_socket_, config_.backlog) != 0) {
        auto err = Socket::lastError("listen");
#ifdef _WIN32
        closesocket(listen_socket_);
#else
        close(listen_socket_);
#endif
        listen_socket_ = kInvalidSocket;
        return std::unexpected(err);
    }

    return {};
}

void TcpServer::acceptThreadFunc() {
    log.debug("Accept thread started");

    while (!stop_requested_.load()) {
#ifdef _WIN32
        // Use select on Windows
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(listen_socket_, &read_fds);

        timeval timeout;
        timeout.tv_sec = 0;
        timeout.tv_usec = 100000;  // 100ms

        int ready = select(0, &read_fds, nullptr, nullptr, &timeout);

        if (ready <= 0) {
            continue;
        }

        if (!FD_ISSET(listen_socket_, &read_fds)) {
            continue;
        }
#else
        // Use poll on Linux
        pollfd pfd;
        pfd.fd = listen_socket_;
        pfd.events = POLLIN;
        pfd.revents = 0;

        int ready = poll(&pfd, 1, 100);  // 100ms timeout

        if (ready <= 0) {
            continue;
        }

        if (!(pfd.revents & POLLIN)) {
            continue;
        }
#endif

        // Accept connection
        sockaddr_in client_addr{};
        socklen_t client_len = sizeof(client_addr);

        SocketHandle client_socket = accept(listen_socket_,
            reinterpret_cast<sockaddr*>(&client_addr), &client_len);

        if (client_socket == kInvalidSocket) {
            if (!stop_requested_.load()) {
                stats_.accept_errors.fetch_add(1, std::memory_order_relaxed);
                log.warnf("Accept failed: {}", utils::socketErrorString(utils::lastSocketError()));
            }
            continue;
        }

        // Check connection limit
        if (stats_.current_connections.load(std::memory_order_relaxed) >= config_.max_connections) {
            stats_.connections_rejected.fetch_add(1, std::memory_order_relaxed);
#ifdef _WIN32
            closesocket(client_socket);
#else
            close(client_socket);
#endif
            log.warnf("Connection rejected: max connections ({}) reached", config_.max_connections);
            continue;
        }

        // Get remote address
        char ip_str[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, ip_str, sizeof(ip_str));
        SocketAddress remote_addr{
            .host = ip_str,
            .port = ntohs(client_addr.sin_port)
        };

        log.debugf("Accepted connection from {}", remote_addr.toString());

        stats_.connections_accepted.fetch_add(1, std::memory_order_relaxed);
        stats_.current_connections.fetch_add(1, std::memory_order_relaxed);
        // Note: caller is responsible for calling notifyConnectionClosed() when the connection closes

        // Notify callback
        TcpServerCallbacks cbs;
        {
            std::lock_guard<std::mutex> lock(callbacks_mutex_);
            cbs = callbacks_;
        }

        if (cbs.on_connection_accepted) {
            try {
                // Create a Socket that wraps the accepted handle
                Socket sock = Socket::fromAccepted(client_socket, remote_addr);
                cbs.on_connection_accepted(std::move(sock), remote_addr);
            } catch (const std::exception& e) {
                log.errorf("Exception in on_connection_accepted callback: {}", e.what());
                stats_.current_connections.fetch_sub(1, std::memory_order_relaxed);
                // Socket destructor will close the handle if it wasn't moved
            }
        } else {
            // No callback, close the socket
            stats_.current_connections.fetch_sub(1, std::memory_order_relaxed);
#ifdef _WIN32
            closesocket(client_socket);
#else
            close(client_socket);
#endif
        }
    }

    log.debug("Accept thread exiting");
}

SocketAddress TcpServer::boundAddress() const {
    if (listen_socket_ == kInvalidSocket) {
        return {};
    }

    sockaddr_in addr{};
    socklen_t addr_len = sizeof(addr);
    if (getsockname(listen_socket_, reinterpret_cast<sockaddr*>(&addr), &addr_len) != 0) {
        return {};
    }

    char ip_str[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &addr.sin_addr, ip_str, sizeof(ip_str));

    return SocketAddress{
        .host = ip_str,
        .port = ntohs(addr.sin_port)
    };
}

} // namespace sentrix::net
