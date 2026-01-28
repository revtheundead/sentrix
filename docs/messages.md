# Working with Messages

The `Message` class represents a decoded ASTERIX record, and `MessageBuilder` provides a fluent API for constructing messages programmatically.

## Message Structure Overview

An ASTERIX message contains:

- **Category** - The ASTERIX category (e.g., CAT048 for radar)
- **Data Source Identifier** - SAC (System Area Code) and SIC (System Identification Code)
- **Timestamp** - When the message was created or received
- **Data Items** - The actual data fields (parsed into `ParsedDataItem`)
- **FSPEC** - Field Specification indicating which items are present
- **Raw Data** - Original encoded bytes (optional)

## Accessing Message Data

### Basic Properties

```cpp
void processMessage(const sentrix::codec::Message& msg) {
    // Category (strong type)
    sentrix::Category cat = msg.category();
    uint8_t catValue = sentrix::value(cat);  // Extract numeric value

    // Data Source
    sentrix::DataSourceId dsid = msg.dataSourceId();
    std::cout << "From SAC=" << static_cast<int>(dsid.sac)
              << " SIC=" << static_cast<int>(dsid.sic) << "\n";

    // Timestamp
    sentrix::Timestamp ts = msg.timestamp();

    // Sequence number (monotonically increasing per transceiver)
    uint64_t seq = msg.sequence();

    // Receive time (when transceiver received it)
    auto recvTime = msg.receiveTime();
}
```

### Checking for Data Items

```cpp
// Check if item exists
if (msg.hasItem(sentrix::di(10))) {
    // Process Data Source Identifier
}

// Get item (returns nullptr if not present)
if (auto* item = msg.getItem(sentrix::di(140))) {
    // Process Time of Day
}
```

### Iterating Over Items

```cpp
for (const auto& item : msg.items()) {
    std::cout << "Item I" << sentrix::value(item.number)
              << " (" << item.name << ")\n";

    for (const auto& [fieldId, value] : item.fields) {
        // Process each field
    }
}
```

## Typed Field Access

### Using getField<T>

The `getField<T>` method provides convenient typed access:

```cpp
// Get a specific field with type conversion
if (auto sac = msg.getField<uint8_t>(sentrix::di(10), "SAC")) {
    std::cout << "SAC: " << static_cast<int>(*sac) << "\n";
}

// Returns std::optional - empty if item/field doesn't exist or type mismatch
if (auto trackNum = msg.getField<uint16_t>(sentrix::di(161), "TrackNumber")) {
    std::cout << "Track: " << *trackNum << "\n";
} else {
    std::cout << "Track number not present\n";
}
```

### Common Field Types

```cpp
// Integer fields
auto sac = msg.getField<uint8_t>(sentrix::di(10), "SAC");
auto trackNum = msg.getField<uint16_t>(sentrix::di(161), "TrackNumber");
auto icaoAddr = msg.getField<uint32_t>(sentrix::di(220), "AircraftAddress");

// Floating point fields
auto latitude = msg.getField<double>(sentrix::di(130), "Latitude");
auto flightLevel = msg.getField<double>(sentrix::di(90), "FlightLevel");

// Boolean fields
auto valid = msg.getField<bool>(sentrix::di(70), "V");
auto garbled = msg.getField<bool>(sentrix::di(70), "G");

// String fields
auto callsign = msg.getField<std::string>(sentrix::di(240), "TargetIdentification");
```

## ParsedDataItem Details

### Structure

```cpp
struct ParsedDataItem {
    DataItemNumber number;              // Item number (e.g., 10, 140, 161)
    std::string_view name;              // Item name (e.g., "Data Source Identifier")
    std::vector<uint8_t> raw_data;      // Original encoded bytes
    std::unordered_map<FieldId, FieldValue> fields;  // Parsed fields
    std::optional<FieldValue> value;    // For simple/dynamic items
};
```

**Using `raw_data` for custom parsing:** When a codec doesn't fully parse an item (e.g., SP/RE fields, or vendor-specific extensions), `raw_data` contains the original bytes. You can parse these yourself:

```cpp
if (auto* item = msg.getItem(sentrix::di(0xSP))) {
    // raw_data contains the SP item's bytes (including length prefix for Explicit items)
    parseVendorExtension(item->raw_data);
}
```

### Field Access Methods

```cpp
if (auto* item = msg.getItem(sentrix::di(70))) {
    // By name (computes hash)
    if (auto mode3a = item->get<uint16_t>("Mode3A")) {
        std::cout << "Mode-3/A: " << std::oct << *mode3a << std::dec << "\n";
    }

    // By pre-computed ID (fastest, zero allocation)
    using namespace sentrix::codec::fields;
    if (auto valid = item->getById<bool>(V)) {
        std::cout << "Valid: " << (*valid ? "yes" : "no") << "\n";
    }

    // Check field presence
    if (item->has("Code")) { /* ... */ }
    if (item->hasById(Code)) { /* ... */ }
}
```

## FieldValue Variant

`FieldValue` is a variant that can hold different types:

```cpp
// FieldValue can be:
// - std::monostate (null)
// - bool
// - int64_t
// - uint64_t
// - double
// - std::string
// - std::vector<uint8_t> (raw bytes)
// - FieldArray (vector of FieldValue)
// - FieldMap (map of FieldId to FieldValue)

sentrix::FieldValue value = /* ... */;

// Type checking
if (value.isNull()) { /* ... */ }
if (value.holds<uint64_t>()) { /* ... */ }

// Type-safe access
if (auto* num = std::get_if<uint64_t>(&value)) {
    std::cout << "Value: " << *num << "\n";
}

// Get with default
uint64_t n = value.getOr<uint64_t>(0);

// Numeric conversions (handles int64_t/uint64_t/double)
// These return std::optional to handle type mismatches
if (auto asInt = value.asInt()) {
    int64_t i = *asInt;
}
if (auto asUint = value.asUint()) {
    uint64_t u = *asUint;
}
if (auto asDouble = value.asDouble()) {
    double d = *asDouble;
}
```

## Compound Fields

Compound items contain optional subfields, each controlled by a presence bit. SENTRIX stores compound subfields with dot-prefixed names in the item's `fields` map for easy access.

**Preferred approach - Direct field access with dotted names:**

```cpp
// CAT048 I120 - Radial Doppler Speed (compound)
// Subfields are stored as "SubfieldName.FieldName" in the fields map
if (auto* item = msg.getItem(sentrix::di(120))) {
    // Access CAL subfield's D flag directly
    if (auto d = item->get<bool>("CAL.D")) {
        std::cout << "Doppler valid: " << (*d ? "yes" : "no") << "\n";
    }

    // Access CAL subfield's calculated speed
    if (auto cal = item->get<int16_t>("CAL.CAL")) {
        std::cout << "Calculated Doppler: " << *cal << "\n";
    }
}
```

**Alternative - Navigate the nested structure:**

```cpp
// For complex processing, you can navigate the FieldMap hierarchy
if (auto* item = msg.getItem(sentrix::di(120))) {
    if (auto* subfields = std::get_if<sentrix::FieldMap>(&item->value)) {
        if (auto it = subfields->find(sentrix::codec::fieldId("CAL")); it != subfields->end()) {
            if (auto* calFields = std::get_if<sentrix::FieldMap>(&it->second)) {
                // Access CAL fields within the nested map
            }
        }
    }
}
```

## Repetitive Fields

Repetitive items contain arrays of repeated data:

```cpp
// CAT021 I400 - Receiver ID (repetitive)
if (auto* item = msg.getItem(sentrix::di(400))) {
    if (auto* repetitions = std::get_if<sentrix::FieldArray>(&item->value)) {
        for (size_t i = 0; i < repetitions->size(); ++i) {
            if (auto* fields = std::get_if<sentrix::FieldMap>(&(*repetitions)[i])) {
                // Access fields for this repetition
            }
        }
    }
}
```

## Explicit Fields

Explicit items (SP/RE fields) contain length-prefixed vendor-specific data. The `raw_data` field preserves the complete ASTERIX encoding, including the length byte.

**Important:** In ASTERIX, the length byte includes itself. So a length value of 5 means 1 length byte + 4 payload bytes = 5 total bytes.

```cpp
// Accessing explicit item data
if (auto* item = msg.getItem(sentrix::di(0xSP))) {
    // raw_data includes the length byte as the first byte
    if (!item->raw_data.empty()) {
        uint8_t total_length = item->raw_data[0];  // Length includes itself
        size_t payload_size = total_length - 1;    // Actual payload bytes

        // Payload starts at offset 1
        std::span<const uint8_t> payload(
            item->raw_data.data() + 1,
            payload_size
        );

        parseVendorExtension(payload);
    }
}
```

### Building Explicit Items

There are two ways to set explicit item data:

**Method 1: Using raw_data (includes length byte)**

```cpp
sentrix::ParsedDataItem explicitItem;
explicitItem.number = sentrix::di(0xSP);
// Length=6 means 1 length byte + 5 payload bytes
explicitItem.raw_data = {0x06, 0x01, 0x02, 0x03, 0x04, 0x05};
builder.addItem(std::move(explicitItem));
```

**Method 2: Using value (auto-calculates length)**

```cpp
sentrix::ParsedDataItem explicitItem;
explicitItem.number = sentrix::di(0xSP);
// Encoder automatically adds length byte (5 = 1 + 4 payload)
explicitItem.value = sentrix::FieldValue(
    std::vector<uint8_t>{0xAA, 0xBB, 0xCC, 0xDD}
);
builder.addItem(std::move(explicitItem));
```

## Building Messages with MessageBuilder

### Basic Usage

```cpp
auto result = sentrix::MessageBuilder(sentrix::cat(48))
    .setDataSource(0x01, 0x02)  // SAC=1, SIC=2
    .setTimestampNow()
    // ... add fields ...
    .build();

if (result) {
    auto& msg = *result;
    // Use message...
} else {
    std::cerr << "Build failed: " << result.error().message() << "\n";
}
```

### Setting Simple Fields

```cpp
auto builder = sentrix::MessageBuilder(sentrix::cat(48));

// Data Source Identifier (I010)
builder.setField(sentrix::di(10), "SAC", uint8_t{1});
builder.setField(sentrix::di(10), "SIC", uint8_t{2});

// Time of Day (I140)
auto tod = sentrix::TimeOfDay::fromTimestamp(std::chrono::system_clock::now());
builder.setField(sentrix::di(140), "ToD", tod.value);

// Track Number (I161)
builder.setField(sentrix::di(161), "TrackNumber", uint16_t{1234});

// Flight Level (I090)
builder.setField(sentrix::di(90), "V", false);
builder.setField(sentrix::di(90), "G", false);
builder.setField(sentrix::di(90), "FlightLevel", int16_t{350});  // FL350

auto result = builder.build();  // Returns Result<Message>
if (result) {
    auto& msg = *result;
    // Use message...
}
```

### Fluent API

Chain calls for concise code:

```cpp
auto result = sentrix::MessageBuilder(sentrix::cat(48))
    .setDataSource(0x01, 0x02)
    .setTimestampNow()
    .setField(sentrix::di(10), "SAC", uint8_t{1})
    .setField(sentrix::di(10), "SIC", uint8_t{2})
    .setField(sentrix::di(140), "ToD", todValue)
    .setField(sentrix::di(161), "TrackNumber", uint16_t{1234})
    .setField(sentrix::di(70), "V", false)
    .setField(sentrix::di(70), "G", false)
    .setField(sentrix::di(70), "L", false)
    .setField(sentrix::di(70), "Mode3A", uint16_t{0o7700})
    .build();

// Access message: *result or result.value()
```

### Setting Compound Subfields

```cpp
// Set field in a subfield of a compound item
builder.setSubfield(sentrix::di(120), "CAL", "D", false);
builder.setSubfield(sentrix::di(120), "CAL", "CAL", int16_t{100});
```

### Setting Repetitive Items

```cpp
// Set repetition count first
builder.setRepetitionCount(sentrix::di(400), 3);

// Set fields for each repetition
builder.setRepetition(sentrix::di(400), 0, "ReceiverID", uint8_t{1});
builder.setRepetition(sentrix::di(400), 1, "ReceiverID", uint8_t{2});
builder.setRepetition(sentrix::di(400), 2, "ReceiverID", uint8_t{3});
```

### Adding Pre-Built Items

```cpp
// Create a ParsedDataItem manually
sentrix::ParsedDataItem item;
item.number = sentrix::di(161);
item.name = "Track Number";
item.fields[sentrix::codec::fieldId("TrackNumber")] = uint16_t{1234};

builder.addItem(std::move(item));
```

### Validation

`build()` returns `Result<Message>` and performs validation:

```cpp
auto result = builder.build();
if (!result) {
    std::cerr << "Build failed: " << result.error().message() << "\n";
} else {
    auto& msg = *result;
    // Use message...
}
```

## Field Types and Conversions

### Integer Fields

```cpp
// Unsigned integers
builder.setField(sentrix::di(10), "SAC", uint8_t{1});
builder.setField(sentrix::di(161), "TrackNumber", uint16_t{1234});
builder.setField(sentrix::di(220), "AircraftAddress", uint32_t{0xABCDEF});

// Signed integers (for things like velocities, headings)
builder.setField(sentrix::di(90), "FlightLevel", int16_t{350});
```

### Floating Point Fields

```cpp
// Geographic coordinates
builder.setField(sentrix::di(130), "Latitude", 51.4775);  // degrees
builder.setField(sentrix::di(130), "Longitude", -0.4614);

// Velocities
builder.setField(sentrix::di(200), "GroundSpeed", 450.0);  // knots
builder.setField(sentrix::di(200), "Heading", 90.0);       // degrees
```

### String Fields

```cpp
// Callsign (8 characters, space-padded)
builder.setField(sentrix::di(240), "TargetIdentification", std::string("BAW123  "));
```

### Raw Bytes

```cpp
// BDS register data
std::vector<uint8_t> bdsData = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0xDE};
builder.setField(sentrix::di(250), "MBData", bdsData);
```

## Best Practices

### Check Field Existence Before Access

```cpp
// Good: Check before access
if (auto value = msg.getField<uint16_t>(sentrix::di(161), "TrackNumber")) {
    processTrack(*value);
}

// Bad: Assuming field exists
auto value = *msg.getField<uint16_t>(sentrix::di(161), "TrackNumber");  // May crash!
```

### Use Appropriate Types

```cpp
// Good: Match the field's actual type
auto sac = msg.getField<uint8_t>(sentrix::di(10), "SAC");

// Bad: Wrong type may fail or give unexpected results
auto sac = msg.getField<uint32_t>(sentrix::di(10), "SAC");  // Might work but wasteful
auto sac = msg.getField<std::string>(sentrix::di(10), "SAC");  // Will fail
```

### Handle Optional Fields Gracefully

```cpp
// Using value_or for defaults
auto trackNum = msg.getField<uint16_t>(sentrix::di(161), "TrackNumber").value_or(0);

// Using conditional processing
if (auto callsign = msg.getField<std::string>(sentrix::di(240), "TargetIdentification")) {
    display.setCallsign(*callsign);
} else {
    display.setCallsign("--------");
}
```

### Use Pre-Computed Field IDs for Performance

```cpp
// Define field IDs at compile time
constexpr auto kTrackNumber = sentrix::codec::fieldId("TrackNumber");
constexpr auto kSAC = sentrix::codec::fieldId("SAC");
constexpr auto kSIC = sentrix::codec::fieldId("SIC");

// Use in hot path
if (auto* item = msg.getItem(sentrix::di(161))) {
    if (auto trackNum = item->getById<uint16_t>(kTrackNumber)) {
        // Fast lookup, no string hashing
    }
}
```

## Common Pitfalls

### Wrong Field Name (Case Sensitive)

```cpp
// Wrong: Field names are case-sensitive
auto sac = msg.getField<uint8_t>(sentrix::di(10), "sac");  // Returns empty!

// Correct
auto sac = msg.getField<uint8_t>(sentrix::di(10), "SAC");
```

### Type Mismatch

```cpp
// Field is stored as uint16_t, requesting int64_t may fail
auto value = msg.getField<int64_t>(sentrix::di(161), "TrackNumber");  // May return empty

// Match the actual storage type
auto value = msg.getField<uint16_t>(sentrix::di(161), "TrackNumber");  // Correct
```

### Missing Required Fields in Builder

```cpp
// Problem: Not setting required fields
auto result = sentrix::MessageBuilder(sentrix::cat(48))
    .setTimestampNow()
    .build();
// result.has_value() may be false - missing Data Source Identifier (I010)

// Solution: Set all mandatory items and check result
auto result = sentrix::MessageBuilder(sentrix::cat(48))
    .setDataSource(0x01, 0x02)
    .setTimestampNow()
    .setField(sentrix::di(10), "SAC", uint8_t{1})
    .setField(sentrix::di(10), "SIC", uint8_t{2})
    .build();
if (result) {
    auto& msg = *result;
    // Use message...
}
```

### Forgetting to Set Fields for Both Parts of a Pair

```cpp
// Problem: Setting only one field of a coordinate pair
builder.setField(sentrix::di(130), "Latitude", 51.4775);
// Missing Longitude!

// Solution: Always set related fields together
builder.setField(sentrix::di(130), "Latitude", 51.4775);
builder.setField(sentrix::di(130), "Longitude", -0.4614);
```

## See Also

- [Transceiver](transceiver.md) - Sending and receiving messages
- [Codecs](codecs.md) - How messages are encoded and decoded
