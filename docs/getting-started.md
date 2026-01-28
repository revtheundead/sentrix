# Getting Started

This guide walks you through building SENTRIX, integrating it into your project, and creating your first ASTERIX application.

## Building the Library

### Prerequisites

- C++23 compatible compiler (GCC 13+, Clang 17+, MSVC 2022 17.7+)
- CMake 3.16 or later

### Build Commands

```bash
# Clone the repository
git clone https://github.com/your-org/sentrix.git
cd sentrix

# Create build directory
mkdir build && cd build

# Configure (Release build)
cmake -DCMAKE_BUILD_TYPE=Release ..

# Build
cmake --build . --config Release

# Install (optional)
cmake --install . --prefix /usr/local
```

### Build Options

| Option | Default | Description |
|--------|---------|-------------|
| `SENTRIX_BUILD_EXAMPLES` | ON | Build example applications |
| `SENTRIX_BUILD_TESTS` | ON | Build unit tests |
| `SENTRIX_BUILD_SHARED` | OFF | Build as shared library |

```bash
cmake -DSENTRIX_BUILD_EXAMPLES=ON -DSENTRIX_BUILD_TESTS=OFF ..
```

## Linking to Your Project

### CMake Integration

Add SENTRIX as a subdirectory or use `find_package`:

```cmake
# Option 1: Subdirectory
add_subdirectory(external/sentrix)
target_link_libraries(your_app PRIVATE sentrix::sentrix)

# Option 2: Installed package
find_package(sentrix REQUIRED)
target_link_libraries(your_app PRIVATE sentrix::sentrix)
```

### Required C++ Standard

```cmake
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
```

## Initializing the Library

Before using SENTRIX, call `sentrix::initialize()` once at startup. This:

- Registers built-in codecs (CAT007, CAT021, CAT048, CAT253)
- Initializes the socket subsystem (required on Windows)
- Adds a default console sink (stderr with colors) to the logger

```cpp
#include <sentrix/sentrix.hpp>

int main() {
    // Must be called before any other SENTRIX function
    sentrix::initialize();

    // Your application code...
    return 0;
}
```

## Minimal Receiver Example

This example connects to an ASTERIX data source and prints received messages:

```cpp
#include <sentrix/sentrix.hpp>
#include <iostream>
#include <csignal>

// Global flag for graceful shutdown
std::atomic<bool> running{true};

void signalHandler(int) {
    running = false;
}

int main(int argc, char* argv[]) {
    // Initialize the library (adds default console sink to stderr)
    sentrix::initialize();

    // Optionally adjust log level (default is Info)
    sentrix::logging::log().setLevel(sentrix::logging::Level::Info);

    // Configure the transceiver
    sentrix::TransceiverConfig config;
    config.host = "192.168.1.100";  // ASTERIX data source IP
    config.port = 8600;             // ASTERIX data source port
    config.auto_reconnect = true;

    // Create and start the transceiver
    sentrix::Transceiver transceiver(config);
    transceiver.start();

    // Set up signal handler for graceful shutdown
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);

    std::cout << "Receiving ASTERIX messages. Press Ctrl+C to stop.\n";

    // Main receive loop (pull mode)
    while (running) {
        if (auto msg = transceiver.receive(std::chrono::milliseconds(100))) {
            auto cat = sentrix::value(msg->category());
            auto dsid = msg->dataSourceId();

            std::cout << "CAT" << static_cast<int>(cat)
                      << " from SAC=" << static_cast<int>(dsid.sac)
                      << " SIC=" << static_cast<int>(dsid.sic) << "\n";
        }
    }

    // Graceful shutdown
    transceiver.stop();
    std::cout << "Stopped. Received " << transceiver.stats().messages_received
              << " messages.\n";

    return 0;
}
```

## Minimal Sender Example

This example builds and sends a CAT048 message:

```cpp
#include <sentrix/sentrix.hpp>
#include <iostream>

int main() {
    sentrix::initialize();

    // Configure transceiver for sending
    sentrix::TransceiverConfig config;
    config.host = "192.168.1.100";
    config.port = 8600;

    sentrix::Transceiver transceiver(config);
    transceiver.start();

    // Build a CAT048 Monoradar Target Report
    auto buildResult = sentrix::MessageBuilder(sentrix::cat(48))
        .setDataSource(0x01, 0x02)          // SAC=1, SIC=2
        .setTimestampNow()
        // Data Source Identifier (I010)
        .setField(sentrix::di(10), "SAC", uint8_t{1})
        .setField(sentrix::di(10), "SIC", uint8_t{2})
        // Time of Day (I140)
        .setField(sentrix::di(140), "ToD", sentrix::TimeOfDay::fromTimestamp(
            std::chrono::system_clock::now()).value)
        // Track Number (I161)
        .setField(sentrix::di(161), "TrackNumber", uint16_t{1234})
        // Mode-3/A Code (I070)
        .setField(sentrix::di(70), "V", false)      // Valid
        .setField(sentrix::di(70), "G", false)      // Not garbled
        .setField(sentrix::di(70), "L", false)      // Not last
        .setField(sentrix::di(70), "Mode3A", uint16_t{0o7700})
        .build();

    if (!buildResult) {
        std::cerr << "Build failed: " << buildResult.error().message() << "\n";
        return 1;
    }

    // Send the message
    if (auto result = transceiver.send(std::move(*buildResult)); !result) {
        std::cerr << "Send failed: " << result.error().message() << "\n";
        return 1;
    }

    std::cout << "Message sent successfully.\n";

    transceiver.stop();
    return 0;
}
```

## Push Mode Example

Instead of polling, you can use a callback handler:

```cpp
#include <sentrix/sentrix.hpp>
#include <iostream>

class MyHandler : public sentrix::IMessageHandler {
public:
    void onMessage(const sentrix::codec::Message& msg) override {
        // Called for each received message
        std::cout << "Received CAT" << static_cast<int>(sentrix::value(msg.category()))
                  << "\n";
    }

    void onConnectionStateChange(sentrix::net::ConnectionState oldState,
                                  sentrix::net::ConnectionState newState) override {
        std::cout << "Connection: " << static_cast<int>(oldState)
                  << " -> " << static_cast<int>(newState) << "\n";
    }

    void onError(const sentrix::Error& error) override {
        std::cerr << "Error: " << error.message() << "\n";
    }
};

int main() {
    sentrix::initialize();

    sentrix::TransceiverConfig config;
    config.host = "192.168.1.100";
    config.port = 8600;

    sentrix::Transceiver transceiver(config);

    // Set up push-mode handler
    auto handler = std::make_shared<MyHandler>();
    transceiver.setHandler(handler);

    transceiver.start();

    // Wait for user input to stop
    std::cout << "Press Enter to stop...\n";
    std::cin.get();

    transceiver.stop();
    return 0;
}
```

## Multi-Peer Example

Connect to multiple ASTERIX data sources and accept incoming connections:

```cpp
#include <sentrix/sentrix.hpp>
#include <iostream>

class MultiPeerHandler : public sentrix::IPeerAwareMessageHandler {
public:
    void onMessage(const sentrix::PeerInfo& peer,
                   const sentrix::codec::Message& msg) override {
        std::cout << "From " << peer.id.name() << ": CAT"
                  << static_cast<int>(sentrix::value(msg.category())) << "\n";
    }

    void onPeerStateChange(const sentrix::PeerInfo& peer,
                           sentrix::net::ConnectionState old_state,
                           sentrix::net::ConnectionState new_state) override {
        std::cout << "Peer " << peer.id.name() << " state changed\n";
    }

    void onPeerError(const sentrix::PeerInfo& peer,
                     const sentrix::Error& error) override {
        std::cerr << "Peer " << peer.id.name() << " error: "
                  << error.message() << "\n";
    }
};

int main() {
    sentrix::initialize();

    // Configure multiple peers
    sentrix::TransceiverConfig config;
    config.peers = {
        {.name = "radar-1", .host = "192.168.1.100", .port = 8600},
        {.name = "radar-2", .host = "192.168.1.101", .port = 8600}
    };

    // Enable server mode for incoming connections
    config.server.bind_port = 9000;
    config.server.max_connections = 50;

    sentrix::Transceiver transceiver(config);

    // Set peer-aware handler
    auto handler = std::make_shared<MultiPeerHandler>();
    transceiver.setPeerAwareHandler(handler);

    transceiver.start();

    // Wait for messages...
    std::cout << "Press Enter to stop...\n";
    std::cin.get();

    transceiver.stop();
    return 0;
}
```

## Running the Examples

After building with `SENTRIX_BUILD_EXAMPLES=ON`:

```bash
# Run the simple receiver
./examples/simple_receiver --host 192.168.1.100 --port 8600

# Run with specific categories only
./examples/simple_receiver --host 192.168.1.100 --port 8600 --categories 48,21

# Run in push mode
./examples/simple_receiver --host 192.168.1.100 --port 8600 --mode push
```

## Testing Without a Data Source

If you don't have access to a real ASTERIX data source, use the included simulator:

```bash
# Start the simulator (acts as both server and client)
./sim/sentrix_simulator --rate 100

# Or run just the server to test your own client
./sim/sentrix_simulator --server-only --port 8600
```

See [Simulator](simulator.md) for full documentation.

## Next Steps

Now that you have a working application, explore these topics:

- [Transceiver](transceiver.md) - Complete guide to message handling
- [Messages](messages.md) - Working with Message and MessageBuilder
- [Codecs](codecs.md) - Defining custom codecs for your ASTERIX specification
- [Error Handling](error-handling.md) - Robust error handling patterns
