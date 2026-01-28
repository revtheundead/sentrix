# SENTRIX Documentation

**SENTRIX** is a modern C++23 library for working with the ASTERIX (All-purpose STructured Eurocontrol SuRveillance Information eXchange) protocol. It provides a complete solution for encoding, decoding, sending, and receiving ASTERIX messages over TCP connections.

## Key Features

- **Modern C++23** - Uses `std::expected`, concepts, ranges, and strong types
- **Type-safe API** - Strong types prevent category/field confusion at compile time
- **Multi-peer support** - Connect to multiple peers and accept incoming connections
- **Per-peer codec profiles** - Different encoding/decoding per connection
- **Flexible receiving** - Push-mode callbacks or pull-mode queues (or both)
- **High performance** - Thread-safe queues, lock-free statistics, per-peer parallelism (100K+ msg/sec)
- **Extensible codecs** - Built-in support for CAT007, CAT021, CAT048, CAT253; easy to add more
- **Robust networking** - Auto-reconnection, connection limiting, graceful shutdown
- **Comprehensive error handling** - `Result<T>` pattern, no exceptions in normal flow
- **Rich logging** - Configurable sinks, levels, and categories

## Quick Start

```cpp
#include <sentrix/sentrix.hpp>

int main() {
    sentrix::initialize();

    sentrix::TransceiverConfig config;
    config.host = "192.168.1.100";
    config.port = 8600;

    sentrix::Transceiver transceiver(config);
    transceiver.start();

    while (auto msg = transceiver.receive(std::chrono::seconds(1))) {
        std::cout << "Received CAT" << static_cast<int>(sentrix::value(msg->category()))
                  << " from " << msg->dataSourceId().toString() << "\n";
    }

    transceiver.stop();
}
```

### Multi-Peer Mode

```cpp
sentrix::TransceiverConfig config;

// Connect to multiple peers
config.peers = {
    {.name = "radar-1", .host = "192.168.1.100", .port = 8600},
    {.name = "radar-2", .host = "192.168.1.101", .port = 8600}
};

// Accept incoming connections
config.server.bind_port = 9000;

sentrix::Transceiver transceiver(config);
transceiver.setPeerAwareHandler(myHandler);  // Receives peer context with messages
transceiver.start();
```

## Documentation

| Document | Description |
|----------|-------------|
| [Getting Started](getting-started.md) | Installation, building, first application |
| [Architecture](architecture.md) | Library design, data flow, key abstractions |
| [Transceiver](transceiver.md) | Main class for sending/receiving messages |
| [Messages](messages.md) | Message structure and MessageBuilder |
| [Codecs](codecs.md) | Codec system, built-in codecs, customization |
| [XML Specification Format](spec-format-xml.md) | Writing ASTERIX specs in XML |
| [JSON Specification Format](spec-format-json.md) | Writing ASTERIX specs in JSON |
| [Networking](networking.md) | TCP client, connections, reconnection |
| [Error Handling](error-handling.md) | Errors, Result<T>, debugging, troubleshooting |
| [Performance](performance.md) | Optimization, queue tuning, benchmarking |
| [Simulator](simulator.md) | Stress testing and benchmarking tool |
| [Configuration](configuration.md) | Complete configuration reference |
| [Logging](logging.md) | Logging system configuration |

## Requirements

- **C++23 compiler** - GCC 13+, Clang 17+, MSVC 2022 17.7+
- **CMake 3.16+**
- **Supported platforms** - Linux, Windows, macOS

## Building

```bash
mkdir build && cd build
cmake ..
cmake --build .
```

## License

SENTRIX is released under the MIT License. See [LICENSE](../LICENSE) for details.

---

*For questions, issues, or contributions, please visit the project repository.*
