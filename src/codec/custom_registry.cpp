// SPDX-License-Identifier: MIT
// SENTRIX - Custom Registry Implementation

#include <sentrix/codec/custom_registry.hpp>
#include <algorithm>
#include <set>

namespace sentrix::codec {

// ============================================================================
// Thread-local storage
// ============================================================================

thread_local std::optional<std::string> CustomRegistry::tls_profile_override_;

// ============================================================================
// Construction
// ============================================================================

CustomRegistry::CustomRegistry()
    : base_(&CategoryRegistry::instance()) {}

CustomRegistry::CustomRegistry(CategoryRegistry& base)
    : base_(&base) {}

// ============================================================================
// Profile management
// ============================================================================

void CustomRegistry::addProfile(std::unique_ptr<CodecProfile> profile) {
    if (!profile) return;

    std::unique_lock lock(mutex_);
    std::string name(profile->name());
    profiles_[name] = std::move(profile);
}

bool CustomRegistry::removeProfile(std::string_view name) {
    std::unique_lock lock(mutex_);

    auto it = profiles_.find(std::string(name));
    if (it == profiles_.end()) {
        return false;
    }

    // Clear active profile if it's being removed
    if (active_profile_ == it->second.get()) {
        active_profile_ = nullptr;
    }

    profiles_.erase(it);
    return true;
}

CodecProfile* CustomRegistry::getProfile(std::string_view name) {
    std::shared_lock lock(mutex_);
    auto it = profiles_.find(std::string(name));
    return it != profiles_.end() ? it->second.get() : nullptr;
}

const CodecProfile* CustomRegistry::getProfile(std::string_view name) const {
    std::shared_lock lock(mutex_);
    auto it = profiles_.find(std::string(name));
    return it != profiles_.end() ? it->second.get() : nullptr;
}

std::vector<std::string> CustomRegistry::profileNames() const {
    std::shared_lock lock(mutex_);
    std::vector<std::string> result;
    result.reserve(profiles_.size());
    for (const auto& [name, _] : profiles_) {
        result.push_back(name);
    }
    std::sort(result.begin(), result.end());
    return result;
}

bool CustomRegistry::hasProfile(std::string_view name) const {
    std::shared_lock lock(mutex_);
    return profiles_.contains(std::string(name));
}

size_t CustomRegistry::profileCount() const {
    std::shared_lock lock(mutex_);
    return profiles_.size();
}

// ============================================================================
// Active profile management
// ============================================================================

bool CustomRegistry::setActiveProfile(std::string_view name) {
    std::unique_lock lock(mutex_);

    auto it = profiles_.find(std::string(name));
    if (it == profiles_.end()) {
        return false;
    }

    active_profile_ = it->second.get();
    return true;
}

void CustomRegistry::clearActiveProfile() {
    std::unique_lock lock(mutex_);
    active_profile_ = nullptr;
}

CodecProfile* CustomRegistry::activeProfile() noexcept {
    std::shared_lock lock(mutex_);
    return active_profile_;
}

const CodecProfile* CustomRegistry::activeProfile() const noexcept {
    std::shared_lock lock(mutex_);
    return active_profile_;
}

std::optional<std::string> CustomRegistry::activeProfileName() const {
    std::shared_lock lock(mutex_);
    if (active_profile_) {
        return std::string(active_profile_->name());
    }
    return std::nullopt;
}

bool CustomRegistry::hasActiveProfile() const noexcept {
    std::shared_lock lock(mutex_);
    return active_profile_ != nullptr;
}

// ============================================================================
// Unified codec lookup
// ============================================================================

ICategoryCodec* CustomRegistry::getCodec(Category cat) {
    // Safe to const_cast: we're non-const, so the underlying codecs are accessible as non-const
    return const_cast<ICategoryCodec*>(getCodecInternalConst(cat));
}

const ICategoryCodec* CustomRegistry::getCodec(Category cat) const {
    return getCodecInternalConst(cat);
}

const ICategoryCodec* CustomRegistry::getCodecInternalConst(Category cat) const {
    std::shared_lock lock(mutex_);

    // Create a lock-free profile lookup function (we already hold the lock)
    auto profileLookup = [this](std::string_view name) -> const CodecProfile* {
        auto it = profiles_.find(std::string(name));
        return it != profiles_.end() ? it->second.get() : nullptr;
    };

    // Check thread-local override first
    if (tls_profile_override_) {
        auto it = profiles_.find(*tls_profile_override_);
        if (it != profiles_.end()) {
            const CodecProfile* profile = it->second.get();

            // Check if disabled
            if (profile->isCategoryDisabled(cat)) {
                return nullptr;
            }

            // Try to resolve from thread-local profile (lock-free lookup)
            if (const auto* codec = profile->resolveCodecWithParent(cat, profileLookup)) {
                return codec;
            }
        }
    }

    // Check active profile
    if (active_profile_) {
        // Check if disabled
        if (active_profile_->isCategoryDisabled(cat)) {
            return nullptr;
        }

        // Try to resolve from active profile chain (lock-free lookup)
        if (const auto* codec = active_profile_->resolveCodecWithParent(cat, profileLookup)) {
            return codec;
        }
    }

    // Fall through to base registry
    return base_->getCodec(cat);
}

bool CustomRegistry::hasCodec(Category cat) const {
    return getCodec(cat) != nullptr;
}

bool CustomRegistry::isCategoryDisabled(Category cat) const {
    std::shared_lock lock(mutex_);

    // Check thread-local override first
    if (tls_profile_override_) {
        auto it = profiles_.find(*tls_profile_override_);
        if (it != profiles_.end() && it->second->isCategoryDisabled(cat)) {
            return true;
        }
    }

    // Check active profile
    if (active_profile_ && active_profile_->isCategoryDisabled(cat)) {
        return true;
    }

    return false;
}

// ============================================================================
// Available categories
// ============================================================================

std::vector<Category> CustomRegistry::availableCategories() const {
    std::shared_lock lock(mutex_);

    std::set<Category> categories;

    // Add base registry categories
    for (auto cat : base_->registeredCategories()) {
        categories.insert(cat);
    }

    // Add custom categories from all profiles
    for (const auto& [_, profile] : profiles_) {
        for (auto cat : profile->customCategories()) {
            categories.insert(cat);
        }
    }

    // Remove disabled categories from thread-local profile (highest priority)
    if (tls_profile_override_) {
        auto it = profiles_.find(*tls_profile_override_);
        if (it != profiles_.end()) {
            for (auto cat : it->second->disabledCategories()) {
                categories.erase(cat);
            }
        }
    }
    // Also remove disabled categories from active profile
    else if (active_profile_) {
        for (auto cat : active_profile_->disabledCategories()) {
            categories.erase(cat);
        }
    }

    return std::vector<Category>(categories.begin(), categories.end());
}

// ============================================================================
// Convenience decode/encode
// ============================================================================

Result<Message> CustomRegistry::decode(std::span<const uint8_t> frame_data) const {
    if (frame_data.empty()) {
        return std::unexpected(
            SENTRIX_ERROR(ErrorCode::BufferUnderrun, "Empty frame data"));
    }

    auto cat = Category(frame_data[0]);

    // Check if disabled
    if (isCategoryDisabled(cat)) {
        return std::unexpected(
            SENTRIX_ERROR(ErrorCode::InvalidCategory,
                std::format("Category {} is disabled", value(cat))));
    }

    auto* codec = getCodec(cat);
    if (!codec) {
        return std::unexpected(
            SENTRIX_ERROR(ErrorCode::CodecNotRegistered,
                std::format("No codec registered for category {}", value(cat))));
    }

    return codec->decode(frame_data.subspan(1));
}

Result<std::vector<Message>> CustomRegistry::decodeBlock(
    const framing::DataBlock& block) const {

    auto cat = block.category();

    // Check if disabled
    if (isCategoryDisabled(cat)) {
        return std::unexpected(
            SENTRIX_ERROR(ErrorCode::InvalidCategory,
                std::format("Category {} is disabled", value(cat))));
    }

    auto* codec = getCodec(cat);
    if (!codec) {
        return std::unexpected(
            SENTRIX_ERROR(ErrorCode::CodecNotRegistered,
                std::format("No codec registered for category {}", value(cat))));
    }

    return codec->decodeBlock(block);
}

Result<std::vector<uint8_t>> CustomRegistry::encode(const Message& message) const {
    auto cat = message.category();

    // Check if disabled
    if (isCategoryDisabled(cat)) {
        return std::unexpected(
            SENTRIX_ERROR(ErrorCode::InvalidCategory,
                std::format("Category {} is disabled", value(cat))));
    }

    auto* codec = getCodec(cat);
    if (!codec) {
        return std::unexpected(
            SENTRIX_ERROR(ErrorCode::CodecNotRegistered,
                std::format("No codec registered for category {}", value(cat))));
    }

    return codec->encode(message);
}

Result<framing::DataBlock> CustomRegistry::encodeBlock(
    std::span<const Message> messages) const {

    if (messages.empty()) {
        return std::unexpected(
            SENTRIX_ERROR(ErrorCode::InvalidArgument, "Empty message list"));
    }

    auto cat = messages[0].category();

    // Check if disabled
    if (isCategoryDisabled(cat)) {
        return std::unexpected(
            SENTRIX_ERROR(ErrorCode::InvalidCategory,
                std::format("Category {} is disabled", value(cat))));
    }

    auto* codec = getCodec(cat);
    if (!codec) {
        return std::unexpected(
            SENTRIX_ERROR(ErrorCode::CodecNotRegistered,
                std::format("No codec registered for category {}", value(cat))));
    }

    return codec->encodeBlock(messages);
}

// ============================================================================
// Codec resolver creation
// ============================================================================

CodecResolver CustomRegistry::createResolver() const {
    // Note: CodecResolver returns ICategoryCodec* (non-const) by design.
    // Codecs are not modified through these pointers (encode/decode are const).
    // The const_cast is safe here as the resolver is meant to provide codec access.
    //
    // IMPORTANT: The returned resolver captures 'this' pointer. The CustomRegistry
    // must outlive any use of the resolver, otherwise undefined behavior occurs.
    return [this](Category cat) -> ICategoryCodec* {
        return const_cast<ICategoryCodec*>(getCodecInternalConst(cat));
    };
}

CodecResolver CustomRegistry::createResolver(std::string_view profileName) const {
    std::string name(profileName);
    // Note: CodecResolver returns ICategoryCodec* (non-const) by design.
    // The const_cast is safe here as the resolver is meant to provide codec access.
    //
    // IMPORTANT: The returned resolver captures 'this' pointer. The CustomRegistry
    // must outlive any use of the resolver, otherwise undefined behavior occurs.
    return [this, name](Category cat) -> ICategoryCodec* {
        std::shared_lock lock(mutex_);

        // Create a lock-free profile lookup function (we already hold the lock)
        auto profileLookup = [this](std::string_view pname) -> const CodecProfile* {
            auto it = profiles_.find(std::string(pname));
            return it != profiles_.end() ? it->second.get() : nullptr;
        };

        auto it = profiles_.find(name);
        if (it != profiles_.end()) {
            const CodecProfile* profile = it->second.get();

            // Check if disabled
            if (profile->isCategoryDisabled(cat)) {
                return nullptr;
            }

            // Try to resolve from profile (lock-free lookup)
            if (const auto* codec = profile->resolveCodecWithParent(cat, profileLookup)) {
                return const_cast<ICategoryCodec*>(codec);
            }
        }

        // Fall through to base
        return base_->getCodec(cat);
    };
}

// ============================================================================
// ScopedProfile implementation
// ============================================================================

CustomRegistry::ScopedProfile::ScopedProfile(
    CustomRegistry& registry, std::string_view profile)
    : registry_(registry)
    , previous_(registry.activeProfileName()) {

    valid_ = registry_.setActiveProfile(profile);
}

CustomRegistry::ScopedProfile::~ScopedProfile() {
    if (previous_) {
        registry_.setActiveProfile(*previous_);
    } else {
        registry_.clearActiveProfile();
    }
}

// ============================================================================
// ScopedThreadProfile implementation
// ============================================================================

CustomRegistry::ScopedThreadProfile::ScopedThreadProfile(std::string_view profile)
    : previous_(threadProfile()) {
    setThreadProfile(profile);
}

CustomRegistry::ScopedThreadProfile::~ScopedThreadProfile() {
    if (previous_) {
        setThreadProfile(*previous_);
    } else {
        clearThreadProfile();
    }
}

// ============================================================================
// Thread-local profile
// ============================================================================

void CustomRegistry::setThreadProfile(std::string_view name) {
    tls_profile_override_ = std::string(name);
}

void CustomRegistry::clearThreadProfile() {
    tls_profile_override_.reset();
}

std::optional<std::string> CustomRegistry::threadProfile() {
    return tls_profile_override_;
}

bool CustomRegistry::isThreadProfileValid() const {
    if (!tls_profile_override_) {
        return true;  // No thread profile set - valid by default
    }

    std::shared_lock lock(mutex_);
    return profiles_.contains(*tls_profile_override_);
}

bool CustomRegistry::setThreadProfileValidated(std::string_view name) {
    if (name.empty()) {
        clearThreadProfile();
        return true;
    }

    std::shared_lock lock(mutex_);
    if (!profiles_.contains(std::string(name))) {
        return false;  // Profile doesn't exist
    }

    // Profile exists, set it
    tls_profile_override_ = std::string(name);
    return true;
}

} // namespace sentrix::codec
