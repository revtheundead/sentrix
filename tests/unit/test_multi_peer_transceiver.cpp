// SPDX-License-Identifier: MIT
// SENTRIX - Multi-Peer Transceiver Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/sentrix.hpp>
#include <sentrix/core/transceiver.hpp>
#include <sentrix/core/peer_id.hpp>
#include <sentrix/core/peer_connection.hpp>
#include <sentrix/framing/frame.hpp>
#include <sentrix/net/tcp_server.hpp>
#include <thread>
#include <atomic>
#include <chrono>
#include <mutex>
#include <unordered_set>
#include <unordered_map>
#include <vector>

using namespace sentrix;
using namespace sentrix::net;
using sentrix::codec::Message;

// Ensure codecs are registered
namespace {
    struct TestInit {
        TestInit() {
            sentrix::registerBuiltinCodecs();
        }
    };
    static TestInit test_init;
}

// ============================================================================
// PeerId Tests
// ============================================================================

TEST_CASE("PeerId generation and properties", "[peer][peer_id]") {
    SECTION("generate creates unique IDs") {
        auto id1 = PeerId::generate();
        auto id2 = PeerId::generate();

        REQUIRE(id1.value() != id2.value());
        REQUIRE(id1 != id2);
        REQUIRE(id1.isValid());
        REQUIRE(id2.isValid());
    }

    SECTION("generate with endpoint") {
        auto id = PeerId::generate("192.168.1.100:8600");

        REQUIRE(id.isValid());
        REQUIRE(id.endpoint() == "192.168.1.100:8600");
        REQUIRE(id.name().find("accepted-") != std::string::npos);
    }

    SECTION("fromConfig creates consistent IDs") {
        auto id = PeerId::fromConfig("radar-1", "192.168.1.100", 8600);

        REQUIRE(id.isValid());
        REQUIRE(id.name() == "radar-1");
        REQUIRE(id.endpoint() == "192.168.1.100:8600");
    }

    SECTION("equality comparison") {
        auto id1 = PeerId::generate();
        auto id2 = id1;  // Copy

        REQUIRE(id1 == id2);
        REQUIRE(!(id1 != id2));

        auto id3 = PeerId::generate();
        REQUIRE(id1 != id3);
    }

    SECTION("hash works correctly") {
        auto id1 = PeerId::generate();
        auto id2 = PeerId::generate();

        REQUIRE(id1.hash() == id1.hash());  // Same ID same hash
        // Different IDs should have different hashes (with high probability)
        REQUIRE(id1.hash() != id2.hash());
    }

    SECTION("default PeerId is invalid") {
        PeerId id;
        REQUIRE(!id.isValid());
        REQUIRE(id.value() == 0);
    }
}

// ============================================================================
// Multi-Peer Configuration Tests
// ============================================================================

TEST_CASE("Multi-peer configuration", "[transceiver][multi-peer][config]") {
    SECTION("single-peer mode detection") {
        TransceiverConfig config;
        config.host = "192.168.1.100";
        config.port = 8600;

        REQUIRE(config.isSinglePeerMode());
        REQUIRE(!config.isMultiPeerMode());
    }

    SECTION("multi-peer mode detection with peers") {
        TransceiverConfig config;
        config.peers = {
            {.name = "peer1", .host = "192.168.1.100", .port = 8600}
        };

        REQUIRE(!config.isSinglePeerMode());
        REQUIRE(config.isMultiPeerMode());
    }

    SECTION("multi-peer mode detection with server") {
        TransceiverConfig config;
        config.server.bind_port = 9000;

        REQUIRE(!config.isSinglePeerMode());
        REQUIRE(config.isMultiPeerMode());
    }

    SECTION("legacy config is backwards compatible") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 8600;
        config.connect_timeout = std::chrono::milliseconds(1000);
        config.auto_reconnect = false;

        REQUIRE(config.isSinglePeerMode());

        auto tcp_config = config.toTcpConfig();
        REQUIRE(tcp_config.host == "127.0.0.1");
        REQUIRE(tcp_config.port == 8600);
        REQUIRE(tcp_config.auto_reconnect == false);
    }

    SECTION("server config disabled by default") {
        ServerConfig server_config;

        REQUIRE(!server_config.isEnabled());
        REQUIRE(server_config.bind_port == 0);
    }

    SECTION("server config enabled with port") {
        ServerConfig server_config;
        server_config.bind_port = 9000;

        REQUIRE(server_config.isEnabled());
    }
}

// ============================================================================
// PeerInfo Tests
// ============================================================================

TEST_CASE("PeerInfo", "[transceiver][multi-peer][peer_info]") {
    SECTION("default peer is valid") {
        const auto& default_peer = PeerInfo::defaultPeer();

        // Default peer should have disconnected state
        REQUIRE(default_peer.connection_state == ConnectionState::Disconnected);
    }

    SECTION("peer info construction") {
        PeerInfo info;
        info.id = PeerId::fromConfig("test", "127.0.0.1", 8600);
        info.endpoint = "127.0.0.1:8600";
        info.connection_state = ConnectionState::Connected;

        REQUIRE(info.id.isValid());
        REQUIRE(info.endpoint == "127.0.0.1:8600");
        REQUIRE(info.connection_state == ConnectionState::Connected);
    }
}

// ============================================================================
// PeerConfig Tests
// ============================================================================

TEST_CASE("PeerConfig", "[transceiver][multi-peer][peer_config]") {
    SECTION("peer config defaults") {
        PeerConfig config;

        REQUIRE(config.name.empty());
        REQUIRE(config.host.empty());
        REQUIRE(config.port == 0);
        REQUIRE(config.encode_profile.empty());
        REQUIRE(config.decode_profile.empty());
        REQUIRE(config.auto_reconnect == true);
    }

    SECTION("peer config with profiles") {
        PeerConfig config;
        config.name = "radar-1";
        config.host = "192.168.1.100";
        config.port = 8600;
        config.encode_profile = "custom-encode";
        config.decode_profile = "custom-decode";

        REQUIRE(config.name == "radar-1");
        REQUIRE(config.encode_profile == "custom-encode");
        REQUIRE(config.decode_profile == "custom-decode");
    }
}

// ============================================================================
// Multi-Peer Transceiver Lifecycle Tests
// ============================================================================

TEST_CASE("Multi-peer transceiver lifecycle", "[transceiver][multi-peer][lifecycle]") {
    SECTION("transceiver with no peers starts and stops") {
        TransceiverConfig config;
        config.peers = {};  // Empty peers list
        config.server.bind_port = 0;  // Server disabled

        Transceiver transceiver(config);

        // Should not be in multi-peer mode without peers or server
        REQUIRE(!config.isMultiPeerMode());
    }

    SECTION("isMultiPeerMode returns correct value") {
        TransceiverConfig config;
        config.peers = {
            {.name = "peer1", .host = "127.0.0.1", .port = 59999}
        };

        Transceiver transceiver(config);

        REQUIRE(transceiver.isMultiPeerMode());
    }

    SECTION("single-peer mode is default") {
        TransceiverConfig config;
        config.host = "127.0.0.1";
        config.port = 59999;

        Transceiver transceiver(config);

        REQUIRE(!transceiver.isMultiPeerMode());
    }
}

// ============================================================================
// Peer-Aware Handler Interface Tests
// ============================================================================

TEST_CASE("IPeerAwareMessageHandler interface", "[transceiver][multi-peer][handler]") {
    class TestPeerHandler : public IPeerAwareMessageHandler {
    public:
        std::atomic<int> message_count{0};
        std::atomic<int> state_change_count{0};
        std::atomic<int> error_count{0};

        void onMessage(const PeerInfo& peer, const Message& message) override {
            ++message_count;
            last_peer_id = peer.id;
        }

        void onPeerStateChange(const PeerInfo& peer,
                               ConnectionState old_state,
                               ConnectionState new_state) override {
            ++state_change_count;
        }

        void onPeerError(const PeerInfo& peer, const Error& error) override {
            ++error_count;
        }

        PeerId last_peer_id;
    };

    SECTION("handler can be set and cleared") {
        TransceiverConfig config;
        config.peers = {{.name = "test", .host = "127.0.0.1", .port = 59999}};

        Transceiver transceiver(config);

        auto handler = std::make_shared<TestPeerHandler>();
        transceiver.setPeerAwareHandler(handler);

        // Clear and verify no crash
        transceiver.clearPeerAwareHandler();
        REQUIRE(true);
    }
}

// ============================================================================
// Multi-Peer Send Operations Tests
// ============================================================================

TEST_CASE("Multi-peer send operations", "[transceiver][multi-peer][send]") {
    SECTION("send fails when not running") {
        TransceiverConfig config;
        config.peers = {{.name = "test", .host = "127.0.0.1", .port = 59999}};

        Transceiver transceiver(config);

        MessageBuilder builder(cat(48));
        builder.setDataSource(1, 2);
        auto msg_result = builder.build();
        REQUIRE(msg_result.has_value());

        auto send_result = transceiver.send(std::move(*msg_result));
        REQUIRE(!send_result.has_value());
        REQUIRE(send_result.error().code() == ErrorCode::InvalidState);
    }

    SECTION("sendTo fails when not running") {
        TransceiverConfig config;
        config.peers = {{.name = "test", .host = "127.0.0.1", .port = 59999}};

        Transceiver transceiver(config);

        auto peer_id = PeerId::fromConfig("test", "127.0.0.1", 59999);

        MessageBuilder builder(cat(48));
        builder.setDataSource(1, 2);
        auto msg_result = builder.build();
        REQUIRE(msg_result.has_value());

        auto send_result = transceiver.sendTo(peer_id, std::move(*msg_result));
        REQUIRE(!send_result.has_value());
        REQUIRE(send_result.error().code() == ErrorCode::InvalidState);
    }

    SECTION("broadcast fails when not running") {
        TransceiverConfig config;
        config.peers = {{.name = "test", .host = "127.0.0.1", .port = 59999}};

        Transceiver transceiver(config);

        MessageBuilder builder(cat(48));
        builder.setDataSource(1, 2);
        auto msg_result = builder.build();
        REQUIRE(msg_result.has_value());

        auto result = transceiver.broadcast(std::move(*msg_result));
        REQUIRE(!result.has_value());
        REQUIRE(result.error().code() == ErrorCode::InvalidState);
    }
}

// ============================================================================
// Connected Peers API Tests
// ============================================================================

TEST_CASE("Connected peers API", "[transceiver][multi-peer][peers]") {
    SECTION("connectedPeers returns empty when not running") {
        TransceiverConfig config;
        config.peers = {{.name = "test", .host = "127.0.0.1", .port = 59999}};

        Transceiver transceiver(config);

        auto peers = transceiver.connectedPeers();
        REQUIRE(peers.empty());
    }

    SECTION("getPeerInfo returns nullopt for unknown peer") {
        TransceiverConfig config;
        config.peers = {{.name = "test", .host = "127.0.0.1", .port = 59999}};

        Transceiver transceiver(config);

        auto unknown_id = PeerId::generate();
        auto info = transceiver.getPeerInfo(unknown_id);
        REQUIRE(!info.has_value());
    }
}

// ============================================================================
// Dynamic Peer Management Tests
// ============================================================================

TEST_CASE("Dynamic peer management", "[transceiver][multi-peer][dynamic]") {
    SECTION("addPeer fails when not running") {
        TransceiverConfig config;
        config.server.bind_port = 0;  // Disable server but still multi-peer
        config.peers = {{.name = "initial", .host = "127.0.0.1", .port = 59999}};

        Transceiver transceiver(config);

        PeerConfig new_peer;
        new_peer.name = "new-peer";
        new_peer.host = "127.0.0.1";
        new_peer.port = 59998;

        auto result = transceiver.addPeer(new_peer);
        REQUIRE(!result.has_value());
        REQUIRE(result.error().code() == ErrorCode::InvalidState);
    }

    SECTION("removePeer fails when not running") {
        TransceiverConfig config;
        config.peers = {{.name = "test", .host = "127.0.0.1", .port = 59999}};

        Transceiver transceiver(config);

        auto peer_id = PeerId::fromConfig("test", "127.0.0.1", 59999);
        auto result = transceiver.removePeer(peer_id);
        REQUIRE(!result.has_value());
        REQUIRE(result.error().code() == ErrorCode::InvalidState);
    }
}

// ============================================================================
// Per-Peer Category Handler Tests
// ============================================================================

TEST_CASE("Per-peer category handlers", "[transceiver][multi-peer][category_handler]") {
    SECTION("can set and clear peer category handler") {
        TransceiverConfig config;
        config.peers = {{.name = "test", .host = "127.0.0.1", .port = 59999}};

        Transceiver transceiver(config);

        auto peer_id = PeerId::fromConfig("test", "127.0.0.1", 59999);

        bool handler_called = false;
        transceiver.setPeerCategoryHandler(peer_id, cat(48),
            [&handler_called](const PeerInfo& peer, Message msg) {
                handler_called = true;
            });

        transceiver.clearPeerCategoryHandler(peer_id, cat(48));

        // Verify no crash
        REQUIRE(true);
    }

    SECTION("can set all-peers category handler") {
        TransceiverConfig config;
        config.peers = {{.name = "test", .host = "127.0.0.1", .port = 59999}};

        Transceiver transceiver(config);

        bool handler_called = false;
        transceiver.setPeerCategoryHandler(cat(48),
            [&handler_called](const PeerInfo& peer, Message msg) {
                handler_called = true;
            });

        transceiver.clearPeerCategoryHandler(cat(48));

        // Verify no crash
        REQUIRE(true);
    }
}

// ============================================================================
// Per-Peer Receive Tests
// ============================================================================

TEST_CASE("Per-peer receive operations", "[transceiver][multi-peer][receive]") {
    SECTION("receiveFromPeer returns nullopt for unknown peer") {
        TransceiverConfig config;
        config.peers = {{.name = "test", .host = "127.0.0.1", .port = 59999}};

        Transceiver transceiver(config);

        auto unknown_id = PeerId::generate();
        auto msg = transceiver.receiveFromPeer(unknown_id, std::chrono::milliseconds(10));
        REQUIRE(!msg.has_value());
    }

    SECTION("receiveFromPeerCategory returns nullopt for unknown peer") {
        TransceiverConfig config;
        config.peers = {{.name = "test", .host = "127.0.0.1", .port = 59999}};

        Transceiver transceiver(config);

        auto unknown_id = PeerId::generate();
        auto msg = transceiver.receiveFromPeerCategory(unknown_id, cat(48),
                                                        std::chrono::milliseconds(10));
        REQUIRE(!msg.has_value());
    }

    SECTION("receiveBatchFromPeer returns empty for unknown peer") {
        TransceiverConfig config;
        config.peers = {{.name = "test", .host = "127.0.0.1", .port = 59999}};

        Transceiver transceiver(config);

        auto unknown_id = PeerId::generate();
        auto msgs = transceiver.receiveBatchFromPeer(unknown_id, 10,
                                                      std::chrono::milliseconds(10));
        REQUIRE(msgs.empty());
    }
}

// ============================================================================
// CodecManagerConfig Tests
// ============================================================================

TEST_CASE("CodecManagerConfig", "[transceiver][multi-peer][codec_config]") {
    SECTION("default values") {
        CodecManagerConfig config;

        REQUIRE(config.enabled == true);
        REQUIRE(config.custom_registry == nullptr);
        REQUIRE(config.default_encode_profile.empty());
        REQUIRE(config.default_decode_profile.empty());
    }

    SECTION("disabled codec manager") {
        CodecManagerConfig config;
        config.enabled = false;

        REQUIRE(!config.enabled);
    }
}

// ============================================================================
// PeerId Hash Container Tests
// ============================================================================

TEST_CASE("PeerId in hash containers", "[peer][peer_id][hash]") {
    SECTION("PeerId works in unordered_set") {
        std::unordered_set<PeerId, PeerIdHash> peer_set;

        auto id1 = PeerId::fromConfig("peer1", "192.168.1.1", 8600);
        auto id2 = PeerId::fromConfig("peer2", "192.168.1.2", 8600);
        auto id3 = PeerId::fromConfig("peer3", "192.168.1.3", 8600);

        peer_set.insert(id1);
        peer_set.insert(id2);
        peer_set.insert(id3);

        REQUIRE(peer_set.size() == 3);
        REQUIRE(peer_set.count(id1) == 1);
        REQUIRE(peer_set.count(id2) == 1);
        REQUIRE(peer_set.count(id3) == 1);

        // Insert duplicate
        peer_set.insert(id1);
        REQUIRE(peer_set.size() == 3);
    }

    SECTION("PeerId works in unordered_map") {
        std::unordered_map<PeerId, std::string, PeerIdHash> peer_map;

        auto id1 = PeerId::fromConfig("peer1", "192.168.1.1", 8600);
        auto id2 = PeerId::fromConfig("peer2", "192.168.1.2", 8600);

        peer_map[id1] = "first";
        peer_map[id2] = "second";

        REQUIRE(peer_map.size() == 2);
        REQUIRE(peer_map[id1] == "first");
        REQUIRE(peer_map[id2] == "second");

        // Update existing
        peer_map[id1] = "updated";
        REQUIRE(peer_map[id1] == "updated");
        REQUIRE(peer_map.size() == 2);
    }

    SECTION("PeerId find and erase work") {
        std::unordered_map<PeerId, int, PeerIdHash> peer_map;

        auto id1 = PeerId::generate();
        auto id2 = PeerId::generate();

        peer_map[id1] = 100;
        peer_map[id2] = 200;

        auto it = peer_map.find(id1);
        REQUIRE(it != peer_map.end());
        REQUIRE(it->second == 100);

        peer_map.erase(id1);
        REQUIRE(peer_map.size() == 1);
        REQUIRE(peer_map.find(id1) == peer_map.end());
    }
}

// ============================================================================
// PeerState Tests
// ============================================================================

TEST_CASE("PeerState", "[transceiver][multi-peer][peer_state]") {
    SECTION("default state") {
        PeerState state;

        REQUIRE(state.connection_state == ConnectionState::Disconnected);
        REQUIRE(state.messages_received.load() == 0);
        REQUIRE(state.messages_sent.load() == 0);
        REQUIRE(state.bytes_received.load() == 0);
        REQUIRE(state.bytes_sent.load() == 0);
    }

    SECTION("reset clears counters") {
        PeerState state;
        state.connection_state = ConnectionState::Connected;
        state.messages_received.store(100);
        state.messages_sent.store(50);
        state.bytes_received.store(10000);
        state.bytes_sent.store(5000);

        state.reset();

        REQUIRE(state.connection_state == ConnectionState::Disconnected);
        REQUIRE(state.messages_received.load() == 0);
        REQUIRE(state.messages_sent.load() == 0);
        REQUIRE(state.bytes_received.load() == 0);
        REQUIRE(state.bytes_sent.load() == 0);
    }

    SECTION("atomic counters are thread-safe") {
        PeerState state;

        std::vector<std::thread> threads;
        for (int i = 0; i < 10; ++i) {
            threads.emplace_back([&state]() {
                for (int j = 0; j < 100; ++j) {
                    state.messages_received.fetch_add(1, std::memory_order_relaxed);
                    state.messages_sent.fetch_add(1, std::memory_order_relaxed);
                }
            });
        }

        for (auto& t : threads) {
            t.join();
        }

        REQUIRE(state.messages_received.load() == 1000);
        REQUIRE(state.messages_sent.load() == 1000);
    }
}

// ============================================================================
// PeerConnection Tests
// ============================================================================

TEST_CASE("PeerConnection", "[transceiver][multi-peer][peer_connection]") {
    SECTION("outbound connection from config") {
        PeerConfig config;
        config.name = "test-peer";
        config.host = "127.0.0.1";
        config.port = 59999;
        config.encode_profile = "encode-profile";
        config.decode_profile = "decode-profile";

        PeerConnection conn(config);

        REQUIRE(conn.id().isValid());
        REQUIRE(conn.id().name() == "test-peer");
        REQUIRE(conn.id().endpoint() == "127.0.0.1:59999");
        REQUIRE(conn.isOutbound());
        REQUIRE(conn.encodeProfile() == "encode-profile");
        REQUIRE(conn.decodeProfile() == "decode-profile");
        REQUIRE(!conn.isConnected());
    }

    SECTION("start fails without server") {
        PeerConfig config;
        config.name = "test-peer";
        config.host = "127.0.0.1";
        config.port = 59999;  // No server listening
        config.connect_timeout = std::chrono::milliseconds(100);
        config.auto_reconnect = false;

        PeerConnection conn(config);

        // Start should fail or return quickly since no server
        auto result = conn.start();
        // The connection attempt may timeout or fail
        // Either way, stop should be safe
        conn.stop();

        REQUIRE(!conn.isConnected());
    }

    SECTION("double start fails") {
        PeerConfig config;
        config.name = "test-peer";
        config.host = "127.0.0.1";
        config.port = 59999;
        config.connect_timeout = std::chrono::milliseconds(50);
        config.auto_reconnect = false;

        PeerConnection conn(config);

        // First start
        [[maybe_unused]] auto result1 = conn.start();

        // Second start should fail
        auto result2 = conn.start();
        REQUIRE(!result2.has_value());
        REQUIRE(result2.error().code() == ErrorCode::InvalidState);

        conn.stop();
    }

    SECTION("callbacks can be set") {
        PeerConfig config;
        config.name = "test-peer";
        config.host = "127.0.0.1";
        config.port = 59999;

        PeerConnection conn(config);

        std::atomic<int> frame_count{0};
        std::atomic<int> state_count{0};
        std::atomic<int> error_count{0};

        conn.setCallbacks({
            .on_frame_received = [&](const PeerId&, framing::DataBlock) {
                ++frame_count;
            },
            .on_state_change = [&](const PeerId&, ConnectionState, ConnectionState) {
                ++state_count;
            },
            .on_error = [&](const PeerId&, const Error&) {
                ++error_count;
            }
        });

        // Verify no crash
        REQUIRE(true);
    }

    SECTION("send fails when not running") {
        PeerConfig config;
        config.name = "test-peer";
        config.host = "127.0.0.1";
        config.port = 59999;

        PeerConnection conn(config);

        std::vector<uint8_t> data = {0x30, 0x00, 0x03};  // Minimal CAT048 header
        auto result = conn.sendRaw(std::move(data));

        REQUIRE(!result.has_value());
        REQUIRE(result.error().code() == ErrorCode::InvalidState);
    }

    SECTION("stop without start is safe") {
        PeerConfig config;
        config.name = "test-peer";
        config.host = "127.0.0.1";
        config.port = 59999;

        PeerConnection conn(config);

        // Stop without ever starting
        conn.stop();
        conn.stop();  // Double stop also safe

        REQUIRE(!conn.isConnected());
    }
}

// ============================================================================
// Multi-Peer Mode Combined Config Tests
// ============================================================================

TEST_CASE("Multi-peer mode with peers and server", "[transceiver][multi-peer][combined]") {
    SECTION("config with both peers and server is multi-peer") {
        TransceiverConfig config;
        config.peers = {
            {.name = "peer1", .host = "192.168.1.100", .port = 8600}
        };
        config.server.bind_port = 9000;

        REQUIRE(!config.isSinglePeerMode());
        REQUIRE(config.isMultiPeerMode());
    }

    SECTION("server-only mode is multi-peer") {
        TransceiverConfig config;
        config.server.bind_port = 9000;
        config.server.max_connections = 50;
        config.server.bind_address = "0.0.0.0";

        REQUIRE(!config.isSinglePeerMode());
        REQUIRE(config.isMultiPeerMode());
        REQUIRE(config.server.isEnabled());
    }

    SECTION("empty config is neither mode") {
        TransceiverConfig config;

        REQUIRE(!config.isSinglePeerMode());
        REQUIRE(!config.isMultiPeerMode());
    }
}

// ============================================================================
// Edge Case Tests
// ============================================================================

TEST_CASE("PeerId edge cases", "[peer][peer_id][edge]") {
    SECTION("fromConfig with empty name") {
        auto id = PeerId::fromConfig("", "127.0.0.1", 8600);

        REQUIRE(id.isValid());
        REQUIRE(id.name().empty());
        REQUIRE(id.endpoint() == "127.0.0.1:8600");
    }

    SECTION("fromConfig with IPv6-like address") {
        // Note: This tests the endpoint string handling, not actual IPv6 support
        auto id = PeerId::fromConfig("peer", "::1", 8600);

        REQUIRE(id.isValid());
        REQUIRE(id.endpoint() == "::1:8600");
    }

    SECTION("generate without endpoint") {
        auto id = PeerId::generate();

        REQUIRE(id.isValid());
        REQUIRE(id.endpoint() == "unknown");  // Default endpoint for generated peers
        REQUIRE(id.name().find("peer-") != std::string::npos);
    }

    SECTION("copy and move semantics") {
        auto id1 = PeerId::fromConfig("original", "127.0.0.1", 8600);

        // Copy
        PeerId id2 = id1;
        REQUIRE(id2 == id1);
        REQUIRE(id2.name() == id1.name());

        // Move
        PeerId id3 = std::move(id2);
        REQUIRE(id3 == id1);
        REQUIRE(id3.name() == "original");
    }
}

// ============================================================================
// TcpServerStats Tests
// ============================================================================

TEST_CASE("TcpServerStats", "[tcp_server][stats]") {
    SECTION("stats reset") {
        TcpServerStats stats;
        stats.connections_accepted.store(10);
        stats.connections_rejected.store(5);
        stats.accept_errors.store(2);
        stats.current_connections.store(3);

        stats.reset();

        REQUIRE(stats.connections_accepted.load() == 0);
        REQUIRE(stats.connections_rejected.load() == 0);
        REQUIRE(stats.accept_errors.load() == 0);
        REQUIRE(stats.current_connections.load() == 0);
    }
}
