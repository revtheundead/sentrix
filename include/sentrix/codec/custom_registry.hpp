// SPDX-License-Identifier: MIT
// SENTRIX - Custom Registry with Profile Support

#pragma once

#include <sentrix/codec/codec_profile.hpp>
#include <sentrix/codec/registry.hpp>
#include <sentrix/core/error.hpp>
#include <sentrix/framing/frame.hpp>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace sentrix::codec {

// ============================================================================
// CodecResolver: Function type for resolving codecs
// ============================================================================

using CodecResolver = std::function<ICategoryCodec*(Category)>;

// ============================================================================
// CustomRegistry: Enhanced registry with profile support
//
// Provides a layered codec lookup system:
// 1. Check if category is disabled in active profile
// 2. Check custom codecs in active profile
// 3. Check override codecs in active profile
// 4. Check parent profiles (if any)
// 5. Fall through to base CategoryRegistry
//
// Thread-safe for all operations.
// ============================================================================

class CustomRegistry {
public:
    // ========================================================================
    // Construction
    // ========================================================================

    // Create with default base registry (singleton)
    CustomRegistry();

    // Create with custom base registry
    explicit CustomRegistry(CategoryRegistry& base);

    // Non-copyable but movable
    CustomRegistry(const CustomRegistry&) = delete;
    CustomRegistry& operator=(const CustomRegistry&) = delete;
    CustomRegistry(CustomRegistry&&) noexcept = default;
    CustomRegistry& operator=(CustomRegistry&&) noexcept = default;

    ~CustomRegistry() = default;

    // ========================================================================
    // Profile management
    // ========================================================================

    // Add a profile to the registry
    void addProfile(std::unique_ptr<CodecProfile> profile);

    // Remove a profile by name
    // Returns true if profile was found and removed
    bool removeProfile(std::string_view name);

    // Get a profile by name (nullptr if not found)
    [[nodiscard]] CodecProfile* getProfile(std::string_view name);
    [[nodiscard]] const CodecProfile* getProfile(std::string_view name) const;

    // Get all profile names
    [[nodiscard]] std::vector<std::string> profileNames() const;

    // Check if a profile exists
    [[nodiscard]] bool hasProfile(std::string_view name) const;

    // Get profile count
    [[nodiscard]] size_t profileCount() const;

    // ========================================================================
    // Active profile management
    // ========================================================================

    // Set the active profile (must exist in registry)
    // Returns true if profile was found and set
    bool setActiveProfile(std::string_view name);

    // Clear the active profile (use defaults only)
    void clearActiveProfile();

    // Get current active profile (nullptr if none)
    [[nodiscard]] CodecProfile* activeProfile() noexcept;
    [[nodiscard]] const CodecProfile* activeProfile() const noexcept;

    // Get active profile name (empty if none)
    [[nodiscard]] std::optional<std::string> activeProfileName() const;

    // Check if an active profile is set
    [[nodiscard]] bool hasActiveProfile() const noexcept;

    // ========================================================================
    // Unified codec lookup (respects active profile)
    // ========================================================================

    // Get codec for category
    // Resolution order:
    // 1. Check disabled → return nullptr
    // 2. Check custom codecs → return if found
    // 3. Check override codecs → return if found
    // 4. Check parent profiles → return if found
    // 5. Fall through to base registry
    [[nodiscard]] ICategoryCodec* getCodec(Category cat);
    [[nodiscard]] const ICategoryCodec* getCodec(Category cat) const;

    // Check if a codec is available for category
    [[nodiscard]] bool hasCodec(Category cat) const;

    // Check if a category is disabled in active profile
    [[nodiscard]] bool isCategoryDisabled(Category cat) const;

    // ========================================================================
    // Available categories
    // ========================================================================

    // Get all potentially available categories from all sources:
    // - Base registry categories
    // - Custom categories from ALL registered profiles (not just active profile)
    //
    // Excludes categories disabled in the thread-local or active profile.
    //
    // Note: This returns categories from all profiles to show what's potentially
    // available if a profile is activated. This differs from getCodec(), which
    // only resolves codecs from the thread-local or active profile.
    //
    // Example: If profile A has CAT199 and profile B has CAT200, and profile A
    // is active, availableCategories() returns both CAT199 and CAT200, but
    // getCodec(cat(200)) returns nullptr because B is not active.
    [[nodiscard]] std::vector<Category> availableCategories() const;

    // ========================================================================
    // Base registry access
    // ========================================================================

    [[nodiscard]] CategoryRegistry& baseRegistry() noexcept { return *base_; }
    [[nodiscard]] const CategoryRegistry& baseRegistry() const noexcept {
        return *base_;
    }

    // ========================================================================
    // Convenience decode/encode
    // ========================================================================

    // Decode a single record
    [[nodiscard]] Result<Message> decode(std::span<const uint8_t> frame_data) const;

    // Decode a data block
    [[nodiscard]] Result<std::vector<Message>>
        decodeBlock(const framing::DataBlock& block) const;

    // Encode a message
    [[nodiscard]] Result<std::vector<uint8_t>> encode(const Message& message) const;

    // Encode messages to a data block
    [[nodiscard]] Result<framing::DataBlock>
        encodeBlock(std::span<const Message> messages) const;

    // ========================================================================
    // Codec resolver creation
    //
    // IMPORTANT LIFETIME WARNING:
    // The returned CodecResolver captures a pointer to this CustomRegistry.
    // The CustomRegistry MUST outlive any use of the resolver. If the registry
    // is destroyed while a resolver is still in use, undefined behavior occurs.
    //
    // Safe usage:
    //   CustomRegistry registry;
    //   auto resolver = registry.createResolver();
    //   transceiver.setCodecResolver(resolver);
    //   // registry must remain valid while transceiver uses the resolver
    //
    // Unsafe usage:
    //   CodecResolver getResolver() {
    //       CustomRegistry temp;  // Destroyed at end of function!
    //       return temp.createResolver();  // Dangling pointer!
    //   }
    // ========================================================================

    // Create a resolver using active profile
    [[nodiscard]] CodecResolver createResolver() const;

    // Create a resolver for a specific profile
    [[nodiscard]] CodecResolver createResolver(std::string_view profileName) const;

    // ========================================================================
    // RAII Scoped profile helpers
    // ========================================================================

    // ScopedProfile: RAII helper for temporarily switching the active profile
    // of a specific CustomRegistry instance.
    class ScopedProfile {
    public:
        ScopedProfile(CustomRegistry& registry, std::string_view profile);
        ~ScopedProfile();

        // Non-copyable, non-movable
        ScopedProfile(const ScopedProfile&) = delete;
        ScopedProfile& operator=(const ScopedProfile&) = delete;
        ScopedProfile(ScopedProfile&&) = delete;
        ScopedProfile& operator=(ScopedProfile&&) = delete;

        // Check if the profile switch was successful
        [[nodiscard]] bool isValid() const noexcept { return valid_; }

    private:
        CustomRegistry& registry_;
        std::optional<std::string> previous_;
        bool valid_ = false;
    };

    // ========================================================================
    // ScopedThreadProfile: RAII helper for thread-local profile override
    //
    // This is the SAFEST way to use thread-local profiles. The thread-local
    // override is automatically cleared when the ScopedThreadProfile goes
    // out of scope, preventing profile leakage between operations.
    //
    // Usage:
    //   {
    //       CustomRegistry::ScopedThreadProfile guard("military");
    //       // All codec lookups in this scope use "military" profile
    //       // (across all CustomRegistry instances on this thread)
    //   }
    //   // Profile override automatically cleared
    //
    // Thread-safety:
    // - Thread-local storage means no cross-thread interference
    // - RAII ensures cleanup even on exceptions
    // - Multiple ScopedThreadProfile instances on same thread will nest
    //   (inner scopes restore to outer scope's profile, not to no-override)
    //
    // WARNING: The profile name is validated at lookup time, not at
    // construction. If the profile doesn't exist in the registry being
    // used, the lookup will fall back to the default resolution path.
    // ========================================================================
    class ScopedThreadProfile {
    public:
        // Set thread-local profile override for the current scope
        explicit ScopedThreadProfile(std::string_view profile);
        ~ScopedThreadProfile();

        // Non-copyable, non-movable
        ScopedThreadProfile(const ScopedThreadProfile&) = delete;
        ScopedThreadProfile& operator=(const ScopedThreadProfile&) = delete;
        ScopedThreadProfile(ScopedThreadProfile&&) = delete;
        ScopedThreadProfile& operator=(ScopedThreadProfile&&) = delete;

    private:
        std::optional<std::string> previous_;
    };

    // ========================================================================
    // Thread-local profile override (optional advanced feature)
    // ========================================================================

    // Set thread-local profile override (highest priority)
    // Note: This is static because thread-local storage applies across all
    // CustomRegistry instances. The profile name is validated at lookup time.
    static void setThreadProfile(std::string_view name);

    // Clear thread-local profile override
    static void clearThreadProfile();

    // Get current thread profile (empty if none)
    [[nodiscard]] static std::optional<std::string> threadProfile();

    // Check if the current thread profile is valid for this registry
    // Returns true if no thread profile is set, or if the profile exists
    [[nodiscard]] bool isThreadProfileValid() const;

    // Set thread-local profile with validation against this registry
    // Returns true if the profile was set (profile exists or name is empty)
    // Returns false if profile doesn't exist (thread profile unchanged)
    bool setThreadProfileValidated(std::string_view name);

private:
    // Get codec with thread-local override support (const version)
    [[nodiscard]] const ICategoryCodec* getCodecInternalConst(Category cat) const;

    CategoryRegistry* base_;
    std::unordered_map<std::string, std::unique_ptr<CodecProfile>> profiles_;
    CodecProfile* active_profile_ = nullptr;
    mutable std::shared_mutex mutex_;

    // Thread-local storage for per-thread profile override
    static thread_local std::optional<std::string> tls_profile_override_;
};

} // namespace sentrix::codec
