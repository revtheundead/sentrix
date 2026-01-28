// SPDX-License-Identifier: MIT
// SENTRIX - Codec Profile Implementation

#include <sentrix/codec/codec_profile.hpp>
#include <algorithm>

namespace sentrix::codec {

// ============================================================================
// Construction
// ============================================================================

CodecProfile::CodecProfile(std::string_view name)
    : name_(name) {}

// ============================================================================
// Identity
// ============================================================================

std::string CodecProfile::description() const {
    std::shared_lock lock(mutex_);
    return description_;
}

void CodecProfile::setDescription(std::string_view desc) {
    std::unique_lock lock(mutex_);
    description_ = std::string(desc);
}

// ============================================================================
// Profile inheritance/composition
// ============================================================================

void CodecProfile::setParent(std::string_view parent_name) {
    std::unique_lock lock(mutex_);
    parent_profile_ = std::string(parent_name);
}

std::string CodecProfile::parent() const {
    std::shared_lock lock(mutex_);
    return parent_profile_;
}

bool CodecProfile::hasParent() const {
    std::shared_lock lock(mutex_);
    return !parent_profile_.empty();
}

// ============================================================================
// Custom codecs
// ============================================================================

void CodecProfile::registerCustomCodec(std::unique_ptr<ICategoryCodec> codec) {
    if (!codec) return;
    std::unique_lock lock(mutex_);
    auto cat = codec->category();
    custom_codecs_[cat] = std::move(codec);
}

bool CodecProfile::hasCustomCodec(Category cat) const {
    std::shared_lock lock(mutex_);
    return custom_codecs_.contains(cat);
}

ICategoryCodec* CodecProfile::getCustomCodec(Category cat) {
    std::shared_lock lock(mutex_);
    auto it = custom_codecs_.find(cat);
    return it != custom_codecs_.end() ? it->second.get() : nullptr;
}

const ICategoryCodec* CodecProfile::getCustomCodec(Category cat) const {
    std::shared_lock lock(mutex_);
    auto it = custom_codecs_.find(cat);
    return it != custom_codecs_.end() ? it->second.get() : nullptr;
}

bool CodecProfile::removeCustomCodec(Category cat) {
    std::unique_lock lock(mutex_);
    return custom_codecs_.erase(cat) > 0;
}

// ============================================================================
// Override codecs
// ============================================================================

void CodecProfile::registerOverride(std::unique_ptr<ICategoryCodec> codec) {
    if (!codec) return;
    std::unique_lock lock(mutex_);
    auto cat = codec->category();
    override_codecs_[cat] = std::move(codec);
}

bool CodecProfile::hasOverride(Category cat) const {
    std::shared_lock lock(mutex_);
    return override_codecs_.contains(cat);
}

ICategoryCodec* CodecProfile::getOverrideCodec(Category cat) {
    std::shared_lock lock(mutex_);
    auto it = override_codecs_.find(cat);
    return it != override_codecs_.end() ? it->second.get() : nullptr;
}

const ICategoryCodec* CodecProfile::getOverrideCodec(Category cat) const {
    std::shared_lock lock(mutex_);
    auto it = override_codecs_.find(cat);
    return it != override_codecs_.end() ? it->second.get() : nullptr;
}

bool CodecProfile::removeOverride(Category cat) {
    std::unique_lock lock(mutex_);
    return override_codecs_.erase(cat) > 0;
}

// ============================================================================
// Category disable/enable
// ============================================================================

void CodecProfile::disableCategory(Category cat) {
    std::unique_lock lock(mutex_);
    disabled_categories_.insert(cat);
}

void CodecProfile::enableCategory(Category cat) {
    std::unique_lock lock(mutex_);
    disabled_categories_.erase(cat);
}

bool CodecProfile::isCategoryDisabled(Category cat) const {
    std::shared_lock lock(mutex_);
    return disabled_categories_.contains(cat);
}

// ============================================================================
// Query methods
// ============================================================================

std::vector<Category> CodecProfile::customCategories() const {
    std::shared_lock lock(mutex_);
    std::vector<Category> result;
    result.reserve(custom_codecs_.size());
    for (const auto& [cat, _] : custom_codecs_) {
        result.push_back(cat);
    }
    std::sort(result.begin(), result.end());
    return result;
}

std::vector<Category> CodecProfile::overriddenCategories() const {
    std::shared_lock lock(mutex_);
    std::vector<Category> result;
    result.reserve(override_codecs_.size());
    for (const auto& [cat, _] : override_codecs_) {
        result.push_back(cat);
    }
    std::sort(result.begin(), result.end());
    return result;
}

std::vector<Category> CodecProfile::disabledCategories() const {
    std::shared_lock lock(mutex_);
    return std::vector<Category>(
        disabled_categories_.begin(),
        disabled_categories_.end()
    );
}

// ============================================================================
// Internal resolution
// ============================================================================

ICategoryCodec* CodecProfile::resolveCodec(Category cat) {
    std::shared_lock lock(mutex_);
    // Check custom codecs first
    auto custom_it = custom_codecs_.find(cat);
    if (custom_it != custom_codecs_.end()) {
        return custom_it->second.get();
    }
    // Then check overrides
    auto override_it = override_codecs_.find(cat);
    return override_it != override_codecs_.end() ? override_it->second.get() : nullptr;
}

const ICategoryCodec* CodecProfile::resolveCodec(Category cat) const {
    std::shared_lock lock(mutex_);
    // Check custom codecs first
    auto custom_it = custom_codecs_.find(cat);
    if (custom_it != custom_codecs_.end()) {
        return custom_it->second.get();
    }
    // Then check overrides
    auto override_it = override_codecs_.find(cat);
    return override_it != override_codecs_.end() ? override_it->second.get() : nullptr;
}

bool CodecProfile::isCategoryDisabledWithParent(
    Category cat, const ProfileLookupFn& profileLookup) const {

    std::unordered_set<std::string_view> visited;
    return isCategoryDisabledWithParentImpl(cat, profileLookup, visited);
}

bool CodecProfile::isCategoryDisabledWithParentImpl(
    Category cat, const ProfileLookupFn& profileLookup,
    std::unordered_set<std::string_view>& visited) const {

    // Check for cycle
    if (visited.contains(name_)) {
        return false;  // Cycle detected, treat as not disabled
    }
    visited.insert(name_);

    // Check if disabled at this level
    if (isCategoryDisabled(cat)) {
        return true;
    }

    // Check parent profile if exists
    std::string parent_name;
    {
        std::shared_lock lock(mutex_);
        if (parent_profile_.empty()) {
            return false;
        }
        parent_name = parent_profile_;
    }

    const auto* parent = profileLookup(parent_name);
    if (parent) {
        return parent->isCategoryDisabledWithParentImpl(cat, profileLookup, visited);
    }

    return false;
}

ICategoryCodec* CodecProfile::resolveCodecWithParent(
    Category cat, const ProfileLookupFn& profileLookup) {
    // Delegate to const version - codecs are owned by profiles, so non-const
    // access is safe when called on a non-const profile
    return const_cast<ICategoryCodec*>(
        static_cast<const CodecProfile*>(this)->resolveCodecWithParent(cat, profileLookup));
}

const ICategoryCodec* CodecProfile::resolveCodecWithParent(
    Category cat, const ProfileLookupFn& profileLookup) const {

    std::unordered_set<std::string_view> visited;
    return resolveCodecWithParentImpl(cat, profileLookup, visited);
}

ICategoryCodec* CodecProfile::resolveCodecWithParentImpl(
    Category cat, const ProfileLookupFn& profileLookup,
    std::unordered_set<std::string_view>& visited) {
    // Delegate to const version for consistent implementation
    return const_cast<ICategoryCodec*>(
        static_cast<const CodecProfile*>(this)->resolveCodecWithParentImpl(
            cat, profileLookup, visited));
}

const ICategoryCodec* CodecProfile::resolveCodecWithParentImpl(
    Category cat, const ProfileLookupFn& profileLookup,
    std::unordered_set<std::string_view>& visited) const {

    // Check for cycle - if we've visited this profile before, stop
    // Note: name_ is immutable, so no lock needed for this check
    if (visited.contains(name_)) {
        return nullptr;  // Cycle detected, stop traversal
    }
    visited.insert(name_);

    // Check if category is disabled at this level of the hierarchy
    // Note: The top-level profile's disabled check is done by CustomRegistry,
    // but we need to check parent profiles in the chain as well.
    if (isCategoryDisabled(cat)) {
        return nullptr;  // Category disabled in this profile
    }

    // Try this profile first (acquires shared lock internally)
    if (const auto* codec = resolveCodec(cat)) {
        return codec;
    }

    // Check parent profile if exists
    std::string parent_name;
    {
        std::shared_lock lock(mutex_);
        if (parent_profile_.empty()) {
            return nullptr;
        }
        parent_name = parent_profile_;
    }

    const auto* parent = profileLookup(parent_name);
    if (parent) {
        return parent->resolveCodecWithParentImpl(cat, profileLookup, visited);
    }

    return nullptr;
}

} // namespace sentrix::codec
