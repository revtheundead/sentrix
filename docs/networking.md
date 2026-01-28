# Networking Guide

SENTRIX provides TCP networking for ASTERIX communication through `TcpClient` (outbound connections) and `TcpServer` (inbound connections). This guide covers connection management, configuration, and best practices.

## Overview

| Component | Purpose | Used By |
|-----------|---------|---------|
| `TcpClient` | Outbound connections to remote peers | Single-peer mode, multi-peer outbound |
| `TcpServer` | Accept incoming connections | Multi-peer server mode |
| `PeerConnection` | Wraps both client and accepted sockets | Multi-peer mode internally |

Most users interact with networking through `Transceiver`, which manages these components internally.

## TcpClient Overview

The `TcpClient` handles:

- TCP connection establishment and maintenance
- Automatic reconnection with exponential backoff
- Frame assembly from TCP byte stream
- Asynchronous send/receive operations
- Connection state monitoring

Direct `TcpClient` use is for advanced scenarios.

## Connection Lifecycle

### Connection States

```cpp
enum class ConnectionState {
    Disconnected,   // Not connected, not trying
    Connecting,     // Connection in progress
    Connected,      // Successfully connected
    Reconnecting,   // Attempting reconnection
    Closing,        // Graceful close in progress
    Closed          // Permanently closed (won't reconnect)
};
```

### State Transitions

```
┌─────────────┐     start()     ┌────────────┐
│ Disconnected│ ───────────────>│ Connecting │
└─────────────┘                 └────────────┘
       ^                              │
       │                    success   │   failure
       │                    ┌─────────┴──────────┐
       │                    v                    v
       │              ┌───────────┐      ┌──────────────┐
       │              │ Connected │      │ Reconnecting │
       │              └───────────┘      └──────────────┘
       │                    │                    │
       │          disconnect│                    │ max retries
       │                    v                    │
       │              ┌─────────┐                │
       └──────────────│ Closing │<───────────────┘
                      └─────────┘
                           │
                           v
                      ┌────────┐
                      │ Closed │
                      └────────┘
```

### Connection State Callbacks

Monitor connection state through callbacks:

```cpp
// Using Transceiver (via IMessageHandler)
class MyHandler : public sentrix::IMessageHandler {
    void onConnectionStateChange(sentrix::net::ConnectionState oldState,
                                  sentrix::net::ConnectionState newState) override {
        std::cout << "Connection: " << stateToString(oldState)
                  << " -> " << stateToString(newState) << "\n";

        if (newState == sentrix::net::ConnectionState::Connected) {
            onConnected();
        } else if (newState == sentrix::net::ConnectionState::Disconnected) {
            onDisconnected();
        }
    }
};

// Using TcpClient directly
sentrix::net::TcpClientCallbacks callbacks;
callbacks.on_state_change = [](sentrix::net::ConnectionState old, sentrix::net::ConnectionState newState) {
    // Handle state change
};
client.setCallbacks(callbacks);
```

### Handling Disconnections

```cpp
void onConnectionStateChange(ConnectionState old, ConnectionState newState) override {
    switch (newState) {
        case ConnectionState::Disconnected:
            // Temporarily lost connection - auto-reconnect will try
            logWarning("Connection lost, reconnecting...");
            break;

        case ConnectionState::Reconnecting:
            // Reconnection attempt in progress
            break;

        case ConnectionState::Connected:
            // (Re)connected successfully
            logInfo("Connected!");
            break;

        case ConnectionState::Closed:
            // Permanently closed - won't reconnect
            logError("Connection closed permanently");
            break;
    }
}
```

## Auto-Reconnection

### How It Works

When connection is lost:

1. State changes to `Disconnected` then `Reconnecting`
2. Wait for `reconnect_initial_delay`
3. Attempt connection
4. If failed, multiply delay by `reconnect_backoff_multiplier`
5. Add jitter (±`reconnect_jitter` %)
6. Repeat until connected or max delay reached
7. Continue retrying at max delay interval

### Configuration

```cpp
sentrix::TransceiverConfig config;
config.host = "192.168.1.100";
config.port = 8600;

// Enable auto-reconnection (default: true)
config.auto_reconnect = true;

// Initial delay before first reconnection attempt
config.reconnect_initial_delay = std::chrono::milliseconds(1000);  // 1 second

// Maximum delay between attempts
config.reconnect_max_delay = std::chrono::milliseconds(60000);  // 1 minute
```

### TcpClientConfig Additional Options

```cpp
sentrix::net::TcpClientConfig tcpConfig;

// Backoff multiplier (default: 2.0)
// Each failed attempt: delay = delay * multiplier
tcpConfig.reconnect_backoff_multiplier = 2.0;

// Jitter (default: 0.1 = ±10%)
// Adds randomness to prevent thundering herd
tcpConfig.reconnect_jitter = 0.1;
```

### Disabling Auto-Reconnect

```cpp
config.auto_reconnect = false;

// With auto-reconnect disabled:
// - Connection failure calls onError
// - State goes to Closed
// - Must manually call start() to reconnect
```

### Reconnection Timeline Example

With default settings (initial=1s, max=60s, multiplier=2.0, jitter=10%):

| Attempt | Base Delay | With Jitter (±10%) |
|---------|------------|-------------------|
| 1 | 1s | 0.9s - 1.1s |
| 2 | 2s | 1.8s - 2.2s |
| 3 | 4s | 3.6s - 4.4s |
| 4 | 8s | 7.2s - 8.8s |
| 5 | 16s | 14.4s - 17.6s |
| 6 | 32s | 28.8s - 35.2s |
| 7+ | 60s | 54s - 66s |

## Configuration Options

### Timeouts

```cpp
sentrix::TransceiverConfig config;

// Connection timeout - how long to wait for TCP connect
config.connect_timeout = std::chrono::milliseconds(5000);  // 5 seconds

// Read timeout - how long to wait for data on connected socket
config.read_timeout = std::chrono::milliseconds(1000);  // 1 second
```

### Buffer Sizes

```cpp
sentrix::net::TcpClientConfig tcpConfig;

// TCP receive buffer size
tcpConfig.receive_buffer_size = 65536;  // 64 KB (default)

// TCP send buffer size
tcpConfig.send_buffer_size = 65536;  // 64 KB (default)
```

### Socket Options

```cpp
sentrix::net::TcpClientConfig tcpConfig;

// TCP_NODELAY - disable Nagle's algorithm for lower latency
tcpConfig.socket_options.tcp_nodelay = true;  // default: true

// SO_KEEPALIVE - enable TCP keepalive
tcpConfig.socket_options.keep_alive = true;  // default: true

// SO_REUSEADDR - allow address reuse
tcpConfig.socket_options.reuse_address = true;  // default: true
```

## Frame Assembly

### TCP Stream to ASTERIX Frames

TCP provides a byte stream, not message boundaries. The `TcpClient` assembles ASTERIX frames:

1. Read category byte (1 byte)
2. Read length (2 bytes, big-endian)
3. Read remaining data (length - 3 bytes)
4. Emit complete frame

### Handling Malformed Data

When invalid data is detected:

```cpp
void onError(const sentrix::Error& error) override {
    if (error.code() == sentrix::ErrorCode::InvalidFrameLength) {
        // Frame length out of valid range (3-65535)
        // Connection may be corrupted
    }
    else if (error.code() == sentrix::ErrorCode::FrameTooShort) {
        // Incomplete frame received
    }
}
```

### Category Zero Handling

By default, the frame assembler rejects frames with category 0 because it is commonly used as a sentinel or uninitialized value. However, the ASTERIX standard does not explicitly reserve category 0.

If your application needs to accept category 0 frames, enable it via the frame assembler:

```cpp
// Direct TcpClient usage
auto& assembler = client.frameAssembler();
assembler.setAllowCategoryZero(true);

// Check current setting
if (assembler.allowsCategoryZero()) {
    // Category 0 frames will be accepted
}
```

**Note:** When using `Transceiver`, you can configure this through the underlying `TcpClient` after construction but before calling `start()`.

### Error Recovery

On malformed data, SENTRIX:

1. Reports error via callback
2. Attempts to resynchronize by scanning for valid frame header
3. May close and reconnect if synchronization fails

## Direct TcpClient Usage

For advanced scenarios, use `TcpClient` directly:

```cpp
#include <sentrix/net/tcp_client.hpp>

sentrix::net::TcpClientConfig config;
config.host = "192.168.1.100";
config.port = 8600;

sentrix::net::TcpClient client(config);

// Set callbacks
sentrix::net::TcpClientCallbacks callbacks;
callbacks.on_frame_received = [](sentrix::framing::DataBlock frame) {
    // Process complete ASTERIX frame
};
callbacks.on_error = [](const sentrix::Error& error) {
    // Handle errors
};
callbacks.on_state_change = [](ConnectionState old, ConnectionState newState) {
    // Track connection state
};
client.setCallbacks(callbacks);

// Start connection
client.start();

// Send data
sentrix::framing::DataBlock frame = /* ... */;
client.send(frame);

// Or send raw bytes
std::vector<uint8_t> data = /* ... */;
client.sendRaw(data);

// Pull-based receive (alternative to callback)
if (auto frame = client.tryReceive()) {
    process(*frame);
}

// Stop
client.stop();
```

### TcpClient Statistics

```cpp
auto stats = client.stats();

std::cout << "Bytes received: " << stats.bytes_received << "\n";
std::cout << "Bytes sent: " << stats.bytes_sent << "\n";
std::cout << "Frames received: " << stats.frames_received << "\n";
std::cout << "Frames sent: " << stats.frames_sent << "\n";
std::cout << "Connection attempts: " << stats.connection_attempts << "\n";
std::cout << "Connection failures: " << stats.connection_failures << "\n";
std::cout << "Disconnections: " << stats.disconnections << "\n";
std::cout << "Callback errors: " << stats.callback_errors << "\n";
```

## TcpServer (Accepting Connections)

The `TcpServer` accepts incoming TCP connections from remote peers. It's used internally by `Transceiver` in multi-peer mode when `server.bind_port` is configured.

### TcpServerConfig

```cpp
sentrix::net::TcpServerConfig config;

// Bind address and port
config.bind_address = "0.0.0.0";  // Listen on all interfaces
config.bind_port = 9000;

// Connection limits
config.backlog = 128;            // Listen queue size
config.max_connections = 100;    // Maximum concurrent connections

// Socket options (same as TcpClient)
config.socket_options.tcp_nodelay = true;
config.socket_options.keep_alive = true;
```

### TcpServer Callbacks

```cpp
sentrix::net::TcpServerCallbacks callbacks;

// Called when a new connection is accepted
callbacks.on_connection_accepted = [](sentrix::net::Socket socket,
                                       const sentrix::net::SocketAddress& remote_addr) {
    std::cout << "New connection from " << remote_addr.toString() << "\n";
    // Handle the connection...
};

// Called on server errors
callbacks.on_error = [](const sentrix::Error& error) {
    std::cerr << "Server error: " << error.message() << "\n";
};

server.setCallbacks(callbacks);
```

### Server Lifecycle

```cpp
sentrix::net::TcpServer server(config);
server.setCallbacks(callbacks);

// Start accepting connections
if (auto result = server.start(); !result) {
    std::cerr << "Failed to start server: " << result.error().message() << "\n";
    return;
}

// Server runs in background thread
std::cout << "Server listening on port " << config.bind_port << "\n";

// ... do work ...

// Stop accepting new connections
server.stop();
```

### TcpServer Statistics

```cpp
auto stats = server.stats();

std::cout << "Connections accepted: " << stats.connections_accepted << "\n";
std::cout << "Current connections: " << stats.current_connections << "\n";
std::cout << "Connections rejected: " << stats.connections_rejected << "\n";
std::cout << "Accept errors: " << stats.accept_errors << "\n";
```

### Connection Limiting

The server enforces `max_connections`. When the limit is reached:

- New connections are immediately closed
- `connections_rejected` counter is incremented
- No error callback is triggered (this is normal operation)

To handle connection limits gracefully:

```cpp
auto stats = server.stats();
if (stats.current_connections >= config.max_connections * 0.9) {
    LOG_WARN("Server near connection limit: {}/{}",
             stats.current_connections, config.max_connections);
}
```

## Best Practices

### Appropriate Timeout Values

```cpp
// Low-latency local network
config.connect_timeout = std::chrono::milliseconds(2000);
config.read_timeout = std::chrono::milliseconds(500);

// Wide-area network / Internet
config.connect_timeout = std::chrono::milliseconds(10000);
config.read_timeout = std::chrono::milliseconds(5000);

// Unreliable network
config.connect_timeout = std::chrono::milliseconds(30000);
config.read_timeout = std::chrono::milliseconds(10000);
```

### Buffer Sizing for Throughput

```cpp
// High-throughput scenario
tcpConfig.receive_buffer_size = 262144;  // 256 KB
tcpConfig.send_buffer_size = 262144;     // 256 KB

// Memory-constrained scenario
tcpConfig.receive_buffer_size = 16384;   // 16 KB
tcpConfig.send_buffer_size = 16384;      // 16 KB
```

### Monitor Connection Health

```cpp
class ConnectionMonitor {
    sentrix::Transceiver& transceiver_;
    std::chrono::steady_clock::time_point lastMessageTime_;

public:
    void onMessage(const sentrix::codec::Message& msg) {
        lastMessageTime_ = std::chrono::steady_clock::now();
    }

    void checkHealth() {
        auto now = std::chrono::steady_clock::now();
        auto sinceLastMessage = now - lastMessageTime_;

        if (sinceLastMessage > std::chrono::seconds(30)) {
            LOG_WARN("No messages for 30 seconds - connection may be stale");
        }

        // Check connection state
        if (!transceiver_.isConnected()) {
            LOG_WARN("Not connected");
        }

        // Check for errors
        auto stats = transceiver_.stats();
        if (stats.connection_errors > 0) {
            LOG_WARN("Connection errors: {}", stats.connection_errors);
        }
    }
};
```

### Graceful Shutdown

```cpp
void shutdown(sentrix::Transceiver& transceiver) {
    // Stop accepting new data
    transceiver.stop();

    // Wait for queued messages to be processed
    while (transceiver.receiveQueueStats().current_size > 0) {
        if (auto msg = transceiver.tryReceive()) {
            processMessage(*msg);
        }
    }

    // Connection is now cleanly closed
}
```

## Common Pitfalls

### Too Short Timeouts

```cpp
// Problem: Timeout too short for network conditions
config.connect_timeout = std::chrono::milliseconds(100);  // 100ms is very short!

// Symptoms:
// - Frequent connection failures
// - Works locally but fails over WAN
// - Intermittent "Connection timeout" errors

// Solution: Use realistic timeouts
config.connect_timeout = std::chrono::milliseconds(5000);  // 5 seconds
```

### Not Handling Disconnection

```cpp
// Problem: Assuming connection is always available
void processLoop() {
    while (running) {
        auto msg = transceiver.receive(std::chrono::seconds(1));
        process(*msg);  // Crash if msg is empty due to disconnect!
    }
}

// Solution: Handle empty results and connection state
void processLoop() {
    while (running) {
        if (auto msg = transceiver.receive(std::chrono::seconds(1))) {
            process(*msg);
        } else if (!transceiver.isConnected()) {
            LOG_WARN("Waiting for reconnection...");
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
}
```

### Ignoring Connection State Changes

```cpp
// Problem: Not monitoring connection state
class BadHandler : public IMessageHandler {
    void onMessage(const Message& msg) override {
        process(msg);
    }
    // No onConnectionStateChange - silently loses connection awareness!
};

// Solution: Always implement state change handler
class GoodHandler : public IMessageHandler {
    void onMessage(const Message& msg) override {
        process(msg);
    }

    void onConnectionStateChange(ConnectionState old, ConnectionState newState) override {
        if (newState == ConnectionState::Disconnected) {
            alertOperator("Lost connection to ASTERIX source");
        } else if (newState == ConnectionState::Connected && old != ConnectionState::Connecting) {
            alertOperator("Reconnected to ASTERIX source");
        }
    }
};
```

### Blocking in Callbacks

```cpp
// Problem: Slow operation in callback blocks network I/O
void onFrameReceived(DataBlock frame) {
    database.save(frame);  // Slow I/O blocks receive thread!
}

// Solution: Queue work for async processing
void onFrameReceived(DataBlock frame) {
    workQueue.push(std::move(frame));  // Fast, non-blocking
}
```

## See Also

- [Transceiver](transceiver.md) - High-level API for sending and receiving messages
- [Configuration](configuration.md) - All TCP and socket configuration options
- [Error Handling](error-handling.md) - Handling connection errors
