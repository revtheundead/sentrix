// SPDX-License-Identifier: MIT
// SENTRIX - Thread-Local Codec Cache

#pragma once

#include <sentrix/codec/codec_base.hpp>
#include <sentrix/codec/registry.hpp>
#include <sentrix/core/types.hpp>
#include <array>
#include <atomic>
#include <cstdint>

namespace sentrix::codec {

// ============================================================================
// CodecCache: Thread-local cache for codec lookups
//
// Eliminates shared_mutex contention by caching codec pointers per-thread.
// Uses a combined instance ID + version counter to handle invalidation.
//
// IMPORTANT: Thread-local cache entries have static duration and persist
// across CodecCache instances. We use a globally unique instance_id to ensure
// stale entries from previous CodecCache instances are properly invalidated.
// ============================================================================

class CodecCache {
public:
    explicit CodecCache(CategoryRegistry& registry)
        : registry_(registry)
        , instance_id_(nextInstanceId()) {
        // Register for invalidation callbacks
        registry_.setInvalidationCallback([this]() { invalidateAll(); });
    }

    ~CodecCache() {
        // Clear the invalidation callback to prevent dangling reference
        registry_.clearInvalidationCallback();
    }

    // Non-copyable, non-movable (due to callback registration)
    CodecCache(const CodecCache&) = delete;
    CodecCache& operator=(const CodecCache&) = delete;

    // Get codec for category (thread-local cache lookup, lock-free in hot path)
    [[nodiscard]] ICategoryCodec* get(Category cat) {
        uint8_t idx = value(cat);
        auto& entry = getThreadLocal();

        // Check instance ID first - invalidate entire cache if from different instance
        // This handles the case where thread-local entries persist across CodecCache lifetimes
        if (entry.instance_id != instance_id_) {
            entry.valid.fill(false);
            entry.instance_id = instance_id_;
            entry.version = 0;  // Reset version for this new instance
        }

        // Check version (acquire to sync with invalidation)
        uint64_t current_version = version_.load(std::memory_order_acquire);
        if (entry.version != current_version) {
            // Cache is stale, invalidate all entries
            entry.valid.fill(false);
            entry.version = current_version;
        }

        // Check if cached
        if (entry.valid[idx]) {
            return entry.codecs[idx];
        }

        // Cache miss - fetch from registry (with lock)
        ICategoryCodec* codec = registry_.getCodec(cat);
        entry.codecs[idx] = codec;
        entry.valid[idx] = true;
        return codec;
    }

    // Invalidate all thread-local caches
    // Called when codecs are registered/unregistered
    void invalidateAll() {
        // Increment version with release ordering so all threads see the new value
        version_.fetch_add(1, std::memory_order_release);
    }

    // Get current version (for testing/debugging)
    [[nodiscard]] uint64_t version() const noexcept {
        return version_.load(std::memory_order_relaxed);
    }

    // Get instance ID (for testing/debugging)
    [[nodiscard]] uint64_t instanceId() const noexcept {
        return instance_id_;
    }

private:
    // Generate a globally unique instance ID
    static uint64_t nextInstanceId() {
        static std::atomic<uint64_t> counter{1};  // Start at 1 so 0 means "uninitialized"
        return counter.fetch_add(1, std::memory_order_relaxed);
    }

    struct ThreadLocalEntry {
        std::array<ICategoryCodec*, 256> codecs{};
        std::array<bool, 256> valid{};
        uint64_t instance_id = 0;  // Which CodecCache instance this entry belongs to
        uint64_t version = 0;      // Version within that instance

        ThreadLocalEntry() {
            codecs.fill(nullptr);
            valid.fill(false);
        }
    };

    ThreadLocalEntry& getThreadLocal() {
        // Thread-local storage for cache entries
        thread_local ThreadLocalEntry entry;
        return entry;
    }

    CategoryRegistry& registry_;
    const uint64_t instance_id_;  // Unique ID for this CodecCache instance
    std::atomic<uint64_t> version_{0};
};

} // namespace sentrix::codec
