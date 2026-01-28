// SPDX-License-Identifier: MIT
// SENTRIX - Main Transceiver Implementation

#include <sentrix/core/transceiver.hpp>
#include <sentrix/codec/field_id.hpp>
#include <sentrix/framing/frame_builder.hpp>
#include <sentrix/logging/logger.hpp>

namespace sentrix {

namespace {
    logging::CategoryLogger log("transceiver");
}

// ============================================================================
// Transceiver Implementation
// ============================================================================

Transceiver::Transceiver(TransceiverConfig config)
    : config_(std::move(config))
    , registry_(codec::CategoryRegistry::instance())
    , message_queue_(config_.receive_queue_capacity, config_.drop_policy)
    , send_queue_(config_.transmit_queue_capacity, queue::DropPolicy::Block) {

    stats_.start_time = std::chrono::steady_clock::now();

    // Initialize enabled categories
    if (config_.enabled_categories.empty()) {
        // Enable all registered categories by default
        // Set flag so isCategoryEnabled knows to accept all categories
        all_categories_enabled_ = true;
        for (auto cat : registry_.registeredCategories()) {
            enabled_categories_.insert(cat);
        }
    } else {
        all_categories_enabled_ = false;
        for (auto cat : config_.enabled_categories) {
            enabled_categories_.insert(cat);
        }
    }
}

Transceiver::~Transceiver() {
    stop();
}

// ============================================================================
// Lifecycle
// ============================================================================

Result<void> Transceiver::start() {
    // Use compare_exchange to prevent TOCTOU race condition
    // This ensures only one thread can start the transceiver
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true)) {
        return std::unexpected(Error(ErrorCode::InvalidState,
            "Transceiver is already running"));
    }

    // From this point, we own the "running" state and must clean up on failure
    auto cleanup_on_failure = [this]() {
        running_.store(false);
    };

    log.info("Starting SENTRIX...");

    // Initialize codec cache for lock-free lookups
    codec_cache_ = std::make_unique<codec::CodecCache>(registry_);

    stop_requested_.store(false);

    // Detect mode and start accordingly
    if (config_.isMultiPeerMode()) {
        log.info("Starting in MULTI-PEER mode");
        startMultiPeerMode();
        log.infof("Transceiver started with {} configured peer(s), server {}",
                  config_.peers.size(),
                  config_.server.isEnabled() ? "enabled" : "disabled");
    } else {
        // Legacy single-peer mode (always single-threaded for guaranteed ordering)
        log.info("Starting in SINGLE-PEER mode");

        // Initialize frame queue
        frame_queue_ = std::make_unique<queue::BoundedQueue<framing::DataBlock>>(
            config_.receive_queue_capacity,
            config_.drop_policy);

        // Create TCP client
        auto tcp_config = config_.toTcpConfig();
        tcp_client_ = std::make_unique<net::TcpClient>(tcp_config);

        // Set up TCP client callbacks
        tcp_client_->setCallbacks({
            .on_state_change = [this](net::ConnectionState old_state,
                                       net::ConnectionState new_state) {
                notifyStateChange(old_state, new_state);
            },
            .on_frame_received = [this](framing::DataBlock block) {
                onFrameReceived(std::move(block));
            },
            .on_error = [this](const Error& error) {
                notifyError(error);
            }
        });

        // Start TCP client
        auto tcp_result = tcp_client_->start();
        if (!tcp_result) {
            log.errorf("Failed to start TCP client: {}", tcp_result.error().message());
            cleanup_on_failure();
            return tcp_result;
        }

        // Bind connection for peer codec manager (if set)
        {
            std::unique_lock lock(peer_codec_mutex_);
            if (peer_codec_manager_) {
                auto ctx = peer_codec_manager_->bindConnection(config_.host, config_.port);
                endpoint_ctx_ = std::make_shared<const codec::EndpointContext>(std::move(ctx));
                log.debugf("Bound peer codec context: encode='{}', decode='{}'",
                           endpoint_ctx_->encode_profile, endpoint_ctx_->decode_profile);
            }
        }

        // Start single worker thread
        worker_threads_.emplace_back(&Transceiver::workerThreadFunc, this, 0);

        log.info("Transceiver started");
    }

    return {};
}

void Transceiver::stop() {
    // Use compare_exchange to ensure only one thread proceeds with shutdown
    bool expected = true;
    if (!running_.compare_exchange_strong(expected, false)) {
        return;  // Already stopped or being stopped by another thread
    }

    log.info("Stopping transceiver...");

    stop_requested_.store(true);

    // Acquire exclusive lock to wait for pending sends to complete
    std::unique_lock lock(send_mutex_);

    if (config_.isMultiPeerMode()) {
        stopMultiPeerMode();
    } else {
        // Stop TCP client first (single-peer mode)
        if (tcp_client_) {
            tcp_client_->stop();
        }

        // Close frame queue
        if (frame_queue_) {
            frame_queue_->close();
        }

        // Wait for worker threads with timeout
        constexpr auto kWorkerJoinTimeout = std::chrono::seconds(5);
        auto join_deadline = std::chrono::steady_clock::now() + kWorkerJoinTimeout;

        for (auto& thread : worker_threads_) {
            if (thread.joinable()) {
                auto now = std::chrono::steady_clock::now();
                if (now >= join_deadline) {
                    log.warn("Worker thread join timeout exceeded, thread may be stuck");
                }
                thread.join();
            }
        }
        worker_threads_.clear();
    }

    // Close common queues
    message_queue_.close();
    send_queue_.close();

    // Clean up codec cache
    codec_cache_.reset();

    log.info("Transceiver stopped");
}

bool Transceiver::isConnected() const noexcept {
    if (config_.isMultiPeerMode()) {
        // In multi-peer mode, connected if at least one peer is connected
        std::shared_lock lock(peers_mutex_);
        for (const auto& [peer_id, conn] : peers_) {
            if (conn->isConnected()) {
                return true;
            }
        }
        return false;
    }
    return tcp_client_ && tcp_client_->isConnected();
}

// ============================================================================
// Handler Registration
// ============================================================================

void Transceiver::setHandler(std::shared_ptr<IMessageHandler> handler) {
    std::lock_guard lock(handler_mutex_);
    handler_ = std::move(handler);
}

void Transceiver::clearHandler() {
    std::lock_guard lock(handler_mutex_);
    handler_.reset();
}

// ============================================================================
// IMessageSource Implementation
// ============================================================================

std::optional<codec::Message> Transceiver::tryReceive() {
    return message_queue_.tryPop();
}

std::optional<codec::Message> Transceiver::receive(std::chrono::milliseconds timeout) {
    return message_queue_.popFor(timeout);
}

std::vector<codec::Message> Transceiver::receiveBatch(size_t max_count,
                                                       std::chrono::milliseconds timeout) {
    return message_queue_.popBatchFor(max_count, timeout);
}

// ============================================================================
// IMessageSink Implementation
// ============================================================================

Result<void> Transceiver::send(codec::Message message) {
    // Shared lock allows concurrent sends but blocks stop()
    std::shared_lock lock(send_mutex_);

    if (!running_.load()) {
        return std::unexpected(Error(ErrorCode::InvalidState,
            "Transceiver is not running"));
    }

    if (config_.isMultiPeerMode()) {
        // In multi-peer mode, broadcast to all connected peers
        return broadcast(std::move(message));
    }

    // Single-peer mode: send via TCP client
    auto frame_result = encodeMessage(message);
    if (!frame_result) {
        stats_.encode_errors.fetch_add(1, std::memory_order_relaxed);
        return std::unexpected(frame_result.error());
    }

    auto send_result = tcp_client_->send(std::move(*frame_result));
    if (!send_result) {
        return send_result;
    }

    stats_.messages_sent.fetch_add(1, std::memory_order_relaxed);
    return {};
}

// ============================================================================
// Category Management
// ============================================================================

codec::CategoryRegistry& Transceiver::registry() noexcept {
    return registry_;
}

const codec::CategoryRegistry& Transceiver::registry() const noexcept {
    return registry_;
}

void Transceiver::setCodecResolver(codec::CodecResolver resolver) {
    std::lock_guard lock(resolver_mutex_);
    codec_resolver_ = std::move(resolver);
}

void Transceiver::clearCodecResolver() {
    std::lock_guard lock(resolver_mutex_);
    codec_resolver_ = nullptr;
}

bool Transceiver::hasCodecResolver() const noexcept {
    std::lock_guard lock(resolver_mutex_);
    return codec_resolver_ != nullptr;
}

bool Transceiver::setPeerCodecManager(std::shared_ptr<codec::PeerCodecManager> manager) {
    if (running_.load()) {
        log.warn("Cannot set peer codec manager while transceiver is running");
        return false;
    }

    std::unique_lock lock(peer_codec_mutex_);
    peer_codec_manager_ = std::move(manager);
    return true;
}

bool Transceiver::clearPeerCodecManager() {
    if (running_.load()) {
        log.warn("Cannot clear peer codec manager while transceiver is running");
        return false;
    }

    std::unique_lock lock(peer_codec_mutex_);
    peer_codec_manager_.reset();
    endpoint_ctx_.reset();
    return true;
}

codec::PeerCodecManager* Transceiver::peerCodecManager() const noexcept {
    std::shared_lock lock(peer_codec_mutex_);
    return peer_codec_manager_.get();
}

bool Transceiver::refreshEndpointContext() {
    if (running_.load()) {
        log.warn("Cannot refresh endpoint context while transceiver is running");
        return false;
    }

    std::unique_lock lock(peer_codec_mutex_);
    if (!peer_codec_manager_) {
        return false;
    }

    // Re-resolve profiles from current bindings
    auto ctx = peer_codec_manager_->bindConnection(config_.host, config_.port);
    endpoint_ctx_ = std::make_shared<const codec::EndpointContext>(std::move(ctx));

    log.debugf("Refreshed peer codec context: encode='{}', decode='{}'",
               endpoint_ctx_->encode_profile, endpoint_ctx_->decode_profile);
    return true;
}

codec::ICategoryCodec* Transceiver::resolveCodec(Category cat, bool is_encode) {
    // Priority 1: Peer codec manager (if set and has endpoint context)
    {
        std::shared_lock lock(peer_codec_mutex_);
        if (peer_codec_manager_ && endpoint_ctx_) {
            return peer_codec_manager_->resolve(cat, is_encode, *endpoint_ctx_);
        }
    }

    // Check custom resolver first
    {
        std::lock_guard lock(resolver_mutex_);
        if (codec_resolver_) {
            return codec_resolver_(cat);
        }
    }
    // Use codec cache for lock-free lookup (falls back to registry on cache miss)
    if (codec_cache_) {
        return codec_cache_->get(cat);
    }
    // Fall back to default registry
    return registry_.getCodec(cat);
}

void Transceiver::enableCategory(Category cat) {
    std::unique_lock lock(categories_mutex_);
    enabled_categories_.insert(cat);
}

void Transceiver::disableCategory(Category cat) {
    std::unique_lock lock(categories_mutex_);
    // Clear the "all enabled" flag so that disabling has effect
    // This transitions from "all categories mode" to "explicit set mode"
    all_categories_enabled_ = false;
    enabled_categories_.erase(cat);
}

bool Transceiver::isCategoryEnabled(Category cat) const {
    std::shared_lock lock(categories_mutex_);
    // If config had empty enabled_categories, all registered categories are enabled
    // This flag ensures that disabling all categories doesn't accidentally re-enable all
    if (all_categories_enabled_) {
        return true;  // Accept all categories when in "all enabled" mode
    }
    // Otherwise, only categories explicitly in the set are enabled
    return enabled_categories_.contains(cat);
}

// ============================================================================
// Category Subscription API
// ============================================================================

void Transceiver::setCategoryHandler(Category cat, CategoryHandler handler) {
    {
        std::unique_lock lock(handlers_mutex_);
        category_handlers_[cat] = std::move(handler);
    }

    // Create category queue if it doesn't exist
    {
        std::unique_lock lock(category_queues_mutex_);
        if (!category_queues_.contains(cat)) {
            category_queues_[cat] = std::make_unique<queue::BoundedQueue<codec::Message>>(
                config_.receive_queue_capacity / 8, config_.drop_policy);
        }
    }
}

void Transceiver::clearCategoryHandler(Category cat) {
    std::unique_lock lock(handlers_mutex_);
    category_handlers_.erase(cat);
}

bool Transceiver::hasCategoryHandler(Category cat) const {
    std::shared_lock lock(handlers_mutex_);
    return category_handlers_.contains(cat);
}

void Transceiver::dispatchToHandler(Category cat, const codec::Message& msg) {
    CategoryHandler handler;
    {
        std::shared_lock lock(handlers_mutex_);
        auto it = category_handlers_.find(cat);
        if (it == category_handlers_.end()) {
            return;  // No handler for this category
        }
        handler = it->second;  // Copy handler to avoid holding lock during call
    }

    if (handler) {
        try {
            handler(msg);
        } catch (const std::exception& e) {
            log.errorf("Exception in category {} handler: {}", value(cat), e.what());
        }
    }
}

void Transceiver::pushToCategoryQueue(Category cat, const codec::Message& msg) {
    std::shared_lock lock(category_queues_mutex_);
    auto it = category_queues_.find(cat);
    if (it != category_queues_.end()) {
        // Copy the message for the category queue
        codec::Message msg_copy = msg;
        if (!it->second->tryPush(std::move(msg_copy))) {
            log.tracef("Category {} queue full, message dropped", value(cat));
        }
    }
}

std::optional<codec::Message> Transceiver::receiveFromCategory(
    Category cat, std::chrono::milliseconds timeout)
{
    queue::BoundedQueue<codec::Message>* queue_ptr = nullptr;
    {
        std::shared_lock lock(category_queues_mutex_);
        auto it = category_queues_.find(cat);
        if (it == category_queues_.end()) {
            return std::nullopt;
        }
        queue_ptr = it->second.get();
    }

    return queue_ptr->popFor(timeout);
}

std::vector<codec::Message> Transceiver::receiveBatchFromCategories(
    const std::unordered_set<Category>& categories,
    size_t max_count, std::chrono::milliseconds timeout)
{
    std::vector<codec::Message> result;
    result.reserve(max_count);

    auto deadline = std::chrono::steady_clock::now() + timeout;

    // Collect messages from all requested category queues
    for (Category cat : categories) {
        if (result.size() >= max_count) {
            break;
        }

        queue::BoundedQueue<codec::Message>* queue_ptr = nullptr;
        {
            std::shared_lock lock(category_queues_mutex_);
            auto it = category_queues_.find(cat);
            if (it == category_queues_.end()) {
                continue;
            }
            queue_ptr = it->second.get();
        }

        // Calculate remaining timeout
        auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            break;
        }
        auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now);

        // Try to get messages from this category
        size_t remaining_count = max_count - result.size();
        auto batch = queue_ptr->popBatchFor(remaining_count, remaining);
        for (auto& msg : batch) {
            result.push_back(std::move(msg));
        }
    }

    return result;
}

// ============================================================================
// Statistics
// ============================================================================

const net::TcpClientStats& Transceiver::networkStats() const {
    static net::TcpClientStats empty_stats;
    return tcp_client_ ? tcp_client_->stats() : empty_stats;
}

const queue::QueueStats& Transceiver::receiveQueueStats() const {
    return message_queue_.stats();
}

// ============================================================================
// New High-Performance I/O and Worker Threads
// ============================================================================

void Transceiver::onFrameReceived(framing::DataBlock block) {
    // Single-peer mode: All frames go to single worker thread (guaranteed ordering)
    if (!frame_queue_->push(std::move(block))) {
        stats_.messages_dropped.fetch_add(1, std::memory_order_relaxed);
        log.trace("Frame queue full, frame dropped");
    }
}

void Transceiver::workerThreadFunc(size_t /*thread_id*/) {
    log.debug("Worker thread started");

    while (!stop_requested_.load()) {
        // Pop frame from queue with timeout
        auto block = frame_queue_->popFor(std::chrono::milliseconds(100));

        if (block) {
            processFrame(std::move(*block));
        }
    }

    log.debug("Worker thread exiting");
}

void Transceiver::processFrame(framing::DataBlock block) {
    Category cat = block.category();

    // Pre-decode category filter (early exit for disabled categories)
    if (!isCategoryEnabled(cat)) {
        log.tracef("Ignoring frame for disabled CAT{:03d}", value(cat));
        return;
    }

    // Get codec from cache (lock-free in hot path!)
    codec::ICategoryCodec* codec = resolveCodec(cat, /*is_encode=*/false);
    if (!codec) {
        log.warnf("No codec registered for CAT{:03d}", value(cat));
        stats_.decode_errors.fetch_add(1, std::memory_order_relaxed);
        return;
    }

    // Capture receive time for all messages in this frame
    auto receive_time = std::chrono::steady_clock::now();

    // Decode the frame
    auto messages = codec->decodeBlock(block);
    if (!messages) {
        log.warnf("Failed to decode CAT{:03d} block: {}",
                  value(cat), messages.error().message());
        stats_.decode_errors.fetch_add(1, std::memory_order_relaxed);
        notifyError(messages.error());
        return;
    }

    // Process each message
    for (auto& msg : *messages) {
        // Assign sequence number (monotonically increasing, unique per transceiver)
        // This allows users to reconstruct original order if using Parallel mode
        msg.setSequence(sequence_counter_.fetch_add(1, std::memory_order_relaxed));
        msg.setReceiveTime(receive_time);

        stats_.messages_received.fetch_add(1, std::memory_order_relaxed);

        // Update per-category count and last message time (lock-free!)
        stats_.incrementCategoryCount(cat);

        // Dispatch to category-specific handler (push mode per-category)
        dispatchToHandler(cat, msg);

        // Notify general handler (push mode)
        notifyHandler(msg);

        // Push to category-specific queue (pull mode per-category)
        pushToCategoryQueue(cat, msg);

        // Queue for general pull-based access
        if (!message_queue_.tryPush(std::move(msg))) {
            stats_.messages_dropped.fetch_add(1, std::memory_order_relaxed);
            log.trace("Message queue full, message dropped");
        }
    }
}

Result<framing::DataBlock> Transceiver::encodeMessage(const codec::Message& message) {
    // Use custom resolver if set, otherwise fall back to registry
    const codec::ICategoryCodec* codec = resolveCodec(message.category(), /*is_encode=*/true);
    if (!codec) {
        return std::unexpected(Error(ErrorCode::CodecNotRegistered,
            std::format("No codec for CAT{:03d}", value(message.category()))));
    }

    auto record = codec->encode(message);
    if (!record) {
        return std::unexpected(record.error());
    }

    // Build frame from single record
    framing::FrameBuilder builder(message.category());
    auto add_result = builder.addRecord(*record);
    if (!add_result) {
        return std::unexpected(add_result.error());
    }

    return builder.build();
}

void Transceiver::notifyHandler(const codec::Message& message) {
    std::shared_ptr<IMessageHandler> handler;
    {
        std::lock_guard lock(handler_mutex_);
        handler = handler_;
    }

    if (handler) {
        try {
            handler->onMessage(message);
        } catch (const std::exception& e) {
            log.errorf("Exception in message handler: {}", e.what());
        }
    }
}

void Transceiver::notifyError(const Error& error) {
    std::shared_ptr<IMessageHandler> handler;
    {
        std::lock_guard lock(handler_mutex_);
        handler = handler_;
    }

    if (handler) {
        try {
            handler->onError(error);
        } catch (const std::exception& e) {
            log.errorf("Exception in error handler: {}", e.what());
        }
    }
}

void Transceiver::notifyStateChange(net::ConnectionState old_state,
                                    net::ConnectionState new_state) {
    std::shared_ptr<IMessageHandler> handler;
    {
        std::lock_guard lock(handler_mutex_);
        handler = handler_;
    }

    if (handler) {
        try {
            handler->onConnectionStateChange(old_state, new_state);
        } catch (const std::exception& e) {
            log.errorf("Exception in state change handler: {}", e.what());
        }
    }

    if (new_state == net::ConnectionState::Connected) {
        log.info("Connected to ASTERIX peer");
    } else if (new_state == net::ConnectionState::Disconnected) {
        log.warn("Disconnected from ASTERIX peer");
        stats_.connection_errors.fetch_add(1, std::memory_order_relaxed);
    }
}

// ============================================================================
// Multi-Peer Mode Implementation
// ============================================================================

const PeerInfo& PeerInfo::defaultPeer() {
    static PeerInfo default_peer{};
    return default_peer;
}

void Transceiver::startMultiPeerMode() {
    // Setup automatic codec manager if configured
    if (config_.codec_manager.enabled) {
        setupAutomaticCodecManager();
    }

    // Start TCP server if configured
    if (config_.server.isEnabled()) {
        net::TcpServerConfig server_config;
        server_config.bind_address = config_.server.bind_address;
        server_config.bind_port = config_.server.bind_port;
        server_config.max_connections = config_.server.max_connections;

        server_ = std::make_unique<net::TcpServer>(server_config);
        server_->setCallbacks({
            .on_connection_accepted = [this](net::Socket socket, const net::SocketAddress& addr) {
                // Create peer connection from accepted socket
                auto peer_conn = std::make_unique<PeerConnection>(std::move(socket), addr);
                PeerId peer_id = peer_conn->id();

                peer_conn->setCallbacks({
                    .on_frame_received = [this, peer_id](const PeerId&, framing::DataBlock block) {
                        onPeerFrameReceived(peer_id, std::move(block));
                    },
                    .on_state_change = [this, peer_id](const PeerId&, net::ConnectionState old_state,
                                                       net::ConnectionState new_state) {
                        if (new_state == net::ConnectionState::Disconnected) {
                            onPeerDisconnected(peer_id);
                        }
                        // Notify user handler of state change (same as outbound peers)
                        auto info = buildPeerInfo(peer_id);
                        notifyPeerStateChange(info, old_state, new_state);
                    },
                    .on_error = [this, peer_id](const PeerId&, const Error& error) {
                        onPeerError(peer_id, error);
                    }
                });

                auto result = peer_conn->start();
                if (result) {
                    std::unique_lock lock(peers_mutex_);
                    peers_[peer_id] = std::move(peer_conn);
                    lock.unlock();
                    onPeerConnected(peer_id);
                } else {
                    log.errorf("Failed to start accepted peer connection: {}",
                               result.error().message());
                }
            },
            .on_error = [this](const Error& error) {
                log.errorf("Server error: {}", error.message());
            }
        });

        auto server_result = server_->start();
        if (!server_result) {
            log.errorf("Failed to start TCP server: {}", server_result.error().message());
        } else {
            log.infof("TCP server started on port {}", server_->boundPort());
        }
    }

    // Start outbound peer connections
    for (const auto& peer_config : config_.peers) {
        auto peer_conn = std::make_unique<PeerConnection>(peer_config);
        PeerId peer_id = peer_conn->id();

        peer_conn->setCallbacks({
            .on_frame_received = [this, peer_id](const PeerId&, framing::DataBlock block) {
                onPeerFrameReceived(peer_id, std::move(block));
            },
            .on_state_change = [this, peer_id](const PeerId&, net::ConnectionState old_state,
                                               net::ConnectionState new_state) {
                if (new_state == net::ConnectionState::Connected) {
                    onPeerConnected(peer_id);
                } else if (new_state == net::ConnectionState::Disconnected) {
                    onPeerDisconnected(peer_id);
                }
                auto info = buildPeerInfo(peer_id);
                notifyPeerStateChange(info, old_state, new_state);
            },
            .on_error = [this, peer_id](const PeerId&, const Error& error) {
                onPeerError(peer_id, error);
            }
        });

        auto result = peer_conn->start();
        if (!result) {
            log.errorf("Failed to start peer '{}' connection: {}",
                       peer_config.name, result.error().message());
            continue;  // Don't add failed peers to the map
        }

        std::unique_lock lock(peers_mutex_);
        peers_[peer_id] = std::move(peer_conn);
    }
}

void Transceiver::stopMultiPeerMode() {
    // Stop server
    if (server_) {
        server_->stop();
        server_.reset();
    }

    // Stop all peer workers first
    {
        std::unique_lock lock(peer_workers_mutex_);
        for (auto& [peer_id, ctx] : peer_workers_) {
            ctx->active.store(false);
            ctx->receive_queue.close();
        }
    }

    // Wait for worker threads
    {
        std::unique_lock lock(peer_workers_mutex_);
        for (auto& [peer_id, ctx] : peer_workers_) {
            if (ctx->worker_thread.joinable()) {
                ctx->worker_thread.join();
            }
        }
        peer_workers_.clear();
    }

    // Stop all peer connections
    {
        std::unique_lock lock(peers_mutex_);
        for (auto& [peer_id, conn] : peers_) {
            conn->stop();
        }
        peers_.clear();
    }

    // Clean up peer queues
    {
        std::unique_lock lock(peer_queues_mutex_);
        peer_message_queues_.clear();
    }

    {
        std::unique_lock lock(peer_category_queues_mutex_);
        peer_category_queues_.clear();
    }

    // Clean up auto codec manager
    auto_codec_manager_.reset();
    owned_custom_registry_.reset();
}

void Transceiver::setupAutomaticCodecManager() {
    // Create custom registry if not provided
    if (!config_.codec_manager.custom_registry) {
        owned_custom_registry_ = std::make_unique<codec::CustomRegistry>();
    }

    auto* custom_reg = config_.codec_manager.custom_registry
        ? config_.codec_manager.custom_registry
        : owned_custom_registry_.get();

    auto_codec_manager_ = std::make_unique<codec::PeerCodecManager>(*custom_reg);

    // Set up peer bindings
    for (const auto& peer_config : config_.peers) {
        if (!peer_config.encode_profile.empty() || !peer_config.decode_profile.empty()) {
            codec::PeerCodecConfig codec_config;
            codec_config.encode_profile = peer_config.encode_profile.empty()
                ? config_.codec_manager.default_encode_profile
                : peer_config.encode_profile;
            codec_config.decode_profile = peer_config.decode_profile.empty()
                ? config_.codec_manager.default_decode_profile
                : peer_config.decode_profile;
            auto_codec_manager_->bindEndpoint(peer_config.host, peer_config.port, codec_config);
        }
    }

    // Use the auto codec manager as the peer codec manager
    peer_codec_manager_ = std::shared_ptr<codec::PeerCodecManager>(
        auto_codec_manager_.get(), [](codec::PeerCodecManager*) {});
}

void Transceiver::onPeerConnected(const PeerId& peer_id) {
    log.infof("Peer '{}' connected", peer_id.name());

    // Create worker context for this peer
    auto ctx = std::make_unique<PeerWorkerContext>(
        peer_id, config_.receive_queue_capacity / std::max<size_t>(1, config_.peers.size()));

    // Start worker thread
    ctx->worker_thread = std::thread(&Transceiver::peerWorkerThreadFunc, this, peer_id);

    {
        std::unique_lock lock(peer_workers_mutex_);
        peer_workers_[peer_id] = std::move(ctx);
    }

    // Create peer message queue
    {
        std::unique_lock lock(peer_queues_mutex_);
        peer_message_queues_[peer_id] = std::make_unique<queue::BoundedQueue<codec::Message>>(
            config_.receive_queue_capacity / 4, config_.drop_policy);
    }
}

void Transceiver::onPeerDisconnected(const PeerId& peer_id) {
    log.infof("Peer '{}' disconnected", peer_id.name());

    // Check if this was an inbound peer (server-accepted)
    bool is_inbound = false;
    {
        std::shared_lock lock(peers_mutex_);
        auto it = peers_.find(peer_id);
        if (it != peers_.end() && !it->second->isOutbound()) {
            is_inbound = true;
            if (server_) {
                server_->notifyConnectionClosed();
            }
        }
    }

    // Stop worker
    {
        std::unique_lock lock(peer_workers_mutex_);
        auto it = peer_workers_.find(peer_id);
        if (it != peer_workers_.end()) {
            it->second->active.store(false);
            it->second->receive_queue.close();
            if (it->second->worker_thread.joinable()) {
                it->second->worker_thread.join();
            }
            peer_workers_.erase(it);
        }
    }

    // For inbound peers, clean up all maps since they won't reconnect
    // (Outbound peers stay in maps because TcpClient may reconnect)
    if (is_inbound) {
        {
            std::unique_lock lock(peers_mutex_);
            auto it = peers_.find(peer_id);
            if (it != peers_.end()) {
                it->second->stop();
                peers_.erase(it);
            }
        }

        {
            std::unique_lock lock(peer_queues_mutex_);
            peer_message_queues_.erase(peer_id);
        }

        {
            std::unique_lock lock(peer_category_queues_mutex_);
            peer_category_queues_.erase(peer_id);
        }

        log.debugf("Cleaned up inbound peer '{}'", peer_id.name());
    }
}

void Transceiver::onPeerError(const PeerId& peer_id, const Error& error) {
    log.warnf("Peer '{}' error: {}", peer_id.name(), error.message());

    auto info = buildPeerInfo(peer_id);

    // Notify peer-aware handler
    std::shared_ptr<IPeerAwareMessageHandler> handler;
    {
        std::lock_guard lock(peer_aware_handler_mutex_);
        handler = peer_aware_handler_;
    }

    if (handler) {
        try {
            handler->onPeerError(info, error);
        } catch (const std::exception& e) {
            log.errorf("Exception in peer error handler: {}", e.what());
        }
    }

    // Also notify legacy handler
    notifyError(error);
}

void Transceiver::onPeerFrameReceived(const PeerId& peer_id, framing::DataBlock block) {
    // Push to peer's worker queue
    std::shared_lock lock(peer_workers_mutex_);
    auto it = peer_workers_.find(peer_id);
    if (it != peer_workers_.end() && it->second->active.load()) {
        if (!it->second->receive_queue.tryPush(std::move(block))) {
            stats_.messages_dropped.fetch_add(1, std::memory_order_relaxed);
            log.tracef("Peer '{}' queue full, frame dropped", peer_id.name());
        }
    }
}

void Transceiver::peerWorkerThreadFunc(PeerId peer_id) {
    log.debugf("Peer worker thread for '{}' started", peer_id.name());

    PeerWorkerContext* ctx = nullptr;
    {
        std::shared_lock lock(peer_workers_mutex_);
        auto it = peer_workers_.find(peer_id);
        if (it != peer_workers_.end()) {
            ctx = it->second.get();
        }
    }

    if (!ctx) {
        log.errorf("No worker context for peer '{}'", peer_id.name());
        return;
    }

    while (ctx->active.load() && !stop_requested_.load()) {
        auto block = ctx->receive_queue.popFor(std::chrono::milliseconds(100));
        if (block) {
            processPeerFrame(peer_id, std::move(*block));
        }
    }

    log.debugf("Peer worker thread for '{}' exiting", peer_id.name());
}

void Transceiver::processPeerFrame(const PeerId& peer_id, framing::DataBlock block) {
    Category cat = block.category();

    // Pre-decode category filter
    if (!isCategoryEnabled(cat)) {
        log.tracef("Ignoring frame for disabled CAT{:03d} from peer '{}'",
                   value(cat), peer_id.name());
        return;
    }

    // Resolve codec for this peer
    codec::ICategoryCodec* codec = resolveCodecForPeer(peer_id, cat, false);
    if (!codec) {
        codec = resolveCodec(cat, false);
    }

    if (!codec) {
        log.warnf("No codec registered for CAT{:03d}", value(cat));
        stats_.decode_errors.fetch_add(1, std::memory_order_relaxed);
        return;
    }

    auto receive_time = std::chrono::steady_clock::now();

    // Decode
    auto messages = codec->decodeBlock(block);
    if (!messages) {
        log.warnf("Failed to decode CAT{:03d} block from peer '{}': {}",
                  value(cat), peer_id.name(), messages.error().message());
        stats_.decode_errors.fetch_add(1, std::memory_order_relaxed);
        return;
    }

    auto peer_info = buildPeerInfo(peer_id);

    // Process each message
    for (auto& msg : *messages) {
        msg.setSequence(sequence_counter_.fetch_add(1, std::memory_order_relaxed));
        msg.setReceiveTime(receive_time);

        stats_.messages_received.fetch_add(1, std::memory_order_relaxed);
        stats_.incrementCategoryCount(cat);

        // Dispatch to peer-aware handler
        notifyPeerHandler(peer_info, msg);

        // Dispatch to legacy handler
        notifyHandler(msg);

        // Dispatch to category handlers
        dispatchToHandler(cat, msg);
        dispatchToPeerHandler(peer_info, cat, msg);

        // Push to queues
        pushToCategoryQueue(cat, msg);
        pushToPeerCategoryQueue(peer_id, cat, msg);

        // Push to peer message queue
        {
            std::shared_lock lock(peer_queues_mutex_);
            auto it = peer_message_queues_.find(peer_id);
            if (it != peer_message_queues_.end()) {
                codec::Message msg_copy = msg;
                it->second->tryPush(std::move(msg_copy));
            }
        }

        // Push to general queue
        if (!message_queue_.tryPush(std::move(msg))) {
            stats_.messages_dropped.fetch_add(1, std::memory_order_relaxed);
        }
    }
}

PeerInfo Transceiver::buildPeerInfo(const PeerId& peer_id) const {
    PeerInfo info;
    info.id = peer_id;
    info.endpoint = peer_id.endpoint();

    std::shared_lock lock(peers_mutex_);
    auto it = peers_.find(peer_id);
    if (it != peers_.end()) {
        info.connection_state = it->second->state().connection_state;
    }

    return info;
}

codec::ICategoryCodec* Transceiver::resolveCodecForPeer(
    const PeerId& peer_id, Category cat, bool is_encode)
{
    // Use auto codec manager or peer codec manager if available
    std::shared_lock lock(peer_codec_mutex_);
    if (auto_codec_manager_ || peer_codec_manager_) {
        auto* mgr = auto_codec_manager_ ? auto_codec_manager_.get() : peer_codec_manager_.get();

        // Find peer config to get host/port
        std::shared_lock peers_lock(peers_mutex_);
        auto it = peers_.find(peer_id);
        if (it != peers_.end()) {
            // Extract host/port from endpoint
            auto endpoint = peer_id.endpoint();
            auto colon_pos = endpoint.rfind(':');
            if (colon_pos != std::string::npos) {
                std::string host = endpoint.substr(0, colon_pos);
                try {
                    uint16_t port = static_cast<uint16_t>(std::stoi(endpoint.substr(colon_pos + 1)));
                    auto ctx = mgr->bindConnection(host, port);
                    return mgr->resolve(cat, is_encode, ctx);
                } catch (const std::exception& e) {
                    log.warnf("Failed to parse port from endpoint '{}': {}", endpoint, e.what());
                }
            }
        }
    }

    return nullptr;
}

void Transceiver::notifyPeerHandler(const PeerInfo& peer, const codec::Message& message) {
    std::shared_ptr<IPeerAwareMessageHandler> handler;
    {
        std::lock_guard lock(peer_aware_handler_mutex_);
        handler = peer_aware_handler_;
    }

    if (handler) {
        try {
            handler->onMessage(peer, message);
        } catch (const std::exception& e) {
            log.errorf("Exception in peer message handler: {}", e.what());
        }
    }
}

void Transceiver::notifyPeerStateChange(const PeerInfo& peer,
                                         net::ConnectionState old_state,
                                         net::ConnectionState new_state) {
    std::shared_ptr<IPeerAwareMessageHandler> handler;
    {
        std::lock_guard lock(peer_aware_handler_mutex_);
        handler = peer_aware_handler_;
    }

    if (handler) {
        try {
            handler->onPeerStateChange(peer, old_state, new_state);
        } catch (const std::exception& e) {
            log.errorf("Exception in peer state change handler: {}", e.what());
        }
    }
}

void Transceiver::dispatchToPeerHandler(const PeerInfo& peer, Category cat,
                                         const codec::Message& msg) {
    PeerCategoryHandler handler;

    {
        std::shared_lock lock(peer_category_handlers_mutex_);

        // Check for peer-specific handler first
        auto peer_it = per_peer_category_handlers_.find(peer.id);
        if (peer_it != per_peer_category_handlers_.end()) {
            auto cat_it = peer_it->second.find(cat);
            if (cat_it != peer_it->second.end()) {
                handler = cat_it->second;
            }
        }

        // Fall back to all-peers handler
        if (!handler) {
            auto it = all_peers_category_handlers_.find(cat);
            if (it != all_peers_category_handlers_.end()) {
                handler = it->second;
            }
        }
    }

    if (handler) {
        try {
            handler(peer, msg);
        } catch (const std::exception& e) {
            log.errorf("Exception in peer category handler: {}", e.what());
        }
    }
}

void Transceiver::pushToPeerCategoryQueue(const PeerId& peer_id, Category cat,
                                           const codec::Message& msg) {
    std::shared_lock lock(peer_category_queues_mutex_);
    auto peer_it = peer_category_queues_.find(peer_id);
    if (peer_it != peer_category_queues_.end()) {
        auto cat_it = peer_it->second.find(cat);
        if (cat_it != peer_it->second.end()) {
            codec::Message msg_copy = msg;
            cat_it->second->tryPush(std::move(msg_copy));
        }
    }
}

// ============================================================================
// Multi-Peer Public API
// ============================================================================

void Transceiver::setPeerAwareHandler(std::shared_ptr<IPeerAwareMessageHandler> handler) {
    std::lock_guard lock(peer_aware_handler_mutex_);
    peer_aware_handler_ = std::move(handler);
}

void Transceiver::clearPeerAwareHandler() {
    std::lock_guard lock(peer_aware_handler_mutex_);
    peer_aware_handler_.reset();
}

void Transceiver::setPeerCategoryHandler(const PeerId& peer, Category cat,
                                          PeerCategoryHandler handler) {
    std::unique_lock lock(peer_category_handlers_mutex_);
    per_peer_category_handlers_[peer][cat] = std::move(handler);
}

void Transceiver::setPeerCategoryHandler(Category cat, PeerCategoryHandler handler) {
    std::unique_lock lock(peer_category_handlers_mutex_);
    all_peers_category_handlers_[cat] = std::move(handler);
}

void Transceiver::clearPeerCategoryHandler(const PeerId& peer, Category cat) {
    std::unique_lock lock(peer_category_handlers_mutex_);
    auto it = per_peer_category_handlers_.find(peer);
    if (it != per_peer_category_handlers_.end()) {
        it->second.erase(cat);
    }
}

void Transceiver::clearPeerCategoryHandler(Category cat) {
    std::unique_lock lock(peer_category_handlers_mutex_);
    all_peers_category_handlers_.erase(cat);
}

std::optional<codec::Message> Transceiver::receiveFromPeer(
    const PeerId& peer, std::chrono::milliseconds timeout)
{
    queue::BoundedQueue<codec::Message>* queue_ptr = nullptr;
    {
        std::shared_lock lock(peer_queues_mutex_);
        auto it = peer_message_queues_.find(peer);
        if (it == peer_message_queues_.end()) {
            return std::nullopt;
        }
        queue_ptr = it->second.get();
    }

    return queue_ptr->popFor(timeout);
}

std::optional<codec::Message> Transceiver::receiveFromPeerCategory(
    const PeerId& peer, Category cat, std::chrono::milliseconds timeout)
{
    queue::BoundedQueue<codec::Message>* queue_ptr = nullptr;
    {
        std::shared_lock lock(peer_category_queues_mutex_);
        auto peer_it = peer_category_queues_.find(peer);
        if (peer_it == peer_category_queues_.end()) {
            return std::nullopt;
        }
        auto cat_it = peer_it->second.find(cat);
        if (cat_it == peer_it->second.end()) {
            return std::nullopt;
        }
        queue_ptr = cat_it->second.get();
    }

    return queue_ptr->popFor(timeout);
}

std::vector<codec::Message> Transceiver::receiveBatchFromPeer(
    const PeerId& peer, size_t max_count, std::chrono::milliseconds timeout)
{
    queue::BoundedQueue<codec::Message>* queue_ptr = nullptr;
    {
        std::shared_lock lock(peer_queues_mutex_);
        auto it = peer_message_queues_.find(peer);
        if (it == peer_message_queues_.end()) {
            return {};
        }
        queue_ptr = it->second.get();
    }

    return queue_ptr->popBatchFor(max_count, timeout);
}

std::vector<PeerInfo> Transceiver::connectedPeers() const {
    std::vector<PeerInfo> result;

    std::shared_lock lock(peers_mutex_);
    for (const auto& [peer_id, conn] : peers_) {
        if (conn->isConnected()) {
            PeerInfo info;
            info.id = peer_id;
            info.endpoint = peer_id.endpoint();
            info.connection_state = conn->state().connection_state;
            result.push_back(info);
        }
    }

    return result;
}

std::optional<PeerInfo> Transceiver::getPeerInfo(const PeerId& id) const {
    std::shared_lock lock(peers_mutex_);
    auto it = peers_.find(id);
    if (it == peers_.end()) {
        return std::nullopt;
    }

    PeerInfo info;
    info.id = id;
    info.endpoint = id.endpoint();
    info.connection_state = it->second->state().connection_state;
    return info;
}

Result<void> Transceiver::sendTo(const PeerId& peer_id, codec::Message message) {
    std::shared_lock lock(send_mutex_);

    if (!running_.load()) {
        return std::unexpected(Error(ErrorCode::InvalidState,
            "Transceiver is not running"));
    }

    // Encode the message
    auto frame_result = encodeMessage(message);
    if (!frame_result) {
        stats_.encode_errors.fetch_add(1, std::memory_order_relaxed);
        return std::unexpected(frame_result.error());
    }

    // Find peer
    std::shared_lock peers_lock(peers_mutex_);
    auto it = peers_.find(peer_id);
    if (it == peers_.end()) {
        return std::unexpected(Error(ErrorCode::InvalidArgument,
            "Peer not found: " + peer_id.name()));
    }

    auto send_result = it->second->send(std::move(*frame_result));
    if (!send_result) {
        return send_result;
    }

    stats_.messages_sent.fetch_add(1, std::memory_order_relaxed);
    return {};
}

Result<void> Transceiver::broadcast(codec::Message message) {
    std::shared_lock lock(send_mutex_);

    if (!running_.load()) {
        return std::unexpected(Error(ErrorCode::InvalidState,
            "Transceiver is not running"));
    }

    // Encode the message
    auto frame_result = encodeMessage(message);
    if (!frame_result) {
        stats_.encode_errors.fetch_add(1, std::memory_order_relaxed);
        return std::unexpected(frame_result.error());
    }

    // Send to all connected peers
    std::shared_lock peers_lock(peers_mutex_);
    size_t sent_count = 0;
    for (auto& [peer_id, conn] : peers_) {
        if (conn->isConnected()) {
            // Create copy of frame for each peer
            auto frame_copy = *frame_result;
            auto send_result = conn->send(std::move(frame_copy));
            if (send_result) {
                ++sent_count;
            }
        }
    }

    stats_.messages_sent.fetch_add(sent_count, std::memory_order_relaxed);
    return {};
}

Result<PeerId> Transceiver::addPeer(const PeerConfig& peer_config) {
    if (!running_.load()) {
        return std::unexpected(Error(ErrorCode::InvalidState,
            "Transceiver is not running"));
    }

    auto peer_conn = std::make_unique<PeerConnection>(peer_config);
    PeerId peer_id = peer_conn->id();

    peer_conn->setCallbacks({
        .on_frame_received = [this, peer_id](const PeerId&, framing::DataBlock block) {
            onPeerFrameReceived(peer_id, std::move(block));
        },
        .on_state_change = [this, peer_id](const PeerId&, net::ConnectionState old_state,
                                           net::ConnectionState new_state) {
            if (new_state == net::ConnectionState::Connected) {
                onPeerConnected(peer_id);
            } else if (new_state == net::ConnectionState::Disconnected) {
                onPeerDisconnected(peer_id);
            }
            auto info = buildPeerInfo(peer_id);
            notifyPeerStateChange(info, old_state, new_state);
        },
        .on_error = [this, peer_id](const PeerId&, const Error& error) {
            onPeerError(peer_id, error);
        }
    });

    auto result = peer_conn->start();
    if (!result) {
        return std::unexpected(result.error());
    }

    {
        std::unique_lock lock(peers_mutex_);
        peers_[peer_id] = std::move(peer_conn);
    }

    return peer_id;
}

Result<void> Transceiver::removePeer(const PeerId& id) {
    if (!running_.load()) {
        return std::unexpected(Error(ErrorCode::InvalidState,
            "Transceiver is not running"));
    }

    // Stop and remove worker
    {
        std::unique_lock lock(peer_workers_mutex_);
        auto it = peer_workers_.find(id);
        if (it != peer_workers_.end()) {
            it->second->active.store(false);
            it->second->receive_queue.close();
            if (it->second->worker_thread.joinable()) {
                it->second->worker_thread.join();
            }
            peer_workers_.erase(it);
        }
    }

    // Stop and remove peer connection
    {
        std::unique_lock lock(peers_mutex_);
        auto it = peers_.find(id);
        if (it == peers_.end()) {
            return std::unexpected(Error(ErrorCode::InvalidArgument,
                "Peer not found: " + id.name()));
        }
        it->second->stop();
        peers_.erase(it);
    }

    // Clean up queues
    {
        std::unique_lock lock(peer_queues_mutex_);
        peer_message_queues_.erase(id);
    }

    {
        std::unique_lock lock(peer_category_queues_mutex_);
        peer_category_queues_.erase(id);
    }

    log.infof("Removed peer '{}'", id.name());
    return {};
}

// ============================================================================
// MessageBuilder Implementation
// ============================================================================

MessageBuilder::MessageBuilder(Category cat)
    : category_(cat) {
    timestamp_ = std::chrono::system_clock::now();
}

MessageBuilder& MessageBuilder::setDataSource(uint8_t sac, uint8_t sic) {
    data_source_ = DataSourceId{sac, sic};
    return *this;
}

MessageBuilder& MessageBuilder::setDataSource(DataSourceId id) {
    data_source_ = id;
    return *this;
}

MessageBuilder& MessageBuilder::setTimestamp(Timestamp ts) {
    timestamp_ = ts;
    return *this;
}

MessageBuilder& MessageBuilder::setTimestampNow() {
    timestamp_ = std::chrono::system_clock::now();
    return *this;
}

MessageBuilder& MessageBuilder::addItem(codec::ParsedDataItem item) {
    items_[item.number] = std::move(item);
    return *this;
}

codec::ParsedDataItem& MessageBuilder::getOrCreateItem(DataItemNumber item) {
    auto it = items_.find(item);
    if (it == items_.end()) {
        codec::ParsedDataItem new_item;
        new_item.number = item;
        items_[item] = std::move(new_item);
        return items_[item];
    }
    return it->second;
}

MessageBuilder& MessageBuilder::setRepetitionCount(DataItemNumber item, size_t count) {
    auto& data_item = getOrCreateItem(item);
    static const codec::FieldId kRepId = codec::fieldId("_repetitions");

    // Create or resize the FieldArray
    auto it = data_item.fields.find(kRepId);
    if (it == data_item.fields.end()) {
        FieldArray reps(count);
        data_item.fields[kRepId] = FieldValue(std::move(reps));
    } else if (auto* arr = it->second.get<FieldArray>()) {
        arr->resize(count);
    } else {
        FieldArray reps(count);
        data_item.fields[kRepId] = FieldValue(std::move(reps));
    }

    // Also set the REP field for compatibility
    data_item.fields[codec::fieldId("REP")] = FieldValue(static_cast<uint64_t>(count));

    return *this;
}

Result<codec::Message> MessageBuilder::build() const {
    codec::Message msg(category_);
    msg.setTimestamp(timestamp_);

    if (data_source_) {
        msg.setDataSourceId(*data_source_);

        // Also add as data item I010
        codec::ParsedDataItem di010;
        di010.number = di(10);
        di010.name = "Data Source Identifier";
        di010.fields[codec::fields::SAC] = FieldValue(static_cast<uint64_t>(data_source_->sac));
        di010.fields[codec::fields::SIC] = FieldValue(static_cast<uint64_t>(data_source_->sic));
        di010.raw_data = {data_source_->sac, data_source_->sic};
        msg.addItem(std::move(di010));
    }

    for (const auto& [num, item] : items_) {
        msg.addItem(item);
    }

    return msg;
}

} // namespace sentrix
