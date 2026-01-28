// SPDX-License-Identifier: MIT
// SENTRIX - Peer-Aware Codec Resolution Implementation

#include <sentrix/codec/peer_codec_manager.hpp>
#include <format>
#include <functional>

namespace sentrix::codec {

// ============================================================================
// PeerId Implementation
// ============================================================================

PeerId PeerId::fromEndpoint(std::string_view host, uint16_t port) {
    PeerId id;
    id.endpoint = std::format("{}:{}", host, port);
    return id;
}

PeerId PeerId::fromEndpointAndSource(std::string_view endpoint, DataSourceId src) {
    PeerId id;
    id.endpoint = std::string(endpoint);
    id.data_source = src;
    return id;
}

size_t PeerId::hash() const noexcept {
    size_t h = std::hash<std::string>{}(endpoint);
    if (data_source) {
        h ^= std::hash<uint16_t>{}(data_source->combined()) << 1;
    }
    return h;
}

// ============================================================================
// EndpointContext Implementation
// ============================================================================

std::string EndpointContext::endpoint() const {
    return std::format("{}:{}", remote_host, remote_port);
}

// ============================================================================
// PeerCodecManager Implementation
// ============================================================================

PeerCodecManager::PeerCodecManager(CustomRegistry& registry)
    : registry_(registry)
    , instance_id_(nextInstanceId()) {
}

uint64_t PeerCodecManager::nextInstanceId() {
    static std::atomic<uint64_t> counter{1};  // Start at 1 so 0 means "uninitialized"
    return counter.fetch_add(1, std::memory_order_relaxed);
}

std::string PeerCodecManager::makeEndpointKey(std::string_view host, uint16_t port) {
    return std::format("{}:{}", host, port);
}

std::string PeerCodecManager::makeEndpointSourceKey(std::string_view host, uint16_t port,
                                                     DataSourceId source) {
    return std::format("{}:{}:{}:{}", host, port, source.sac, source.sic);
}

// ============================================================================
// Endpoint Binding (Level 1)
// ============================================================================

void PeerCodecManager::bindEndpoint(std::string_view host, uint16_t port,
                                     const PeerCodecConfig& config) {
    std::unique_lock lock(mutex_);
    endpoint_bindings_[makeEndpointKey(host, port)] = config;
    version_.fetch_add(1, std::memory_order_release);
}

void PeerCodecManager::unbindEndpoint(std::string_view host, uint16_t port) {
    std::unique_lock lock(mutex_);
    endpoint_bindings_.erase(makeEndpointKey(host, port));
    version_.fetch_add(1, std::memory_order_release);
}

bool PeerCodecManager::hasEndpointBinding(std::string_view host, uint16_t port) const {
    std::shared_lock lock(mutex_);
    return endpoint_bindings_.contains(makeEndpointKey(host, port));
}

std::optional<PeerCodecConfig> PeerCodecManager::getEndpointBinding(
    std::string_view host, uint16_t port) const {
    std::shared_lock lock(mutex_);
    auto key = makeEndpointKey(host, port);
    auto it = endpoint_bindings_.find(key);
    if (it != endpoint_bindings_.end()) {
        return it->second;
    }
    return std::nullopt;
}

// ============================================================================
// SAC/SIC Binding (Level 2)
// ============================================================================

void PeerCodecManager::bindDataSource(DataSourceId source, const PeerCodecConfig& config) {
    std::unique_lock lock(mutex_);
    global_source_bindings_[source.combined()] = config;
    version_.fetch_add(1, std::memory_order_release);
}

void PeerCodecManager::bindDataSource(std::string_view host, uint16_t port,
                                       DataSourceId source, const PeerCodecConfig& config) {
    std::unique_lock lock(mutex_);
    endpoint_source_bindings_[makeEndpointSourceKey(host, port, source)] = config;
    version_.fetch_add(1, std::memory_order_release);
}

void PeerCodecManager::unbindDataSource(DataSourceId source) {
    std::unique_lock lock(mutex_);
    global_source_bindings_.erase(source.combined());
    version_.fetch_add(1, std::memory_order_release);
}

void PeerCodecManager::unbindDataSource(std::string_view host, uint16_t port,
                                         DataSourceId source) {
    std::unique_lock lock(mutex_);
    endpoint_source_bindings_.erase(makeEndpointSourceKey(host, port, source));
    version_.fetch_add(1, std::memory_order_release);
}

// ============================================================================
// Default Configuration
// ============================================================================

void PeerCodecManager::setDefaultConfig(const PeerCodecConfig& config) {
    std::unique_lock lock(mutex_);
    default_config_ = config;
    version_.fetch_add(1, std::memory_order_release);
}

PeerCodecConfig PeerCodecManager::defaultConfig() const {
    std::shared_lock lock(mutex_);
    return default_config_;
}

// ============================================================================
// Runtime Switching
// ============================================================================

void PeerCodecManager::switchConfig(std::string_view host, uint16_t port,
                                     const PeerCodecConfig& config) {
    std::unique_lock lock(mutex_);
    endpoint_bindings_[makeEndpointKey(host, port)] = config;
    version_.fetch_add(1, std::memory_order_release);
}

// ============================================================================
// Connection-Level Binding
// ============================================================================

EndpointContext PeerCodecManager::bindConnection(std::string_view host, uint16_t port) {
    EndpointContext ctx;
    ctx.remote_host = std::string(host);
    ctx.remote_port = port;
    ctx.connection_id = next_connection_id_.fetch_add(1, std::memory_order_relaxed);

    // Resolve profiles once at connection time
    std::shared_lock lock(mutex_);
    ctx.encode_profile = resolveProfile(host, port, /*is_encode=*/true);
    ctx.decode_profile = resolveProfile(host, port, /*is_encode=*/false);

    return ctx;
}

// ============================================================================
// Profile Resolution
// ============================================================================

std::string PeerCodecManager::resolveProfile(std::string_view host, uint16_t port,
                                              bool is_encode) const {
    // Note: Caller must hold at least shared lock on mutex_

    // Check endpoint binding first
    auto key = makeEndpointKey(host, port);
    auto it = endpoint_bindings_.find(key);
    if (it != endpoint_bindings_.end()) {
        return is_encode ? it->second.encode_profile : it->second.decode_profile;
    }

    // Fall back to default
    return is_encode ? default_config_.encode_profile : default_config_.decode_profile;
}

std::string PeerCodecManager::resolveProfileWithSource(std::string_view host, uint16_t port,
                                                        DataSourceId source,
                                                        bool is_encode) const {
    // Note: Caller must hold at least shared lock on mutex_

    // Check endpoint+source binding first (most specific)
    auto endpoint_source_key = makeEndpointSourceKey(host, port, source);
    auto it = endpoint_source_bindings_.find(endpoint_source_key);
    if (it != endpoint_source_bindings_.end()) {
        return is_encode ? it->second.encode_profile : it->second.decode_profile;
    }

    // Check global source binding
    auto source_it = global_source_bindings_.find(source.combined());
    if (source_it != global_source_bindings_.end()) {
        return is_encode ? source_it->second.encode_profile : source_it->second.decode_profile;
    }

    // Fall back to endpoint-level resolution
    return resolveProfile(host, port, is_encode);
}

// ============================================================================
// Codec Resolution (HOT PATH)
// ============================================================================

ICategoryCodec* PeerCodecManager::getCodecFromProfile(Category cat,
                                                       const std::string& profile_name) {
    if (profile_name.empty()) {
        // Use base registry when no profile specified
        return registry_.baseRegistry().getCodec(cat);
    }

    // Try to get profile from registry
    CodecProfile* profile = registry_.getProfile(profile_name);
    if (!profile) {
        // Profile doesn't exist, fall back to base registry
        return registry_.baseRegistry().getCodec(cat);
    }

    // Create profile lookup function
    auto profileLookup = [this](std::string_view parent_name) -> const CodecProfile* {
        return registry_.getProfile(parent_name);
    };

    // Try to resolve codec from profile (with parent chain)
    // This will return nullptr if:
    // - No codec found in any profile in the chain, OR
    // - Category is disabled at some level in the chain
    ICategoryCodec* codec = profile->resolveCodecWithParent(cat, profileLookup);

    if (codec) {
        return codec;
    }

    // Codec not found in profile chain.
    // Check if category is disabled anywhere in the chain.
    // If disabled, do NOT fall back to base registry.
    if (profile->isCategoryDisabledWithParent(cat, profileLookup)) {
        return nullptr;
    }

    // Not disabled, fall back to base registry
    return registry_.baseRegistry().getCodec(cat);
}

PeerCodecManager::CacheEntry& PeerCodecManager::getThreadLocal() {
    thread_local CacheEntry entry;
    return entry;
}

ICategoryCodec* PeerCodecManager::resolve(Category cat, bool is_encode,
                                           const EndpointContext& ctx) {
    uint8_t idx = value(cat);
    auto& entry = getThreadLocal();

    // Check instance ID first - invalidate entire cache if from different instance
    if (entry.instance_id != instance_id_) {
        entry.encode_valid.fill(false);
        entry.decode_valid.fill(false);
        entry.instance_id = instance_id_;
        entry.version = 0;
        entry.connection_id = 0;
        entry.encode_profile.clear();
        entry.decode_profile.clear();
    }

    // Check version (acquire to sync with invalidation)
    uint64_t current_version = version_.load(std::memory_order_acquire);
    if (entry.version != current_version) {
        // Cache is stale, invalidate all entries
        entry.encode_valid.fill(false);
        entry.decode_valid.fill(false);
        entry.version = current_version;
        entry.connection_id = 0;  // Force profile re-cache
        entry.encode_profile.clear();
        entry.decode_profile.clear();
    }

    // Check if connection ID changed (different endpoint)
    if (entry.connection_id != ctx.connection_id) {
        entry.encode_valid.fill(false);
        entry.decode_valid.fill(false);
        entry.connection_id = ctx.connection_id;
        entry.encode_profile = ctx.encode_profile;
        entry.decode_profile = ctx.decode_profile;
    }

    // Select appropriate arrays based on encode/decode
    auto& codecs = is_encode ? entry.encode_codecs : entry.decode_codecs;
    auto& valid = is_encode ? entry.encode_valid : entry.decode_valid;
    const auto& profile_name = is_encode ? entry.encode_profile : entry.decode_profile;

    // Check if cached
    if (valid[idx]) {
        return codecs[idx];
    }

    // Cache miss - fetch codec from profile
    ICategoryCodec* codec = getCodecFromProfile(cat, profile_name);
    codecs[idx] = codec;
    valid[idx] = true;
    return codec;
}

ICategoryCodec* PeerCodecManager::resolve(Category cat, bool is_encode,
                                           const EndpointContext& ctx,
                                           DataSourceId source) {
    // For SAC/SIC resolution, we need to check if there's a specific binding
    // This path is slightly slower as it may need lock
    std::string profile_name;
    {
        std::shared_lock lock(mutex_);
        profile_name = resolveProfileWithSource(ctx.remote_host, ctx.remote_port,
                                                 source, is_encode);
    }

    // Check if it matches the connection-level profile (most common case)
    const auto& ctx_profile = is_encode ? ctx.encode_profile : ctx.decode_profile;
    if (profile_name == ctx_profile) {
        // Same profile as connection-level, use cached path
        return resolve(cat, is_encode, ctx);
    }

    // Different profile for this source - lookup directly (no cache for source-specific)
    return getCodecFromProfile(cat, profile_name);
}

// ============================================================================
// Cache Management
// ============================================================================

void PeerCodecManager::invalidateAll() {
    version_.fetch_add(1, std::memory_order_release);
}

uint64_t PeerCodecManager::version() const noexcept {
    return version_.load(std::memory_order_relaxed);
}

uint64_t PeerCodecManager::instanceId() const noexcept {
    return instance_id_;
}

} // namespace sentrix::codec
