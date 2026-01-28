# Error Handling and Debugging

SENTRIX uses the `Result<T>` pattern (based on `std::expected`) for error handling. This guide covers error types, handling patterns, and debugging techniques.

## Error Types

### Error Class

The `Error` class encapsulates error information:

```cpp
sentrix::Error error = /* ... */;

// Basic information
sentrix::ErrorCode code = error.code();
std::string_view message = error.message();
std::source_location loc = error.location();
sentrix::Timestamp ts = error.timestamp();

// Derived properties
sentrix::ErrorSeverity severity = error.severity();
bool recoverable = error.isRecoverable();

// Formatting
std::string detailed = error.format();       // Full details with location
std::string brief = error.formatShort();     // Concise format
```

### ErrorCode Ranges

Error codes are organized into ranges:

| Range | Category | Examples |
|-------|----------|----------|
| 100-199 | Connection | ConnectionRefused, ConnectionTimeout, ConnectionReset |
| 200-299 | Protocol | InvalidFrameLength, MalformedFspec, UnknownDataItem |
| 300-399 | Data | InvalidFieldValue, BufferUnderrun, ValueOutOfRange |
| 400-499 | Internal | QueueFull, CodecNotRegistered, InvalidState |
| 500-599 | Configuration | InvalidConfiguration, MissingConfiguration |
| 600-699 | File/IO | FileNotFound, IoError, ParseError |

### Common Error Scenarios

| Error | When It Occurs | Typical Cause |
|-------|----------------|---------------|
| `ConnectionRefused` | `start()` or reconnect | Server not running, wrong port, firewall |
| `ConnectionTimeout` | `start()` or reconnect | Network unreachable, server overloaded |
| `InvalidFrameLength` | Receiving data | Corrupted stream, non-ASTERIX data |
| `MalformedFspec` | Decoding record | Truncated data, spec mismatch |
| `CodecNotRegistered` | Decoding/encoding | Forgot `initialize()`, unknown category |
| `QueueFull` | `send()` or receiving | Processing too slow, queue too small |
| `EncodingFailed` | `send()` | Missing required fields, invalid values |
| `ParseError` | Loading spec file | Malformed JSON/XML, schema violation |

### ErrorSeverity Levels

```cpp
enum class ErrorSeverity {
    Debug,      // Diagnostic information
    Info,       // Informational
    Warning,    // Potential issue, operation continues
    Error,      // Operation failed
    Critical,   // System-level failure
    Fatal       // Unrecoverable, should terminate
};
```

### Error Classification

```cpp
sentrix::Error error = /* ... */;

// Classify the error
if (error.isConnectionError()) {
    // Network-related: ConnectionRefused, Timeout, Reset, etc.
    handleConnectionIssue(error);
}
else if (error.isProtocolError()) {
    // ASTERIX format issues: InvalidFrameLength, MalformedFspec, etc.
    handleProtocolIssue(error);
}
else if (error.isDataError()) {
    // Data content issues: InvalidFieldValue, BufferUnderrun, etc.
    handleDataIssue(error);
}

// Check if operation can be retried
if (error.isRecoverable()) {
    // Safe to retry (e.g., timeout, temporary network issue)
    retryOperation();
} else {
    // Permanent failure (e.g., invalid data, missing codec)
    logAndSkip(error);
}
```

## Result<T> Pattern

### Basic Usage

```cpp
sentrix::Result<sentrix::codec::Message> result = codec.decode(data);

if (result) {
    // Success - access the value
    processMessage(*result);
} else {
    // Error - access the error
    handleError(result.error());
}
```

### Value Access

```cpp
sentrix::Result<int> result = /* ... */;

// Check and access
if (result.has_value()) {
    int value = result.value();
    // or
    int value = *result;
}

// Access with default
int value = result.value_or(0);

// Direct access (throws if error)
int value = result.value();  // throws std::bad_expected_access if error
```

### Error Access

```cpp
sentrix::Result<int> result = /* ... */;

if (!result) {
    sentrix::Error& error = result.error();
    std::cerr << error.message() << "\n";
}
```

### SENTRIX_TRY Macro

Propagate errors up the call stack:

```cpp
sentrix::Result<Message> processData(std::span<const uint8_t> data) {
    // SENTRIX_TRY extracts value or returns early with error
    auto frame = SENTRIX_TRY(parseFrame(data));
    auto record = SENTRIX_TRY(extractRecord(frame));
    auto message = SENTRIX_TRY(decodeRecord(record));

    return message;  // Return success
}
```

> **MSVC Note**: The `SENTRIX_TRY` macro uses GCC statement expressions which are
> not available on MSVC. For MSVC compatibility, use `SENTRIX_TRY_ASSIGN` instead:
>
> ```cpp
> SENTRIX_TRY_ASSIGN(Frame, frame, parseFrame(data));
> SENTRIX_TRY_ASSIGN(Record, record, extractRecord(frame));
> SENTRIX_TRY_ASSIGN(Message, message, decodeRecord(record));
> ```

Equivalent to:

```cpp
sentrix::Result<Message> processData(std::span<const uint8_t> data) {
    auto frameResult = parseFrame(data);
    if (!frameResult) return std::unexpected(frameResult.error());
    auto frame = *frameResult;

    auto recordResult = extractRecord(frame);
    if (!recordResult) return std::unexpected(recordResult.error());
    auto record = *recordResult;

    auto messageResult = decodeRecord(record);
    if (!messageResult) return std::unexpected(messageResult.error());
    auto message = *messageResult;

    return message;
}
```

### SENTRIX_ENSURE Macro

Check conditions and return error if false:

```cpp
sentrix::Result<void> validateConfig(const Config& config) {
    SENTRIX_ENSURE(!config.host.empty(),
                   sentrix::ErrorCode::InvalidConfiguration,
                   "Host cannot be empty");

    SENTRIX_ENSURE(config.port > 0,
                   sentrix::ErrorCode::InvalidConfiguration,
                   "Port must be positive");

    return {};  // Success
}
```

### VoidResult for Operations Without Return Value

```cpp
sentrix::VoidResult doSomething() {
    if (failed) {
        return std::unexpected(SENTRIX_ERROR(ErrorCode::InternalError, "Operation failed"));
    }
    return {};  // Success (void)
}

// Usage
if (auto result = doSomething(); !result) {
    handleError(result.error());
}
```

## Error Context

Chain errors with context for better diagnostics:

```cpp
sentrix::ErrorContext ctx;
ctx.add("Processing CAT048 message");
ctx.add("Decoding item I070");

if (auto result = decodeField(data); !result) {
    // Wrap the original error with context
    return std::unexpected(ctx.wrap(result.error()));
}
```

## Handler Error Callbacks

### IMessageHandler::onError

```cpp
class MyHandler : public sentrix::IMessageHandler {
public:
    void onError(const sentrix::Error& error) override {
        // Called for:
        // - Connection errors
        // - Decode errors (when transceiver encounters bad data)
        // - Internal errors

        if (error.isConnectionError()) {
            logger_.warn("Connection issue: {}", error.message());
        } else if (error.isProtocolError()) {
            logger_.error("Protocol error: {}", error.format());
        } else {
            logger_.error("Error: {}", error.format());
        }
    }
};
```

### When Errors Are Reported

| Error Type | When Reported |
|------------|---------------|
| Connection errors | On connect failure, disconnect, network issues |
| Decode errors | When frame or record cannot be decoded |
| Queue errors | When queue is full and message dropped |
| Encode errors | When send() fails to encode message |

## Debugging Techniques

### Enable Verbose Logging

```cpp
#include <sentrix/logging/logger.hpp>

// Set global log level
sentrix::logging::log().setLevel(sentrix::logging::Level::Trace);

// Add console sink with colors
auto sink = std::make_shared<sentrix::logging::ConsoleSink>(
    false,  // use stdout
    true    // enable colors
);
sentrix::logging::log().addSink(sink);
```

### Log Categories

Filter logs by category:

```cpp
// Create category-specific loggers
sentrix::logging::CategoryLogger netLog("net");
sentrix::logging::CategoryLogger codecLog("codec");
sentrix::logging::CategoryLogger framingLog("framing");

// These are used internally by SENTRIX
// Categories: "net", "codec", "framing", "transceiver", "queue"
```

### Hex Dumps for Binary Data

```cpp
// Dump binary data for debugging
std::vector<uint8_t> frameData = /* ... */;
sentrix::logging::log().hexDump(
    sentrix::logging::Level::Debug,
    "Received frame",
    frameData,
    64  // max bytes to dump
);
```

Output:

```
[DEBUG] Received frame:
  00000000: 30 00 1A 01 02 FF E2 28 00 00 02 00 00 80 00 00  0......(........
  00000010: 00 00 00 00 00 00 00 00 00 00                    ..........
```

### Error Message Context

Include relevant context in error messages:

```cpp
sentrix::Error error = SENTRIX_ERROR(
    sentrix::ErrorCode::DecodingFailed,
    std::format("Failed to decode CAT{} item I{:03d}: {}",
                catNum, itemNum, reason));
```

## Troubleshooting Guide

### "Connection refused"

**Causes:**
- Server not running on target host/port
- Firewall blocking connection
- Wrong host or port

**Fixes:**
```cpp
// Verify connectivity
// 1. Check host/port are correct
std::cout << "Connecting to " << config.host << ":" << config.port << "\n";

// 2. Test with telnet/nc first
// $ telnet 192.168.1.100 8600

// 3. Check firewall rules
// 4. Verify server is accepting connections
```

### "Invalid frame length"

**Causes:**
- Corrupted TCP stream
- Non-ASTERIX data on connection
- Partial frame received

**Fixes:**
```cpp
// Enable frame-level logging
sentrix::logging::log().setLevel(sentrix::logging::Level::Trace);

// Check raw data
// Look for ASTERIX frame structure: CAT (1 byte) + LEN (2 bytes) + data

// Verify data source is sending valid ASTERIX
// Frame length must be 3 <= len <= 65535
```

### "Codec not registered"

**Causes:**
- Forgot to call `sentrix::initialize()`
- Custom category without registered codec
- Typo in category number

**Fixes:**
```cpp
// Ensure initialization
sentrix::initialize();  // Must be called first!

// Check codec registration
auto& registry = sentrix::codec::CategoryRegistry::instance();
if (!registry.hasCodec(sentrix::cat(48))) {
    std::cerr << "CAT048 codec not registered!\n";
}

// Register custom codec if needed
registry.registerCodec(std::make_unique<MyCustomCodec>());
```

### "Queue full"

**Causes:**
- Processing too slow
- Burst of messages
- Queue capacity too small

**Fixes:**
```cpp
// 1. Increase queue capacity
config.receive_queue_capacity = 65536;  // Default is 32768

// 2. Use batch receiving for efficiency
auto messages = transceiver.receiveBatch(100, std::chrono::milliseconds(50));

// 3. Process faster (avoid blocking I/O in handler)

// 4. Use multi-peer mode for per-peer parallelism
// Each peer gets its own worker thread

// 5. Monitor queue depth
auto rxStats = transceiver.receiveQueueStats();
auto rxCapacity = config.receive_queue_capacity;
if (rxStats.current_size > rxCapacity * 0.8) {
    std::cerr << "Warning: receive queue 80% full\n";
}
```

### "Decode failed"

**Causes:**
- Malformed ASTERIX data
- Codec version mismatch
- Missing optional item definition

**Fixes:**
```cpp
// Enable verbose decode logging
sentrix::logging::log().setLevel(sentrix::logging::Level::Trace);

// Hex dump the problematic frame
void onError(const sentrix::Error& error) override {
    if (error.code() == sentrix::ErrorCode::DecodingFailed) {
        LOG_ERROR("Decode failed: {}", error.format());
        // Raw frame data may be available in error context
    }
}

// Check codec version matches data source
auto codec = registry.getCodec(sentrix::cat(48));
std::cout << "Using CAT048 edition: " << codec->edition().toString() << "\n";
```

### "Connection timeout"

**Causes:**
- Network latency too high
- Server overloaded
- Timeout too short

**Fixes:**
```cpp
// Increase timeout
config.connect_timeout = std::chrono::milliseconds(10000);  // 10 seconds
config.read_timeout = std::chrono::milliseconds(5000);      // 5 seconds

// Check network latency
// $ ping 192.168.1.100

// Verify server is responding
```

### "Send failed: Not connected"

**Causes:**
- Transceiver not started
- Connection lost
- Sending before connection established

**Fixes:**
```cpp
// 1. Ensure transceiver is started
transceiver.start();

// 2. Wait for connection before sending
// Option A: Use connection state callback
void onConnectionStateChange(ConnectionState, ConnectionState newState) override {
    if (newState == ConnectionState::Connected) {
        readyToSend = true;
    }
}

// Option B: Check state before send
if (transceiver.isConnected()) {
    transceiver.send(std::move(msg));
}
```

## Best Practices

### Always Check Result<T>

```cpp
// Bad: Ignoring result
transceiver.send(std::move(msg));

// Good: Check result
if (auto result = transceiver.send(std::move(msg)); !result) {
    LOG_ERROR("Send failed: {}", result.error().message());
}
```

### Log Errors with Context

```cpp
void processMessage(const sentrix::codec::Message& msg) {
    if (auto result = validate(msg); !result) {
        LOG_ERROR("Validation failed for CAT{} from {}: {}",
                  sentrix::value(msg.category()),
                  msg.dataSourceId().toString(),
                  result.error().message());
    }
}
```

### Implement onError Handler

```cpp
class MyHandler : public sentrix::IMessageHandler {
    void onError(const sentrix::Error& error) override {
        // Don't ignore errors!
        metrics_.incrementErrorCount(error.code());

        if (error.severity() >= sentrix::ErrorSeverity::Error) {
            alerting_.sendAlert(error.format());
        }
    }
};
```

### Use Error Classification for Handling

```cpp
void handleError(const sentrix::Error& error) {
    if (error.isConnectionError()) {
        // Wait for auto-reconnect
        LOG_WARN("Connection issue: {}", error.message());
    }
    else if (error.isProtocolError()) {
        // Log and continue - one bad frame shouldn't stop processing
        LOG_ERROR("Protocol error (skipping): {}", error.message());
    }
    else if (!error.isRecoverable()) {
        // Fatal error - may need intervention
        LOG_FATAL("Unrecoverable error: {}", error.format());
        throw sentrix::SentrixException(error);
    }
}
```

## See Also

- [Logging](logging.md) - Setting up logging for debugging
- [Networking](networking.md) - Connection error details
- [Codecs](codecs.md) - Decode/encode error handling
