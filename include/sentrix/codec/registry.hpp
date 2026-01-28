// SPDX-License-Identifier: MIT
// SENTRIX - Category Codec Registry

#pragma once

#include <sentrix/codec/codec_base.hpp>
#include <sentrix/core/types.hpp>
#include <functional>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

namespace sentrix::codec {

// ============================================================================
// CategoryRegistry: Manages registration and lookup of category codecs
//
// Thread-safe singleton pattern with lazy initialization.
// Supports both compile-time (auto-registration) and runtime registration.
// ============================================================================

class CategoryRegistry {
public:
    // ========================================================================
    // Singleton access
    // ========================================================================

    static CategoryRegistry& instance();

    // Non-copyable, non-movable
    CategoryRegistry(const CategoryRegistry&) = delete;
    CategoryRegistry& operator=(const CategoryRegistry&) = delete;

    // ========================================================================
    // Registration
    // ========================================================================

    // Register a codec instance
    void registerCodec(std::unique_ptr<ICategoryCodec> codec);

    // Register a codec by type (creates instance)
    template<typename T>
        requires std::derived_from<T, ICategoryCodec>
    void registerCodec() {
        registerCodec(std::make_unique<T>());
    }

    // Unregister a codec
    bool unregisterCodec(Category cat);

    // ========================================================================
    // Lookup
    // ========================================================================

    // Get codec for category (returns nullptr if not registered)
    [[nodiscard]] ICategoryCodec* getCodec(Category cat);
    [[nodiscard]] const ICategoryCodec* getCodec(Category cat) const;

    // Check if category is registered
    [[nodiscard]] bool hasCodec(Category cat) const;

    // Get all registered categories
    [[nodiscard]] std::vector<Category> registeredCategories() const;

    // Get count of registered codecs
    [[nodiscard]] size_t codecCount() const;

    // ========================================================================
    // Convenience decoding
    // ========================================================================

    // Decode a record given just bytes (looks up codec by category)
    [[nodiscard]] Result<Message> decode(std::span<const uint8_t> frame_data) const;

    // Decode a data block
    [[nodiscard]] Result<std::vector<Message>>
        decodeBlock(const framing::DataBlock& block) const;

    // ========================================================================
    // Cache invalidation support
    // ========================================================================

    using InvalidationCallback = std::function<void()>;

    // Set callback to be notified when codecs change
    void setInvalidationCallback(InvalidationCallback cb) {
        std::unique_lock lock(mutex_);
        invalidation_cb_ = std::move(cb);
    }

    // Clear the invalidation callback
    void clearInvalidationCallback() {
        std::unique_lock lock(mutex_);
        invalidation_cb_ = nullptr;
    }

    // ========================================================================
    // Auto-registration helper
    // ========================================================================

    template<typename T>
    struct AutoRegister {
        AutoRegister() {
            CategoryRegistry::instance().registerCodec<T>();
        }
    };

private:
    CategoryRegistry() = default;

    // Notify invalidation callback (call while holding write lock)
    void notifyInvalidation() {
        if (invalidation_cb_) {
            invalidation_cb_();
        }
    }

    mutable std::shared_mutex mutex_;
    std::unordered_map<Category, std::unique_ptr<ICategoryCodec>> codecs_;
    InvalidationCallback invalidation_cb_;
};

// ============================================================================
// Convenience macro for auto-registration
//
// Usage in .cpp file:
//   SENTRIX_REGISTER_CODEC(Cat048Codec);
// ============================================================================

#define SENTRIX_REGISTER_CODEC(CodecClass) \
    namespace { \
        static const ::sentrix::codec::CategoryRegistry::AutoRegister<CodecClass> \
            _auto_register_##CodecClass{}; \
    }

// ============================================================================
// Multi-category decoder (processes stream with mixed categories)
// ============================================================================

class MultiCategoryDecoder {
public:
    explicit MultiCategoryDecoder(const CategoryRegistry& registry = CategoryRegistry::instance());

    // Decode all records from a data block
    [[nodiscard]] Result<std::vector<Message>>
        decodeBlock(const framing::DataBlock& block) const;

    // Decode multiple data blocks
    [[nodiscard]] std::vector<Result<std::vector<Message>>>
        decodeBlocks(std::span<const framing::DataBlock> blocks) const;

    // Statistics
    struct Stats {
        uint64_t blocks_processed = 0;
        uint64_t messages_decoded = 0;
        uint64_t decode_errors = 0;
        std::unordered_map<Category, uint64_t> messages_per_category;
    };

    [[nodiscard]] const Stats& stats() const noexcept { return stats_; }
    void resetStats() { stats_ = {}; }

private:
    const CategoryRegistry& registry_;
    mutable Stats stats_;
};

} // namespace sentrix::codec
