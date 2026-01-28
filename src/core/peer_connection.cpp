// SPDX-License-Identifier: MIT
// SENTRIX - Per-Peer Connection Implementation

#include <sentrix/core/peer_connection.hpp>
#include <sentrix/logging/logger.hpp>
#include <format>

namespace sentrix {

namespace {
    logging::CategoryLogger log("peer");
}

// ============================================================================
// PeerConnection Implementation
// ============================================================================

PeerConnection::PeerConnection(const PeerConfig& config)
    : id_(PeerId::fromConfig(config.name, config.host, config.port))
    , is_outbound_(true)
    , encode_profile_(config.encode_profile)
    , decode_profile_(config.decode_profile)
    , config_(config)
    , send_queue_(1024, queue::DropPolicy::Block)
    , receive_buffer_(65536) {

    state_.id = id_;
}

PeerConnection::PeerConnection(net::Socket accepted_socket, const net::SocketAddress& remote_addr)
    : id_(PeerId::generate(remote_addr.toString()))
    , is_outbound_(false)
    , accepted_socket_(std::move(accepted_socket))
    , send_queue_(1024, queue::DropPolicy::Block)
    , receive_buffer_(65536) {

    state_.id = id_;
}

PeerConnection::~PeerConnection() {
    stop();
}

Result<void> PeerConnection::start() {
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true)) {
        return std::unexpected(Error(ErrorCode::InvalidState,
            "Peer connection is already running"));
    }

    stop_requested_.store(false);

    if (is_outbound_) {
        // Create TcpClient for outbound connection
        net::TcpClientConfig tcp_config;
        tcp_config.host = config_.host;
        tcp_config.port = config_.port;
        tcp_config.connect_timeout = config_.connect_timeout;
        tcp_config.read_timeout = config_.read_timeout;
        tcp_config.auto_reconnect = config_.auto_reconnect;
        tcp_config.reconnect_initial_delay = config_.reconnect_initial_delay;
        tcp_config.reconnect_max_delay = config_.reconnect_max_delay;

        tcp_client_ = std::make_unique<net::TcpClient>(tcp_config);
        setupTcpClientCallbacks();

        auto result = tcp_client_->start();
        if (!result) {
            running_.store(false);
            tcp_client_.reset();
            return result;
        }

        log.infof("Started outbound connection to peer '{}' ({})", id_.name(), id_.endpoint());
    } else {
        // For inbound connections, start I/O thread to handle the accepted socket
        setState(net::ConnectionState::Connected);
        state_.connected_since = std::chrono::steady_clock::now();

        io_thread_ = std::thread(&PeerConnection::ioThreadFunc, this);

        log.infof("Started inbound connection from peer '{}' ({})", id_.name(), id_.endpoint());
    }

    return {};
}

void PeerConnection::stop() {
    bool expected = true;
    if (!running_.compare_exchange_strong(expected, false)) {
        return;
    }

    log.debugf("Stopping peer connection '{}'", id_.name());

    stop_requested_.store(true);

    if (is_outbound_) {
        if (tcp_client_) {
            tcp_client_->stop();
            tcp_client_.reset();
        }
    } else {
        // Close the socket to unblock I/O
        accepted_socket_.disconnect();
        send_queue_.close();

        if (io_thread_.joinable()) {
            io_thread_.join();
        }
    }

    log.infof("Stopped peer connection '{}'", id_.name());
}

bool PeerConnection::isConnected() const noexcept {
    if (is_outbound_) {
        return tcp_client_ && tcp_client_->isConnected();
    }
    return accepted_socket_.isConnected();
}

void PeerConnection::setCallbacks(PeerConnectionCallbacks callbacks) {
    std::lock_guard lock(callbacks_mutex_);
    callbacks_ = std::move(callbacks);
}

Result<void> PeerConnection::send(framing::DataBlock block) {
    auto data = block.data();
    return sendRaw(std::vector<uint8_t>(data.begin(), data.end()));
}

Result<void> PeerConnection::sendRaw(std::vector<uint8_t> data) {
    if (!running_.load()) {
        return std::unexpected(Error(ErrorCode::InvalidState,
            "Peer connection is not running"));
    }

    if (is_outbound_) {
        if (!tcp_client_) {
            return std::unexpected(Error(ErrorCode::InvalidState,
                "TCP client not initialized"));
        }
        auto result = tcp_client_->sendRaw(std::move(data));
        if (result) {
            state_.messages_sent.fetch_add(1, std::memory_order_relaxed);
        }
        return result;
    } else {
        // For inbound, queue the data for the I/O thread
        if (!send_queue_.tryPush(std::move(data))) {
            return std::unexpected(Error(ErrorCode::QueueFull,
                "Send queue full"));
        }
        state_.messages_sent.fetch_add(1, std::memory_order_relaxed);
        return {};
    }
}

void PeerConnection::setupTcpClientCallbacks() {
    tcp_client_->setCallbacks({
        .on_state_change = [this](net::ConnectionState old_state, net::ConnectionState new_state) {
            setState(new_state);
            if (new_state == net::ConnectionState::Connected) {
                state_.connected_since = std::chrono::steady_clock::now();
            }
            notifyStateChange(old_state, new_state);
        },
        .on_frame_received = [this](framing::DataBlock block) {
            state_.messages_received.fetch_add(1, std::memory_order_relaxed);
            notifyFrameReceived(std::move(block));
        },
        .on_error = [this](const Error& error) {
            notifyError(error);
        }
    });
}

void PeerConnection::ioThreadFunc() {
    log.debugf("I/O thread started for peer '{}'", id_.name());

    while (!stop_requested_.load()) {
        // Process incoming data
        processReceive();

        // Process outgoing data
        processSend();

        // Small sleep to prevent busy loop
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    log.debugf("I/O thread exiting for peer '{}'", id_.name());
}

void PeerConnection::processReceive() {
    if (!accepted_socket_.isConnected()) {
        return;
    }

    // Check if data is available (non-blocking)
    auto has_data = accepted_socket_.hasData(std::chrono::milliseconds(10));
    if (!has_data || !*has_data) {
        return;
    }

    // Receive data
    auto result = accepted_socket_.receive(receive_buffer_);
    if (!result) {
        if (result.error().code() != ErrorCode::Timeout) {
            notifyError(result.error());
            setState(net::ConnectionState::Disconnected);
        }
        return;
    }

    size_t bytes_received = *result;
    if (bytes_received == 0) {
        // Connection closed by peer
        log.infof("Peer '{}' closed connection", id_.name());
        setState(net::ConnectionState::Disconnected);
        notifyStateChange(net::ConnectionState::Connected, net::ConnectionState::Disconnected);
        return;
    }

    state_.bytes_received.fetch_add(bytes_received, std::memory_order_relaxed);

    // Feed data to frame assembler
    std::span<const uint8_t> data(receive_buffer_.data(), bytes_received);
    frame_assembler_.feed(data);

    // Get completed frames
    auto frames = frame_assembler_.takeFrames();
    for (auto& frame : frames) {
        state_.messages_received.fetch_add(1, std::memory_order_relaxed);
        notifyFrameReceived(std::move(frame));
    }
}

void PeerConnection::processSend() {
    if (!accepted_socket_.isConnected()) {
        return;
    }

    // Try to get data from send queue (non-blocking)
    auto data = send_queue_.tryPop();
    if (!data) {
        return;
    }

    // Send the data
    auto result = accepted_socket_.sendAll(*data);
    if (!result) {
        notifyError(result.error());
        // Put data back in queue? For now, just log the error
        log.warnf("Failed to send to peer '{}': {}", id_.name(), result.error().message());
    } else {
        state_.bytes_sent.fetch_add(data->size(), std::memory_order_relaxed);
    }
}

void PeerConnection::setState(net::ConnectionState new_state) {
    state_.connection_state = new_state;
}

void PeerConnection::notifyStateChange(net::ConnectionState old_state, net::ConnectionState new_state) {
    PeerConnectionCallbacks cbs;
    {
        std::lock_guard lock(callbacks_mutex_);
        cbs = callbacks_;
    }

    if (cbs.on_state_change) {
        try {
            cbs.on_state_change(id_, old_state, new_state);
        } catch (const std::exception& e) {
            log.errorf("Exception in state change callback for peer '{}': {}",
                       id_.name(), e.what());
        }
    }
}

void PeerConnection::notifyError(const Error& error) {
    PeerConnectionCallbacks cbs;
    {
        std::lock_guard lock(callbacks_mutex_);
        cbs = callbacks_;
    }

    if (cbs.on_error) {
        try {
            cbs.on_error(id_, error);
        } catch (const std::exception& e) {
            log.errorf("Exception in error callback for peer '{}': {}",
                       id_.name(), e.what());
        }
    }
}

void PeerConnection::notifyFrameReceived(framing::DataBlock block) {
    PeerConnectionCallbacks cbs;
    {
        std::lock_guard lock(callbacks_mutex_);
        cbs = callbacks_;
    }

    if (cbs.on_frame_received) {
        try {
            cbs.on_frame_received(id_, std::move(block));
        } catch (const std::exception& e) {
            log.errorf("Exception in frame received callback for peer '{}': {}",
                       id_.name(), e.what());
        }
    }
}

} // namespace sentrix
