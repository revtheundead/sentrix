# Configuration Reference

This document provides a complete reference for all SENTRIX configuration options.

## TransceiverConfig

Main configuration for the `Transceiver` class.

```cpp
#include <sentrix/core/transceiver.hpp>

sentrix::TransceiverConfig config;
```

### Connection Settings

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `host` | `std::string` | `""` | Server hostname or IP address |
| `port` | `uint16_t` | `0` | Server port number |
| `connect_timeout` | `milliseconds` | `5000ms` | TCP connection timeout |
| `read_timeout` | `milliseconds` | `1000ms` | Socket read timeout |

```cpp
config.host = "192.168.1.100";
config.port = 8600;
config.connect_timeout = std::chrono::milliseconds(5000);
config.read_timeout = std::chrono::milliseconds(1000);
```

### Auto-Reconnection Settings

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `auto_reconnect` | `bool` | `true` | Enable automatic reconnection |
| `reconnect_initial_delay` | `milliseconds` | `1000ms` | Initial delay before first retry |
| `reconnect_max_delay` | `milliseconds` | `60000ms` | Maximum delay between retries |

```cpp
config.auto_reconnect = true;
config.reconnect_initial_delay = std::chrono::milliseconds(1000);
config.reconnect_max_delay = std::chrono::milliseconds(60000);
```

### Queue Settings

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `receive_queue_capacity` | `size_t` | `32768` | Max messages in receive queue |
| `transmit_queue_capacity` | `size_t` | `8192` | Max messages in transmit queue |
| `drop_policy` | `DropPolicy` | `DropOldest` | Policy when queue is full |

```cpp
config.receive_queue_capacity = 32768;
config.transmit_queue_capacity = 8192;
config.drop_policy = sentrix::queue::DropPolicy::DropOldest;
```

#### DropPolicy Options

| Value | Behavior |
|-------|----------|
| `DropOldest` | Remove oldest message to make room for new one |
| `DropNewest` | Reject new message, keep existing messages |
| `Block` | Block until space is available in the queue |

### Category Filtering

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `enabled_categories` | `vector<Category>` | `{}` (all) | Categories to process |

```cpp
// Process all categories (default)
config.enabled_categories = {};

// Process only specific categories
config.enabled_categories = {sentrix::cat(48), sentrix::cat(21)};
```

**Runtime changes:** After the transceiver starts, use `enableCategory()` and `disableCategory()` to modify filtering. If you started with an empty `enabled_categories` (all enabled), calling `disableCategory()` will switch to explicit mode where only enabled categories are processed.

### Converting to TcpClientConfig

```cpp
// TransceiverConfig can be converted to TcpClientConfig
sentrix::net::TcpClientConfig tcpConfig = config.toTcpConfig();
```

### Mode Detection

```cpp
// Check which mode the config uses
if (config.isSinglePeerMode()) {
    // Uses host/port fields only
}

if (config.isMultiPeerMode()) {
    // Uses peers array or server configuration
}
```

## Multi-Peer Configuration

For multi-peer mode, use `peers`, `server`, and `codec_manager` fields.

### PeerConfig

Configuration for each outbound peer connection:

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `name` | `std::string` | `""` | Unique peer name (required) |
| `host` | `std::string` | `""` | Remote hostname or IP (required) |
| `port` | `uint16_t` | `0` | Remote port (required) |
| `encode_profile` | `std::string` | `""` | Codec profile for encoding |
| `decode_profile` | `std::string` | `""` | Codec profile for decoding |
| `connect_timeout` | `milliseconds` | `5000ms` | TCP connection timeout |
| `read_timeout` | `milliseconds` | `1000ms` | Socket read timeout |
| `auto_reconnect` | `bool` | `true` | Enable automatic reconnection |
| `reconnect_initial_delay` | `milliseconds` | `1000ms` | Initial delay before first retry |
| `reconnect_max_delay` | `milliseconds` | `60000ms` | Maximum delay between retries |

```cpp
config.peers = {
    // Basic peer - uses default profiles
    {.name = "radar-1", .host = "192.168.1.100", .port = 8600},

    // Peer with custom codec profiles
    {.name = "radar-2", .host = "192.168.1.101", .port = 8600,
     .encode_profile = "site_a", .decode_profile = "site_a"},

    // Peer with custom connection settings
    {.name = "remote-server", .host = "10.0.0.1", .port = 8600,
     .connect_timeout = std::chrono::milliseconds(10000),
     .auto_reconnect = false}
};
```

### ServerConfig

Configuration for accepting incoming connections:

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `bind_address` | `std::string` | `"0.0.0.0"` | Address to bind to |
| `bind_port` | `uint16_t` | `0` | Port (0 = disabled) |
| `default_encode_profile` | `std::string` | `""` | Default profile for accepted connections |
| `default_decode_profile` | `std::string` | `""` | Default profile for accepted connections |
| `max_connections` | `size_t` | `100` | Maximum concurrent connections |

```cpp
config.server = {
    .bind_address = "0.0.0.0",
    .bind_port = 9000,
    .default_encode_profile = "rx",
    .default_decode_profile = "rx",
    .max_connections = 50
};

// Check if server is enabled
if (config.server.isEnabled()) {
    // bind_port > 0
}
```

### CodecManagerConfig

Configuration for automatic PeerCodecManager setup:

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `enabled` | `bool` | `true` | Auto-create PeerCodecManager |
| `custom_registry` | `CustomRegistry*` | `nullptr` | Use existing registry (optional) |
| `default_encode_profile` | `std::string` | `""` | Fallback encode profile |
| `default_decode_profile` | `std::string` | `""` | Fallback decode profile |

```cpp
config.codec_manager = {
    .enabled = true,
    .default_encode_profile = "tx",
    .default_decode_profile = "rx"
};
```

When `codec_manager.enabled` is `true` and the transceiver is in multi-peer mode:
- A `PeerCodecManager` is automatically created
- Each peer's `encode_profile`/`decode_profile` is bound to the manager
- Per-peer codec resolution is used during message processing

## TcpClientConfig

Low-level TCP client configuration. Usually not needed directly (use `TransceiverConfig`).

```cpp
#include <sentrix/net/tcp_client.hpp>

sentrix::net::TcpClientConfig tcpConfig;
```

### Connection Settings

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `host` | `std::string` | `""` | Server hostname or IP address |
| `port` | `uint16_t` | `0` | Server port number |
| `connect_timeout` | `milliseconds` | `5000ms` | TCP connection timeout |
| `read_timeout` | `milliseconds` | `1000ms` | Socket read timeout |

### Reconnection Settings

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `auto_reconnect` | `bool` | `true` | Enable automatic reconnection |
| `reconnect_initial_delay` | `milliseconds` | `1000ms` | Initial delay before first retry |
| `reconnect_max_delay` | `milliseconds` | `60000ms` | Maximum delay between retries |
| `reconnect_backoff_multiplier` | `double` | `2.0` | Delay multiplier after each failure |
| `reconnect_jitter` | `double` | `0.1` | Random jitter factor (±10%) |

```cpp
tcpConfig.auto_reconnect = true;
tcpConfig.reconnect_initial_delay = std::chrono::milliseconds(1000);
tcpConfig.reconnect_max_delay = std::chrono::milliseconds(60000);
tcpConfig.reconnect_backoff_multiplier = 2.0;
tcpConfig.reconnect_jitter = 0.1;
```

### Buffer Settings

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `receive_buffer_size` | `size_t` | `65536` | TCP receive buffer (bytes) |
| `send_buffer_size` | `size_t` | `65536` | TCP send buffer (bytes) |

```cpp
tcpConfig.receive_buffer_size = 65536;  // 64 KB
tcpConfig.send_buffer_size = 65536;     // 64 KB
```

### Socket Options

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `socket_options.tcp_nodelay` | `bool` | `true` | Disable Nagle's algorithm |
| `socket_options.keep_alive` | `bool` | `true` | Enable TCP keepalive |
| `socket_options.reuse_address` | `bool` | `true` | Allow address reuse |
| `socket_options.receive_buffer_size` | `size_t` | `1048576` | Socket receive buffer (1MB) |
| `socket_options.send_buffer_size` | `size_t` | `1048576` | Socket send buffer (1MB) |
| `socket_options.receive_timeout` | `milliseconds` | `0` | Receive timeout (0 = none) |
| `socket_options.send_timeout` | `milliseconds` | `0` | Send timeout (0 = none) |

```cpp
tcpConfig.socket_options.tcp_nodelay = true;    // Low latency
tcpConfig.socket_options.keep_alive = true;     // Detect dead connections
tcpConfig.socket_options.reuse_address = true;  // Useful for quick restarts
```

## SocketOptions

Socket-level options for fine-tuning network behavior.

```cpp
struct SocketOptions {
    bool tcp_nodelay = true;           // Disable Nagle's algorithm (TCP_NODELAY)
    bool reuse_address = true;         // Allow address reuse (SO_REUSEADDR)
    bool keep_alive = true;            // Enable TCP keepalive (SO_KEEPALIVE)
    size_t receive_buffer_size = 1048576;  // 1MB (0 = system default)
    size_t send_buffer_size = 1048576;     // 1MB (0 = system default)
    std::chrono::milliseconds receive_timeout{0};  // 0 = no timeout
    std::chrono::milliseconds send_timeout{0};     // 0 = no timeout
};
```

### TCP_NODELAY

- **Default:** `true`
- **Effect:** Disables Nagle's algorithm
- **When to enable:** Low-latency requirements, small frequent messages
- **When to disable:** Bandwidth-constrained networks, large messages

### keep_alive (SO_KEEPALIVE)

- **Default:** `true`
- **Effect:** OS sends periodic keepalive probes
- **When to disable:** Short-lived connections where keepalive overhead is unnecessary
- **Note:** Keepalive timing is controlled by OS settings

### reuse_address (SO_REUSEADDR)

- **Default:** `true`
- **Effect:** Allows binding to address in TIME_WAIT state
- **When to disable:** When you need strict address exclusivity

## Default Values

The `sentrix::defaults` namespace contains library-wide constants:

```cpp
#include <sentrix/core/config.hpp>

namespace sentrix::defaults {
    // Network
    constexpr uint16_t kDefaultPort = 8600;
    constexpr auto kConnectTimeout = std::chrono::milliseconds{5000};
    constexpr auto kReadTimeout = std::chrono::milliseconds{1000};
    constexpr auto kWriteTimeout = std::chrono::milliseconds{1000};

    // Reconnection
    constexpr auto kReconnectInitialDelay = std::chrono::milliseconds{1000};
    constexpr auto kReconnectMaxDelay = std::chrono::milliseconds{60000};
    constexpr double kReconnectBackoffMultiplier = 2.0;
    constexpr double kReconnectJitter = 0.1;

    // Queues
    constexpr size_t kReceiveQueueCapacity = 4096;
    constexpr size_t kTransmitQueueCapacity = 1024;

    // Buffers
    constexpr size_t kReceiveBufferSize = 8192;
    constexpr size_t kSendBufferSize = 8192;
}
```

**Note:** `TransceiverConfig` uses larger default values optimized for high-throughput scenarios (e.g., `receive_queue_capacity = 32768`). See the configuration tables above for actual struct defaults.

## Environment-Specific Tuning

### Low-Latency Settings

Optimized for minimum message latency:

```cpp
sentrix::TransceiverConfig config;
config.host = "server";
config.port = 8600;

// Short timeouts
config.connect_timeout = std::chrono::milliseconds(2000);
config.read_timeout = std::chrono::milliseconds(100);

// Quick reconnection
config.reconnect_initial_delay = std::chrono::milliseconds(100);
config.reconnect_max_delay = std::chrono::milliseconds(5000);

// Small queues (don't buffer)
config.receive_queue_capacity = 1024;
config.drop_policy = sentrix::queue::DropPolicy::DropOldest;
```

Socket options for low latency:

```cpp
auto tcpConfig = config.toTcpConfig();
tcpConfig.socket_options.tcp_nodelay = true;  // Essential!
tcpConfig.receive_buffer_size = 16384;        // Smaller buffers
tcpConfig.send_buffer_size = 16384;
```

### High-Throughput Settings

Optimized for maximum messages per second:

```cpp
sentrix::TransceiverConfig config;
config.host = "server";
config.port = 8600;

// Standard timeouts
config.connect_timeout = std::chrono::milliseconds(5000);
config.read_timeout = std::chrono::milliseconds(1000);

// Large queues to absorb bursts
config.receive_queue_capacity = 131072;  // 128K messages
config.transmit_queue_capacity = 32768;
config.drop_policy = sentrix::queue::DropPolicy::DropOldest;

// For high throughput, use multi-peer mode
// Each peer gets its own worker thread automatically
```

Socket options for throughput:

```cpp
auto tcpConfig = config.toTcpConfig();
tcpConfig.socket_options.tcp_nodelay = false;  // Allow batching
tcpConfig.receive_buffer_size = 262144;        // 256 KB
tcpConfig.send_buffer_size = 262144;
```

### Resource-Constrained Settings

Optimized for minimal memory usage:

```cpp
sentrix::TransceiverConfig config;
config.host = "server";
config.port = 8600;

// Standard timeouts
config.connect_timeout = std::chrono::milliseconds(5000);
config.read_timeout = std::chrono::milliseconds(1000);

// Small queues
config.receive_queue_capacity = 1024;
config.transmit_queue_capacity = 256;
config.drop_policy = sentrix::queue::DropPolicy::DropNewest;

// Filter to only needed categories
config.enabled_categories = {sentrix::cat(48)};  // Only CAT048
```

Socket options for memory efficiency:

```cpp
auto tcpConfig = config.toTcpConfig();
tcpConfig.receive_buffer_size = 8192;   // 8 KB
tcpConfig.send_buffer_size = 8192;
```

### Unreliable Network Settings

Optimized for connections that may drop frequently:

```cpp
sentrix::TransceiverConfig config;
config.host = "remote-server";
config.port = 8600;

// Longer timeouts for slow/unreliable networks
config.connect_timeout = std::chrono::milliseconds(30000);
config.read_timeout = std::chrono::milliseconds(10000);

// Aggressive reconnection
config.auto_reconnect = true;
config.reconnect_initial_delay = std::chrono::milliseconds(500);
config.reconnect_max_delay = std::chrono::milliseconds(30000);

// Buffer during disconnection
config.receive_queue_capacity = 65536;
```

Socket options:

```cpp
auto tcpConfig = config.toTcpConfig();
tcpConfig.socket_options.keep_alive = true;  // Detect dead connections
tcpConfig.reconnect_backoff_multiplier = 1.5;  // Slower backoff
tcpConfig.reconnect_jitter = 0.2;              // More jitter
```

## Configuration Validation

Validate configuration before use:

```cpp
bool validateConfig(const sentrix::TransceiverConfig& config) {
    // Must be either single-peer or multi-peer mode
    if (!config.isSinglePeerMode() && !config.isMultiPeerMode()) {
        std::cerr << "No connection configured (set host/port or peers/server)\n";
        return false;
    }

    // Single-peer mode validation
    if (config.isSinglePeerMode()) {
        if (config.host.empty()) {
            std::cerr << "Host cannot be empty\n";
            return false;
        }
        if (config.port == 0) {
            std::cerr << "Port cannot be zero\n";
            return false;
        }
    }

    // Multi-peer mode validation
    if (config.isMultiPeerMode()) {
        for (const auto& peer : config.peers) {
            if (peer.name.empty() || peer.host.empty() || peer.port == 0) {
                std::cerr << "Each peer must have name, host, and port\n";
                return false;
            }
        }
    }

    if (config.receive_queue_capacity == 0) {
        std::cerr << "Receive queue capacity cannot be zero\n";
        return false;
    }

    return true;
}
```

## See Also

- [Getting Started](getting-started.md) - Initial setup and examples
- [Performance](performance.md) - Tuning for throughput and latency
- [Networking](networking.md) - Connection configuration details
