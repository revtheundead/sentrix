// SPDX-License-Identifier: MIT
// SENTRIX - Codec Profile for Custom Category Extension

#pragma once

#include <sentrix/codec/codec_base.hpp>
#include <sentrix/core/types.hpp>
#include <functional>
#include <memory>
#include <set>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace sentrix::codec {

// Forward declaration
class CustomRegistry;

// ============================================================================
// CodecProfile: Named configuration for codec customization
//
// A profile allows:
// - Adding new custom categories (codecs for new category numbers)
// - Overriding existing categories (replacing default codecs)
// - Disabling categories (preventing them from being used)
//
// Thread-safety:
// All public methods are thread-safe. The profile can be safely read from
// multiple threads while being modified from another thread. However, it is
// recommended to configure profiles before use (at startup) and then only
// read from them during operation.
// ============================================================================

class CodecProfile {
public:
    // ========================================================================
    // Construction
    // ========================================================================

    explicit CodecProfile(std::string_view name);

    // Non-copyable, non-movable (due to internal mutex)
    CodecProfile(const CodecProfile&) = delete;
    CodecProfile& operator=(const CodecProfile&) = delete;
    CodecProfile(CodecProfile&&) = delete;
    CodecProfile& operator=(CodecProfile&&) = delete;

    ~CodecProfile() = default;

    // ========================================================================
    // Identity
    // ========================================================================

    // Name is immutable after construction, so no lock needed
    [[nodiscard]] std::string_view name() const noexcept { return name_; }

    [[nodiscard]] std::string description() const;

    void setDescription(std::string_view desc);

    // ========================================================================
    // Profile inheritance/composition
    // ========================================================================

    // Set parent profile name (for inheritance)
    void setParent(std::string_view parent_name);

    [[nodiscard]] std::string parent() const;

    [[nodiscard]] bool hasParent() const;

    // ========================================================================
    // Custom codecs (new categories not in base registry)
    // ========================================================================

    // Register a custom codec instance
    void registerCustomCodec(std::unique_ptr<ICategoryCodec> codec);

    // Register a custom codec by type
    template<typename T>
        requires std::derived_from<T, ICategoryCodec>
    void registerCustomCodec() {
        registerCustomCodec(std::make_unique<T>());
    }

    // Check if a custom codec exists
    [[nodiscard]] bool hasCustomCodec(Category cat) const;

    // Get custom codec (nullptr if not found)
    [[nodiscard]] ICategoryCodec* getCustomCodec(Category cat);
    [[nodiscard]] const ICategoryCodec* getCustomCodec(Category cat) const;

    // Remove a custom codec
    // Returns true if the codec was found and removed
    bool removeCustomCodec(Category cat);

    // ========================================================================
    // Override codecs (replace default codecs from base registry)
    // ========================================================================

    // Register an override codec instance
    void registerOverride(std::unique_ptr<ICategoryCodec> codec);

    // Register an override codec by type
    template<typename T>
        requires std::derived_from<T, ICategoryCodec>
    void registerOverride() {
        registerOverride(std::make_unique<T>());
    }

    // Check if an override exists
    [[nodiscard]] bool hasOverride(Category cat) const;

    // Get override codec (nullptr if not found)
    [[nodiscard]] ICategoryCodec* getOverrideCodec(Category cat);
    [[nodiscard]] const ICategoryCodec* getOverrideCodec(Category cat) const;

    // Remove an override codec
    // Returns true if the override was found and removed
    bool removeOverride(Category cat);

    // ========================================================================
    // Category disable/enable
    // ========================================================================

    // Disable a category (prevent it from being used)
    void disableCategory(Category cat);

    // Re-enable a previously disabled category
    void enableCategory(Category cat);

    // Check if a category is disabled
    [[nodiscard]] bool isCategoryDisabled(Category cat) const;

    // ========================================================================
    // Query methods
    // ========================================================================

    // Get all custom category numbers
    [[nodiscard]] std::vector<Category> customCategories() const;

    // Get all overridden category numbers
    [[nodiscard]] std::vector<Category> overriddenCategories() const;

    // Get all disabled category numbers
    [[nodiscard]] std::vector<Category> disabledCategories() const;

    // ========================================================================
    // Internal resolution (called by CustomRegistry)
    // ========================================================================

    // Resolve codec for a category within this profile
    // Returns nullptr if no codec found (falls through to parent/default)
    // Does NOT check disabled - caller must check isCategoryDisabled() first
    [[nodiscard]] ICategoryCodec* resolveCodec(Category cat);
    [[nodiscard]] const ICategoryCodec* resolveCodec(Category cat) const;

    // Profile lookup function type for parent traversal
    using ProfileLookupFn = std::function<const CodecProfile*(std::string_view)>;

    // Check if category is disabled anywhere in the profile chain
    // (this profile or any parent)
    [[nodiscard]] bool isCategoryDisabledWithParent(
        Category cat, const ProfileLookupFn& profileLookup) const;

    // Resolve with parent chain (used by CustomRegistry)
    // Returns nullptr if not found in this profile or any parent, or if
    // the category is disabled anywhere in the chain.
    // Detects and handles circular parent references (returns nullptr if cycle detected)
    //
    // The profileLookup function is used to find parent profiles without
    // acquiring additional locks (caller must ensure thread-safety).
    [[nodiscard]] ICategoryCodec* resolveCodecWithParent(
        Category cat, const ProfileLookupFn& profileLookup);
    [[nodiscard]] const ICategoryCodec* resolveCodecWithParent(
        Category cat, const ProfileLookupFn& profileLookup) const;

private:
    // Internal helper with cycle detection
    [[nodiscard]] ICategoryCodec* resolveCodecWithParentImpl(
        Category cat, const ProfileLookupFn& profileLookup,
        std::unordered_set<std::string_view>& visited);
    [[nodiscard]] const ICategoryCodec* resolveCodecWithParentImpl(
        Category cat, const ProfileLookupFn& profileLookup,
        std::unordered_set<std::string_view>& visited) const;

    // Internal helper for disabled check with cycle detection
    [[nodiscard]] bool isCategoryDisabledWithParentImpl(
        Category cat, const ProfileLookupFn& profileLookup,
        std::unordered_set<std::string_view>& visited) const;

private:
    std::string name_;
    std::string description_;
    std::string parent_profile_;

    // Custom codecs for new categories
    std::unordered_map<Category, std::unique_ptr<ICategoryCodec>> custom_codecs_;

    // Override codecs for existing categories
    std::unordered_map<Category, std::unique_ptr<ICategoryCodec>> override_codecs_;

    // Disabled categories
    std::set<Category> disabled_categories_;

    // Mutex for thread-safe access
    mutable std::shared_mutex mutex_;
};

} // namespace sentrix::codec
