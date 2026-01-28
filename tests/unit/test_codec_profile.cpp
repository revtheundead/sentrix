// SPDX-License-Identifier: MIT
// SENTRIX - CodecProfile Unit Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/codec/codec_profile.hpp>
#include <sentrix/codec/codec_builder.hpp>

using namespace sentrix;
using namespace sentrix::codec;

// ============================================================================
// Mock codec for testing
// ============================================================================

class MockCodec : public CategoryCodecBase<199, 1, 0> {
public:
    std::string_view name() const noexcept override { return "Mock Category 199"; }
    std::string_view description() const noexcept override { return "Test mock codec"; }
    std::span<const DataItemDef> dataItemDefs() const override { return {}; }
};

class AnotherMockCodec : public CategoryCodecBase<200, 1, 0> {
public:
    std::string_view name() const noexcept override { return "Mock Category 200"; }
    std::string_view description() const noexcept override { return "Another test mock"; }
    std::span<const DataItemDef> dataItemDefs() const override { return {}; }
};

class OverrideCodec : public CategoryCodecBase<48, 2, 0> {
public:
    std::string_view name() const noexcept override { return "Override CAT048"; }
    std::string_view description() const noexcept override { return "Custom CAT048"; }
    std::span<const DataItemDef> dataItemDefs() const override { return {}; }
};

// ============================================================================
// Construction tests
// ============================================================================

TEST_CASE("CodecProfile construction", "[codec_profile]") {
    SECTION("basic construction") {
        CodecProfile profile("test-profile");

        REQUIRE(profile.name() == "test-profile");
        REQUIRE(profile.description().empty());
        REQUIRE_FALSE(profile.hasParent());
    }

    SECTION("with description") {
        CodecProfile profile("relay-mode");
        profile.setDescription("Relay mode profile for custom messages");

        REQUIRE(profile.name() == "relay-mode");
        REQUIRE(profile.description() == "Relay mode profile for custom messages");
    }

    SECTION("with parent") {
        CodecProfile profile("child");
        profile.setParent("parent");

        REQUIRE(profile.hasParent());
        REQUIRE(profile.parent() == "parent");
    }
}

// ============================================================================
// Custom codec tests
// ============================================================================

TEST_CASE("CodecProfile custom codecs", "[codec_profile]") {
    CodecProfile profile("custom");

    SECTION("register custom codec") {
        profile.registerCustomCodec(std::make_unique<MockCodec>());

        REQUIRE(profile.hasCustomCodec(cat(199)));
        REQUIRE_FALSE(profile.hasCustomCodec(cat(48)));

        auto* codec = profile.getCustomCodec(cat(199));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->category() == cat(199));
        REQUIRE(codec->name() == "Mock Category 199");
    }

    SECTION("register custom codec by type") {
        profile.registerCustomCodec<MockCodec>();
        profile.registerCustomCodec<AnotherMockCodec>();

        REQUIRE(profile.hasCustomCodec(cat(199)));
        REQUIRE(profile.hasCustomCodec(cat(200)));
        REQUIRE_FALSE(profile.hasCustomCodec(cat(48)));
    }

    SECTION("customCategories returns all registered") {
        profile.registerCustomCodec<MockCodec>();
        profile.registerCustomCodec<AnotherMockCodec>();

        auto cats = profile.customCategories();
        REQUIRE(cats.size() == 2);
        REQUIRE(std::find(cats.begin(), cats.end(), cat(199)) != cats.end());
        REQUIRE(std::find(cats.begin(), cats.end(), cat(200)) != cats.end());
    }

    SECTION("replace existing custom codec") {
        profile.registerCustomCodec(std::make_unique<MockCodec>());

        auto result = CodecBuilder::create(cat(199), {2, 0})
            .withName("Replaced Mock")
            .build();
        REQUIRE(result.has_value());
        profile.registerCustomCodec(std::move(*result));

        auto* codec = profile.getCustomCodec(cat(199));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->name() == "Replaced Mock");
    }
}

// ============================================================================
// Remove custom codec tests
// ============================================================================

TEST_CASE("CodecProfile remove custom codecs", "[codec_profile]") {
    CodecProfile profile("remove-custom");

    SECTION("remove existing custom codec") {
        profile.registerCustomCodec<MockCodec>();
        REQUIRE(profile.hasCustomCodec(cat(199)));

        bool removed = profile.removeCustomCodec(cat(199));
        REQUIRE(removed);
        REQUIRE_FALSE(profile.hasCustomCodec(cat(199)));
        REQUIRE(profile.getCustomCodec(cat(199)) == nullptr);
    }

    SECTION("remove non-existent custom codec returns false") {
        bool removed = profile.removeCustomCodec(cat(199));
        REQUIRE_FALSE(removed);
    }

    SECTION("remove one of multiple custom codecs") {
        profile.registerCustomCodec<MockCodec>();
        profile.registerCustomCodec<AnotherMockCodec>();

        REQUIRE(profile.customCategories().size() == 2);

        bool removed = profile.removeCustomCodec(cat(199));
        REQUIRE(removed);
        REQUIRE_FALSE(profile.hasCustomCodec(cat(199)));
        REQUIRE(profile.hasCustomCodec(cat(200)));
        REQUIRE(profile.customCategories().size() == 1);
    }
}

// ============================================================================
// Override codec tests
// ============================================================================

TEST_CASE("CodecProfile override codecs", "[codec_profile]") {
    CodecProfile profile("override");

    SECTION("register override codec") {
        profile.registerOverride(std::make_unique<OverrideCodec>());

        REQUIRE(profile.hasOverride(cat(48)));
        REQUIRE_FALSE(profile.hasOverride(cat(199)));

        auto* codec = profile.getOverrideCodec(cat(48));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->name() == "Override CAT048");
    }

    SECTION("register override by type") {
        profile.registerOverride<OverrideCodec>();

        REQUIRE(profile.hasOverride(cat(48)));
    }

    SECTION("overriddenCategories returns all registered") {
        profile.registerOverride<OverrideCodec>();

        auto cats = profile.overriddenCategories();
        REQUIRE(cats.size() == 1);
        REQUIRE(cats[0] == cat(48));
    }

    SECTION("remove existing override codec") {
        profile.registerOverride<OverrideCodec>();
        REQUIRE(profile.hasOverride(cat(48)));

        bool removed = profile.removeOverride(cat(48));
        REQUIRE(removed);
        REQUIRE_FALSE(profile.hasOverride(cat(48)));
        REQUIRE(profile.getOverrideCodec(cat(48)) == nullptr);
    }

    SECTION("remove non-existent override returns false") {
        bool removed = profile.removeOverride(cat(48));
        REQUIRE_FALSE(removed);
    }
}

// ============================================================================
// Disabled categories tests
// ============================================================================

TEST_CASE("CodecProfile disabled categories", "[codec_profile]") {
    CodecProfile profile("filtered");

    SECTION("disable category") {
        profile.disableCategory(cat(7));
        profile.disableCategory(cat(253));

        REQUIRE(profile.isCategoryDisabled(cat(7)));
        REQUIRE(profile.isCategoryDisabled(cat(253)));
        REQUIRE_FALSE(profile.isCategoryDisabled(cat(48)));
    }

    SECTION("enable previously disabled category") {
        profile.disableCategory(cat(7));
        REQUIRE(profile.isCategoryDisabled(cat(7)));

        profile.enableCategory(cat(7));
        REQUIRE_FALSE(profile.isCategoryDisabled(cat(7)));
    }

    SECTION("disabledCategories returns all disabled") {
        profile.disableCategory(cat(7));
        profile.disableCategory(cat(21));
        profile.disableCategory(cat(253));

        auto disabled = profile.disabledCategories();
        REQUIRE(disabled.size() == 3);
    }

    SECTION("enable category that was not disabled") {
        profile.enableCategory(cat(48));  // Should not crash
        REQUIRE_FALSE(profile.isCategoryDisabled(cat(48)));
    }
}

// ============================================================================
// Codec resolution tests
// ============================================================================

TEST_CASE("CodecProfile codec resolution", "[codec_profile]") {
    CodecProfile profile("resolve");

    SECTION("resolve custom codec") {
        profile.registerCustomCodec<MockCodec>();

        auto* codec = profile.resolveCodec(cat(199));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->category() == cat(199));
    }

    SECTION("resolve override codec") {
        profile.registerOverride<OverrideCodec>();

        auto* codec = profile.resolveCodec(cat(48));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->name() == "Override CAT048");
    }

    SECTION("custom takes precedence over override for same category") {
        // Register both custom and override for same category
        auto result = CodecBuilder::create(cat(48), {3, 0})
            .withName("Custom CAT048")
            .build();
        REQUIRE(result.has_value());
        profile.registerCustomCodec(std::move(*result));
        profile.registerOverride<OverrideCodec>();

        auto* codec = profile.resolveCodec(cat(48));
        REQUIRE(codec != nullptr);
        REQUIRE(codec->name() == "Custom CAT048");
    }

    SECTION("resolve returns nullptr for unknown category") {
        auto* codec = profile.resolveCodec(cat(99));
        REQUIRE(codec == nullptr);
    }
}

// ============================================================================
// Const correctness tests
// ============================================================================

TEST_CASE("CodecProfile const correctness", "[codec_profile]") {
    CodecProfile profile("const-test");
    profile.registerCustomCodec<MockCodec>();
    profile.registerOverride<OverrideCodec>();
    profile.disableCategory(cat(7));

    const CodecProfile& const_ref = profile;

    SECTION("const getters work") {
        REQUIRE(const_ref.name() == "const-test");
        REQUIRE(const_ref.hasCustomCodec(cat(199)));
        REQUIRE(const_ref.hasOverride(cat(48)));
        REQUIRE(const_ref.isCategoryDisabled(cat(7)));

        const ICategoryCodec* custom = const_ref.getCustomCodec(cat(199));
        REQUIRE(custom != nullptr);

        const ICategoryCodec* override = const_ref.getOverrideCodec(cat(48));
        REQUIRE(override != nullptr);

        const ICategoryCodec* resolved = const_ref.resolveCodec(cat(199));
        REQUIRE(resolved != nullptr);
    }
}
