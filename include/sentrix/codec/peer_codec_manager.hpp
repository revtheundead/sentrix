// SPDX-License-Identifier: MIT
// SENTRIX - Peer-Aware Codec Resolution

#pragma once

#include <sentrix/codec/codec_base.hpp>
#include <sentrix/codec/custom_registry.hpp>
#include <sentrix/core/types.hpp>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace sentrix::codec {

// ============================================================================
// PeerId: Two-level peer identification
//
// Level 1: Endpoint (IP:port) - identified at connection time
// Level 2: SAC/SIC - identified per message from data source identifier
// ============================================================================

struct PeerId {
    std::string endpoint;                    // "host:port"
    std::optional<DataSourceId> data_source; // SAC/SIC (optional refinement)

    // Factory methods
    static PeerId fromEndpoint(std::string_view host, uint16_t port);
    static PeerId fromEndpointAndSource(std::string_view endpoint, DataSourceId src);

    bool operator==(const PeerId&) const = default;

    [[nodiscard]] size_t hash() const noexcept;
};

// Hash support for PeerId
struct PeerIdHash {
    std::size_t operator()(const PeerId& id) const noexcept {
        return id.hash();
    }
};

// ============================================================================
// EndpointContext: Context propagated through pipeline
//
// Created ONCE at connection time by bindConnection().
// Contains pre-resolved profile names for zero-cost codec lookup in hot path.
// ============================================================================

struct EndpointContext {
    std::string remote_host;
    uint16_t remote_port = 0;
    uint64_t connection_id = 0;
    std::string encode_profile;  // Resolved ONCE at connection time
    std::string decode_profile;  // Resolved ONCE at connection time

    // Convenience method to get endpoint string
    [[nodiscard]] std::string endpoint() const;
};

// ============================================================================
// PeerCodecConfig: Codec configuration for a peer
// ============================================================================

struct PeerCodecConfig {
    std::string encode_profile;  // Profile for sending
    std::string decode_profile;  // Profile for receiving
};

// ============================================================================
// PeerCodecManager: Peer-aware codec resolution
//
// Enables different codec configurations for different network peers.
// Uses two-level identification:
// - Level 1: Endpoint (IP:port) - bound at connection time
// - Level 2: SAC/SIC - optional refinement for per-source overrides
//
// Performance characteristics:
// - Connection-level binding resolves profiles ONCE (zero per-message overhead)
// - Thread-local caching provides lock-free hot path (typically <100ns,
//   varies by platform and cache state)
// - Atomic version invalidation for runtime profile switching
// - Designed for high-throughput scenarios (>1M lookups/sec with warm cache)
//
// Usage:
//   auto peerManager = std::make_shared<PeerCodecManager>(registry);
//   peerManager->setDefaultConfig({.encode_profile = "tx", .decode_profile = "rx"});
//   peerManager->bindEndpoint("192.168.1.100", 8600, {.encode_profile = "site_a"});
//   transceiver.setPeerCodecManager(peerManager);
// ============================================================================

class PeerCodecManager {
public:
    explicit PeerCodecManager(CustomRegistry& registry);
    ~PeerCodecManager() = default;

    // Non-copyable, non-movable (due to thread-local cache)
    PeerCodecManager(const PeerCodecManager&) = delete;
    PeerCodecManager& operator=(const PeerCodecManager&) = delete;

    // ========================================================================
    // Endpoint binding (Level 1)
    // ========================================================================

    // Bind codec configuration to an endpoint
    void bindEndpoint(std::string_view host, uint16_t port, const PeerCodecConfig& config);

    // Unbind endpoint configuration
    void unbindEndpoint(std::string_view host, uint16_t port);

    // Check if endpoint is bound
    [[nodiscard]] bool hasEndpointBinding(std::string_view host, uint16_t port) const;

    // Get endpoint binding (nullopt if not bound)
    [[nodiscard]] std::optional<PeerCodecConfig> getEndpointBinding(
        std::string_view host, uint16_t port) const;

    // ========================================================================
    // SAC/SIC binding (Level 2)
    // ========================================================================

    // Bind codec configuration to a data source (global, any endpoint)
    void bindDataSource(DataSourceId source, const PeerCodecConfig& config);

    // Bind codec configuration to a data source at a specific endpoint
    void bindDataSource(std::string_view host, uint16_t port,
                        DataSourceId source, const PeerCodecConfig& config);

    // Unbind data source configuration
    void unbindDataSource(DataSourceId source);
    void unbindDataSource(std::string_view host, uint16_t port, DataSourceId source);

    // ========================================================================
    // Default configuration
    // ========================================================================

    // Set default configuration for unknown peers
    void setDefaultConfig(const PeerCodecConfig& config);

    // Get default configuration (returns copy for thread-safety)
    [[nodiscard]] PeerCodecConfig defaultConfig() const;

    // ========================================================================
    // Runtime switching
    // ========================================================================

    // Switch configuration for an endpoint (invalidates cache)
    void switchConfig(std::string_view host, uint16_t port, const PeerCodecConfig& config);

    // ========================================================================
    // Connection-level binding
    // ========================================================================

    // Bind connection and resolve profiles (called ONCE per connection)
    // Returns EndpointContext with pre-resolved encode/decode profiles
    [[nodiscard]] EndpointContext bindConnection(std::string_view host, uint16_t port);

    // ========================================================================
    // Codec resolution (HOT PATH)
    // ========================================================================

    // Resolve codec using endpoint context (lock-free via thread-local cache)
    [[nodiscard]] ICategoryCodec* resolve(Category cat, bool is_encode,
                                          const EndpointContext& ctx);

    // Resolve codec with SAC/SIC refinement
    [[nodiscard]] ICategoryCodec* resolve(Category cat, bool is_encode,
                                          const EndpointContext& ctx,
                                          DataSourceId source);

    // ========================================================================
    // Cache management
    // ========================================================================

    // Invalidate all thread-local caches
    void invalidateAll();

    // Get current version (for testing/debugging)
    [[nodiscard]] uint64_t version() const noexcept;

    // Get instance ID (for testing/debugging)
    [[nodiscard]] uint64_t instanceId() const noexcept;

    // ========================================================================
    // Registry access
    // ========================================================================

    [[nodiscard]] CustomRegistry& registry() noexcept { return registry_; }
    [[nodiscard]] const CustomRegistry& registry() const noexcept { return registry_; }

private:
    // Generate a globally unique instance ID
    static uint64_t nextInstanceId();

    // Create endpoint key string
    static std::string makeEndpointKey(std::string_view host, uint16_t port);

    // Create endpoint+source key string
    static std::string makeEndpointSourceKey(std::string_view host, uint16_t port,
                                              DataSourceId source);

    // Resolve profile name for endpoint (with fallback chain)
    [[nodiscard]] std::string resolveProfile(std::string_view host, uint16_t port,
                                              bool is_encode) const;

    // Resolve profile name with data source refinement
    [[nodiscard]] std::string resolveProfileWithSource(std::string_view host, uint16_t port,
                                                        DataSourceId source,
                                                        bool is_encode) const;

    // Get codec from profile name
    [[nodiscard]] ICategoryCodec* getCodecFromProfile(Category cat,
                                                       const std::string& profile_name);

    // ========================================================================
    // Thread-local cache
    // ========================================================================

    struct CacheEntry {
        std::array<ICategoryCodec*, 256> encode_codecs{};
        std::array<ICategoryCodec*, 256> decode_codecs{};
        std::array<bool, 256> encode_valid{};
        std::array<bool, 256> decode_valid{};
        uint64_t connection_id = 0;
        uint64_t instance_id = 0;
        uint64_t version = 0;
        std::string encode_profile;  // Cached profile name
        std::string decode_profile;  // Cached profile name

        CacheEntry() {
            encode_codecs.fill(nullptr);
            decode_codecs.fill(nullptr);
            encode_valid.fill(false);
            decode_valid.fill(false);
        }
    };

    CacheEntry& getThreadLocal();

    // Members
    CustomRegistry& registry_;
    const uint64_t instance_id_;

    // Bindings (protected by mutex_)
    std::unordered_map<std::string, PeerCodecConfig> endpoint_bindings_;
    std::unordered_map<uint16_t, PeerCodecConfig> global_source_bindings_;  // SAC<<8|SIC -> config
    std::unordered_map<std::string, PeerCodecConfig> endpoint_source_bindings_;  // endpoint:SAC:SIC -> config
    PeerCodecConfig default_config_;

    mutable std::shared_mutex mutex_;
    std::atomic<uint64_t> version_{0};
    std::atomic<uint64_t> next_connection_id_{1};
};

} // namespace sentrix::codec
