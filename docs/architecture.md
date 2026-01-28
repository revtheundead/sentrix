# Architecture Overview

This document explains the design of SENTRIX for developers who want a deeper understanding of the library.

## Three-Layer Architecture

SENTRIX is organized into three layers:

```
┌─────────────────────────────────────────────────────────────┐
│                     Application Layer                        │
│  (Transceiver, MessageBuilder, IMessageHandler)             │
└─────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────┐
│                      Codec Layer                             │
│  (ICategoryCodec, CategoryRegistry, Message, ParsedDataItem)│
└─────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────┐
│                    Framing/Network Layer                     │
│  (TcpClient, FrameAssembler, DataBlock)                     │
└─────────────────────────────────────────────────────────────┘
```

### Network Layer

Handles TCP communication and byte stream management:

- **TcpClient**: Manages TCP connection lifecycle
- **FrameAssembler**: Converts TCP byte stream to ASTERIX frames
- **DataBlock**: Represents a complete ASTERIX data block

### Framing Layer

Handles ASTERIX frame structure:

- **DataBlock**: Category + Length + Records
- **Fspec**: Field specification bitmap
- **Record**: Single record within a data block

### Codec Layer

Handles message encoding and decoding:

- **ICategoryCodec**: Interface for category-specific codecs
- **CategoryRegistry**: Global registry of codecs
- **Message**: Decoded ASTERIX record
- **ParsedDataItem**: Single decoded data item with fields

### Application Layer

High-level API for users:

- **Transceiver**: Main entry point combining all layers
- **MessageBuilder**: Fluent API for building messages
- **IMessageHandler**: Callback interface for push-mode

## ASTERIX Protocol Basics

### Frame Structure

An ASTERIX transmission consists of one or more data blocks:

```
┌──────────────────────────────────────────────────────────┐
│                     ASTERIX Frame                         │
├──────────┬──────────┬────────────────────────────────────┤
│ CAT (1B) │ LEN (2B) │ Records...                         │
└──────────┴──────────┴────────────────────────────────────┘
     │          │              │
     │          │              └── Variable number of records
     │          └── Total length including CAT and LEN
     └── Category number (0-255)
```

### Record Structure

Each record contains:

```
┌──────────────────────────────────────────────────────────┐
│                        Record                             │
├────────────────────┬─────────────────────────────────────┤
│ FSPEC (1-8 bytes)  │ Data Items...                       │
└────────────────────┴─────────────────────────────────────┘
         │                        │
         │                        └── Items indicated by FSPEC
         └── Bitmap of present items (FX bit continues)
```

### FSPEC (Field Specification)

FSPEC indicates which data items are present:

```
Byte 1:   [FRN1][FRN2][FRN3][FRN4][FRN5][FRN6][FRN7][FX]
Byte 2:   [FRN8][FRN9][FRN10][FRN11][FRN12][FRN13][FRN14][FX]
...

FRNx = 1: Data item with Field Reference Number x is present
FX = 1: Another FSPEC byte follows
FX = 0: End of FSPEC
```

**Example:** FSPEC bytes `0xF1 0x80`

```
Byte 1: 0xF1 = 11110001
        ││││││││
        │││││││└─ FX=1 (another byte follows)
        ││││││└── FRN7=0 (item 7 absent)
        │││││└─── FRN6=0 (item 6 absent)
        ││││└──── FRN5=0 (item 5 absent)
        │││└───── FRN4=1 (item 4 PRESENT)
        ││└────── FRN3=1 (item 3 PRESENT)
        │└─────── FRN2=1 (item 2 PRESENT)
        └──────── FRN1=1 (item 1 PRESENT)

Byte 2: 0x80 = 10000000
        ││││││││
        │││││││└─ FX=0 (end of FSPEC)
        ││││││└── FRN14=0
        │││││└─── FRN13=0
        ││││└──── FRN12=0
        │││└───── FRN11=0
        ││└────── FRN10=0
        │└─────── FRN9=0
        └──────── FRN8=1 (item 8 PRESENT)

Result: Items 1, 2, 3, 4, and 8 are present in this record
```

### Data Item Types

| Type | Description | Length |
|------|-------------|--------|
| Fixed | Known fixed size | Constant |
| Extended | FX bit continuation | Variable |
| Variable | Length prefix | 1 + length |
| Repetitive | Count + repeated items | 1 + N × item_size |
| Compound | Sub-FSPEC + sub-items | Variable |
| Explicit | Length prefix + data | 1 + length |

## Data Flow

### Receiving Data Flow

```
TCP Bytes → Frames → Records → Messages → Application

1. TcpClient receives TCP byte stream
2. FrameAssembler assembles complete ASTERIX frames
3. Frame is split into DataBlock (CAT + LEN + Records)
4. Codec decodes each record into Message
5. Message delivered via handler or queue
```

Detailed flow:

```cpp
// 1. TCP bytes arrive
TcpClient::onDataReceived(std::span<uint8_t> data)

// 2. Frame assembly
FrameAssembler::feed(data) → std::optional<DataBlock>

// 3. Codec lookup
ICategoryCodec* codec = registry.getCodec(block.category())

// 4. Decode
Result<Message> result = codec->decode(block.records())

// 5. Delivery
handler->onMessage(message)
// or
receiveQueue.push(message)
```

### Sending Data Flow

```
Application → Messages → Records → Frames → TCP Bytes

1. Application builds Message with MessageBuilder
2. Codec encodes Message to record bytes
3. Record wrapped in DataBlock (CAT + LEN + Records)
4. DataBlock sent via TcpClient
```

Detailed flow:

```cpp
// 1. Build message
auto buildResult = MessageBuilder(cat(48))
    .setField(di(10), "SAC", 1)
    .build();
Message& msg = *buildResult;  // Returns Result<Message>

// 2. Encode
ICategoryCodec* codec = registry.getCodec(msg.category());
Result<std::vector<uint8_t>> encoded = codec->encode(msg);

// 3. Frame
DataBlock block(msg.category(), *encoded)

// 4. Send
tcpClient.send(block)
```

## Key Abstractions

### Strong Types

SENTRIX uses strong types to prevent confusion:

```cpp
// Category, DataItemNumber, FieldRefNumber are distinct types
Category cat = cat(48);           // ASTERIX category
DataItemNumber item = di(10);     // Data item number
FieldRefNumber frn = frn(1);      // FRN in FSPEC

// Won't compile - types don't mix
// Category c = di(10);  // Error!
// DataItemNumber n = frn(1);  // Error!

// Extract raw value when needed
uint8_t catValue = value(cat);    // 48
uint16_t itemValue = value(item); // 10
```

### Result<T> for Error Handling

Operations that can fail return `Result<T>`:

```cpp
// Result<T> is std::expected<T, Error>
Result<Message> result = codec->decode(data);

if (result) {
    Message& msg = *result;  // Success
} else {
    Error& error = result.error();  // Failure
}
```

This avoids exceptions for expected error cases while maintaining type safety.

### FieldValue Variant

Fields can hold different types:

```cpp
using FieldValue = std::variant<
    std::monostate,           // null
    bool,                     // boolean
    int64_t,                  // signed integer
    uint64_t,                 // unsigned integer
    double,                   // floating point
    std::string,              // text
    std::vector<uint8_t>,     // raw bytes
    FieldArray,               // array (repetitive)
    FieldMap                  // map (compound)
>;
```

Type-safe access:

```cpp
FieldValue value = item.fields[fieldId("TrackNumber")];

// Check type
if (value.holds<uint64_t>()) {
    uint64_t num = value.get<uint64_t>();
}

// Or with default
uint64_t num = value.getOr<uint64_t>(0);
```

### FieldId for Fast Lookup

Field names are hashed at compile time:

```cpp
// Computed at compile time (FNV-1a hash)
constexpr FieldId kTrackNumber = fieldId("TrackNumber");
constexpr FieldId kSAC = fieldId("SAC");

// Fast lookup (no string comparison)
auto value = item.getById<uint16_t>(kTrackNumber);
```

## ASTERIX-Specific Types

SENTRIX provides type-safe wrappers for common ASTERIX concepts.

### TimeOfDay

ASTERIX timestamps use a midnight-relative format with 1/128 second resolution:

```cpp
struct TimeOfDay {
    uint32_t value = 0;  // Units of 1/128 second from midnight

    double toSeconds() const;                     // Convert to seconds
    static TimeOfDay fromSeconds(double seconds); // Create from seconds

    Timestamp toTimestamp() const;                // Convert to system time
    static TimeOfDay fromTimestamp(Timestamp ts); // Create from system time
};
```

**Usage:**

```cpp
// Create from current time
auto tod = sentrix::TimeOfDay::fromTimestamp(std::chrono::system_clock::now());

// Use in message
builder.setField(sentrix::di(140), "ToD", tod.value);

// Convert back to readable time
double seconds = tod.toSeconds();  // Seconds since midnight
```

**Note:** The raw `value` is stored in messages. When encoding/decoding, SENTRIX handles the 1/128 second conversion automatically for fields marked as time-of-day in the codec specification.

### Category, DataItemNumber, FieldRefNumber

Strong types prevent accidental mixing of different numeric identifiers:

```cpp
Category cat = sentrix::cat(48);           // ASTERIX category (0-255)
DataItemNumber item = sentrix::di(10);     // Data item number (I010, I140, etc.)
FieldRefNumber frn = sentrix::frn(1);      // FRN position in FSPEC

// Extract raw value
uint8_t catValue = sentrix::value(cat);    // 48
uint16_t itemValue = sentrix::value(item); // 10
uint8_t frnValue = sentrix::value(frn);    // 1
```

### FieldId

Field names are hashed at compile time for fast lookups:

```cpp
// Computed at compile time (FNV-1a hash)
constexpr FieldId kSAC = sentrix::codec::fieldId("SAC");
constexpr FieldId kSIC = sentrix::codec::fieldId("SIC");
constexpr FieldId kTrackNumber = sentrix::codec::fieldId("TrackNumber");

// Fast lookup without string comparison
auto sac = item.getById<uint8_t>(kSAC);
```

## Data Source Identification

### SAC/SIC in ASTERIX

Every ASTERIX data source is uniquely identified by two values:

- **SAC (System Area Code)**: Identifies the geographical area or system (0-255)
- **SIC (System Identification Code)**: Identifies the specific sensor within that area (0-255)

Together, SAC/SIC form a globally unique 16-bit identifier for each radar, ADS-B receiver, or other surveillance sensor. This is encoded in Data Item I010 (Data Source Identifier), which is typically the first item in every ASTERIX record.

### DataSourceId Struct

SENTRIX represents SAC/SIC as a `DataSourceId`:

```cpp
struct DataSourceId {
    uint8_t sac = 0;  // System Area Code
    uint8_t sic = 0;  // System Identification Code

    // Combine to 16-bit value: (SAC << 8) | SIC
    uint16_t combined() const noexcept;

    // Create from combined value
    static DataSourceId fromCombined(uint16_t val) noexcept;

    // Format as "SAC/SIC" string
    std::string toString() const;
};
```

**Usage examples:**

```cpp
// Create from individual values
DataSourceId source{25, 100};  // SAC=25, SIC=100

// Access fields
uint8_t sac = source.sac;  // 25
uint8_t sic = source.sic;  // 100

// Get combined 16-bit value
uint16_t combined = source.combined();  // 6500 (0x1964)

// Create from combined
auto source2 = DataSourceId::fromCombined(0x1964);

// Format for display
std::cout << source.toString();  // "25/100"
```

### Data Source in Messages

Access the data source from decoded messages:

```cpp
void processMessage(const Message& msg) {
    DataSourceId dsid = msg.dataSourceId();

    std::cout << "Message from SAC=" << static_cast<int>(dsid.sac)
              << " SIC=" << static_cast<int>(dsid.sic) << "\n";
}
```

## Thread Safety Model

### What's Thread-Safe

- **CategoryRegistry**: Thread-safe singleton, safe to query from any thread
- **Logger**: Thread-safe logging from any thread
- **Transceiver queues**: Thread-safe push/pop operations
- **Statistics**: Atomic counters, lock-free reads

### What's Not Thread-Safe

- **Message**: Not thread-safe; don't share between threads without synchronization
- **MessageBuilder**: Not thread-safe; build in single thread
- **Codec instances**: Generally not thread-safe for concurrent decode

### Transceiver Threading

```
┌─────────────────────────────────────────────────────────────┐
│                      User Thread(s)                          │
│  - Call receive(), send()                                    │
│  - Access stats()                                            │
└─────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────┐
│                    Thread-Safe Queues                        │
│  - receiveQueue (messages for application)                   │
│  - transmitQueue (messages to send)                          │
└─────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────┐
│                   Internal I/O Thread                        │
│  - TcpClient operations                                      │
│  - Frame assembly                                            │
│  - Codec decode/encode                                       │
│  - Calls IMessageHandler callbacks                           │
└─────────────────────────────────────────────────────────────┘
```

**Important**: `IMessageHandler::onMessage()` is called from the internal thread. Keep it fast and use thread-safe data structures if sharing data.

### Multi-Peer Threading

In multi-peer mode, the threading model changes:

```
┌─────────────────────────────────────────────────────────────┐
│                      User Thread(s)                          │
│  - Call receive(), send(), sendTo(), broadcast()            │
│  - Access stats(), connectedPeers()                         │
└─────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────┐
│                    Thread-Safe Queues                        │
│  - General message queue (all peers)                        │
│  - Per-peer message queues                                  │
│  - Per-peer category queues                                 │
└─────────────────────────────────────────────────────────────┘
          │                   │                   │
          ▼                   ▼                   ▼
┌──────────────┐       ┌──────────────┐       ┌──────────────┐
│ Peer Worker  │       │ Peer Worker  │       │ Peer Worker  │
│   (radar-1)  │       │   (radar-2)  │       │  (accepted)  │
│              │       │              │       │              │
│ - Decode     │       │ - Decode     │       │ - Decode     │
│ - Dispatch   │       │ - Dispatch   │       │ - Dispatch   │
│ - Callbacks  │       │ - Callbacks  │       │ - Callbacks  │
└──────────────┘       └──────────────┘       └──────────────┘
```

**Key differences from single-peer mode:**

| Aspect | Single-Peer | Multi-Peer |
|--------|-------------|------------|
| Worker threads | 1 | 1 per peer |
| Ordering | Global | Per-peer |
| Parallelism | None | Automatic (per-peer) |
| Codec resolution | Single profile | Per-peer profiles |

**Ordering guarantees in multi-peer mode:**

- Messages from the same peer are strictly ordered
- Messages from different peers may be processed in parallel
- Each peer has its own worker thread, eliminating contention

**Handler callbacks:**

- `IMessageHandler::onMessage()` may be called from different threads (one per peer)
- `IPeerAwareMessageHandler::onMessage()` includes peer context with each call
- Handler implementations should be thread-safe if they share state

## Memory Management

### No Raw Pointers in Public API

The public API uses:

- **Values** for small types (Category, DataItemNumber, etc.)
- **References** for read-only access (const Message&)
- **std::unique_ptr** for ownership transfer (custom codecs)
- **std::shared_ptr** for shared ownership (handlers, sinks)

```cpp
// Handler lifetime managed by shared_ptr
auto handler = std::make_shared<MyHandler>();
transceiver.setHandler(handler);

// Codec ownership transferred
auto codec = std::make_unique<MyCodec>();
registry.registerCodec(std::move(codec));
```

### Message Ownership

- Messages returned from `receive()` are moved to caller
- Messages passed to `send()` are moved into queue
- Handler receives const reference (don't store the reference)

```cpp
// Good: Copy if you need to keep it
void onMessage(const Message& msg) override {
    Message copy = msg;  // Explicit copy
    workQueue.push(std::move(copy));
}

// Bad: Don't store the reference
void onMessage(const Message& msg) override {
    storedRef = &msg;  // Dangling after return!
}
```

### Memory Allocation Patterns

SENTRIX minimizes allocations in hot paths:

- **FieldId**: Compile-time hash, no allocation
- **ParsedDataItem fields**: Pre-allocated hash map
- **Queues**: Fixed capacity, reuse slots
- **Buffers**: Pooled where possible

## Extension Points

### Custom Codecs

Implement `ICategoryCodec` for new categories:

```cpp
class MyCodec : public ICategoryCodec {
    Category category() const override;
    Result<Message> decode(std::span<const uint8_t>) const override;
    Result<std::vector<uint8_t>> encode(const Message&) const override;
    // ...
};

registry.registerCodec(std::make_unique<MyCodec>());
```

### Custom Handlers

Implement `IMessageHandler` for custom processing:

```cpp
class MyHandler : public IMessageHandler {
    void onMessage(const Message&) override;
    void onConnectionStateChange(ConnectionState, ConnectionState) override;
    void onError(const Error&) override;
};
```

### Custom Log Sinks

Implement `ILogSink` for custom log destinations:

```cpp
class MySink : public ILogSink {
    void write(const LogEntry&) override;
    void flush() override;
};
```

## See Also

- [Getting Started](getting-started.md) - Build and run your first application
- [Transceiver](transceiver.md) - Using the main API
- [Codecs](codecs.md) - Understanding the codec system
