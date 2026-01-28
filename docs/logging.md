# Logging System

SENTRIX includes a flexible logging system for debugging, monitoring, and troubleshooting. This guide covers configuration, sinks, and best practices.

## Logger Overview

The logging system consists of:

- **Logger** - Singleton that manages log output
- **Level** - Log severity levels
- **ILogSink** - Interface for log destinations
- **ConsoleSink** - Output to console with optional colors
- **FileSink** - Output to file
- **CategoryLogger** - Category-scoped logging

## Log Levels

```cpp
enum class Level {
    Trace,   // Very detailed debugging (high volume)
    Debug,   // Debugging information
    Info,    // Informational messages
    Warn,    // Potential issues
    Error,   // Errors that don't stop operation
    Fatal,   // Critical errors
    Off      // Disable logging
};
```

### Level Recommendations

| Level | Use For | Example |
|-------|---------|---------|
| Trace | Detailed tracing | "Parsing byte 42 of frame" |
| Debug | Development debugging | "Decoded CAT048 with 5 items" |
| Info | Operational info | "Connected to server" |
| Warn | Potential issues | "Queue 80% full" |
| Error | Errors (recoverable) | "Failed to decode frame" |
| Fatal | Critical failures | "Out of memory" |

## Basic Usage

### Setting Log Level

```cpp
#include <sentrix/logging/logger.hpp>

// Set global log level
sentrix::logging::log().setLevel(sentrix::logging::Level::Info);

// Check current level
auto level = sentrix::logging::log().level();

// Check if level is enabled
if (sentrix::logging::log().isEnabled(sentrix::logging::Level::Debug)) {
    // Debug logging is active
}
```

### Adding Sinks

`sentrix::initialize()` automatically adds a `ConsoleSink` that outputs to stderr with colors enabled. You can add additional sinks or clear existing ones and configure your own:

```cpp
// Add another console sink (to stdout, with colors)
auto consoleSink = std::make_shared<sentrix::logging::ConsoleSink>(
    false,  // false = stdout, true = stderr
    true    // enable colors
);
sentrix::logging::log().addSink(consoleSink);

// Or clear existing sinks and add your own
sentrix::logging::log().clearSinks();
sentrix::logging::log().addSink(consoleSink);

// File sink
auto fileSink = std::make_shared<sentrix::logging::FileSink>(
    "sentrix.log",
    false  // false = overwrite, true = append
);
sentrix::logging::log().addSink(fileSink);
```

### Logging Messages

```cpp
using namespace sentrix::logging;

// Simple string messages
log().trace("Very detailed message");
log().debug("Debug information");
log().info("Informational message");
log().warn("Warning message");
log().error("Error occurred");
log().fatal("Fatal error!");

// Formatted messages (using std::format)
log().infof("Connected to {}:{}", host, port);
log().warnf("Queue at {}% capacity", utilization * 100);
log().errorf("Failed to decode CAT{}: {}", catNum, error.message());
```

### Logging Macros

Convenience macros include source location:

```cpp
LOG_TRACE("Trace message");
LOG_DEBUG("Debug message");
LOG_INFO("Info message");
LOG_WARN("Warning message");
LOG_ERROR("Error message");
LOG_FATAL("Fatal message");
```

## ConsoleSink

### Configuration

```cpp
// Create with options
auto sink = std::make_shared<sentrix::logging::ConsoleSink>(
    true,   // use stderr instead of stdout
    true    // enable ANSI colors
);

// Configure after creation
sink->setColorEnabled(true);
sink->setCompactFormat(true);  // Shorter output format
```

### Color Support

Colors are automatically detected based on terminal capabilities:

```cpp
// Check if colors are supported
if (sentrix::logging::colors::supportsColor()) {
    sink->setColorEnabled(true);
}
```

Color mapping:

| Level | Color |
|-------|-------|
| Trace | Dim |
| Debug | Cyan |
| Info | Green |
| Warn | Yellow |
| Error | Red |
| Fatal | Bright Red |

### Output Format

**Standard format:**
```
[2024-01-15 10:30:45.123] [INFO] [net] Connected to server
```

**Compact format:**
```
10:30:45 I [net] Connected to server
```

## FileSink

### Configuration

```cpp
// Create file sink
auto sink = std::make_shared<sentrix::logging::FileSink>(
    "/var/log/sentrix/app.log",
    true  // append mode
);

// Check if file is open
if (!sink->isOpen()) {
    std::cerr << "Failed to open log file\n";
}

sentrix::logging::log().addSink(sink);
```

### Log Rotation

SENTRIX doesn't have built-in log rotation. Use external tools:

**Linux (logrotate):**
```
/var/log/sentrix/*.log {
    daily
    rotate 7
    compress
    missingok
    notifempty
    copytruncate
}
```

**Or implement in code:**
```cpp
class RotatingFileSink : public sentrix::logging::ILogSink {
    void checkRotation() {
        if (currentSize_ > maxSize_) {
            rotate();
        }
    }
    // ...
};
```

## CategoryLogger

Create loggers for specific subsystems:

```cpp
// Create category logger
sentrix::logging::CategoryLogger netLog("net");
sentrix::logging::CategoryLogger codecLog("codec");

// Log with category
netLog.info("Connection established");
netLog.warnf("Reconnection attempt {}", attempt);

codecLog.debug("Decoding CAT048 frame");
codecLog.errorf("Unknown data item: I{:03d}", itemNum);
```

### Built-in Categories

SENTRIX uses these categories internally:

| Category | Description |
|----------|-------------|
| `net` | Network operations |
| `codec` | Encoding/decoding |
| `framing` | Frame assembly |
| `transceiver` | Transceiver operations |
| `queue` | Queue operations |

## Custom Sinks

Implement `ILogSink` for custom log destinations:

```cpp
class MySink : public sentrix::logging::ILogSink {
public:
    void write(const sentrix::logging::LogEntry& entry) override {
        // Format and output the entry
        std::string formatted = entry.format(false);  // no colors

        // Send to your destination
        sendToMonitoring(formatted);
        sendToDatabase(entry);
    }

    void flush() override {
        // Flush any buffered output
    }

private:
    void sendToMonitoring(const std::string& msg);
    void sendToDatabase(const LogEntry& entry);
};

// Register custom sink
auto mySink = std::make_shared<MySink>();
sentrix::logging::log().addSink(mySink);
```

### LogEntry Structure

```cpp
struct LogEntry {
    Level level;
    std::chrono::system_clock::time_point timestamp;
    std::string message;
    std::string category;
    std::source_location location;

    // Formatting methods
    std::string format(bool with_color) const;
    std::string formatCompact(bool with_color) const;
};
```

## Hex Dumps

For debugging binary data:

```cpp
std::vector<uint8_t> frameData = /* ... */;

// Dump up to 64 bytes
sentrix::logging::log().hexDump(
    sentrix::logging::Level::Debug,
    "Received frame",
    frameData,
    64  // max bytes
);
```

Output:
```
[DEBUG] Received frame:
  00000000: 30 00 1A 01 02 FF E2 28 00 00 02 00 00 80 00 00  0......(........
  00000010: 00 00 00 00 00 00 00 00 00 00                    ..........
```

## Filtering

### Global Level Filter

```cpp
// Only log warnings and above
sentrix::logging::log().setLevel(sentrix::logging::Level::Warn);
```

### Category-Specific Filtering

Implement in your sink:

```cpp
class FilteredSink : public sentrix::logging::ILogSink {
    std::unordered_map<std::string, Level> categoryLevels_;
    Level defaultLevel_ = Level::Info;

public:
    void setCategoryLevel(const std::string& category, Level level) {
        categoryLevels_[category] = level;
    }

    void write(const LogEntry& entry) override {
        Level threshold = defaultLevel_;
        if (auto it = categoryLevels_.find(entry.category);
            it != categoryLevels_.end()) {
            threshold = it->second;
        }

        if (entry.level >= threshold) {
            doWrite(entry);
        }
    }
};
```

## Best Practices

### Production vs Development Settings

```cpp
void configureLogging(bool isProduction) {
    auto& logger = sentrix::logging::log();
    logger.clearSinks();

    if (isProduction) {
        // Production: file only, info level
        logger.setLevel(sentrix::logging::Level::Info);
        auto fileSink = std::make_shared<sentrix::logging::FileSink>(
            "/var/log/sentrix/app.log", true);
        logger.addSink(fileSink);
    } else {
        // Development: console with colors, debug level
        logger.setLevel(sentrix::logging::Level::Debug);
        auto consoleSink = std::make_shared<sentrix::logging::ConsoleSink>(
            false, true);
        logger.addSink(consoleSink);
    }
}
```

### Structured Logging

Include machine-parseable information:

```cpp
// Good: Structured, parseable
log().infof("msg_received cat={} sac={} sic={} track={}",
            catNum, sac, sic, trackNum);

// Less good: Free-form text
log().info("Received a CAT48 message from SAC 1 SIC 2 with track 1234");
```

### Performance Considerations

```cpp
// Expensive operations - guard with level check
if (log().isEnabled(Level::Debug)) {
    std::string expensive = computeExpensiveDebugInfo();
    log().debug(expensive);
}

// Or use lazy formatting
log().debugf("Items: {}", formatItems(items));  // formatItems only called if Debug enabled
```

### Flushing

Ensure logs are written before exit:

```cpp
void shutdown() {
    LOG_INFO("Shutting down...");
    sentrix::logging::log().flush();  // Ensure all logs written
}
```

## Troubleshooting with Logs

### Enable Verbose Logging

```cpp
// Maximum verbosity for debugging
sentrix::logging::log().setLevel(sentrix::logging::Level::Trace);
```

### Common Log Patterns to Watch For

**Connection issues:**
```
[WARN] [net] Connection refused to 192.168.1.100:8600
[INFO] [net] Reconnecting in 2000ms...
[INFO] [net] Connected to 192.168.1.100:8600
```

**Decode issues:**
```
[ERROR] [codec] Failed to decode CAT48: Invalid FSPEC at byte 3
[DEBUG] [codec] Frame hex dump: 30 00 1A 01 02 FF ...
```

**Queue issues:**
```
[WARN] [queue] Receive queue at 80% capacity
[ERROR] [queue] Dropped message - queue full
```

### Correlating Events

Use timestamps and sequence numbers:

```cpp
void onMessage(const Message& msg) {
    LOG_DEBUG("Processing msg seq={} cat={} from {}",
              msg.sequence(),
              sentrix::value(msg.category()),
              msg.dataSourceId().toString());
}
```

## Thread Safety

The logging system is thread-safe:

- Logger singleton access is thread-safe
- Sink `write()` calls are serialized
- Multiple threads can log concurrently

However, sinks should be added before starting multi-threaded operations:

```cpp
// Do this during initialization
sentrix::logging::log().addSink(consoleSink);
sentrix::logging::log().addSink(fileSink);

// Then start threads
transceiver.start();
```

## See Also

- [Error Handling](error-handling.md) - Debugging with logs
- [Getting Started](getting-started.md) - Initial logging setup
