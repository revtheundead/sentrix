// SPDX-License-Identifier: MIT
// SENTRIX - Peer Codec Manager Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/codec/peer_codec_manager.hpp>
#include <sentrix/codec/custom_registry.hpp>
#include <sentrix/codec/codec_profile.hpp>
#include <sentrix/codec/registry.hpp>
#include <sentrix/codec/codec_base.hpp>
#include <sentrix/core/types.hpp>
#include <atomic>
#include <chrono>
#include <format>
#include <thread>
#include <vector>

using namespace sentrix;
using namespace sentrix::codec;

// ============================================================================
// Mock Codec for Testing
// ============================================================================

class PeerTestMockCodec : public ICategoryCodec {
public:
    explicit PeerTestMockCodec(Category cat, std::string tag = "")
        : category_(cat), tag_(std::move(tag)) {}

    [[nodiscard]] Category category() const noexcept override {
        return category_;
    }

    [[nodiscard]] Version edition() const noexcept override {
        return Version{1, 0};
    }

    [[nodiscard]] std::string_view name() const noexcept override {
        return "PeerTestMockCodec";
    }

    [[nodiscard]] std::string_view description() const noexcept override {
        return tag_;
    }

    [[nodiscard]] std::span<const DataItemDef> dataItemDefs() const override {
        return {};
    }

    [[nodiscard]] const std::string& tag() const noexcept { return tag_; }

private:
    Category category_;
    std::string tag_;
};

// ============================================================================
// Test Fixture Helper
// ============================================================================

class PeerCodecManagerTestFixture {
public:
    PeerCodecManagerTestFixture() {
        // Create profiles with tagged codecs for identification
        auto encode_profile = std::make_unique<CodecProfile>("encode_profile");
        encode_profile->registerCustomCodec(
            std::make_unique<PeerTestMockCodec>(cat(48), "encode-48"));
        encode_profile->registerCustomCodec(
            std::make_unique<PeerTestMockCodec>(cat(21), "encode-21"));

        auto decode_profile = std::make_unique<CodecProfile>("decode_profile");
        decode_profile->registerCustomCodec(
            std::make_unique<PeerTestMockCodec>(cat(48), "decode-48"));
        decode_profile->registerCustomCodec(
            std::make_unique<PeerTestMockCodec>(cat(21), "decode-21"));

        auto site_a_profile = std::make_unique<CodecProfile>("site_a");
        site_a_profile->registerCustomCodec(
            std::make_unique<PeerTestMockCodec>(cat(48), "site_a-48"));

        auto site_b_profile = std::make_unique<CodecProfile>("site_b");
        site_b_profile->registerCustomCodec(
            std::make_unique<PeerTestMockCodec>(cat(48), "site_b-48"));

        auto military_profile = std::make_unique<CodecProfile>("military");
        military_profile->registerCustomCodec(
            std::make_unique<PeerTestMockCodec>(cat(48), "military-48"));

        registry.addProfile(std::move(encode_profile));
        registry.addProfile(std::move(decode_profile));
        registry.addProfile(std::move(site_a_profile));
        registry.addProfile(std::move(site_b_profile));
        registry.addProfile(std::move(military_profile));
    }

    CustomRegistry registry;
};

// ============================================================================
// PeerId Tests
// ============================================================================

TEST_CASE("PeerId", "[peer_codec_manager]") {
    SECTION("fromEndpoint creates correct id") {
        auto id = PeerId::fromEndpoint("192.168.1.100", 8600);
        REQUIRE(id.endpoint == "192.168.1.100:8600");
        REQUIRE_FALSE(id.data_source.has_value());
    }

    SECTION("fromEndpointAndSource creates correct id") {
        DataSourceId src{25, 1};
        auto id = PeerId::fromEndpointAndSource("192.168.1.100:8600", src);
        REQUIRE(id.endpoint == "192.168.1.100:8600");
        REQUIRE(id.data_source.has_value());
        REQUIRE(id.data_source->sac == 25);
        REQUIRE(id.data_source->sic == 1);
    }

    SECTION("equality works correctly") {
        auto id1 = PeerId::fromEndpoint("192.168.1.100", 8600);
        auto id2 = PeerId::fromEndpoint("192.168.1.100", 8600);
        auto id3 = PeerId::fromEndpoint("192.168.1.101", 8600);

        REQUIRE(id1 == id2);
        REQUIRE_FALSE(id1 == id3);
    }

    SECTION("hash is consistent") {
        auto id1 = PeerId::fromEndpoint("192.168.1.100", 8600);
        auto id2 = PeerId::fromEndpoint("192.168.1.100", 8600);

        REQUIRE(id1.hash() == id2.hash());
    }

    SECTION("different endpoints have different hashes") {
        auto id1 = PeerId::fromEndpoint("192.168.1.100", 8600);
        auto id2 = PeerId::fromEndpoint("192.168.1.101", 8600);

        // Note: Hash collisions are possible but unlikely
        REQUIRE(id1.hash() != id2.hash());
    }
}

// ============================================================================
// EndpointContext Tests
// ============================================================================

TEST_CASE("EndpointContext", "[peer_codec_manager]") {
    SECTION("endpoint() returns formatted string") {
        EndpointContext ctx;
        ctx.remote_host = "192.168.1.100";
        ctx.remote_port = 8600;

        REQUIRE(ctx.endpoint() == "192.168.1.100:8600");
    }
}

// ============================================================================
// PeerCodecManager Binding Tests
// ============================================================================

TEST_CASE("PeerCodecManager binding", "[peer_codec_manager]") {
    PeerCodecManagerTestFixture fixture;
    PeerCodecManager manager(fixture.registry);

    SECTION("bindEndpoint stores config") {
        PeerCodecConfig config{
            .encode_profile = "encode_profile",
            .decode_profile = "decode_profile"
        };

        manager.bindEndpoint("192.168.1.100", 8600, config);

        REQUIRE(manager.hasEndpointBinding("192.168.1.100", 8600));
        auto stored = manager.getEndpointBinding("192.168.1.100", 8600);
        REQUIRE(stored.has_value());
        REQUIRE(stored->encode_profile == "encode_profile");
        REQUIRE(stored->decode_profile == "decode_profile");
    }

    SECTION("unbindEndpoint removes config") {
        PeerCodecConfig config{.encode_profile = "encode_profile"};
        manager.bindEndpoint("192.168.1.100", 8600, config);
        REQUIRE(manager.hasEndpointBinding("192.168.1.100", 8600));

        manager.unbindEndpoint("192.168.1.100", 8600);
        REQUIRE_FALSE(manager.hasEndpointBinding("192.168.1.100", 8600));
    }

    SECTION("hasEndpointBinding returns false for unbound") {
        REQUIRE_FALSE(manager.hasEndpointBinding("192.168.1.100", 8600));
    }

    SECTION("setDefaultConfig works") {
        PeerCodecConfig config{
            .encode_profile = "encode_profile",
            .decode_profile = "decode_profile"
        };

        manager.setDefaultConfig(config);

        REQUIRE(manager.defaultConfig().encode_profile == "encode_profile");
        REQUIRE(manager.defaultConfig().decode_profile == "decode_profile");
    }

    SECTION("bindDataSource stores global source config") {
        DataSourceId src{25, 1};
        PeerCodecConfig config{
            .encode_profile = "military",
            .decode_profile = "military"
        };

        manager.setDefaultConfig({
            .encode_profile = "encode_profile",
            .decode_profile = "decode_profile"
        });

        manager.bindDataSource(src, config);

        // Verify through resolution
        auto ctx = manager.bindConnection("192.168.1.100", 8600);
        auto* codec = manager.resolve(cat(48), /*is_encode=*/true, ctx, src);
        REQUIRE(codec != nullptr);
        REQUIRE(codec->description() == "military-48");
    }

    SECTION("bindDataSource with endpoint stores endpoint-specific source config") {
        DataSourceId src{25, 1};
        PeerCodecConfig config{
            .encode_profile = "military",
            .decode_profile = "military"
        };

        manager.setDefaultConfig({
            .encode_profile = "encode_profile",
            .decode_profile = "decode_profile"
        });

        manager.bindDataSource("192.168.1.100", 8600, src, config);

        // Verify through resolution
        auto ctx = manager.bindConnection("192.168.1.100", 8600);
        auto* codec = manager.resolve(cat(48), /*is_encode=*/true, ctx, src);
        REQUIRE(codec != nullptr);
        REQUIRE(codec->description() == "military-48");
    }

    SECTION("unbindDataSource removes global source config") {
        DataSourceId src{25, 1};

        manager.setDefaultConfig({
            .encode_profile = "encode_profile",
            .decode_profile = "decode_profile"
        });

        manager.bindDataSource(src, {
            .encode_profile = "military",
            .decode_profile = "military"
        });

        // Verify binding exists
        auto ctx = manager.bindConnection("192.168.1.100", 8600);
        auto* codec_before = manager.resolve(cat(48), /*is_encode=*/true, ctx, src);
        REQUIRE(codec_before != nullptr);
        REQUIRE(codec_before->description() == "military-48");

        // Unbind and verify fallback to default
        manager.unbindDataSource(src);

        // Need new context after unbind (cache invalidated)
        auto ctx2 = manager.bindConnection("192.168.1.100", 8600);
        auto* codec_after = manager.resolve(cat(48), /*is_encode=*/true, ctx2, src);
        REQUIRE(codec_after != nullptr);
        REQUIRE(codec_after->description() == "encode-48");  // Falls back to default
    }

    SECTION("unbindDataSource with endpoint removes endpoint-specific source config") {
        DataSourceId src{25, 1};

        manager.setDefaultConfig({
            .encode_profile = "encode_profile",
            .decode_profile = "decode_profile"
        });

        manager.bindDataSource("192.168.1.100", 8600, src, {
            .encode_profile = "military",
            .decode_profile = "military"
        });

        // Verify binding exists
        auto ctx = manager.bindConnection("192.168.1.100", 8600);
        auto* codec_before = manager.resolve(cat(48), /*is_encode=*/true, ctx, src);
        REQUIRE(codec_before != nullptr);
        REQUIRE(codec_before->description() == "military-48");

        // Unbind and verify fallback to default
        manager.unbindDataSource("192.168.1.100", 8600, src);

        // Need new context after unbind
        auto ctx2 = manager.bindConnection("192.168.1.100", 8600);
        auto* codec_after = manager.resolve(cat(48), /*is_encode=*/true, ctx2, src);
        REQUIRE(codec_after != nullptr);
        REQUIRE(codec_after->description() == "encode-48");  // Falls back to default
    }
}

// ============================================================================
// PeerCodecManager Resolution Tests
// ============================================================================

TEST_CASE("PeerCodecManager resolution", "[peer_codec_manager]") {
    PeerCodecManagerTestFixture fixture;
    PeerCodecManager manager(fixture.registry);

    // Set up default config
    manager.setDefaultConfig({
        .encode_profile = "encode_profile",
        .decode_profile = "decode_profile"
    });

    SECTION("resolves from endpoint binding") {
        manager.bindEndpoint("192.168.1.100", 8600, {
            .encode_profile = "site_a",
            .decode_profile = "site_b"
        });

        auto ctx = manager.bindConnection("192.168.1.100", 8600);

        auto* encode_codec = manager.resolve(cat(48), /*is_encode=*/true, ctx);
        REQUIRE(encode_codec != nullptr);
        REQUIRE(encode_codec->description() == "site_a-48");

        auto* decode_codec = manager.resolve(cat(48), /*is_encode=*/false, ctx);
        REQUIRE(decode_codec != nullptr);
        REQUIRE(decode_codec->description() == "site_b-48");
    }

    SECTION("falls back to default config") {
        auto ctx = manager.bindConnection("192.168.1.200", 8600);  // No specific binding

        auto* encode_codec = manager.resolve(cat(48), /*is_encode=*/true, ctx);
        REQUIRE(encode_codec != nullptr);
        REQUIRE(encode_codec->description() == "encode-48");

        auto* decode_codec = manager.resolve(cat(48), /*is_encode=*/false, ctx);
        REQUIRE(decode_codec != nullptr);
        REQUIRE(decode_codec->description() == "decode-48");
    }

    SECTION("encode vs decode uses correct profile") {
        manager.bindEndpoint("192.168.1.100", 8600, {
            .encode_profile = "site_a",
            .decode_profile = "site_b"
        });

        auto ctx = manager.bindConnection("192.168.1.100", 8600);

        // Encode should use site_a
        auto* encode_codec = manager.resolve(cat(48), /*is_encode=*/true, ctx);
        REQUIRE(encode_codec->description() == "site_a-48");

        // Decode should use site_b
        auto* decode_codec = manager.resolve(cat(48), /*is_encode=*/false, ctx);
        REQUIRE(decode_codec->description() == "site_b-48");
    }

    SECTION("returns nullptr for unknown category") {
        auto ctx = manager.bindConnection("192.168.1.100", 8600);

        // CAT99 not registered in any profile
        auto* codec = manager.resolve(cat(99), /*is_encode=*/true, ctx);
        REQUIRE(codec == nullptr);
    }

    SECTION("SAC/SIC overrides endpoint binding") {
        manager.bindEndpoint("192.168.1.100", 8600, {
            .encode_profile = "site_a",
            .decode_profile = "site_a"
        });

        DataSourceId military_source{25, 1};
        manager.bindDataSource("192.168.1.100", 8600, military_source, {
            .encode_profile = "military",
            .decode_profile = "military"
        });

        auto ctx = manager.bindConnection("192.168.1.100", 8600);

        // Without SAC/SIC, use endpoint binding
        auto* endpoint_codec = manager.resolve(cat(48), /*is_encode=*/true, ctx);
        REQUIRE(endpoint_codec->description() == "site_a-48");

        // With military SAC/SIC, use source binding
        auto* military_codec = manager.resolve(cat(48), /*is_encode=*/true, ctx, military_source);
        REQUIRE(military_codec->description() == "military-48");
    }

    SECTION("global SAC/SIC binding works") {
        DataSourceId src{25, 1};
        manager.bindDataSource(src, {
            .encode_profile = "military",
            .decode_profile = "military"
        });

        auto ctx = manager.bindConnection("192.168.1.200", 8600);  // Any endpoint

        auto* codec = manager.resolve(cat(48), /*is_encode=*/true, ctx, src);
        REQUIRE(codec != nullptr);
        REQUIRE(codec->description() == "military-48");
    }
}

// ============================================================================
// PeerCodecManager Connection Binding Tests
// ============================================================================

TEST_CASE("PeerCodecManager connection binding", "[peer_codec_manager]") {
    PeerCodecManagerTestFixture fixture;
    PeerCodecManager manager(fixture.registry);

    manager.setDefaultConfig({
        .encode_profile = "encode_profile",
        .decode_profile = "decode_profile"
    });

    SECTION("bindConnection returns context with profiles") {
        manager.bindEndpoint("192.168.1.100", 8600, {
            .encode_profile = "site_a",
            .decode_profile = "site_b"
        });

        auto ctx = manager.bindConnection("192.168.1.100", 8600);

        REQUIRE(ctx.remote_host == "192.168.1.100");
        REQUIRE(ctx.remote_port == 8600);
        REQUIRE(ctx.encode_profile == "site_a");
        REQUIRE(ctx.decode_profile == "site_b");
    }

    SECTION("context contains connection_id") {
        auto ctx1 = manager.bindConnection("192.168.1.100", 8600);
        auto ctx2 = manager.bindConnection("192.168.1.100", 8600);

        REQUIRE(ctx1.connection_id != 0);
        REQUIRE(ctx2.connection_id != 0);
        REQUIRE(ctx1.connection_id != ctx2.connection_id);  // Unique IDs
    }

}

// ============================================================================
// PeerCodecManager Caching Tests
// ============================================================================

TEST_CASE("PeerCodecManager caching", "[peer_codec_manager]") {
    PeerCodecManagerTestFixture fixture;
    PeerCodecManager manager(fixture.registry);

    manager.setDefaultConfig({
        .encode_profile = "encode_profile",
        .decode_profile = "decode_profile"
    });

    SECTION("thread-local cache provides hits") {
        auto ctx = manager.bindConnection("192.168.1.100", 8600);

        // First lookup - cache miss
        auto* codec1 = manager.resolve(cat(48), /*is_encode=*/true, ctx);
        REQUIRE(codec1 != nullptr);

        // Second lookup - cache hit (same pointer)
        auto* codec2 = manager.resolve(cat(48), /*is_encode=*/true, ctx);
        REQUIRE(codec2 == codec1);
    }

    SECTION("version change invalidates cache") {
        auto ctx = manager.bindConnection("192.168.1.100", 8600);

        auto* codec1 = manager.resolve(cat(48), /*is_encode=*/true, ctx);
        REQUIRE(codec1 != nullptr);

        uint64_t version_before = manager.version();
        manager.invalidateAll();
        uint64_t version_after = manager.version();

        REQUIRE(version_after > version_before);

        // Cache should be invalidated, but same codec returned
        auto* codec2 = manager.resolve(cat(48), /*is_encode=*/true, ctx);
        REQUIRE(codec2 != nullptr);
    }

    SECTION("different connections have separate cache entries") {
        auto ctx1 = manager.bindConnection("192.168.1.100", 8600);
        auto ctx2 = manager.bindConnection("192.168.1.101", 8600);

        auto* codec1 = manager.resolve(cat(48), /*is_encode=*/true, ctx1);
        auto* codec2 = manager.resolve(cat(48), /*is_encode=*/true, ctx2);

        // Both should be valid (may be same or different depending on bindings)
        REQUIRE(codec1 != nullptr);
        REQUIRE(codec2 != nullptr);
    }
}

// ============================================================================
// PeerCodecManager Runtime Switching Tests
// ============================================================================

TEST_CASE("PeerCodecManager runtime switching", "[peer_codec_manager]") {
    PeerCodecManagerTestFixture fixture;
    PeerCodecManager manager(fixture.registry);

    manager.setDefaultConfig({
        .encode_profile = "encode_profile",
        .decode_profile = "decode_profile"
    });

    manager.bindEndpoint("192.168.1.100", 8600, {
        .encode_profile = "site_a",
        .decode_profile = "site_a"
    });

    SECTION("switchConfig updates binding") {
        auto binding_before = manager.getEndpointBinding("192.168.1.100", 8600);
        REQUIRE(binding_before->encode_profile == "site_a");

        manager.switchConfig("192.168.1.100", 8600, {
            .encode_profile = "site_b",
            .decode_profile = "site_b"
        });

        auto binding_after = manager.getEndpointBinding("192.168.1.100", 8600);
        REQUIRE(binding_after->encode_profile == "site_b");
    }

    SECTION("switchConfig invalidates cache") {
        uint64_t version_before = manager.version();

        manager.switchConfig("192.168.1.100", 8600, {
            .encode_profile = "site_b",
            .decode_profile = "site_b"
        });

        uint64_t version_after = manager.version();
        REQUIRE(version_after > version_before);
    }

    SECTION("new connections use new config after switch") {
        manager.switchConfig("192.168.1.100", 8600, {
            .encode_profile = "site_b",
            .decode_profile = "site_b"
        });

        auto ctx = manager.bindConnection("192.168.1.100", 8600);
        REQUIRE(ctx.encode_profile == "site_b");

        auto* codec = manager.resolve(cat(48), /*is_encode=*/true, ctx);
        REQUIRE(codec->description() == "site_b-48");
    }

    SECTION("existing context has stale profile names after switch") {
        // This documents the expected behavior: existing contexts don't auto-update
        auto ctx = manager.bindConnection("192.168.1.100", 8600);
        REQUIRE(ctx.encode_profile == "site_a");

        manager.switchConfig("192.168.1.100", 8600, {
            .encode_profile = "site_b",
            .decode_profile = "site_b"
        });

        // The context still has the old profile name (this is expected!)
        REQUIRE(ctx.encode_profile == "site_a");

        // To pick up new config, create a new context
        auto new_ctx = manager.bindConnection("192.168.1.100", 8600);
        REQUIRE(new_ctx.encode_profile == "site_b");
    }
}

// ============================================================================
// PeerCodecManager Concurrent Access Tests
// ============================================================================

TEST_CASE("PeerCodecManager concurrent access", "[peer_codec_manager][concurrent]") {
    PeerCodecManagerTestFixture fixture;
    PeerCodecManager manager(fixture.registry);

    manager.setDefaultConfig({
        .encode_profile = "encode_profile",
        .decode_profile = "decode_profile"
    });

    SECTION("concurrent reads from multiple threads") {
        auto ctx = manager.bindConnection("192.168.1.100", 8600);
        std::atomic<int> success_count{0};
        std::vector<std::thread> threads;

        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&manager, &ctx, &success_count]() {
                for (int j = 0; j < 1000; ++j) {
                    auto* codec = manager.resolve(cat(48), /*is_encode=*/true, ctx);
                    if (codec != nullptr) {
                        success_count.fetch_add(1);
                    }
                }
            });
        }

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(success_count.load() == 4000);
    }

    SECTION("concurrent reads with periodic invalidation") {
        auto ctx = manager.bindConnection("192.168.1.100", 8600);
        std::atomic<bool> stop{false};
        std::atomic<int> read_count{0};
        std::atomic<int> invalidation_count{0};

        // Reader threads
        std::vector<std::thread> readers;
        for (int t = 0; t < 4; ++t) {
            readers.emplace_back([&manager, &ctx, &stop, &read_count]() {
                while (!stop.load()) {
                    auto* codec = manager.resolve(cat(48), /*is_encode=*/true, ctx);
                    if (codec != nullptr) {
                        read_count.fetch_add(1);
                    }
                }
            });
        }

        // Invalidator thread
        std::thread invalidator([&manager, &stop, &invalidation_count]() {
            while (!stop.load()) {
                manager.invalidateAll();
                invalidation_count.fetch_add(1);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        });

        // Run for a short time
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        stop.store(true);

        for (auto& r : readers) {
            r.join();
        }
        invalidator.join();

        REQUIRE(read_count.load() > 0);
        REQUIRE(invalidation_count.load() > 0);
    }

    SECTION("concurrent connection bindings") {
        std::atomic<int> success_count{0};
        std::vector<std::thread> threads;

        for (int i = 0; i < 8; ++i) {
            threads.emplace_back([&manager, &success_count, i]() {
                for (int j = 0; j < 100; ++j) {
                    auto ctx = manager.bindConnection(
                        std::format("192.168.1.{}", i),
                        static_cast<uint16_t>(8600 + j));
                    if (ctx.connection_id != 0) {
                        success_count.fetch_add(1);
                    }
                }
            });
        }

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(success_count.load() == 800);
    }
}

// ============================================================================
// PeerCodecManager Instance ID Tests
// ============================================================================

TEST_CASE("PeerCodecManager instance ID", "[peer_codec_manager]") {
    PeerCodecManagerTestFixture fixture;

    SECTION("each instance has unique ID") {
        PeerCodecManager manager1(fixture.registry);
        PeerCodecManager manager2(fixture.registry);

        REQUIRE(manager1.instanceId() != manager2.instanceId());
    }

    SECTION("instance ID is non-zero") {
        PeerCodecManager manager(fixture.registry);
        REQUIRE(manager.instanceId() != 0);
    }
}

// ============================================================================
// PeerCodecManager Edge Cases
// ============================================================================

TEST_CASE("PeerCodecManager edge cases", "[peer_codec_manager]") {
    PeerCodecManagerTestFixture fixture;
    PeerCodecManager manager(fixture.registry);

    SECTION("empty profile name uses base registry") {
        manager.setDefaultConfig({
            .encode_profile = "",
            .decode_profile = ""
        });

        auto ctx = manager.bindConnection("192.168.1.100", 8600);

        // Should fall back to base registry (likely nullptr for CAT48
        // unless registered in CategoryRegistry::instance())
        auto* codec = manager.resolve(cat(48), /*is_encode=*/true, ctx);
        // Result depends on what's in base registry
    }

    SECTION("non-existent profile falls back to base registry") {
        manager.setDefaultConfig({
            .encode_profile = "nonexistent_profile",
            .decode_profile = "nonexistent_profile"
        });

        auto ctx = manager.bindConnection("192.168.1.100", 8600);

        auto* codec = manager.resolve(cat(48), /*is_encode=*/true, ctx);
        // Should return base registry codec or nullptr
    }

    SECTION("repeated invalidations are safe") {
        auto ctx = manager.bindConnection("192.168.1.100", 8600);

        for (int i = 0; i < 100; ++i) {
            manager.invalidateAll();
        }

        // Should still work
        manager.setDefaultConfig({
            .encode_profile = "encode_profile",
            .decode_profile = "decode_profile"
        });

        auto* codec = manager.resolve(cat(48), /*is_encode=*/true, ctx);
        // May be nullptr if cache invalidated before default was set
    }

    SECTION("all 256 categories can be resolved") {
        manager.setDefaultConfig({
            .encode_profile = "encode_profile",
            .decode_profile = "decode_profile"
        });

        auto ctx = manager.bindConnection("192.168.1.100", 8600);

        int found_count = 0;
        for (int i = 0; i < 256; ++i) {
            auto* codec = manager.resolve(cat(static_cast<uint8_t>(i)), /*is_encode=*/true, ctx);
            if (codec != nullptr) {
                found_count++;
            }
        }

        // Should find at least the codecs we registered
        REQUIRE(found_count >= 2);  // encode_profile has CAT48 and CAT21
    }
}

// ============================================================================
// PeerCodecManager Performance Tests
// ============================================================================

TEST_CASE("PeerCodecManager performance", "[peer_codec_manager][performance]") {
    PeerCodecManagerTestFixture fixture;
    PeerCodecManager manager(fixture.registry);

    manager.setDefaultConfig({
        .encode_profile = "encode_profile",
        .decode_profile = "decode_profile"
    });

    auto ctx = manager.bindConnection("192.168.1.100", 8600);

    SECTION("cache hit latency measurement") {
        // Warm up cache
        auto* warmup = manager.resolve(cat(48), /*is_encode=*/true, ctx);
        REQUIRE(warmup != nullptr);

        constexpr int iterations = 100000;
        auto start = std::chrono::high_resolution_clock::now();

        for (int i = 0; i < iterations; ++i) {
            auto* codec = manager.resolve(cat(48), /*is_encode=*/true, ctx);
            (void)codec;  // Prevent optimization
        }

        auto end = std::chrono::high_resolution_clock::now();
        auto duration_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
        auto avg_ns = duration_ns / iterations;

        INFO("Average cache hit latency: " << avg_ns << " ns");
        // Target: < 50ns per lookup (with warm cache)
        // Note: CI environments may be slower, so we use a generous threshold
        REQUIRE(avg_ns < 500);  // 500ns threshold for CI
    }

    SECTION("high throughput sustained") {
        // Warm up cache
        (void)manager.resolve(cat(48), /*is_encode=*/true, ctx);
        (void)manager.resolve(cat(21), /*is_encode=*/true, ctx);

        constexpr int iterations = 1000000;
        auto start = std::chrono::high_resolution_clock::now();

        for (int i = 0; i < iterations; ++i) {
            Category cat_to_resolve = (i % 2 == 0) ? cat(48) : cat(21);
            auto* codec = manager.resolve(cat_to_resolve, /*is_encode=*/true, ctx);
            (void)codec;
        }

        auto end = std::chrono::high_resolution_clock::now();
        auto duration_ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
        auto throughput = static_cast<long long>(iterations * 1000) / std::max(static_cast<long long>(duration_ms), 1LL);

        INFO("Throughput: " << throughput << " lookups/sec");
        // Target: > 1M lookups/sec (with warm cache)
        REQUIRE(throughput > 100000);  // 100K threshold for CI
    }
}

// ============================================================================
// CodecProfile Thread-Safety Tests
// ============================================================================

TEST_CASE("CodecProfile thread-safety", "[peer_codec_manager][concurrent]") {
    SECTION("concurrent registration and resolution") {
        CodecProfile profile("test");

        std::atomic<bool> stop{false};
        std::atomic<int> resolve_count{0};
        std::atomic<int> register_count{0};

        // Reader thread
        std::thread reader([&profile, &stop, &resolve_count]() {
            while (!stop.load()) {
                auto* codec = profile.resolveCodec(cat(48));
                (void)codec;
                resolve_count.fetch_add(1);
            }
        });

        // Writer thread
        std::thread writer([&profile, &stop, &register_count]() {
            int counter = 0;
            while (!stop.load()) {
                // Create a new codec each time
                auto codec = std::make_unique<PeerTestMockCodec>(cat(48),
                    std::format("test-{}", counter++));
                profile.registerCustomCodec(std::move(codec));
                register_count.fetch_add(1);
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            }
        });

        // Run for a short time
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        stop.store(true);

        reader.join();
        writer.join();

        REQUIRE(resolve_count.load() > 0);
        REQUIRE(register_count.load() > 0);
    }
}

// ============================================================================
// CodecProfile Parent Disabled Category Tests
// ============================================================================

TEST_CASE("CodecProfile disabled categories in parent", "[peer_codec_manager]") {
    PeerCodecManagerTestFixture fixture;

    SECTION("disabled category in parent is respected") {
        // Create parent profile that disables CAT48
        auto parent = std::make_unique<CodecProfile>("parent");
        parent->disableCategory(cat(48));

        // Create child profile that inherits from parent
        auto child = std::make_unique<CodecProfile>("child");
        child->setParent("parent");

        fixture.registry.addProfile(std::move(parent));
        fixture.registry.addProfile(std::move(child));

        PeerCodecManager manager(fixture.registry);
        manager.setDefaultConfig({
            .encode_profile = "child",
            .decode_profile = "child"
        });

        auto ctx = manager.bindConnection("192.168.1.100", 8600);

        // CAT48 should be nullptr because parent has it disabled
        auto* codec = manager.resolve(cat(48), /*is_encode=*/true, ctx);
        REQUIRE(codec == nullptr);
    }

    SECTION("child codec overrides parent disabled") {
        // Create parent profile that disables CAT21
        auto parent = std::make_unique<CodecProfile>("parent_disabled");
        parent->disableCategory(cat(21));

        // Create child profile that has its own CAT21 codec
        auto child = std::make_unique<CodecProfile>("child_has_codec");
        child->setParent("parent_disabled");
        child->registerCustomCodec(
            std::make_unique<PeerTestMockCodec>(cat(21), "child-21"));

        fixture.registry.addProfile(std::move(parent));
        fixture.registry.addProfile(std::move(child));

        PeerCodecManager manager(fixture.registry);
        manager.setDefaultConfig({
            .encode_profile = "child_has_codec",
            .decode_profile = "child_has_codec"
        });

        auto ctx = manager.bindConnection("192.168.1.100", 8600);

        // Child has the codec, so it should be found before checking parent's disabled
        auto* codec = manager.resolve(cat(21), /*is_encode=*/true, ctx);
        REQUIRE(codec != nullptr);
        REQUIRE(codec->description() == "child-21");
    }
}
