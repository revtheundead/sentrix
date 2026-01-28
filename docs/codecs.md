# Codec System

SENTRIX uses a codec system to encode and decode ASTERIX messages. This guide covers built-in codecs, the registry, and how to create custom codecs.

## Codec Architecture Overview

The codec system consists of:

- **ICategoryCodec** - Interface for category-specific encoders/decoders
- **CategoryRegistry** - Singleton registry for all codecs
- **CodecBuilder** - Fluent API for building custom codecs programmatically
- **CodecProfile** - Configuration-based codec customization
- **CustomRegistry** - Profile-aware codec resolution

## Built-in Codecs

SENTRIX includes basic codecs for common ASTERIX categories:

| Category | Name | Description |
|----------|------|-------------|
| CAT007 | System Status | Transmission of surveillance system status |
| CAT021 | ADS-B Target Reports | ADS-B surveillance data |
| CAT048 | Monoradar Target Reports | Primary/secondary radar data |
| CAT253 | Service Messages | Service messages between systems |

These are registered automatically when you call `sentrix::initialize()`.

**Important:** Built-in codecs are provided primarily for testing and prototyping. Production systems should define custom codecs that match their exact ASTERIX specification requirements using `CodecBuilder` or by loading specification files. ASTERIX implementations vary between vendors and installations—always verify codec definitions against your system's documentation.

### Checking Available Codecs

```cpp
sentrix::initialize();  // Registers built-in codecs

auto& registry = sentrix::codec::CategoryRegistry::instance();

// Check available codecs
for (auto cat : registry.registeredCategories()) {
    std::cout << "CAT" << static_cast<int>(sentrix::value(cat)) << " registered\n";
}

// Check if a specific category is registered
if (registry.hasCodec(sentrix::cat(48))) {
    // Codec available
}
```

## CategoryRegistry

### Singleton Access

```cpp
auto& registry = sentrix::codec::CategoryRegistry::instance();
```

### Registering Codecs

```cpp
// Register by instance
auto myCodec = std::make_unique<MyCustomCodec>();
registry.registerCodec(std::move(myCodec));

// Register by type
registry.registerCodec<MyCustomCodec>();
```

### Looking Up Codecs

```cpp
// Get codec (returns nullptr if not registered)
if (auto* codec = registry.getCodec(sentrix::cat(48))) {
    auto result = codec->decode(data);
}

// Check if registered
if (registry.hasCodec(sentrix::cat(48))) {
    // CAT048 is available
}

// Get all registered categories
std::vector<sentrix::Category> cats = registry.registeredCategories();
```

### Unregistering Codecs

```cpp
// Remove a codec
registry.unregisterCodec(sentrix::cat(48));
```

### Decode Helpers

```cpp
// Decode using registry (auto-selects codec by category)
if (auto result = registry.decode(frameData)) {
    processMessage(*result);
}

// Decode a DataBlock (multiple records)
sentrix::framing::DataBlock block = /* ... */;
if (auto result = registry.decodeBlock(block)) {
    for (auto& msg : *result) {
        processMessage(msg);
    }
}
```

## CodecBuilder

Build custom codecs programmatically using the fluent API. This is the recommended approach for production systems where you need precise control over ASTERIX encoding/decoding.

### Creating a New Codec

```cpp
auto result = sentrix::codec::CodecBuilder::create(sentrix::cat(99), {1, 0})
    .withName("Custom Category 99")
    .withDescription("My custom ASTERIX category")
    // Add data items...
    .build();

if (result) {
    auto& codec = *result;
    // Use the codec...
}
```

### FieldDef Structure

Before adding items, understand the `FieldDef` structure that describes individual fields within a data item:

```cpp
struct FieldDef {
    std::string name;           // Field name (e.g., "SAC", "TrackNumber")
    FieldType type;             // Data type (see below)
    uint16_t bits;              // Size in bits
    uint16_t offset;            // Bit offset from start of item
    double scale = 1.0;         // Scaling factor for numeric conversions
    double bias = 0.0;          // Bias for numeric conversions
    std::string unit;           // Unit description (e.g., "degrees", "knots")
};
```

**Field Types:**

| FieldType | Description | Typical Use |
|-----------|-------------|-------------|
| `Boolean` | Single bit flag | Status flags (V, G, L) |
| `Unsigned` | Unsigned integer | Track numbers, codes |
| `Signed` | Signed integer | Velocities, headings |
| `Float` | Floating point (with scale/bias) | Coordinates, altitudes |
| `String` | ASCII characters | Callsigns, identifiers |
| `Raw` | Raw bytes | Mode-S data, BDS registers |
| `Spare` | Unused bits | Padding, reserved bits |

**Scaling and Bias:**

For fields that require conversion, use `scale` and `offset` (bias):

```cpp
// Latitude in 180/2^23 degrees resolution
FieldDef latField = {
    .name = "Latitude",
    .bit_offset = 0,
    .bit_size = 24,
    .type = sentrix::codec::FieldType::Signed,
    .scale = 180.0 / (1 << 23),  // LSB = 180/2^23 degrees
    .offset = 0.0                 // no bias
};

// Flight level in 1/4 FL units
FieldDef flField = {
    .name = "FlightLevel",
    .bit_offset = 2,    // offset (after V and G flags)
    .bit_size = 14,
    .type = sentrix::codec::FieldType::Signed,
    .scale = 0.25,      // 1/4 FL per LSB
    .offset = 0.0       // no bias
};
```

**FieldDef struct members (in order):**
- `name` - Field name (string_view)
- `bit_offset` - Bit offset from start of data item
- `bit_size` - Size in bits
- `type` - Field type (Unsigned, Signed, Boolean, etc.)
- `scale` - Multiplier for numeric conversion (default: 1.0)
- `offset` - Bias/offset for numeric conversion (default: 0.0)

**Bit ordering:** The programmatic API uses big-endian bit ordering where `bit_offset = 0` is the most significant bit (MSB) and offsets increase toward less significant bits. This differs from XML/JSON specs where field order is implicit (listed MSB to LSB without explicit offsets).

### Adding Fixed Items

Fixed-length items with known size:

```cpp
// Define fields for Data Source Identifier (I010)
std::vector<sentrix::codec::FieldDef> i010Fields = {
    {.name = "SAC", .bit_offset = 0, .bit_size = 8, .type = FieldType::Unsigned},
    {.name = "SIC", .bit_offset = 8, .bit_size = 8, .type = FieldType::Unsigned},
};

builder.addFixedItem(
    sentrix::di(10),    // Item number
    sentrix::frn(1),    // FRN (Field Reference Number in FSPEC)
    "Data Source Identifier",
    2,                  // Size in bytes
    i010Fields,
    "System Area Code and System Identification Code"  // Description
);

// Another example: Flight Level (I090)
std::vector<sentrix::codec::FieldDef> i090Fields = {
    {.name = "V", .bit_offset = 0, .bit_size = 1, .type = FieldType::Boolean},
    {.name = "G", .bit_offset = 1, .bit_size = 1, .type = FieldType::Boolean},
    {.name = "FlightLevel", .bit_offset = 2, .bit_size = 14,
     .type = FieldType::Signed, .scale = 0.25},  // 1/4 FL
};

builder.addFixedItem(
    sentrix::di(90),
    sentrix::frn(5),
    "Flight Level in Binary Representation",
    2,
    i090Fields,
    "Mode-C altitude in 1/4 FL units"
);
```

### Adding Extended Items

Items with FX (Field Extension) bit:

```cpp
std::vector<sentrix::codec::FieldDef> i020Fields = {
    {.name = "TYP", .bit_offset = 0, .bit_size = 3, .type = FieldType::Unsigned},
    {.name = "SIM", .bit_offset = 3, .bit_size = 1, .type = FieldType::Boolean},
    {.name = "RDP", .bit_offset = 4, .bit_size = 1, .type = FieldType::Boolean},
    {.name = "SPI", .bit_offset = 5, .bit_size = 1, .type = FieldType::Boolean},
    {.name = "RAB", .bit_offset = 6, .bit_size = 1, .type = FieldType::Boolean},
    {.name = "FX",  .bit_offset = 7, .bit_size = 1, .type = FieldType::Boolean},
    // Extension fields...
};

builder.addExtendedItem(
    sentrix::di(20),
    sentrix::frn(2),
    "Target Report Descriptor",
    i020Fields,
    "Type and characteristics of the radar target"
);
```

### Adding Variable Items

Items with length prefix:

```cpp
builder.addVariableItem(
    sentrix::di(250),
    sentrix::frn(15),
    "Mode S MB Data",
    mbDataFields,
    "Mode S Comm-B data"
);
```

### Adding Repetitive Items

Items that repeat N times:

```cpp
std::vector<sentrix::codec::FieldDef> receiverFields = {
    {.name = "ReceiverID", .bit_offset = 0, .bit_size = 8, .type = FieldType::Unsigned},
};

builder.addRepetitiveItem(
    sentrix::di(400),
    sentrix::frn(20),
    "Receiver ID",
    1,  // Each repetition is 1 byte
    receiverFields,
    "List of receiver IDs"
);
```

### Adding Compound Items

Items containing sub-items:

```cpp
// Define sub-items
std::vector<sentrix::codec::DataItemDef> subItems = {
    // CAL - Calculated Doppler Speed
    {sentrix::di(1), sentrix::frn(1), "CAL", sentrix::codec::DataItemType::Fixed, 2, calFields},
    // RDS - Raw Doppler Speed
    {sentrix::di(2), sentrix::frn(2), "RDS", sentrix::codec::DataItemType::Repetitive, 6, rdsFields},
};

builder.addCompoundItem(
    sentrix::di(120),
    sentrix::frn(12),
    "Radial Doppler Speed",
    subItems,
    "Doppler speed information"
);
```

### Adding Conditional Items

Items with variations based on other field values:

```cpp
builder.addConditionalFixedItem(
    sentrix::di(30),
    sentrix::frn(5),
    "Warning/Error Conditions",
    "Condition flags that vary by message type"
)
    .defaultVariation(2, defaultFields)
    .whenFieldEquals(sentrix::di(20), "TYP", 1, 3, type1Fields)
    .whenFieldEquals(sentrix::di(20), "TYP", 2, 4, type2Fields)
    .whenFieldRange(sentrix::di(20), "TYP", 3, 5, 2, type3to5Fields)
    .endConditional();
```

### Custom Processing Hooks

```cpp
builder.onPostDecode([](sentrix::codec::Message& msg, sentrix::codec::ParseContext& ctx) {
    // Called after standard decoding
    // Can modify message or add derived fields
    if (auto* item = msg.getItem(sentrix::di(140))) {
        // Add derived timestamp
    }
});

builder.onPreEncode([](const sentrix::codec::Message& msg, sentrix::codec::Fspec& fspec) {
    // Called before standard encoding
    // Can modify FSPEC based on message content
});
```

### Building and Validating

```cpp
// Build returns Result<> with validation
if (auto result = builder.build()) {
    auto codec = std::move(*result);
    registry.registerCodec(std::move(codec));
} else {
    std::cerr << "Codec build failed: " << result.error().message() << "\n";
}
```

**What `build()` validates:**

| Check | Error If Failed |
|-------|-----------------|
| At least one data item defined | "No data items defined" |
| No duplicate FRN numbers | "Duplicate FRN: N" |
| No duplicate item numbers | "Duplicate item number: N" |
| Field bit ranges don't overlap | "Overlapping bit ranges in item N" |
| Field offsets within item size | "Field offset exceeds item size" |
| Compound subfields have valid references | "Invalid subfield reference" |

The codec is ready to use immediately after successful `build()`.

## CodecProfile

A `CodecProfile` represents a named configuration of codecs. Profiles let you define different codec sets for different environments or use cases without changing code.

### When to Use Profiles

- **Environment separation:** Different codecs for production, testing, development
- **Vendor compatibility:** Different profiles for different ASTERIX data sources
- **Feature toggling:** Enable/disable categories based on deployment
- **A/B testing:** Compare codec implementations

### Creating a Profile

```cpp
sentrix::codec::CodecProfile profile("production");
profile.setDescription("Production codec configuration for ACME radar");
```

### Custom Codecs (New Categories)

Add codecs for categories not in the base registry:

```cpp
// Build a custom codec for a proprietary category
auto result = sentrix::codec::CodecBuilder::create(sentrix::cat(200), {1, 0})
    .withName("Proprietary Extension")
    .addFixedItem(sentrix::di(10), sentrix::frn(1), "Header", 4, headerFields)
    .build();

if (result) {
    profile.registerCustomCodec(std::move(*result));
}
```

### Override Codecs (Replace Existing)

Replace built-in codecs with custom implementations:

```cpp
// Build a codec that matches your specific ASTERIX specification
auto result = sentrix::codec::CodecBuilder::create(sentrix::cat(48), {1, 21})
    .withName("ACME Radar CAT048")
    // Define items matching your radar's specification...
    .build();

if (result) {
    profile.registerOverride(std::move(*result));
}
```

### Disabling Categories

Disable categories to ignore them entirely:

```cpp
// Ignore system status messages
profile.disableCategory(sentrix::cat(7));

// Ignore service messages
profile.disableCategory(sentrix::cat(253));

// Disabled categories return nullptr from codec lookups
// Messages of disabled categories are silently dropped
```

### Profile Inheritance

Profiles can inherit from parent profiles:

```cpp
sentrix::codec::CodecProfile baseProfile("base");
baseProfile.registerCustomCodec(std::move(sharedCodec));

sentrix::codec::CodecProfile devProfile("development", &baseProfile);
devProfile.disableCategory(sentrix::cat(253));  // Inherits base codecs, disables CAT253

sentrix::codec::CodecProfile testProfile("testing", &baseProfile);
testProfile.registerOverride(std::move(mockCodec));  // Inherits base, overrides one
```

## CustomRegistry

A `CustomRegistry` manages multiple profiles and provides profile-aware codec resolution. It sits between your application and the base `CategoryRegistry`.

### Why Use CustomRegistry

- **Dynamic switching:** Change codec behavior at runtime
- **Multi-tenant support:** Different codec sets for different data sources
- **Thread isolation:** Per-thread codec configurations
- **Scoped testing:** Temporarily use test codecs

### Setting Up

```cpp
// Create custom registry (uses default CategoryRegistry as base)
sentrix::codec::CustomRegistry customRegistry;

// Create and configure profiles
auto prodProfile = std::make_unique<sentrix::codec::CodecProfile>("production");
prodProfile->registerOverride(std::move(prodCodec));

auto testProfile = std::make_unique<sentrix::codec::CodecProfile>("testing");
testProfile->registerOverride(std::move(testCodec));

// Add profiles to registry
customRegistry.addProfile(std::move(prodProfile));
customRegistry.addProfile(std::move(testProfile));

// Set the default active profile
customRegistry.setActiveProfile("production");
```

### Codec Resolution Order

When looking up a codec, CustomRegistry checks in order:

1. **Thread-local profile** (if set) → Check its codecs
2. **Active profile** → Is category disabled? → Return nullptr
3. **Active profile** → Has custom codec? → Return it
4. **Active profile** → Has override codec? → Return it
5. **Parent profile** (recursive) → Check parent chain
6. **Base registry** → Return built-in codec if registered
7. **Not found** → Return nullptr

### Using with Transceiver

Connect your custom registry to a transceiver using a codec resolver:

```cpp
sentrix::codec::CustomRegistry customRegistry;
// Configure profiles...

// Create resolver function that queries the custom registry
auto resolver = customRegistry.createResolver();

// Set on transceiver - all codec lookups now go through CustomRegistry
transceiver.setCodecResolver(resolver);
```

See [Codec Resolvers](#codec-resolvers) for more details.

### Switching Profiles at Runtime

```cpp
// Switch the global active profile
customRegistry.setActiveProfile("testing");

// All subsequent codec lookups use "testing" profile
// Existing decoded messages are unaffected
```

### Scoped Profile Switching

Use `ScopedProfile` for temporary profile changes that automatically revert:

```cpp
void runTests() {
    // Temporarily switch to testing profile
    sentrix::codec::CustomRegistry::ScopedProfile scope(customRegistry, "testing");

    if (scope.isValid()) {
        // All codec lookups in this scope use "testing" profile
        processTestData();
        verifyResults();
    }
    // Automatically reverts to previous profile when scope exits
}
```

This is exception-safe—the profile reverts even if an exception is thrown.

### Thread-Local Profiles

For multi-threaded applications, you can set per-thread profile overrides. This is useful when different threads handle data from different sources requiring different codec configurations.

```cpp
// Worker thread for Vendor A data
void vendorAWorker() {
    // Set profile for this thread only
    sentrix::codec::CustomRegistry::setThreadProfile("vendor-a");

    while (running) {
        // All codec lookups in this thread use "vendor-a" profile
        processVendorAData();
    }

    // Clean up when thread exits
    sentrix::codec::CustomRegistry::clearThreadProfile();
}

// Worker thread for Vendor B data
void vendorBWorker() {
    sentrix::codec::CustomRegistry::setThreadProfile("vendor-b");

    while (running) {
        // This thread uses "vendor-b" profile independently
        processVendorBData();
    }

    sentrix::codec::CustomRegistry::clearThreadProfile();
}
```

**Use cases for thread-local profiles:**

- **Multi-source ingestion:** Different radar systems with different ASTERIX versions
- **Parallel testing:** Run production and test codecs simultaneously
- **Data migration:** Compare old and new codec behavior side-by-side
- **Load balancing:** Route different data streams to appropriate codecs

```cpp
// Check if current thread has a profile override
if (auto name = sentrix::codec::CustomRegistry::threadProfile()) {
    std::cout << "Thread using profile: " << *name << "\n";
} else {
    std::cout << "Thread using global active profile\n";
}
```

### ScopedThreadProfile (Recommended)

For safer thread-local profile management, use the RAII helper `ScopedThreadProfile`. This ensures automatic cleanup even when exceptions occur:

```cpp
void processRequest(const Request& req) {
    // Profile override active only within this scope
    sentrix::codec::CustomRegistry::ScopedThreadProfile guard(req.profile);

    // All codec lookups use req.profile
    auto message = decodeData(req.data);
    processMessage(message);

    // Profile automatically cleared when guard goes out of scope
}
```

**Key advantages over manual `setThreadProfile`/`clearThreadProfile`:**

- **Exception-safe:** Profile cleared even if exception thrown
- **Nested scopes:** Inner scopes restore to outer scope's profile, not to no-override
- **No forgotten cleanup:** RAII guarantees cleanup

```cpp
// Nested example
void outerFunction() {
    ScopedThreadProfile outer("profile-a");
    // Using "profile-a"

    {
        ScopedThreadProfile inner("profile-b");
        // Using "profile-b"
    }
    // Automatically restored to "profile-a"
}
// Automatically restored to no thread profile
```

**Warning:** Profile names are validated at lookup time, not at construction. If the profile doesn't exist in the registry, codec lookups fall back to the default resolution path.

## Codec Resolvers

A codec resolver is a function that maps categories to codecs. The transceiver uses a resolver to find the appropriate codec for each message.

### Default Behavior

By default, the transceiver uses the global `CategoryRegistry`:

```cpp
// This is the default resolver behavior
auto defaultResolver = [](sentrix::Category cat) -> sentrix::codec::ICategoryCodec* {
    return sentrix::codec::CategoryRegistry::instance().getCodec(cat);
};
```

### Custom Resolvers

Set a custom resolver for fine-grained control:

```cpp
// Use custom codecs for specific categories
std::unique_ptr<sentrix::codec::ICategoryCodec> myRadarCodec = /* ... */;
std::unique_ptr<sentrix::codec::ICategoryCodec> myAdsbCodec = /* ... */;

transceiver.setCodecResolver([&](sentrix::Category cat) -> sentrix::codec::ICategoryCodec* {
    if (cat == sentrix::cat(48)) {
        return myRadarCodec.get();
    }
    if (cat == sentrix::cat(21)) {
        return myAdsbCodec.get();
    }
    // Fall back to registry for other categories
    return sentrix::codec::CategoryRegistry::instance().getCodec(cat);
});
```

### Resolver with CustomRegistry

The easiest way to use profiles is through `CustomRegistry::createResolver()`:

```cpp
sentrix::codec::CustomRegistry customRegistry;
// Configure profiles...

// Create a resolver that respects profiles, thread-local overrides, etc.
transceiver.setCodecResolver(customRegistry.createResolver());
```

### Clearing the Resolver

Revert to default behavior:

```cpp
transceiver.clearCodecResolver();
// Now uses CategoryRegistry::instance() directly
```

### Resolver Use Cases

| Use Case | Resolver Approach |
|----------|-------------------|
| Single custom codec | Lambda returning your codec for one category |
| Multiple profiles | `CustomRegistry::createResolver()` |
| Dynamic selection | Lambda with runtime logic |
| Caching/metrics | Wrapper resolver that logs or caches |

## Best Practices

### Register Codecs Before Starting

```cpp
// Good: Register all codecs first
sentrix::initialize();
registry.registerCodec(std::make_unique<MyCustomCodec>());
transceiver.start();  // Codecs ready

// Bad: Registering after start (may miss messages)
transceiver.start();
registry.registerCodec(std::make_unique<MyCustomCodec>());  // Too late for early messages!
```

### Use Specs for Complex Categories

For categories with many items, loading from a specification file is easier. SENTRIX supports both XML and JSON specification formats. See [XML Specification Format](spec-format-xml.md) and [JSON Specification Format](spec-format-json.md) for details.

```cpp
// Load from spec file (auto-detects XML or JSON format)
auto codecs = sentrix::spec::SpecLoader::loadCodecs("cat048_spec.json");
if (codecs) {
    for (auto& codec : *codecs) {
        registry.registerCodec(std::move(codec));
    }
}
```

### Test Encode/Decode Roundtrip

```cpp
// Build a message
auto buildResult = sentrix::MessageBuilder(sentrix::cat(48))
    .setDataSource(0x01, 0x02)
    // ... set fields ...
    .build();
ASSERT_TRUE(buildResult);
auto& original = *buildResult;

// Encode
auto encodeResult = codec->encode(original);
ASSERT_TRUE(encodeResult);

// Decode
auto decodeResult = codec->decode(*encodeResult);
ASSERT_TRUE(decodeResult);

// Verify
ASSERT_EQ(original.dataSourceId(), decodeResult->dataSourceId());
// ... verify other fields ...
```

### Use Pre-Computed Field IDs

```cpp
// Define at compile time
namespace fields {
    constexpr auto SAC = sentrix::codec::fieldId("SAC");
    constexpr auto SIC = sentrix::codec::fieldId("SIC");
    constexpr auto TrackNumber = sentrix::codec::fieldId("TrackNumber");
}

// Use in codec definitions and access
```

## Common Pitfalls

### Forgetting to Register Custom Codecs

```cpp
// Problem: Custom codec not registered
auto myCodec = std::make_unique<MyCustomCodec>();  // Created but not registered!

// Solution: Register with the registry
registry.registerCodec(std::move(myCodec));
```

### FRN Ordering Mistakes

```cpp
// Problem: FRN gaps or duplicates cause FSPEC parsing issues
builder.addFixedItem(sentrix::di(10), sentrix::frn(1), ...);
builder.addFixedItem(sentrix::di(20), sentrix::frn(3), ...);  // Skipped FRN 2!

// Solution: FRNs should be sequential (1, 2, 3, ...)
builder.addFixedItem(sentrix::di(10), sentrix::frn(1), ...);
builder.addFixedItem(sentrix::di(20), sentrix::frn(2), ...);
builder.addFixedItem(sentrix::di(30), sentrix::frn(3), ...);
```

### Incorrect Field Sizes

```cpp
// Problem: Field definitions don't match actual ASTERIX spec
std::vector<FieldDef> fields = {
    {.name = "SAC", .bit_offset = 0, .bit_size = 16, .type = FieldType::Unsigned},
    // Wrong! SAC is 8 bits, not 16
};

// Solution: Match ASTERIX specification exactly
std::vector<FieldDef> fields = {
    {.name = "SAC", .bit_offset = 0, .bit_size = 8, .type = FieldType::Unsigned},
    {.name = "SIC", .bit_offset = 8, .bit_size = 8, .type = FieldType::Unsigned},
};
```

### Not Handling Codec Not Found

```cpp
// Problem: Assuming codec always exists
auto* codec = registry.getCodec(sentrix::cat(99));
auto result = codec->decode(data);  // Crash if codec is nullptr!

// Solution: Check before use
if (auto* codec = registry.getCodec(sentrix::cat(99))) {
    auto result = codec->decode(data);
} else {
    LOG_ERROR("No codec for CAT99");
}
```

## ICategoryCodec Interface

When implementing a custom codec class:

```cpp
class MyCodec : public sentrix::codec::ICategoryCodec {
public:
    // Required: Category info
    sentrix::Category category() const override { return sentrix::cat(99); }
    sentrix::Version edition() const override { return {1, 0}; }
    std::string_view name() const override { return "My Custom Category"; }
    std::string_view description() const override { return "Description"; }

    // Required: Item definitions
    std::span<const sentrix::codec::DataItemDef> dataItemDefs() const override;
    const sentrix::codec::DataItemDef* getItemDefByFrn(sentrix::FieldRefNumber frn) const override;
    const sentrix::codec::DataItemDef* getItemDefByNumber(sentrix::DataItemNumber num) const override;

    // Required: Decode/Encode
    sentrix::Result<sentrix::codec::Message> decode(std::span<const uint8_t> data) const override;
    sentrix::Result<std::vector<sentrix::codec::Message>> decodeBlock(
        const sentrix::framing::DataBlock& block) const override;
    sentrix::Result<std::vector<uint8_t>> encode(const sentrix::codec::Message& msg) const override;
    sentrix::Result<sentrix::framing::DataBlock> encodeBlock(
        std::span<const sentrix::codec::Message> messages) const override;
};
```

## Peer-Based Codec Resolution

For scenarios where different network peers require different codec configurations, SENTRIX provides `PeerCodecManager`. This enables:

- **Uplink/Downlink**: Different formats for sending vs receiving
- **Multi-Vendor**: Different ASTERIX implementations per vendor
- **Multi-Site**: Site-specific ASTERIX interpretations

### Two-Level Peer Identification

`PeerCodecManager` supports two levels of peer identification:

1. **Level 1: Endpoint (IP:port)** - Identified at connection time
2. **Level 2: SAC/SIC** - Optional refinement per message

A utility struct `PeerId` is provided for applications that need to track or identify peers:

```cpp
// Create peer identifier from endpoint
auto peer1 = sentrix::codec::PeerId::fromEndpoint("192.168.1.100", 8600);

// Create peer identifier with SAC/SIC refinement
auto peer2 = sentrix::codec::PeerId::fromEndpointAndSource(
    "192.168.1.100:8600",
    sentrix::DataSourceId{25, 1}
);

// PeerId supports equality comparison and hashing for use in containers
std::unordered_set<sentrix::codec::PeerId, sentrix::codec::PeerIdHash> activePeers;
activePeers.insert(peer1);
```

### Basic Setup

```cpp
#include <sentrix/codec/peer_codec_manager.hpp>
#include <sentrix/codec/custom_registry.hpp>

// Create registry with profiles
sentrix::codec::CustomRegistry registry;

// Create uplink profile
auto uplink = std::make_unique<sentrix::codec::CodecProfile>("uplink");
// ... register codecs or load from spec ...
registry.addProfile(std::move(uplink));

// Create downlink profile
auto downlink = std::make_unique<sentrix::codec::CodecProfile>("downlink");
// ... register codecs or load from spec ...
registry.addProfile(std::move(downlink));

// Create peer manager
auto peerManager = std::make_shared<sentrix::codec::PeerCodecManager>(registry);
peerManager->setDefaultConfig({
    .encode_profile = "uplink",
    .decode_profile = "downlink"
});

// Attach to transceiver BEFORE starting
// IMPORTANT: setPeerCodecManager must be called before start()
transceiver.setPeerCodecManager(peerManager);
transceiver.start();  // Binds connection with resolved profiles
```

### Multi-Peer Configuration

Bind different configurations to different endpoints:

```cpp
// Site A uses specific profiles
peerManager->bindEndpoint("192.168.1.100", 8600, {
    .encode_profile = "site_a_tx",
    .decode_profile = "site_a_rx"
});

// Site B uses different profiles
peerManager->bindEndpoint("192.168.2.100", 8600, {
    .encode_profile = "site_b_tx",
    .decode_profile = "site_b_rx"
});

// Unknown endpoints fall back to default config
```

### SAC/SIC Refinement

Override codec selection for specific data sources:

```cpp
// Military data source uses special profile
sentrix::DataSourceId military_source{25, 1};
peerManager->bindDataSource(military_source, {
    .encode_profile = "military",
    .decode_profile = "military"
});

// Endpoint-specific SAC/SIC override
peerManager->bindDataSource("192.168.1.100", 8600,
    sentrix::DataSourceId{10, 5}, {
        .encode_profile = "special_radar",
        .decode_profile = "special_radar"
    });
```

### Runtime Switching

To switch profiles at runtime, stop the transceiver, update the configuration, and restart:

```cpp
// Stop the transceiver first
transceiver.stop();

// Switch to degraded mode
peerManager->switchConfig("192.168.1.100", 8600, {
    .encode_profile = "degraded_tx",
    .decode_profile = "degraded_rx"
});

// Restart to pick up new configuration
transceiver.start();
```

**Why stop/start is required:** When `bindConnection()` is called during `start()`, the profile names are resolved once and cached in an `EndpointContext`. The `switchConfig()` method invalidates the codec cache, but the cached profile names in the context are stale until the connection is re-bound.

For advanced use cases where you need to refresh profiles without a full reconnection cycle:

```cpp
// Stop the transceiver
transceiver.stop();

// Update configuration
peerManager->switchConfig("192.168.1.100", 8600, newConfig);

// Refresh the endpoint context (resolves new profile names)
transceiver.refreshEndpointContext();

// Restart
transceiver.start();
```

**Note:** `refreshEndpointContext()` also requires the transceiver to be stopped for thread-safety.

### Multi-Peer Architecture

Each `Transceiver` handles exactly **one TCP connection** to **one endpoint**. To communicate with multiple peers, create multiple Transceiver instances and share a single `PeerCodecManager`:

```cpp
// Create shared peer codec manager with per-endpoint configurations
auto peerManager = std::make_shared<sentrix::codec::PeerCodecManager>(registry);
peerManager->bindEndpoint("192.168.1.100", 8600, {
    .encode_profile = "site_a",
    .decode_profile = "site_a"
});
peerManager->bindEndpoint("192.168.2.100", 8600, {
    .encode_profile = "site_b",
    .decode_profile = "site_b"
});

// Create one transceiver per peer
sentrix::Transceiver tx1({.host = "192.168.1.100", .port = 8600});
sentrix::Transceiver tx2({.host = "192.168.2.100", .port = 8600});

// Share the same PeerCodecManager - each transceiver gets its own config
tx1.setPeerCodecManager(peerManager);
tx2.setPeerCodecManager(peerManager);

// Start both
tx1.start();
tx2.start();
```

Each transceiver calls `bindConnection()` internally with its own endpoint, receiving the appropriate codec configuration. The `PeerCodecManager` is thread-safe and can be shared across any number of transceivers.

### How It Works

The peer codec manager uses a high-performance resolution strategy:

1. **Connection Binding**: When a transceiver connects, it calls `bindConnection()` which resolves profile names ONCE and stores them in an `EndpointContext`.

2. **Thread-Local Caching**: Codec lookups use a thread-local cache with atomic version invalidation, providing lock-free hot path resolution.

3. **Resolution Priority**:
   - Endpoint+SAC/SIC binding (most specific)
   - Global SAC/SIC binding
   - Endpoint binding
   - Default config

4. **Encode vs Decode**: The system tracks whether the codec is needed for encoding (sending) or decoding (receiving), allowing asymmetric configurations.

### Performance Characteristics

| Operation | Lock Required | Expected Time |
|-----------|---------------|---------------|
| Cache hit (hot path) | None | <100ns typical |
| Cache miss | shared_mutex read | <200ns |
| bindEndpoint | shared_mutex write | <1ms |
| switchConfig | shared_mutex write | <1ms |
| bindConnection | shared_mutex read | <100ns |

**Note:** Cache hit latency varies by platform and cache state. The system is designed for >1M lookups/sec with warm cache.

### Best Practices

1. **Configure before starting**: Call `setPeerCodecManager()` and configure all bindings before `transceiver.start()`
2. **Bind profiles at startup**: Register all profiles in the registry before creating the peer manager
3. **Use endpoint-level binding**: Simpler and faster than per-message SAC/SIC resolution
4. **Set default config**: Handles unknown peers gracefully
5. **Use stop/start for runtime changes**: Profile switching requires stopping and restarting the transceiver

### Common Patterns

**Pattern 1: Asymmetric Send/Receive**
```cpp
peerManager->setDefaultConfig({
    .encode_profile = "outbound_format",
    .decode_profile = "inbound_format"
});
```

**Pattern 2: Vendor-Specific Codecs**
```cpp
peerManager->bindEndpoint("vendor_a_ip", 8600, {.encode_profile = "vendor_a"});
peerManager->bindEndpoint("vendor_b_ip", 8600, {.encode_profile = "vendor_b"});
```

**Pattern 3: Legacy System Support**
```cpp
// Old system uses legacy format
peerManager->bindEndpoint("192.168.1.10", 8600, {
    .encode_profile = "legacy_v1",
    .decode_profile = "legacy_v1"
});

// New systems use current format (default)
peerManager->setDefaultConfig({
    .encode_profile = "current",
    .decode_profile = "current"
});
```

### Backwards Compatibility

When no `PeerCodecManager` is set:
- Falls through to existing resolution (custom resolver → cache → registry)
- No performance impact
- All existing code works unchanged

## See Also

- [Messages](messages.md) - Building and accessing decoded messages
- [Transceiver](transceiver.md) - Using codecs with the transceiver
- [Error Handling](error-handling.md) - Handling codec decode/encode errors
- [XML Specification Format](spec-format-xml.md) - Writing ASTERIX specifications in XML
- [JSON Specification Format](spec-format-json.md) - Writing ASTERIX specifications in JSON
