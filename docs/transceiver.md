# Transceiver Guide

The `Transceiver` class is the main entry point for ASTERIX communication. It manages TCP connections, frame encoding/decoding, message queuing, and provides both push and pull interfaces for message handling.

## Overview

The Transceiver combines several responsibilities:

- **Network management** - TCP connections with auto-reconnection (outbound) and server mode (inbound)
- **Multi-peer support** - Connect to multiple peers and accept incoming connections
- **Frame processing** - Assembly and parsing of ASTERIX frames
- **Message decoding/encoding** - Using registered codecs with per-peer codec profiles
- **Message queuing** - Thread-safe queues for async processing
- **Statistics collection** - Counters for monitoring and debugging

## Operating Modes

The Transceiver supports two operating modes:

| Mode | Description | When to Use |
|------|-------------|-------------|
| **Single-peer** | Legacy mode with one outbound connection | Simple point-to-point scenarios |
| **Multi-peer** | Multiple outbound connections and/or server for inbound | Multi-sensor networks, hub architectures |

The mode is automatically detected based on configuration:
- **Single-peer**: Uses `host` and `port` fields only
- **Multi-peer**: Uses `peers` array or `server` configuration (or both)

## Single-Peer Configuration

For simple single-peer scenarios (backwards compatible):

```cpp
sentrix::TransceiverConfig config;

// Connection settings
config.host = "192.168.1.100";
config.port = 8600;
config.connect_timeout = std::chrono::milliseconds(5000);
config.read_timeout = std::chrono::milliseconds(1000);

// Auto-reconnection
config.auto_reconnect = true;
config.reconnect_initial_delay = std::chrono::milliseconds(1000);
config.reconnect_max_delay = std::chrono::milliseconds(60000);

// Queue settings
config.receive_queue_capacity = 32768;
config.transmit_queue_capacity = 8192;
config.drop_policy = sentrix::queue::DropPolicy::DropOldest;

// Category filtering (empty = all categories)
config.enabled_categories = {sentrix::cat(48), sentrix::cat(21)};
```

## Multi-Peer Configuration

For connecting to multiple peers and/or accepting incoming connections:

```cpp
sentrix::TransceiverConfig config;

// Define outbound peer connections
config.peers = {
    {.name = "radar-1", .host = "192.168.1.100", .port = 8600},
    {.name = "radar-2", .host = "192.168.1.101", .port = 8600,
     .encode_profile = "custom", .decode_profile = "custom"}
};

// Optional: Enable server mode for accepting incoming connections
config.server = {
    .bind_address = "0.0.0.0",
    .bind_port = 9000,
    .max_connections = 50
};

// Automatic codec manager setup (enabled by default)
config.codec_manager = {
    .enabled = true,
    .default_encode_profile = "tx",
    .default_decode_profile = "rx"
};

// Common settings (apply to all connections)
config.connect_timeout = std::chrono::milliseconds(5000);
config.auto_reconnect = true;
```

### PeerConfig Structure

Each peer in the `peers` array has:

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `name` | `std::string` | `""` | Unique name for this peer (required) |
| `host` | `std::string` | `""` | Remote hostname or IP (required) |
| `port` | `uint16_t` | `0` | Remote port (required) |
| `encode_profile` | `std::string` | `""` | Codec profile for sending |
| `decode_profile` | `std::string` | `""` | Codec profile for receiving |
| `connect_timeout` | `milliseconds` | `5000ms` | TCP connection timeout |
| `read_timeout` | `milliseconds` | `1000ms` | Socket read timeout |
| `auto_reconnect` | `bool` | `true` | Enable automatic reconnection |
| `reconnect_initial_delay` | `milliseconds` | `1000ms` | Initial delay before first retry |
| `reconnect_max_delay` | `milliseconds` | `60000ms` | Maximum delay between retries |

### ServerConfig Structure

Server configuration for accepting incoming connections:

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `bind_address` | `std::string` | `"0.0.0.0"` | Address to bind to |
| `bind_port` | `uint16_t` | `0` | Port to listen on (0 = disabled) |
| `default_encode_profile` | `std::string` | `""` | Default profile for accepted connections |
| `default_decode_profile` | `std::string` | `""` | Default profile for accepted connections |
| `max_connections` | `size_t` | `100` | Maximum concurrent connections |

See [Configuration Reference](configuration.md) for all options.

## Lifecycle

### Construction

```cpp
// Create with configuration
sentrix::Transceiver transceiver(config);

// Or with custom registry
auto& registry = sentrix::codec::CategoryRegistry::instance();
sentrix::Transceiver transceiver(config, registry);
```

### Starting

```cpp
transceiver.start();
// Now connecting to host, processing begins when connected
```

The transceiver connects asynchronously. Use a handler or poll connection state to know when connected.

### Stopping

```cpp
transceiver.stop();
// Gracefully closes connection, flushes queues
```

After `stop()`, you can call `start()` again to reconnect.

### Destruction

The destructor calls `stop()` automatically if not already stopped.

## Receiving Messages

SENTRIX supports three receiving patterns: push mode, pull mode, and hybrid.

### Choosing a Pattern

| Pattern | Best For | Trade-offs |
|---------|----------|------------|
| **Push** | Event-driven apps, real-time processing | Handler runs on internal thread; must be fast |
| **Pull** | Batch processing, existing event loops | Adds latency; you control timing |
| **Hybrid** | Mixed workloads (some real-time, some batch) | More complex setup |

**Quick decision guide:**
- Need immediate processing with minimal latency? → **Push mode**
- Already have an event loop or want explicit control? → **Pull mode**
- Different categories need different handling? → **Hybrid mode**

### Push Mode (Callback Handler)

Implement `IMessageHandler` and register it before starting:

```cpp
class MyHandler : public sentrix::IMessageHandler {
public:
    void onMessage(const sentrix::codec::Message& msg) override {
        // Process message - called from internal thread
        processMessage(msg);
    }

    void onConnectionStateChange(sentrix::net::ConnectionState oldState,
                                  sentrix::net::ConnectionState newState) override {
        if (newState == sentrix::net::ConnectionState::Connected) {
            std::cout << "Connected!\n";
        } else if (newState == sentrix::net::ConnectionState::Disconnected) {
            std::cout << "Disconnected.\n";
        }
    }

    void onError(const sentrix::Error& error) override {
        std::cerr << "Error: " << error.message() << "\n";
    }
};

// Register handler
auto handler = std::make_shared<MyHandler>();
transceiver.setHandler(handler);

transceiver.start();
```

**Important:** `onMessage` is called from an internal thread. Keep processing fast and non-blocking.

### Pull Mode (Queue-Based)

Poll for messages from your own thread:

```cpp
transceiver.start();

while (running) {
    // Non-blocking check
    if (auto msg = transceiver.tryReceive()) {
        process(*msg);
    }

    // Or with timeout (blocking)
    if (auto msg = transceiver.receive(std::chrono::milliseconds(100))) {
        process(*msg);
    }

    // Or batch receive for efficiency
    auto messages = transceiver.receiveBatch(100, std::chrono::milliseconds(50));
    for (auto& msg : messages) {
        process(msg);
    }
}
```

### Category-Specific Handlers

Route different categories to different handlers:

```cpp
// Handler for CAT048 only
transceiver.setCategoryHandler(sentrix::cat(48),
    [](const sentrix::codec::Message& msg) {
        // Process radar target reports
    });

// Handler for CAT021 only
transceiver.setCategoryHandler(sentrix::cat(21),
    [](const sentrix::codec::Message& msg) {
        // Process ADS-B reports
    });

// Messages without specific handlers go to the global handler (if set)
// or to the receive queue
```

### Category-Specific Pull

Pull messages from specific categories:

```cpp
// Receive only CAT048 messages
if (auto msg = transceiver.receiveFromCategory(
        sentrix::cat(48), std::chrono::milliseconds(100))) {
    processRadar(*msg);
}

// Batch receive from multiple categories
std::unordered_set<sentrix::Category> cats = {sentrix::cat(48), sentrix::cat(21)};
auto messages = transceiver.receiveBatchFromCategories(
    cats, 100, std::chrono::milliseconds(50));
```

### Hybrid Mode

Combine push for some categories, pull for others:

```cpp
// Push mode for CAT021 (time-critical ADS-B)
transceiver.setCategoryHandler(sentrix::cat(21),
    [](const sentrix::codec::Message& msg) {
        handleAdsb(msg);  // Immediate processing
    });

// Pull mode for CAT048 (can be batched)
std::unordered_set<sentrix::Category> radarCats = {sentrix::cat(48)};
while (running) {
    auto radarMsgs = transceiver.receiveBatchFromCategories(
        radarCats, 100, std::chrono::milliseconds(50));
    processRadarBatch(radarMsgs);
}
```

## Multi-Peer Message Handling

In multi-peer mode, you can receive messages with peer context and filter by peer.

### Peer-Aware Handler (Push Mode)

Implement `IPeerAwareMessageHandler` to receive peer context with each message:

```cpp
class MyPeerHandler : public sentrix::IPeerAwareMessageHandler {
public:
    void onMessage(const sentrix::PeerInfo& peer,
                   const sentrix::codec::Message& msg) override {
        std::cout << "Message from peer '" << peer.id.name()
                  << "' (" << peer.endpoint << "): CAT"
                  << static_cast<int>(sentrix::value(msg.category())) << "\n";
    }

    void onPeerStateChange(const sentrix::PeerInfo& peer,
                           sentrix::net::ConnectionState old_state,
                           sentrix::net::ConnectionState new_state) override {
        if (new_state == sentrix::net::ConnectionState::Connected) {
            std::cout << "Peer '" << peer.id.name() << "' connected\n";
        } else if (new_state == sentrix::net::ConnectionState::Disconnected) {
            std::cout << "Peer '" << peer.id.name() << "' disconnected\n";
        }
    }

    void onPeerError(const sentrix::PeerInfo& peer, const sentrix::Error& error) override {
        std::cerr << "Error from peer '" << peer.id.name() << "': "
                  << error.message() << "\n";
    }
};

auto handler = std::make_shared<MyPeerHandler>();
transceiver.setPeerAwareHandler(handler);
```

### Receive from Specific Peer (Pull Mode)

Filter messages by peer in pull mode:

```cpp
// Get list of connected peers
auto peers = transceiver.connectedPeers();

// Receive from a specific peer
for (const auto& peer : peers) {
    if (auto msg = transceiver.receiveFromPeer(peer.id, std::chrono::milliseconds(10))) {
        process(*msg);
    }
}

// Receive from specific peer and category
if (auto msg = transceiver.receiveFromPeerCategory(
        peer_id, sentrix::cat(48), std::chrono::milliseconds(100))) {
    processRadarFromPeer(*msg);
}

// Batch receive from peer
auto messages = transceiver.receiveBatchFromPeer(
    peer_id, 100, std::chrono::milliseconds(50));
```

### Per-Peer Category Handlers

Set handlers that filter by both peer and category:

```cpp
// Handler for CAT048 from a specific peer
transceiver.setPeerCategoryHandler(radar1_id, sentrix::cat(48),
    [](const sentrix::PeerInfo& peer, sentrix::codec::Message msg) {
        processRadar1(msg);
    });

// Handler for CAT048 from all peers
transceiver.setPeerCategoryHandler(sentrix::cat(48),
    [](const sentrix::PeerInfo& peer, sentrix::codec::Message msg) {
        std::cout << "CAT048 from " << peer.id.name() << "\n";
    });
```

### Querying Peer Information

```cpp
// Get all connected peers
std::vector<sentrix::PeerInfo> peers = transceiver.connectedPeers();

for (const auto& peer : peers) {
    std::cout << "Peer: " << peer.id.name()
              << " (" << peer.endpoint << ")"
              << " State: " << static_cast<int>(peer.connection_state) << "\n";
}

// Get info for a specific peer
if (auto info = transceiver.getPeerInfo(peer_id)) {
    std::cout << "Peer " << info->id.name() << " is connected\n";
}

// Check mode
if (transceiver.isMultiPeerMode()) {
    std::cout << "Running in multi-peer mode\n";
}
```

## Sending Messages

### Basic Sending

```cpp
// Build a message
auto buildResult = sentrix::MessageBuilder(sentrix::cat(48))
    .setDataSource(0x01, 0x02)
    .setTimestampNow()
    .setField(sentrix::di(10), "SAC", uint8_t{1})
    .setField(sentrix::di(10), "SIC", uint8_t{2})
    .build();

if (!buildResult) {
    std::cerr << "Build failed: " << buildResult.error().message() << "\n";
    return;
}

// Send (async, queued)
if (auto result = transceiver.send(std::move(*buildResult)); !result) {
    std::cerr << "Send failed: " << result.error().message() << "\n";
}
```

### Error Handling for Sends

```cpp
auto result = transceiver.send(std::move(msg));
if (!result) {
    auto& error = result.error();

    if (error.code() == sentrix::ErrorCode::QueueFull) {
        // Transmit queue is full - slow down or drop
    } else if (error.isConnectionError()) {
        // Not connected - message not queued
    } else if (error.code() == sentrix::ErrorCode::EncodingFailed) {
        // Message couldn't be encoded - check codec registration
    }
}
```

### Backpressure

The transmit queue has limited capacity. When full:

- With `DropPolicy::DropOldest`: Oldest message is dropped, new one queued
- With `DropPolicy::DropNewest`: New message is dropped (send returns error)

Monitor `stats().messages_dropped` to detect backpressure.

### Multi-Peer Sending

In multi-peer mode, you can send to specific peers or broadcast to all:

```cpp
// Send to a specific peer
if (auto result = transceiver.sendTo(radar1_id, std::move(msg)); !result) {
    std::cerr << "Send to radar-1 failed: " << result.error().message() << "\n";
}

// Broadcast to all connected peers
if (auto result = transceiver.broadcast(std::move(msg)); !result) {
    std::cerr << "Broadcast failed: " << result.error().message() << "\n";
}

// In single-peer mode, send() works as before
// In multi-peer mode, send() broadcasts to all peers
```

### Dynamic Peer Management

Add or remove peers at runtime:

```cpp
// Add a new peer
sentrix::PeerConfig new_peer{
    .name = "radar-3",
    .host = "192.168.1.102",
    .port = 8600,
    .encode_profile = "default",
    .decode_profile = "default"
};

auto result = transceiver.addPeer(new_peer);
if (result) {
    sentrix::PeerId new_id = *result;
    std::cout << "Added peer with ID: " << new_id.name() << "\n";
}

// Remove a peer
if (auto result = transceiver.removePeer(peer_id); !result) {
    std::cerr << "Failed to remove peer: " << result.error().message() << "\n";
}
```

## Category Management

### Runtime Filtering

Enable or disable categories at runtime:

```cpp
// Only process CAT048 and CAT021
transceiver.enableCategory(sentrix::cat(48));
transceiver.enableCategory(sentrix::cat(21));

// Disable all others
transceiver.disableCategory(sentrix::cat(7));
transceiver.disableCategory(sentrix::cat(253));

// Check if category is enabled
bool isEnabled = transceiver.isCategoryEnabled(sentrix::cat(48));
```

### Initial Filtering

Configure in `TransceiverConfig`:

```cpp
config.enabled_categories = {sentrix::cat(48), sentrix::cat(21)};
// Empty vector means all categories enabled
```

## Statistics and Monitoring

### Accessing Statistics

```cpp
auto stats = transceiver.stats();

std::cout << "Messages received: " << stats.messages_received << "\n";
std::cout << "Messages sent: " << stats.messages_sent << "\n";
std::cout << "Messages dropped: " << stats.messages_dropped << "\n";
std::cout << "Decode errors: " << stats.decode_errors << "\n";
std::cout << "Encode errors: " << stats.encode_errors << "\n";
std::cout << "Connection errors: " << stats.connection_errors << "\n";
```

### Per-Category Statistics

```cpp
auto stats = transceiver.stats();
for (const auto& [cat, count] : stats.getCategoryCounts()) {
    std::cout << "CAT" << static_cast<int>(sentrix::value(cat))
              << ": " << count << " messages\n";
}
```

### Timing Information

```cpp
auto stats = transceiver.stats();
auto uptime = std::chrono::steady_clock::now() - stats.start_time;
auto lastMsgTime = stats.getLastMessageTime();
auto since_last = std::chrono::steady_clock::now() - lastMsgTime;

std::cout << "Uptime: " << std::chrono::duration_cast<std::chrono::seconds>(uptime).count()
          << " seconds\n";
```

### Resetting Statistics

```cpp
transceiver.resetStats();
```

### Queue Status

```cpp
auto rxStats = transceiver.receiveQueueStats();
std::cout << "RX queue depth: " << rxStats.current_size << "\n";
std::cout << "RX queue capacity: " << transceiver.config().receive_queue_capacity << "\n";
```

## Custom Codec Resolution

Override codec lookup for specific use cases:

```cpp
// Use custom codec for CAT048
auto customCat48 = createMyCustomCat48Codec();

transceiver.setCodecResolver([&](sentrix::Category cat) -> sentrix::codec::ICategoryCodec* {
    if (cat == sentrix::cat(48)) {
        return customCat48.get();
    }
    // Fall back to registry for other categories
    return sentrix::codec::CategoryRegistry::instance().getCodec(cat);
});

// Clear to restore default behavior
transceiver.clearCodecResolver();
```

## Best Practices

### Handler Thread Safety

- `onMessage` is called from an internal thread
- Use thread-safe data structures if sharing data with other threads
- Consider queuing work items rather than processing inline

```cpp
void onMessage(const sentrix::codec::Message& msg) override {
    // Thread-safe: queue for processing elsewhere
    workQueue_.push(msg);
}
```

### Avoid Blocking in Callbacks

- Keep `onMessage` fast (< 1ms ideally)
- Don't do I/O, database calls, or heavy computation
- Use async patterns for slow operations

```cpp
// Bad: Blocking I/O in callback
void onMessage(const sentrix::codec::Message& msg) override {
    database.save(msg);  // Blocks internal thread!
}

// Good: Queue for async processing
void onMessage(const sentrix::codec::Message& msg) override {
    asyncProcessor_.enqueue(msg);  // Fast, non-blocking
}
```

### Graceful Shutdown

```cpp
std::atomic<bool> running{true};

void signalHandler(int) {
    running = false;
}

int main() {
    std::signal(SIGINT, signalHandler);

    sentrix::Transceiver transceiver(config);
    transceiver.start();

    while (running) {
        // Process messages...
    }

    transceiver.stop();  // Graceful shutdown
    // All queued messages processed, connection closed cleanly
}
```

### Monitor Queue Depths

```cpp
// Periodic monitoring
void checkHealth(sentrix::Transceiver& t) {
    auto rxStats = t.receiveQueueStats();

    if (rxStats.current_size > t.config().receive_queue_capacity * 0.8) {
        LOG_WARN("RX queue 80% full - processing may be too slow");
    }

    auto stats = t.stats();
    if (stats.messages_dropped > 0) {
        LOG_ERROR("Messages dropped! Consider increasing queue capacity");
    }
}
```

## Common Pitfalls

### Forgetting to Call start()

```cpp
sentrix::Transceiver transceiver(config);
// transceiver.start();  // Forgot this!

auto msg = transceiver.receive(std::chrono::seconds(5));
// msg is always empty - transceiver never started!
```

### Blocking in onMessage Callback

```cpp
// Problem: Slow processing blocks all message handling
void onMessage(const sentrix::codec::Message& msg) override {
    std::this_thread::sleep_for(std::chrono::seconds(1));  // Never do this!
}
```

### Not Handling Connection State Changes

```cpp
// Problem: Assuming always connected
void onMessage(const sentrix::codec::Message& msg) override {
    process(msg);
}
// When disconnected, no messages arrive but no error either

// Solution: Monitor connection state
void onConnectionStateChange(ConnectionState old, ConnectionState new) override {
    if (new == ConnectionState::Disconnected) {
        alertOperator("Lost connection to ASTERIX source!");
    }
}
```

### Ignoring Send Errors

```cpp
// Problem: Fire and forget
transceiver.send(std::move(msg));  // Errors ignored!

// Solution: Check result
if (auto result = transceiver.send(std::move(msg)); !result) {
    handleSendError(result.error());
}
```

## See Also

- [Configuration](configuration.md) - Complete configuration reference including multi-peer options
- [Messages](messages.md) - Building and accessing message content
- [Codecs](codecs.md) - Customizing encoding and decoding
- [Networking](networking.md) - TcpClient and TcpServer details
- [Performance](performance.md) - Tuning for high throughput
