// SPDX-License-Identifier: MIT
// SENTRIX - CustomRegistry Unit Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/codec/custom_registry.hpp>
#include <sentrix/codec/codec_builder.hpp>

using namespace sentrix;
using namespace sentrix::codec;

// ============================================================================
// Mock codecs for testing
// ============================================================================

class MockCodec199 : public CategoryCodecBase<199, 1, 0> {
public:
    std::string_view name() const noexcept override { return "Mock Category 199"; }
    std::string_view description() const noexcept override { return "Test mock codec"; }
    std::span<const DataItemDef> dataItemDefs() const override { return {}; }
};

class MockCodec200 : public CategoryCodecBase<200, 1, 0> {
public:
    std::string_view name() const noexcept override { return "Mock Category 200"; }
    std::string_view description() const noexcept override { return "Another mock"; }
    std::span<const DataItemDef> dataItemDefs() const override { return {}; }
};

class OverrideCodec48 : public CategoryCodecBase<48, 2, 0> {
public:
    std::string_view name() const noexcept override { return "Override CAT048"; }
    std::string_view description() const noexcept override { return "Custom CAT048"; }
    std::span<const DataItemDef> dataItemDefs() const override { return {}; }
};

// ============================================================================
// Construction tests
// ============================================================================

TEST_CASE("CustomRegistry construction", "[custom_registry]") {
    SECTION("default construction uses singleton") {
        CustomRegistry registry;

        // Should have access to base registry
        REQUIRE(&registry.baseRegistry() == &CategoryRegistry::instance());
    }
}

// ============================================================================
// Profile management tests
// ============================================================================

TEST_CASE("CustomRegistry profile management", "[custom_registry]") {
    CustomRegistry registry;

    SECTION("add profile") {
        auto profile = std::make_unique<CodecProfile>("test");
        registry.addProfile(std::move(profile));

        REQUIRE(registry.hasProfile("test"));
        REQUIRE(registry.profileCount() == 1);
    }

    SECTION("add multiple profiles") {
        registry.addProfile(std::make_unique<CodecProfile>("profile1"));
        registry.addProfile(std::make_unique<CodecProfile>("profile2"));
        registry.addProfile(std::make_unique<CodecProfile>("profile3"));

        REQUIRE(registry.profileCount() == 3);
        REQUIRE(registry.hasProfile("profile1"));
        REQUIRE(registry.hasProfile("profile2"));
        REQUIRE(registry.hasProfile("profile3"));
    }

    SECTION("get profile") {
        auto profile = std::make_unique<CodecProfile>("my-profile");
        profile->setDescription("Test description");
        registry.addProfile(std::move(profile));

        auto* retrieved = registry.getProfile("my-profile");
        REQUIRE(retrieved != nullptr);
        REQUIRE(retrieved->name() == "my-profile");
        REQUIRE(retrieved->description() == "Test description");
    }

    SECTION("get non-existent profile returns nullptr") {
        auto* profile = registry.getProfile("does-not-exist");
        REQUIRE(profile == nullptr);
    }

    SECTION("remove profile") {
        registry.addProfile(std::make_unique<CodecProfile>("to-remove"));
        REQUIRE(registry.hasProfile("to-remove"));

        bool removed = registry.removeProfile("to-remove");
        REQUIRE(removed);
        REQUIRE_FALSE(registry.hasProfile("to-remove"));
    }

    SECTION("remove non-existent profile returns false") {
        bool removed = registry.removeProfile("does-not-exist");
        REQUIRE_FALSE(removed);
    }

    SECTION("profileNames returns sorted list") {
        registry.addProfile(std::make_unique<CodecProfile>("zebra"));
        registry.addProfile(std::make_unique<CodecProfile>("alpha"));
        registry.addProfile(std::make_unique<CodecProfile>("middle"));

        auto names = registry.profileNames();
        REQUIRE(names.size() == 3);
        REQUIRE(names[0] == "alpha");
        REQUIRE(names[1] == "middle");
        REQUIRE(names[2] == "zebra");
    }
}

// ============================================================================
// Active profile tests
// ============================================================================

TEST_CASE("CustomRegistry active profile", "[custom_registry]") {
    CustomRegistry registry;

    SECTION("no active profile by default") {
        REQUIRE_FALSE(registry.hasActiveProfile());
        REQUIRE(registry.activeProfile() == nullptr);
        REQUIRE_FALSE(registry.activeProfileName().has_value());
    }

    SECTION("set active profile") {
        registry.addProfile(std::make_unique<CodecProfile>("active"));
        bool set = registry.setActiveProfile("active");

        REQUIRE(set);
        REQUIRE(registry.hasActiveProfile());
        REQUIRE(registry.activeProfile() != nullptr);
        REQUIRE(registry.activeProfileName() == "active");
    }

    SECTION("set non-existent profile returns false") {
        bool set = registry.setActiveProfile("does-not-exist");
        REQUIRE_FALSE(set);
        REQUIRE_FALSE(registry.hasActiveProfile());
    }

    SECTION("clear active profile") {
        registry.addProfile(std::make_unique<CodecProfile>("active"));
        registry.setActiveProfile("active");
        REQUIRE(registry.hasActiveProfile());

        registry.clearActiveProfile();
        REQUIRE_FALSE(registry.hasActiveProfile());
    }

    SECTION("removing active profile clears it") {
        registry.addProfile(std::make_unique<CodecProfile>("active"));
        registry.setActiveProfile("active");
        REQUIRE(registry.hasActiveProfile());

        registry.removeProfile("active");
        REQUIRE_FALSE(registry.hasActiveProfile());
    }
}

// ============================================================================
// Codec lookup tests
// ============================================================================

TEST_CASE("CustomRegistry codec lookup", "[custom_registry]") {
    CustomRegistry registry;

    SECTION("lookup custom codec from active profile") {
        auto profile = std::make_unique<CodecProfile>("custom-lookup");
        profile->registerCustomCodec<MockCodec200>();
        registry.addProfile(std::move(profile));
        registry.setActiveProfile("custom-lookup");

        auto* codec = registry.getCodec(cat(200));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->category() == cat(200));

        registry.clearActiveProfile();
        registry.removeProfile("custom-lookup");
    }

    SECTION("override codec takes precedence over base") {
        auto profile = std::make_unique<CodecProfile>("override-lookup");
        auto result = CodecBuilder::create(cat(199), {2, 0})
            .withName("Overridden 199")
            .build();
        REQUIRE(result.has_value());
        profile->registerOverride(std::move(*result));
        registry.addProfile(std::move(profile));
        registry.setActiveProfile("override-lookup");

        auto* codec = registry.getCodec(cat(199));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->name() == "Overridden 199");

        registry.clearActiveProfile();
        registry.removeProfile("override-lookup");
    }

    SECTION("disabled category returns nullptr") {
        // First verify the category exists in base
        auto profile = std::make_unique<CodecProfile>("disabled-lookup");
        profile->registerCustomCodec<MockCodec199>();
        profile->disableCategory(cat(199));
        registry.addProfile(std::move(profile));
        registry.setActiveProfile("disabled-lookup");

        auto* codec = registry.getCodec(cat(199));
        REQUIRE(codec == nullptr);
        REQUIRE(registry.isCategoryDisabled(cat(199)));

        registry.clearActiveProfile();
        registry.removeProfile("disabled-lookup");
    }

    SECTION("hasCodec reflects disabled state") {
        auto profile = std::make_unique<CodecProfile>("hascodec-test");
        profile->registerCustomCodec<MockCodec199>();
        profile->disableCategory(cat(199));
        registry.addProfile(std::move(profile));
        registry.setActiveProfile("hascodec-test");

        REQUIRE_FALSE(registry.hasCodec(cat(199)));

        registry.clearActiveProfile();
        registry.removeProfile("hascodec-test");
    }

    SECTION("lookup without active profile uses base only") {
        auto profile = std::make_unique<CodecProfile>("unused-lookup");
        profile->registerCustomCodec<MockCodec200>();
        registry.addProfile(std::move(profile));
        // Don't set active profile

        REQUIRE_FALSE(registry.hasCodec(cat(200)));

        registry.removeProfile("unused-lookup");
    }
}

// ============================================================================
// Available categories tests
// ============================================================================

TEST_CASE("CustomRegistry available categories", "[custom_registry]") {
    CustomRegistry registry;

    SECTION("includes custom categories from profiles") {
        auto profile = std::make_unique<CodecProfile>("avail-custom");
        profile->registerCustomCodec<MockCodec200>();
        registry.addProfile(std::move(profile));

        auto cats = registry.availableCategories();
        REQUIRE(std::find(cats.begin(), cats.end(), cat(200)) != cats.end());

        registry.removeProfile("avail-custom");
    }

    SECTION("excludes disabled categories") {
        auto profile = std::make_unique<CodecProfile>("avail-filtered");
        profile->registerCustomCodec<MockCodec199>();
        profile->disableCategory(cat(199));
        registry.addProfile(std::move(profile));
        registry.setActiveProfile("avail-filtered");

        auto cats = registry.availableCategories();
        REQUIRE(std::find(cats.begin(), cats.end(), cat(199)) == cats.end());

        registry.clearActiveProfile();
        registry.removeProfile("avail-filtered");
    }
}

// ============================================================================
// ScopedProfile tests
// ============================================================================

TEST_CASE("CustomRegistry ScopedProfile", "[custom_registry]") {
    CustomRegistry registry;

    registry.addProfile(std::make_unique<CodecProfile>("scoped-profile1"));
    registry.addProfile(std::make_unique<CodecProfile>("scoped-profile2"));

    SECTION("switches profile within scope") {
        registry.setActiveProfile("scoped-profile1");
        REQUIRE(registry.activeProfileName() == "scoped-profile1");

        {
            CustomRegistry::ScopedProfile scope(registry, "scoped-profile2");
            REQUIRE(scope.isValid());
            REQUIRE(registry.activeProfileName() == "scoped-profile2");
        }

        // Restored to scoped-profile1
        REQUIRE(registry.activeProfileName() == "scoped-profile1");

        registry.clearActiveProfile();
    }

    SECTION("restores no active profile") {
        REQUIRE_FALSE(registry.hasActiveProfile());

        {
            CustomRegistry::ScopedProfile scope(registry, "scoped-profile1");
            REQUIRE(registry.activeProfileName() == "scoped-profile1");
        }

        REQUIRE_FALSE(registry.hasActiveProfile());
    }

    SECTION("invalid profile name") {
        {
            CustomRegistry::ScopedProfile scope(registry, "does-not-exist");
            REQUIRE_FALSE(scope.isValid());
        }
    }

    registry.removeProfile("scoped-profile1");
    registry.removeProfile("scoped-profile2");
}

// ============================================================================
// CodecResolver tests
// ============================================================================

TEST_CASE("CustomRegistry CodecResolver", "[custom_registry]") {
    CustomRegistry registry;

    auto profile = std::make_unique<CodecProfile>("resolver-custom");
    profile->registerCustomCodec<MockCodec199>();
    profile->registerCustomCodec<MockCodec200>();
    registry.addProfile(std::move(profile));
    registry.setActiveProfile("resolver-custom");

    SECTION("createResolver uses active profile") {
        auto resolver = registry.createResolver();

        auto* codec199 = resolver(cat(199));
        REQUIRE(codec199 != nullptr);

        auto* codec200 = resolver(cat(200));
        REQUIRE(codec200 != nullptr);
    }

    SECTION("createResolver with profile name") {
        auto resolver = registry.createResolver("resolver-custom");

        auto* codec = resolver(cat(200));
        REQUIRE(codec != nullptr);
    }

    SECTION("resolver for disabled category returns nullptr") {
        auto filtered = std::make_unique<CodecProfile>("resolver-filtered");
        filtered->registerCustomCodec<MockCodec199>();
        filtered->disableCategory(cat(199));
        registry.addProfile(std::move(filtered));

        auto resolver = registry.createResolver("resolver-filtered");
        auto* codec = resolver(cat(199));
        REQUIRE(codec == nullptr);

        registry.removeProfile("resolver-filtered");
    }

    registry.clearActiveProfile();
    registry.removeProfile("resolver-custom");
}

// ============================================================================
// Thread-local profile tests
// ============================================================================

TEST_CASE("CustomRegistry thread-local profile", "[custom_registry]") {
    CustomRegistry registry;

    auto baseProfile = std::make_unique<CodecProfile>("tls-base");
    baseProfile->registerCustomCodec<MockCodec199>();
    registry.addProfile(std::move(baseProfile));

    auto tlsProfile = std::make_unique<CodecProfile>("tls-override");
    auto result = CodecBuilder::create(cat(199), {2, 0})
        .withName("Thread Local Override")
        .build();
    REQUIRE(result.has_value());
    tlsProfile->registerCustomCodec(std::move(*result));
    registry.addProfile(std::move(tlsProfile));

    registry.setActiveProfile("tls-base");

    SECTION("thread-local override takes precedence") {
        // Without thread-local, get base profile codec
        auto* codec1 = registry.getCodec(cat(199));
        REQUIRE(codec1->name() == "Mock Category 199");

        // Set thread-local override
        CustomRegistry::setThreadProfile("tls-override");

        auto* codec2 = registry.getCodec(cat(199));
        REQUIRE(codec2->name() == "Thread Local Override");

        // Clear thread-local
        CustomRegistry::clearThreadProfile();

        auto* codec3 = registry.getCodec(cat(199));
        REQUIRE(codec3->name() == "Mock Category 199");
    }

    SECTION("threadProfile returns current setting") {
        REQUIRE_FALSE(CustomRegistry::threadProfile().has_value());

        CustomRegistry::setThreadProfile("test");
        REQUIRE(CustomRegistry::threadProfile() == "test");

        CustomRegistry::clearThreadProfile();
        REQUIRE_FALSE(CustomRegistry::threadProfile().has_value());
    }

    SECTION("isThreadProfileValid returns true when no thread profile set") {
        CustomRegistry::clearThreadProfile();
        REQUIRE(registry.isThreadProfileValid());
    }

    SECTION("isThreadProfileValid returns true for existing profile") {
        CustomRegistry::setThreadProfile("tls-base");
        REQUIRE(registry.isThreadProfileValid());
        CustomRegistry::clearThreadProfile();
    }

    SECTION("isThreadProfileValid returns false for non-existent profile") {
        CustomRegistry::setThreadProfile("non-existent-profile");
        REQUIRE_FALSE(registry.isThreadProfileValid());
        CustomRegistry::clearThreadProfile();
    }

    SECTION("setThreadProfileValidated sets existing profile") {
        bool result = registry.setThreadProfileValidated("tls-base");
        REQUIRE(result);
        REQUIRE(CustomRegistry::threadProfile() == "tls-base");
        CustomRegistry::clearThreadProfile();
    }

    SECTION("setThreadProfileValidated rejects non-existent profile") {
        bool result = registry.setThreadProfileValidated("non-existent");
        REQUIRE_FALSE(result);
        REQUIRE_FALSE(CustomRegistry::threadProfile().has_value());
    }

    SECTION("setThreadProfileValidated with empty name clears") {
        CustomRegistry::setThreadProfile("tls-base");
        REQUIRE(CustomRegistry::threadProfile().has_value());

        bool result = registry.setThreadProfileValidated("");
        REQUIRE(result);
        REQUIRE_FALSE(CustomRegistry::threadProfile().has_value());
    }

    registry.clearActiveProfile();
    registry.removeProfile("tls-base");
    registry.removeProfile("tls-override");
}

// ============================================================================
// Profile inheritance tests
// ============================================================================

TEST_CASE("CustomRegistry profile inheritance", "[custom_registry]") {
    CustomRegistry registry;

    SECTION("child profile inherits from parent") {
        // Create parent profile with custom codec
        auto parent = std::make_unique<CodecProfile>("inherit-parent");
        parent->registerCustomCodec<MockCodec199>();
        registry.addProfile(std::move(parent));

        // Create child profile that inherits from parent
        auto child = std::make_unique<CodecProfile>("inherit-child");
        child->setParent("inherit-parent");
        child->registerCustomCodec<MockCodec200>();
        registry.addProfile(std::move(child));

        registry.setActiveProfile("inherit-child");

        // Should resolve codec from parent
        auto* codec199 = registry.getCodec(cat(199));
        REQUIRE(codec199 != nullptr);

        // Should resolve codec from child
        auto* codec200 = registry.getCodec(cat(200));
        REQUIRE(codec200 != nullptr);

        registry.clearActiveProfile();
        registry.removeProfile("inherit-child");
        registry.removeProfile("inherit-parent");
    }

    SECTION("child override takes precedence over parent") {
        auto parent = std::make_unique<CodecProfile>("override-parent");
        parent->registerCustomCodec<MockCodec199>();
        registry.addProfile(std::move(parent));

        auto child = std::make_unique<CodecProfile>("override-child");
        child->setParent("override-parent");
        auto result = CodecBuilder::create(cat(199), {2, 0})
            .withName("Child Override")
            .build();
        REQUIRE(result.has_value());
        child->registerCustomCodec(std::move(*result));
        registry.addProfile(std::move(child));

        registry.setActiveProfile("override-child");

        auto* codec = registry.getCodec(cat(199));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->name() == "Child Override");

        registry.clearActiveProfile();
        registry.removeProfile("override-child");
        registry.removeProfile("override-parent");
    }

    SECTION("circular parent reference is handled safely") {
        // Create profiles with circular parent references
        auto profileA = std::make_unique<CodecProfile>("circular-A");
        profileA->setParent("circular-B");
        registry.addProfile(std::move(profileA));

        auto profileB = std::make_unique<CodecProfile>("circular-B");
        profileB->setParent("circular-A");  // Creates a cycle
        registry.addProfile(std::move(profileB));

        registry.setActiveProfile("circular-A");

        // Should not infinite loop or crash - returns nullptr for non-existent category
        auto* codec = registry.getCodec(cat(199));
        REQUIRE(codec == nullptr);

        registry.clearActiveProfile();
        registry.removeProfile("circular-A");
        registry.removeProfile("circular-B");
    }

    SECTION("self-referential parent is handled safely") {
        auto profile = std::make_unique<CodecProfile>("self-ref");
        profile->setParent("self-ref");  // Points to itself
        registry.addProfile(std::move(profile));

        registry.setActiveProfile("self-ref");

        // Should not infinite loop or crash
        auto* codec = registry.getCodec(cat(199));
        REQUIRE(codec == nullptr);

        registry.clearActiveProfile();
        registry.removeProfile("self-ref");
    }
}

// ============================================================================
// ScopedThreadProfile tests
// ============================================================================

TEST_CASE("CustomRegistry ScopedThreadProfile", "[custom_registry]") {
    CustomRegistry registry;

    auto baseProfile = std::make_unique<CodecProfile>("stp-base");
    baseProfile->registerCustomCodec<MockCodec199>();
    registry.addProfile(std::move(baseProfile));

    auto overrideProfile = std::make_unique<CodecProfile>("stp-override");
    auto result = CodecBuilder::create(cat(199), {2, 0})
        .withName("ScopedThreadProfile Override")
        .build();
    REQUIRE(result.has_value());
    overrideProfile->registerCustomCodec(std::move(*result));
    registry.addProfile(std::move(overrideProfile));

    registry.setActiveProfile("stp-base");

    SECTION("RAII sets and clears thread profile") {
        // Verify no thread profile initially
        REQUIRE_FALSE(CustomRegistry::threadProfile().has_value());

        {
            CustomRegistry::ScopedThreadProfile guard("stp-override");
            REQUIRE(CustomRegistry::threadProfile() == "stp-override");

            // Codec resolution should use the thread profile
            auto* codec = registry.getCodec(cat(199));
            REQUIRE(codec != nullptr);
            REQUIRE(codec->name() == "ScopedThreadProfile Override");
        }

        // Thread profile should be cleared after scope exit
        REQUIRE_FALSE(CustomRegistry::threadProfile().has_value());

        // Codec resolution should use active profile again
        auto* codec = registry.getCodec(cat(199));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->name() == "Mock Category 199");
    }

    SECTION("nested ScopedThreadProfile restores previous") {
        CustomRegistry::setThreadProfile("stp-base");
        REQUIRE(CustomRegistry::threadProfile() == "stp-base");

        {
            CustomRegistry::ScopedThreadProfile outer("stp-override");
            REQUIRE(CustomRegistry::threadProfile() == "stp-override");

            {
                // Create another profile for inner scope
                auto innerProfile = std::make_unique<CodecProfile>("stp-inner");
                innerProfile->registerCustomCodec<MockCodec200>();
                registry.addProfile(std::move(innerProfile));

                CustomRegistry::ScopedThreadProfile inner("stp-inner");
                REQUIRE(CustomRegistry::threadProfile() == "stp-inner");
            }

            // Should restore to outer scope's profile
            REQUIRE(CustomRegistry::threadProfile() == "stp-override");
            registry.removeProfile("stp-inner");
        }

        // Should restore to profile set before outer scope
        REQUIRE(CustomRegistry::threadProfile() == "stp-base");

        CustomRegistry::clearThreadProfile();
    }

    SECTION("ScopedThreadProfile handles no previous profile") {
        REQUIRE_FALSE(CustomRegistry::threadProfile().has_value());

        {
            CustomRegistry::ScopedThreadProfile guard("stp-override");
            REQUIRE(CustomRegistry::threadProfile() == "stp-override");
        }

        // Should clear to no profile
        REQUIRE_FALSE(CustomRegistry::threadProfile().has_value());
    }

    SECTION("ScopedThreadProfile is exception safe") {
        REQUIRE_FALSE(CustomRegistry::threadProfile().has_value());

        try {
            CustomRegistry::ScopedThreadProfile guard("stp-override");
            REQUIRE(CustomRegistry::threadProfile() == "stp-override");
            throw std::runtime_error("test exception");
        } catch (const std::runtime_error&) {
            // Expected
        }

        // Thread profile should still be cleared even after exception
        REQUIRE_FALSE(CustomRegistry::threadProfile().has_value());
    }

    registry.clearActiveProfile();
    registry.removeProfile("stp-base");
    registry.removeProfile("stp-override");
}

// ============================================================================
// Const correctness tests
// ============================================================================

TEST_CASE("CustomRegistry const correctness", "[custom_registry]") {
    CustomRegistry registry;

    auto profile = std::make_unique<CodecProfile>("const-test");
    profile->registerCustomCodec<MockCodec199>();
    registry.addProfile(std::move(profile));
    registry.setActiveProfile("const-test");

    const CustomRegistry& const_ref = registry;

    SECTION("const getters work") {
        REQUIRE(const_ref.hasProfile("const-test"));
        REQUIRE(const_ref.profileCount() == 1);
        REQUIRE(const_ref.hasActiveProfile());
        REQUIRE(const_ref.activeProfileName() == "const-test");

        const CodecProfile* profile_ptr = const_ref.getProfile("const-test");
        REQUIRE(profile_ptr != nullptr);

        const ICategoryCodec* codec = const_ref.getCodec(cat(199));
        REQUIRE(codec != nullptr);

        REQUIRE(const_ref.hasCodec(cat(199)));
        REQUIRE_FALSE(const_ref.isCategoryDisabled(cat(199)));
    }

    registry.clearActiveProfile();
    registry.removeProfile("const-test");
}
