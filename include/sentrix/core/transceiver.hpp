// SPDX-License-Identifier: MIT
// SENTRIX - Main Transceiver Class

#pragma once

#include <sentrix/codec/codec_base.hpp>
#include <sentrix/codec/codec_cache.hpp>
#include <sentrix/codec/custom_registry.hpp>
#include <sentrix/codec/field_id.hpp>
#include <sentrix/codec/peer_codec_manager.hpp>
#include <sentrix/codec/registry.hpp>
#include <sentrix/core/atomic_stats.hpp>
#include <sentrix/core/error.hpp>
#include <sentrix/core/peer_id.hpp>
#include <sentrix/core/peer_connection.hpp>
#include <sentrix/core/types.hpp>
#include <sentrix/framing/frame.hpp>
#include <sentrix/net/tcp_client.hpp>
#include <sentrix/net/tcp_server.hpp>
#include <sentrix/queue/bounded_queue.hpp>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <shared_mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace sentrix {

// ============================================================================
// Message Handler Interface (for Relay integration)
// ============================================================================

class IMessageHandler {
public:
    virtual ~IMessageHandler() = default;

    // Called when a message is decoded
    // Takes const reference for efficiency - copy if you need to store it
    virtual void onMessage(const codec::Message& message) = 0;

    // Called when connection state changes
    virtual void onConnectionStateChange(net::ConnectionState old_state,
                                         net::ConnectionState new_state) = 0;

    // Called on errors
    virtual void onError(const Error& error) = 0;
};

// ============================================================================
// Peer Information (for multi-peer scenarios)
// ============================================================================

struct PeerInfo {
    PeerId id;
    std::string endpoint;
    net::ConnectionState connection_state = net::ConnectionState::Disconnected;

    // Static default peer for single-peer mode compatibility
    [[nodiscard]] static const PeerInfo& defaultPeer();
};

// ============================================================================
// Peer-Aware Message Handler Interface (for multi-peer scenarios)
// ============================================================================

class IPeerAwareMessageHandler {
public:
    virtual ~IPeerAwareMessageHandler() = default;

    // Called when a message is decoded, includes peer context
    virtual void onMessage(const PeerInfo& peer, const codec::Message& message) = 0;

    // Called when a peer's connection state changes
    virtual void onPeerStateChange(const PeerInfo& peer,
                                   net::ConnectionState old_state,
                                   net::ConnectionState new_state) = 0;

    // Called on peer-specific errors
    virtual void onPeerError(const PeerInfo& peer, const Error& error) = 0;
};

// Per-peer category handler (filters by category AND peer)
using PeerCategoryHandler = std::function<void(const PeerInfo& peer, codec::Message)>;

// ============================================================================
// Message Source Interface (pull-based, for Relay integration)
// ============================================================================

class IMessageSource {
public:
    virtual ~IMessageSource() = default;

    // Non-blocking receive
    [[nodiscard]] virtual std::optional<codec::Message> tryReceive() = 0;

    // Blocking receive with timeout
    [[nodiscard]] virtual std::optional<codec::Message>
        receive(std::chrono::milliseconds timeout) = 0;

    // Batch receive
    [[nodiscard]] virtual std::vector<codec::Message>
        receiveBatch(size_t max_count, std::chrono::milliseconds timeout) = 0;
};

// ============================================================================
// Message Sink Interface (for sending)
// ============================================================================

class IMessageSink {
public:
    virtual ~IMessageSink() = default;

    // Queue message for sending (non-blocking, asynchronous)
    [[nodiscard]] virtual Result<void> send(codec::Message message) = 0;
};

// ============================================================================
// Server Configuration (for accepting incoming connections)
// ============================================================================

struct ServerConfig {
    std::string bind_address = "0.0.0.0";
    uint16_t bind_port = 0;     // 0 = disabled
    std::string default_encode_profile;
    std::string default_decode_profile;
    size_t max_connections = 100;

    [[nodiscard]] bool isEnabled() const noexcept { return bind_port > 0; }
};

// ============================================================================
// Codec Manager Configuration (automatic PeerCodecManager setup)
// ============================================================================

struct CodecManagerConfig {
    bool enabled = true;        // Auto-create PeerCodecManager
    codec::CustomRegistry* custom_registry = nullptr;
    std::string default_encode_profile;
    std::string default_decode_profile;
};

// ============================================================================
// Transceiver Configuration
// ============================================================================

struct TransceiverConfig {
    // ========================================================================
    // Legacy single-peer configuration (backwards compatible)
    // ========================================================================
    std::string host;
    uint16_t port = 0;

    // ========================================================================
    // Multi-peer configuration
    // ========================================================================
    std::vector<PeerConfig> peers;
    ServerConfig server;
    CodecManagerConfig codec_manager;

    // ========================================================================
    // Common settings
    // ========================================================================

    // Timeouts (apply to all outbound connections)
    std::chrono::milliseconds connect_timeout{5000};
    std::chrono::milliseconds read_timeout{1000};

    // Reconnection (applies to outbound connections)
    bool auto_reconnect = true;
    std::chrono::milliseconds reconnect_initial_delay{1000};
    std::chrono::milliseconds reconnect_max_delay{60000};

    // Queue sizes (sized for high throughput scenarios)
    size_t receive_queue_capacity = 32768;
    size_t transmit_queue_capacity = 8192;

    // Backpressure
    queue::DropPolicy drop_policy = queue::DropPolicy::DropOldest;

    // Categories to decode (empty = all registered)
    std::vector<Category> enabled_categories;

    // ========================================================================
    // Mode detection
    // ========================================================================

    // Returns true if using legacy single-peer mode (host/port only)
    [[nodiscard]] bool isSinglePeerMode() const noexcept {
        return !host.empty() && port > 0 && peers.empty() && !server.isEnabled();
    }

    // Returns true if using multi-peer mode (peers list or server enabled)
    [[nodiscard]] bool isMultiPeerMode() const noexcept {
        return !peers.empty() || server.isEnabled();
    }

    // Create TCP client config for legacy single-peer mode
    [[nodiscard]] net::TcpClientConfig toTcpConfig() const {
        net::TcpClientConfig cfg;
        cfg.host = host;
        cfg.port = port;
        cfg.connect_timeout = connect_timeout;
        cfg.read_timeout = read_timeout;
        cfg.auto_reconnect = auto_reconnect;
        cfg.reconnect_initial_delay = reconnect_initial_delay;
        cfg.reconnect_max_delay = reconnect_max_delay;
        return cfg;
    }
};

// ============================================================================
// Transceiver Statistics
// ============================================================================

struct TransceiverStats {
    // Message counts (lock-free atomics)
    std::atomic<uint64_t> messages_received{0};
    std::atomic<uint64_t> messages_sent{0};
    std::atomic<uint64_t> messages_dropped{0};

    // Error counts (lock-free atomics)
    std::atomic<uint64_t> decode_errors{0};
    std::atomic<uint64_t> encode_errors{0};
    std::atomic<uint64_t> connection_errors{0};

    // Per-category counts (lock-free atomic array)
    AtomicCategoryStats category_counts;

    // Timing (lock-free atomics)
    std::chrono::steady_clock::time_point start_time;
    AtomicTimestamp last_message_time;

    // Lock-free increment of category count and update last message time
    void incrementCategoryCount(Category cat) noexcept {
        category_counts.increment(cat);
        last_message_time.touch();
    }

    // Get snapshot of category counts (creates copy, no locks held during iteration)
    [[nodiscard]] std::unordered_map<Category, uint64_t> getCategoryCounts() const {
        return category_counts.snapshot();
    }

    // Get last message time (lock-free)
    [[nodiscard]] std::chrono::steady_clock::time_point getLastMessageTime() const noexcept {
        return last_message_time.get();
    }

    void reset() noexcept {
        messages_received.store(0, std::memory_order_relaxed);
        messages_sent.store(0, std::memory_order_relaxed);
        messages_dropped.store(0, std::memory_order_relaxed);
        decode_errors.store(0, std::memory_order_relaxed);
        encode_errors.store(0, std::memory_order_relaxed);
        connection_errors.store(0, std::memory_order_relaxed);
        category_counts.reset();
        last_message_time.reset();
    }
};

// ============================================================================
// Transceiver: Main entry point for ASTERIX communication
//
// Responsibilities:
// - Manages TCP connection via TcpClient
// - Decodes received frames into Messages
// - Encodes Messages for transmission
// - Provides both push (callback) and pull (queue) interfaces
// - Exposes codec registry for category management
// ============================================================================

class Transceiver : public IMessageSource, public IMessageSink {
public:
    explicit Transceiver(TransceiverConfig config);
    ~Transceiver();

    // Non-copyable, non-movable
    Transceiver(const Transceiver&) = delete;
    Transceiver& operator=(const Transceiver&) = delete;

    // ========================================================================
    // Lifecycle
    // ========================================================================

    // Start the transceiver
    [[nodiscard]] Result<void> start();

    // Stop the transceiver
    void stop();

    // Check state
    [[nodiscard]] bool isRunning() const noexcept { return running_.load(); }
    [[nodiscard]] bool isConnected() const noexcept;

    // ========================================================================
    // Handler Registration (push mode)
    // ========================================================================

    void setHandler(std::shared_ptr<IMessageHandler> handler);
    void clearHandler();

    // ========================================================================
    // IMessageSource Implementation (pull mode)
    // ========================================================================

    [[nodiscard]] std::optional<codec::Message> tryReceive() override;

    [[nodiscard]] std::optional<codec::Message>
        receive(std::chrono::milliseconds timeout) override;

    [[nodiscard]] std::vector<codec::Message>
        receiveBatch(size_t max_count, std::chrono::milliseconds timeout) override;

    // ========================================================================
    // IMessageSink Implementation
    // ========================================================================

    // Queue message for sending (non-blocking, asynchronous)
    [[nodiscard]] Result<void> send(codec::Message message) override;

    // ========================================================================
    // Category Management
    // ========================================================================

    // Access the codec registry
    [[nodiscard]] codec::CategoryRegistry& registry() noexcept;
    [[nodiscard]] const codec::CategoryRegistry& registry() const noexcept;

    // Set a custom codec resolver (for use with CustomRegistry)
    // When set, this resolver is used instead of the default registry lookup.
    // Pass nullptr to clear the resolver and use the default registry.
    //
    // Example with CustomRegistry:
    //   CustomRegistry customReg;
    //   // ... configure profiles ...
    //   transceiver.setCodecResolver(customReg.createResolver());
    void setCodecResolver(codec::CodecResolver resolver);

    // Clear the custom codec resolver (use default registry)
    void clearCodecResolver();

    // Check if a custom resolver is set
    [[nodiscard]] bool hasCodecResolver() const noexcept;

    // ========================================================================
    // Peer Codec Manager (for multi-peer scenarios)
    // ========================================================================

    // Set peer codec manager for peer-aware codec resolution.
    // When set, codec resolution uses endpoint context and supports
    // different codecs for different peers.
    // IMPORTANT: Must be called before start() - transceiver must be stopped.
    // Returns false if transceiver is running.
    bool setPeerCodecManager(std::shared_ptr<codec::PeerCodecManager> manager);

    // Clear the peer codec manager.
    // IMPORTANT: Must be called when transceiver is stopped.
    // Returns false if transceiver is running.
    bool clearPeerCodecManager();

    // Get peer codec manager (may be nullptr)
    [[nodiscard]] codec::PeerCodecManager* peerCodecManager() const noexcept;

    // Refresh endpoint context after runtime config changes.
    // Call this after PeerCodecManager::switchConfig() to pick up new profiles.
    // IMPORTANT: Must be called when transceiver is stopped. Use stop()/start()
    // cycle for runtime profile switching.
    // Returns false if transceiver is running or no peer codec manager is set.
    bool refreshEndpointContext();

    // Enable/disable specific categories
    void enableCategory(Category cat);
    void disableCategory(Category cat);
    [[nodiscard]] bool isCategoryEnabled(Category cat) const;

    // ========================================================================
    // Category Subscription API (push mode per-category)
    // ========================================================================

    // Category-specific handler type
    using CategoryHandler = std::function<void(codec::Message)>;

    // Set handler for a specific category (creates per-category queue if needed)
    void setCategoryHandler(Category cat, CategoryHandler handler);

    // Clear handler for a specific category
    void clearCategoryHandler(Category cat);

    // Check if a category has a handler
    [[nodiscard]] bool hasCategoryHandler(Category cat) const;

    // ========================================================================
    // Category-Filtered Receive (pull mode per-category)
    // ========================================================================

    // Receive from specific category queue with timeout
    [[nodiscard]] std::optional<codec::Message>
        receiveFromCategory(Category cat, std::chrono::milliseconds timeout);

    // Receive batch from multiple categories
    [[nodiscard]] std::vector<codec::Message>
        receiveBatchFromCategories(const std::unordered_set<Category>& categories,
                                   size_t max_count, std::chrono::milliseconds timeout);

    // ========================================================================
    // Statistics
    // ========================================================================

    [[nodiscard]] const TransceiverStats& stats() const noexcept { return stats_; }
    void resetStats() { stats_.reset(); }

    // Network statistics
    [[nodiscard]] const net::TcpClientStats& networkStats() const;

    // Queue statistics
    [[nodiscard]] const queue::QueueStats& receiveQueueStats() const;

    // ========================================================================
    // Configuration
    // ========================================================================

    [[nodiscard]] const TransceiverConfig& config() const noexcept { return config_; }

    // ========================================================================
    // Multi-Peer API
    // ========================================================================

    // Set peer-aware handler (receives peer context with each message)
    void setPeerAwareHandler(std::shared_ptr<IPeerAwareMessageHandler> handler);
    void clearPeerAwareHandler();

    // Per-peer category handlers (filter by category AND peer)
    void setPeerCategoryHandler(const PeerId& peer, Category cat, PeerCategoryHandler handler);
    void setPeerCategoryHandler(Category cat, PeerCategoryHandler handler);  // All peers
    void clearPeerCategoryHandler(const PeerId& peer, Category cat);
    void clearPeerCategoryHandler(Category cat);

    // Pull-based receive with peer filtering
    [[nodiscard]] std::optional<codec::Message> receiveFromPeer(
        const PeerId& peer, std::chrono::milliseconds timeout);
    [[nodiscard]] std::optional<codec::Message> receiveFromPeerCategory(
        const PeerId& peer, Category cat, std::chrono::milliseconds timeout);
    [[nodiscard]] std::vector<codec::Message> receiveBatchFromPeer(
        const PeerId& peer, size_t max_count, std::chrono::milliseconds timeout);

    // Peer information
    [[nodiscard]] std::vector<PeerInfo> connectedPeers() const;
    [[nodiscard]] std::optional<PeerInfo> getPeerInfo(const PeerId& id) const;
    [[nodiscard]] bool isMultiPeerMode() const noexcept { return config_.isMultiPeerMode(); }

    // Multi-peer send operations
    [[nodiscard]] Result<void> sendTo(const PeerId& peer_id, codec::Message message);
    [[nodiscard]] Result<void> broadcast(codec::Message message);

    // Dynamic peer management
    [[nodiscard]] Result<PeerId> addPeer(const PeerConfig& config);
    [[nodiscard]] Result<void> removePeer(const PeerId& id);

private:
    // ========================================================================
    // Legacy single-peer callbacks
    // ========================================================================
    void onFrameReceived(framing::DataBlock block);
    void workerThreadFunc(size_t partition_id);
    void processFrame(framing::DataBlock block);

    // ========================================================================
    // Multi-peer callbacks and workers
    // ========================================================================
    void onPeerFrameReceived(const PeerId& peer_id, framing::DataBlock block);
    void onPeerConnected(const PeerId& peer_id);
    void onPeerDisconnected(const PeerId& peer_id);
    void onPeerError(const PeerId& peer_id, const Error& error);
    void peerWorkerThreadFunc(PeerId peer_id);
    void processPeerFrame(const PeerId& peer_id, framing::DataBlock block);

    // ========================================================================
    // Multi-peer setup helpers
    // ========================================================================
    void setupAutomaticCodecManager();
    void startMultiPeerMode();
    void stopMultiPeerMode();
    PeerInfo buildPeerInfo(const PeerId& peer_id) const;

    // ========================================================================
    // Message dispatch
    // ========================================================================
    void dispatchToHandler(Category cat, const codec::Message& msg);
    void dispatchToPeerHandler(const PeerInfo& peer, Category cat, const codec::Message& msg);
    void pushToCategoryQueue(Category cat, const codec::Message& msg);
    void pushToPeerCategoryQueue(const PeerId& peer_id, Category cat, const codec::Message& msg);

    // Message encoding
    [[nodiscard]] Result<framing::DataBlock> encodeMessage(const codec::Message& message);

    // Resolve codec for category (uses peer manager, custom resolver, or codec cache/registry)
    [[nodiscard]] codec::ICategoryCodec* resolveCodec(Category cat, bool is_encode = false);
    [[nodiscard]] codec::ICategoryCodec* resolveCodecForPeer(
        const PeerId& peer_id, Category cat, bool is_encode = false);

    // Callback helpers
    void notifyHandler(const codec::Message& message);
    void notifyPeerHandler(const PeerInfo& peer, const codec::Message& message);
    void notifyError(const Error& error);
    void notifyStateChange(net::ConnectionState old_state, net::ConnectionState new_state);
    void notifyPeerStateChange(const PeerInfo& peer, net::ConnectionState old_state, net::ConnectionState new_state);

    // ========================================================================
    // Configuration
    // ========================================================================
    TransceiverConfig config_;

    // ========================================================================
    // Network layer - Single-peer mode
    // ========================================================================
    std::unique_ptr<net::TcpClient> tcp_client_;

    // ========================================================================
    // Network layer - Multi-peer mode
    // ========================================================================
    std::unordered_map<PeerId, std::unique_ptr<PeerConnection>, PeerIdHash> peers_;
    mutable std::shared_mutex peers_mutex_;
    std::unique_ptr<net::TcpServer> server_;

    // Per-peer worker contexts
    struct PeerWorkerContext {
        PeerId peer_id;
        std::thread worker_thread;
        queue::BoundedQueue<framing::DataBlock> receive_queue;
        std::atomic<bool> active{true};
        std::shared_ptr<const codec::EndpointContext> codec_context;

        explicit PeerWorkerContext(const PeerId& id, size_t queue_capacity)
            : peer_id(id)
            , receive_queue(queue_capacity, queue::DropPolicy::DropOldest) {}
    };
    std::unordered_map<PeerId, std::unique_ptr<PeerWorkerContext>, PeerIdHash> peer_workers_;
    mutable std::shared_mutex peer_workers_mutex_;

    // Automatic codec manager (created from config)
    std::unique_ptr<codec::PeerCodecManager> auto_codec_manager_;
    std::unique_ptr<codec::CustomRegistry> owned_custom_registry_;

    // ========================================================================
    // Codec registry and cache
    // ========================================================================
    codec::CategoryRegistry& registry_;
    std::unique_ptr<codec::CodecCache> codec_cache_;

    // Custom codec resolver (optional, takes precedence over registry_)
    codec::CodecResolver codec_resolver_;
    mutable std::mutex resolver_mutex_;

    // Peer codec manager (optional, highest precedence when set)
    std::shared_ptr<codec::PeerCodecManager> peer_codec_manager_;
    std::shared_ptr<const codec::EndpointContext> endpoint_ctx_;
    mutable std::shared_mutex peer_codec_mutex_;

    // ========================================================================
    // Handlers
    // ========================================================================

    // Legacy handler (for push mode)
    std::shared_ptr<IMessageHandler> handler_;
    mutable std::mutex handler_mutex_;

    // Peer-aware handler (for multi-peer push mode)
    std::shared_ptr<IPeerAwareMessageHandler> peer_aware_handler_;
    mutable std::mutex peer_aware_handler_mutex_;

    // Per-peer category handlers
    std::unordered_map<PeerId, std::unordered_map<Category, PeerCategoryHandler>, PeerIdHash>
        per_peer_category_handlers_;
    std::unordered_map<Category, PeerCategoryHandler> all_peers_category_handlers_;
    mutable std::shared_mutex peer_category_handlers_mutex_;

    // ========================================================================
    // Queues
    // ========================================================================

    // General message queue for pull-based access
    queue::BoundedQueue<codec::Message> message_queue_;
    queue::BoundedQueue<codec::Message> send_queue_;

    // Frame queue for single-peer mode
    std::unique_ptr<queue::BoundedQueue<framing::DataBlock>> frame_queue_;

    // Per-peer message queues (multi-peer mode)
    std::unordered_map<PeerId, std::unique_ptr<queue::BoundedQueue<codec::Message>>, PeerIdHash>
        peer_message_queues_;
    mutable std::shared_mutex peer_queues_mutex_;

    // Per-peer category queues
    std::unordered_map<PeerId,
        std::unordered_map<Category, std::unique_ptr<queue::BoundedQueue<codec::Message>>>, PeerIdHash>
        peer_category_queues_;
    mutable std::shared_mutex peer_category_queues_mutex_;

    // ========================================================================
    // Threading - Single-peer mode
    // ========================================================================
    std::vector<std::thread> worker_threads_;

    // ========================================================================
    // State
    // ========================================================================
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};

    // Mutex to synchronize send() with stop()
    mutable std::shared_mutex send_mutex_;

    // Enabled categories
    std::unordered_set<Category> enabled_categories_;
    bool all_categories_enabled_ = false;
    mutable std::shared_mutex categories_mutex_;

    // Category-specific handlers (push mode)
    std::unordered_map<Category, CategoryHandler> category_handlers_;
    mutable std::shared_mutex handlers_mutex_;

    // Category-specific output queues (pull mode)
    std::unordered_map<Category, std::unique_ptr<queue::BoundedQueue<codec::Message>>> category_queues_;
    mutable std::shared_mutex category_queues_mutex_;

    // ========================================================================
    // Statistics
    // ========================================================================
    TransceiverStats stats_;

    // Sequence counter for message ordering
    std::atomic<uint64_t> sequence_counter_{0};
};

// ============================================================================
// Message Builder Helper
// ============================================================================

class MessageBuilder {
public:
    explicit MessageBuilder(Category cat);

    MessageBuilder& setDataSource(uint8_t sac, uint8_t sic);
    MessageBuilder& setDataSource(DataSourceId id);

    MessageBuilder& setTimestamp(Timestamp ts);
    MessageBuilder& setTimestampNow();

    MessageBuilder& addItem(codec::ParsedDataItem item);

    /// Set a field value in a data item
    /// For simple Element/Group items: setField(di(10), "SAC", 25)
    template<typename T>
    MessageBuilder& setField(DataItemNumber item, std::string_view field, T value) {
        auto it = items_.find(item);
        if (it == items_.end()) {
            codec::ParsedDataItem new_item;
            new_item.number = item;
            items_[item] = std::move(new_item);
            it = items_.find(item);
        }
        it->second.fields[codec::fieldId(field)] = FieldValue(std::move(value));
        return *this;
    }

    /// Set a field within a Compound item's subfield
    /// Example: setSubfield(di(110), "TIS", "NAV", true)
    /// This creates items_[110].fields["TIS"] = FieldMap{ {"NAV", true} }
    template<typename T>
    MessageBuilder& setSubfield(DataItemNumber item,
                                 std::string_view subfield_name,
                                 std::string_view field_name,
                                 T value) {
        auto& data_item = getOrCreateItem(item);
        codec::FieldId subfield_id = codec::fieldId(subfield_name);
        codec::FieldId field_id = codec::fieldId(field_name);

        auto it = data_item.fields.find(subfield_id);
        if (it == data_item.fields.end()) {
            // Create new FieldMap for this subfield
            FieldMap subfield_map;
            subfield_map[field_id] = FieldValue(std::move(value));
            data_item.fields[subfield_id] = FieldValue(std::move(subfield_map));
        } else {
            // Subfield exists - must be a FieldMap
            if (auto* fm = it->second.get<FieldMap>()) {
                (*fm)[field_id] = FieldValue(std::move(value));
            } else {
                // Replace with a new FieldMap
                FieldMap subfield_map;
                subfield_map[field_id] = FieldValue(std::move(value));
                data_item.fields[subfield_id] = FieldValue(std::move(subfield_map));
            }
        }
        return *this;
    }

    /// Set the number of repetitions for a Repetitive item
    /// This pre-allocates the _repetitions FieldArray
    /// Example: setRepetitionCount(di(610), 2)
    MessageBuilder& setRepetitionCount(DataItemNumber item, size_t count);

    /// Set a field within a specific repetition of a Repetitive item
    /// Example: setRepetition(di(610), 0, "RGD", 123.5)
    /// This accesses items_[610].fields["_repetitions"][index]["RGD"]
    template<typename T>
    MessageBuilder& setRepetition(DataItemNumber item,
                                   size_t repetition_index,
                                   std::string_view field_name,
                                   T value) {
        auto& data_item = getOrCreateItem(item);
        static const codec::FieldId kRepId = codec::fieldId("_repetitions");
        codec::FieldId field_id = codec::fieldId(field_name);

        auto it = data_item.fields.find(kRepId);
        if (it == data_item.fields.end()) {
            // Create new FieldArray
            FieldArray reps(repetition_index + 1);
            FieldMap rep_fields;
            rep_fields[field_id] = FieldValue(std::move(value));
            reps[repetition_index] = FieldValue(std::move(rep_fields));
            data_item.fields[kRepId] = FieldValue(std::move(reps));
        } else {
            // FieldArray exists
            if (auto* arr = it->second.get<FieldArray>()) {
                // Expand if needed
                if (arr->size() <= repetition_index) {
                    arr->resize(repetition_index + 1);
                }

                // Get or create the FieldMap at this index
                auto& rep_val = (*arr)[repetition_index];
                if (auto* fm = rep_val.get<FieldMap>()) {
                    (*fm)[field_id] = FieldValue(std::move(value));
                } else {
                    FieldMap rep_fields;
                    rep_fields[field_id] = FieldValue(std::move(value));
                    rep_val = FieldValue(std::move(rep_fields));
                }
            } else {
                // Replace with a new FieldArray
                FieldArray reps(repetition_index + 1);
                FieldMap rep_fields;
                rep_fields[field_id] = FieldValue(std::move(value));
                reps[repetition_index] = FieldValue(std::move(rep_fields));
                data_item.fields[kRepId] = FieldValue(std::move(reps));
            }
        }
        return *this;
    }

    [[nodiscard]] Result<codec::Message> build() const;

private:
    /// Get or create a ParsedDataItem for the given number
    codec::ParsedDataItem& getOrCreateItem(DataItemNumber item);

    Category category_;
    std::optional<DataSourceId> data_source_;
    Timestamp timestamp_;
    std::unordered_map<DataItemNumber, codec::ParsedDataItem> items_;
};

} // namespace sentrix
