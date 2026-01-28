// SPDX-License-Identifier: MIT
// SENTRIX - TCP Client Implementation

#include <sentrix/net/tcp_client.hpp>
#include <sentrix/logging/logger.hpp>
#include <cmath>
#include <random>

namespace sentrix::net {

namespace {
    logging::CategoryLogger log("net");

    // Queue capacity constants
    constexpr size_t kDefaultReceiveQueueCapacity = 4096;
    constexpr size_t kDefaultSendQueueCapacity = 1024;
}

// ============================================================================
// TcpClient Implementation
// ============================================================================

TcpClient::TcpClient(TcpClientConfig config)
    : config_(std::move(config))
    , frame_assembler_(config_.receive_buffer_size * 2)
    , receive_queue_(kDefaultReceiveQueueCapacity, queue::DropPolicy::DropOldest)
    , send_queue_(kDefaultSendQueueCapacity, queue::DropPolicy::Block)
    , receive_buffer_(config_.receive_buffer_size) {

    // Set up frame assembler callback
    frame_assembler_.setFrameCallback([this](framing::DataBlock block) {
        stats_.frames_received.fetch_add(1, std::memory_order_relaxed);
        stats_.setLastReceiveTime(std::chrono::steady_clock::now());

        // If a callback is set, use push mode (callback receives frames directly)
        // Otherwise, use pull mode (frames queued for later retrieval)
        std::function<void(framing::DataBlock)> callback;
        {
            std::lock_guard<std::mutex> lock(callbacks_mutex_);
            callback = callbacks_.on_frame_received;
        }
        if (callback) {
            try {
                callback(std::move(block));
            } catch (const std::exception& e) {
                log.errorf("Exception in frame callback: {}", e.what());
                stats_.callback_errors.fetch_add(1, std::memory_order_relaxed);
            } catch (...) {
                log.error("Unknown exception in frame callback");
                stats_.callback_errors.fetch_add(1, std::memory_order_relaxed);
            }
        } else {
            // No callback - queue for pull-based access
            if (!receive_queue_.tryPush(std::move(block))) {
                log.warn("Receive queue full, frame dropped");
            }
        }
    });
}

TcpClient::~TcpClient() {
    stop();
}

// ============================================================================
// Lifecycle
// ============================================================================

Result<void> TcpClient::start() {
    // Use compare_exchange to ensure only one thread can start the client
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true)) {
        return std::unexpected(Error(ErrorCode::InvalidState,
            "TcpClient is already running"));
    }

    if (config_.host.empty() || config_.port == 0) {
        running_.store(false);  // Revert since we're returning error
        return std::unexpected(Error(ErrorCode::InvalidConfiguration,
            "Host and port must be configured"));
    }

    log.infof("Starting TcpClient for {}:{}", config_.host, config_.port);

    stop_requested_.store(false);
    reconnect_attempts_ = 0;

    // Start I/O thread
    io_thread_ = std::thread(&TcpClient::ioThreadFunc, this);

    return {};
}

void TcpClient::stop() {
    // Use compare_exchange to ensure only one thread proceeds with shutdown
    bool expected = true;
    if (!running_.compare_exchange_strong(expected, false)) {
        return;  // Already stopped or being stopped by another thread
    }

    log.info("Stopping TcpClient...");

    stop_requested_.store(true);

    // Close socket to unblock any blocking reads
    socket_.disconnect();

    // Close queues to unblock any waiting threads
    receive_queue_.close();
    send_queue_.close();

    // Wait for I/O thread
    if (io_thread_.joinable()) {
        io_thread_.join();
    }

    setState(ConnectionState::Closed);

    log.info("TcpClient stopped");
}

// ============================================================================
// Data Transfer
// ============================================================================

Result<void> TcpClient::send(framing::DataBlock frame) {
    if (!running_.load()) {
        return std::unexpected(Error(ErrorCode::InvalidState,
            "TcpClient is not running"));
    }

    auto data = frame.takeData();
    return sendRaw(std::move(data));
}

Result<void> TcpClient::sendRaw(std::vector<uint8_t> data) {
    if (!running_.load()) {
        return std::unexpected(Error(ErrorCode::InvalidState,
            "TcpClient is not running"));
    }

    if (!send_queue_.push(std::move(data))) {
        return std::unexpected(Error(ErrorCode::QueueFull,
            "Send queue is full or closed"));
    }

    return {};
}

std::optional<framing::DataBlock> TcpClient::tryReceive() {
    return receive_queue_.tryPop();
}

std::optional<framing::DataBlock> TcpClient::receive(std::chrono::milliseconds timeout) {
    return receive_queue_.popFor(timeout);
}

std::vector<framing::DataBlock> TcpClient::receiveBatch(size_t max_count) {
    return receive_queue_.popBatch(max_count);
}

// ============================================================================
// Connection Management
// ============================================================================

void TcpClient::reconnect() {
    // Use CAS to atomically transition from Connected to Reconnecting
    // This prevents race conditions with the I/O thread
    ConnectionState expected = ConnectionState::Connected;
    if (state_.compare_exchange_strong(expected, ConnectionState::Reconnecting)) {
        socket_.disconnect();
        log.debug("Reconnection requested");
    }
}

void TcpClient::disconnect() {
    // Atomically transition to Disconnected state
    ConnectionState old_state = state_.exchange(ConnectionState::Disconnected);
    socket_.disconnect();
    if (old_state != ConnectionState::Disconnected) {
        log.debug("Disconnection requested");
    }
}

// ============================================================================
// I/O Thread
// ============================================================================

void TcpClient::ioThreadFunc() {
    log.debug("I/O thread started");

    while (!stop_requested_.load()) {
        ConnectionState current_state = state_.load();

        switch (current_state) {
            case ConnectionState::Disconnected:
            case ConnectionState::Reconnecting: {
                // Attempt to connect
                auto result = tryConnect();
                if (result) {
                    setState(ConnectionState::Connected);
                    reconnect_attempts_ = 0;
                    stats_.setConnectedSince(std::chrono::steady_clock::now());
                } else {
                    // Connection failed
                    if (config_.auto_reconnect && !stop_requested_.load()) {
                        auto delay = calculateReconnectDelay();
                        log.infof("Reconnecting in {} ms...", delay.count());
                        std::this_thread::sleep_for(delay);
                    } else {
                        // No auto-reconnect, just wait a bit
                        std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    }
                }
                break;
            }

            case ConnectionState::Connected: {
                // Process I/O - read as fast as possible when data is available
                // The poll in processReceive() handles waiting when no data
                processReceive();
                processSend();
                break;
            }

            case ConnectionState::Connecting:
            case ConnectionState::Closing:
            case ConnectionState::Closed:
                // Wait for state change
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                break;
        }
    }

    // Clean up
    socket_.disconnect();
    log.debug("I/O thread exiting");
}

Result<void> TcpClient::tryConnect() {
    setState(ConnectionState::Connecting);
    stats_.connection_attempts.fetch_add(1, std::memory_order_relaxed);

    log.infof("Connecting to {}:{}...", config_.host, config_.port);

    auto result = socket_.connect(config_.host, config_.port, config_.connect_timeout);

    if (!result) {
        stats_.connection_failures.fetch_add(1, std::memory_order_relaxed);
        reconnect_attempts_++;
        last_reconnect_attempt_ = std::chrono::steady_clock::now();

        log.warnf("Connection failed: {}", result.error().message());

        {
            std::lock_guard<std::mutex> lock(callbacks_mutex_);
            if (callbacks_.on_error) {
                callbacks_.on_error(result.error());
            }
        }

        setState(ConnectionState::Disconnected);
        return result;
    }

    // Apply socket options
    auto opts_result = socket_.setOptions(config_.socket_options);
    if (!opts_result) {
        log.warnf("Failed to set socket options: {}", opts_result.error().message());
    }

    // Set receive timeout for non-blocking behavior
    (void)socket_.setReceiveTimeout(config_.read_timeout);

    log.infof("Connected to {}:{}", config_.host, config_.port);

    return {};
}

void TcpClient::handleDisconnect() {
    stats_.disconnections.fetch_add(1, std::memory_order_relaxed);

    log.warn("Connection lost");

    socket_.disconnect();
    frame_assembler_.reset();

    if (config_.auto_reconnect) {
        setState(ConnectionState::Reconnecting);
    } else {
        setState(ConnectionState::Disconnected);
    }
}

std::chrono::milliseconds TcpClient::calculateReconnectDelay() {
    // Exponential backoff with jitter
    double base = static_cast<double>(config_.reconnect_initial_delay.count());
    double max_delay = static_cast<double>(config_.reconnect_max_delay.count());

    // Cap exponent to prevent floating-point overflow (2^30 is already huge)
    constexpr size_t kMaxExponent = 30;
    size_t capped_attempts = std::min(reconnect_attempts_, kMaxExponent);

    double multiplier = std::pow(config_.reconnect_backoff_multiplier,
                                  static_cast<double>(capped_attempts));
    double delay = base * multiplier;

    // Handle overflow/infinity - fall back to max delay
    if (!std::isfinite(delay) || delay > max_delay) {
        delay = max_delay;
    }

    // Add jitter
    if (config_.reconnect_jitter > 0) {
        // Use a combination of random_device, time, and thread ID for seeding
        // This provides better entropy on platforms where random_device may be deterministic
        // (e.g., some MinGW implementations)
        static thread_local std::mt19937 rng([]() -> std::mt19937::result_type {
            std::random_device rd;
            std::mt19937::result_type seed = rd();
            // Mix in time and thread ID for additional entropy
            // Use modulo to safely narrow the values
            auto time_val = static_cast<uint64_t>(
                std::chrono::steady_clock::now().time_since_epoch().count());
            auto thread_val = static_cast<uint64_t>(
                std::hash<std::thread::id>{}(std::this_thread::get_id()));
            seed ^= static_cast<std::mt19937::result_type>(time_val & 0xFFFFFFFFu);
            seed ^= static_cast<std::mt19937::result_type>(thread_val & 0xFFFFFFFFu);
            return seed;
        }());
        std::uniform_real_distribution<double> dist(
            1.0 - config_.reconnect_jitter,
            1.0 + config_.reconnect_jitter
        );
        delay *= dist(rng);
    }

    return std::chrono::milliseconds(static_cast<long long>(delay));
}

void TcpClient::processReceive() {
    // Check if data is available (short timeout for high throughput)
    auto has_data = socket_.hasData(std::chrono::milliseconds(1));
    if (!has_data || !*has_data) {
        return;
    }

    // Receive data
    auto result = socket_.receive(receive_buffer_);

    if (!result) {
        if (result.error().code() == ErrorCode::Timeout) {
            // Timeout is normal, just return
            return;
        }

        // Connection error
        log.warnf("Receive error: {}", result.error().message());
        handleDisconnect();
        return;
    }

    size_t bytes_received = *result;
    if (bytes_received == 0) {
        // Connection closed by peer
        log.info("Connection closed by peer");
        handleDisconnect();
        return;
    }

    stats_.bytes_received.fetch_add(bytes_received, std::memory_order_relaxed);

    // Feed to frame assembler
    std::span<const uint8_t> data(receive_buffer_.data(), bytes_received);
    frame_assembler_.feed(data);
}

void TcpClient::processSend() {
    // First, try to send any pending data from a previous failed send
    if (!pending_send_.empty()) {
        auto result = socket_.sendAll(pending_send_);
        if (!result) {
            // Still failing, keep pending_send_ for next attempt
            if (result.error().isConnectionError()) {
                handleDisconnect();
            }
            return;
        }
        stats_.bytes_sent.fetch_add(pending_send_.size(), std::memory_order_relaxed);
        stats_.frames_sent.fetch_add(1, std::memory_order_relaxed);
        pending_send_.clear();
    }

    // Try to get new data to send
    auto data = send_queue_.tryPop();
    if (!data) {
        return;
    }

    // Send the data
    auto result = socket_.sendAll(*data);

    if (!result) {
        log.warnf("Send error: {}", result.error().message());

        // Save data for retry on reconnection
        pending_send_ = std::move(*data);

        {
            std::lock_guard<std::mutex> lock(callbacks_mutex_);
            if (callbacks_.on_error) {
                callbacks_.on_error(result.error());
            }
        }

        // If it's a connection error, handle disconnect
        if (result.error().isConnectionError()) {
            handleDisconnect();
        }
        return;
    }

    stats_.bytes_sent.fetch_add(data->size(), std::memory_order_relaxed);
    stats_.frames_sent.fetch_add(1, std::memory_order_relaxed);
}

void TcpClient::setState(ConnectionState new_state) {
    ConnectionState old_state = state_.exchange(new_state);

    if (old_state != new_state) {
        log.debugf("Connection state: {} -> {}",
                   connectionStateToString(old_state),
                   connectionStateToString(new_state));

        std::lock_guard<std::mutex> lock(callbacks_mutex_);
        if (callbacks_.on_state_change) {
            callbacks_.on_state_change(old_state, new_state);
        }
    }
}

} // namespace sentrix::net
