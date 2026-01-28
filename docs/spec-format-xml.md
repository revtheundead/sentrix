# XML Specification Format

This document describes the XML format for defining ASTERIX category specifications in SENTRIX. This format is based on the [Croatia Control ASTERIX XML specifications](https://github.com/CroatiaControlLtd/asterix/tree/master/asterix-specs-converter/specs), which provide comprehensive definitions for many ASTERIX categories.

## Overview

XML specification files use the root element `<Asterix>` containing one or more `<Category>` elements. Each category defines a complete ASTERIX specification including metadata, data items, and the User Application Profile (UAP).

```xml
<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="48" name="Monoradar Target Reports" ver="1.32">
        <DataItem id="010" rule="mandatory">
            <!-- Data item definition -->
        </DataItem>
        <!-- More data items... -->
        <UAP>
            <!-- Field Reference Number mappings -->
        </UAP>
    </Category>
</Asterix>
```

## Category Element

The `<Category>` element defines the top-level container for a specification.

| Attribute | Required | Description |
|-----------|----------|-------------|
| `id` | Yes | Category number (1-255) |
| `name` | No | Human-readable category name |
| `ver` | No | Edition version string (e.g., "1.32") |

## Data Item Element

Each `<DataItem>` defines a single ASTERIX data item.

```xml
<DataItem id="010" rule="mandatory">
    <DataItemName>Data Source Identifier</DataItemName>
    <DataItemDefinition>Identification of the radar station.</DataItemDefinition>
    <DataItemFormat desc="Two-octet fixed length data item.">
        <!-- Format definition -->
    </DataItemFormat>
    <DataItemNote>Optional notes about this item.</DataItemNote>
</DataItem>
```

| Attribute | Required | Description |
|-----------|----------|-------------|
| `id` | Yes | Item number as string (e.g., "010", "040", "SP", "RE") |
| `rule` | No | `mandatory` or `optional` |

### Child Elements

| Element | Description |
|---------|-------------|
| `<DataItemName>` | Short name for the item |
| `<DataItemDefinition>` | Technical definition text |
| `<DataItemFormat>` | Structure definition (see below) |
| `<DataItemNote>` | Additional notes or remarks |

## Data Item Formats

The `<DataItemFormat>` element contains one of the following structure types.

### Fixed

Fixed-length data with a specific byte count. Fields are defined using `<Bits>` elements.

```xml
<Fixed length="2">
    <Bits from="16" to="9">
        <BitsShortName>SAC</BitsShortName>
        <BitsName>System Area Code</BitsName>
    </Bits>
    <Bits from="8" to="1">
        <BitsShortName>SIC</BitsShortName>
        <BitsName>System Identification Code</BitsName>
    </Bits>
</Fixed>
```

| Attribute | Description |
|-----------|-------------|
| `length` | Number of bytes |

The parser automatically fills gaps between defined bit ranges with spare fields, so you don't need to explicitly define every unused bit.

### Variable (Extended)

Variable-length data using FX (Field Extension) bits for continuation. Each `<Fixed>` child represents one octet.

```xml
<Variable>
    <Fixed length="1">
        <Bits bit="8">
            <BitsShortName>TYP</BitsShortName>
            <BitsValue val="0">Plot</BitsValue>
            <BitsValue val="1">Track</BitsValue>
        </Bits>
        <Bits from="7" to="2">
            <BitsShortName>FLAGS</BitsShortName>
        </Bits>
        <Bits bit="1" fx="1">
            <BitsShortName>FX</BitsShortName>
            <BitsValue val="0">End of Data Item</BitsValue>
            <BitsValue val="1">Extension into next extent</BitsValue>
        </Bits>
    </Fixed>
    <Fixed length="1">
        <!-- Extension octet fields -->
        <Bits from="8" to="2">
            <BitsShortName>EXT_FLAGS</BitsShortName>
        </Bits>
        <Bits bit="1" fx="1">
            <BitsShortName>FX</BitsShortName>
        </Bits>
    </Fixed>
</Variable>
```

The first `<Fixed>` defines the primary octet; subsequent `<Fixed>` elements define extension octets. The last bit in each octet should have `fx="1"` to mark it as the extension indicator.

### Repetitive

Count-prefixed repeated data. The wire format includes a repetition count (REP) field followed by that many repetitions of the inner structure.

```xml
<!-- Default: 1-byte counter (0-255 repetitions) -->
<Repetitive>
    <Fixed length="2">
        <Bits from="16" to="9">
            <BitsShortName>SAC</BitsShortName>
        </Bits>
        <Bits from="8" to="1">
            <BitsShortName>SIC</BitsShortName>
        </Bits>
    </Fixed>
</Repetitive>

<!-- 2-byte counter (0-65535 repetitions) -->
<Repetitive rep="2">
    <Fixed length="4">
        <Bits from="32" to="17"><BitsShortName>ID</BitsShortName></Bits>
        <Bits from="16" to="1"><BitsShortName>VAL</BitsShortName></Bits>
    </Fixed>
</Repetitive>

<!-- FX-based repetition (no explicit counter) -->
<Repetitive rep="0">
    <Variable>...</Variable>
</Repetitive>
```

| Attribute | Default | Description |
|-----------|---------|-------------|
| `rep` | 1 | Counter size in bytes (0 = FX-based, 1-8 = byte count) |

| rep Value | Max Repetitions | Use Case |
|-----------|-----------------|----------|
| 0 | Unlimited (FX-based) | Each item ends with FX bit |
| 1 | 255 | Standard ASTERIX (most common) |
| 2 | 65,535 | Extended repetition counts |
| 3 | 16,777,215 | Very large data sets |

**Important:** The REP field is implicit and handled automatically by the codec—the XML only defines the structure that repeats. For example, with `rep="1"` and wire data `03 01 02 03 04 05 06`, the `03` is the repetition count (3 items), and the remaining bytes are three 2-byte items.

The inner element can be `<Fixed>`, `<Variable>`, or `<Compound>`, defining the structure that repeats.

### Compound

A Compound item contains optional subfields, each controlled by a presence bit in a sub-FSPEC (Field Specification). This allows variable-length encoding where only present subfields are transmitted.

**Wire Format:**
```
[Sub-FSPEC (1+ bytes)] [Subfield 1 if present] [Subfield 2 if present] ...
```

The sub-FSPEC uses the same FX-bit extension mechanism as the main FSPEC—bit 1 of each octet indicates whether another FSPEC octet follows.

**Structure:**
1. First child: `<Variable>` defining the sub-FSPEC with presence bits
2. Subsequent children: Subfield definitions in order (can be Fixed, Variable, Group, etc.)

```xml
<Compound>
    <!-- Sub-FSPEC (presence indicator) -->
    <Variable>
        <Fixed length="1">
            <Bits bit="8">
                <BitsShortName>TCP</BitsShortName>
                <BitsName>Time to Conflict Presence</BitsName>
                <BitsPresence>1</BitsPresence>
            </Bits>
            <Bits bit="7">
                <BitsShortName>TCAP</BitsShortName>
                <BitsName>Time to Closest Approach Presence</BitsName>
                <BitsPresence>2</BitsPresence>
            </Bits>
            <Bits from="6" to="2">
                <BitsShortName>spare</BitsShortName>
                <BitsConst>0</BitsConst>
            </Bits>
            <Bits bit="1" fx="1">
                <BitsShortName>FX</BitsShortName>
            </Bits>
        </Fixed>
    </Variable>
    <!-- Subfield 1: Time to Conflict (3 bytes) -->
    <Fixed length="3">
        <Bits from="24" to="1">
            <BitsShortName>TC</BitsShortName>
            <BitsUnit scale="0.125">s</BitsUnit>
        </Bits>
    </Fixed>
    <!-- Subfield 2: Time to Closest Approach (3 bytes) -->
    <Fixed length="3">
        <Bits from="24" to="1">
            <BitsShortName>TCA</BitsShortName>
            <BitsUnit scale="0.125">s</BitsUnit>
        </Bits>
    </Fixed>
</Compound>
```

**Key Elements:**

| Element | Description |
|---------|-------------|
| `<BitsPresence>N</BitsPresence>` | Links this presence bit to subfield N (1-indexed) |
| `fx="1"` on a `<Bits>` | Marks the FX bit for sub-FSPEC extension |

**Wire Data Example:**

For the spec above with both subfields present:
```
Sub-FSPEC: 0xC0 (bits 8,7 set = subfields 1,2 present, FX=0)
Subfield 1: 3 bytes (TC value)
Subfield 2: 3 bytes (TCA value)
Total: 7 bytes
```

With only subfield 2 present:
```
Sub-FSPEC: 0x40 (bit 7 set = subfield 2 present, FX=0)
Subfield 2: 3 bytes (TCA value)
Total: 4 bytes
```

**Subfield Types:**

Subfields can be any variation type:
- `<Fixed>` - Fixed-length data
- `<Variable>` - FX-extended data
- `<Repetitive>` - Repeated structures
- `<Compound>` - Nested compound (rare but valid)

### Explicit

Length-prefixed data block used for SP (Special Purpose) and RE (Reserved Expansion) items. The content is application-specific and treated as opaque by the codec.

**Wire Format:**
```
[Length (1 byte)] [Data (Length - 1 bytes)]
```

The length byte contains the **total size including itself**. For example:
- Length = 5 means 1 length byte + 4 data bytes = 5 total bytes
- Length = 1 means just the length byte with no data (minimum valid value)
- Length = 0 is invalid

**Maximum payload:** 254 bytes (length byte max value 255 = 1 + 254)

```xml
<DataItem id="SP">
    <DataItemName>Special Purpose Field</DataItemName>
    <DataItemFormat>
        <Explicit>
            <!-- Content is application-specific and not parsed -->
        </Explicit>
    </DataItemFormat>
</DataItem>
```

**Wire Data Example:**

SP field with 3 bytes of application data:
```
Length: 0x04 (4 = 1 length byte + 3 data bytes)
Data:   0xAA 0xBB 0xCC
Total:  04 AA BB CC
```

**Library Handling:**

When decoding, the codec reads the length byte and stores the entire block (length + data) in `raw_data`. When encoding:
- If `raw_data` is provided, it's written directly (must include length byte)
- If a `vector<uint8_t>` payload is provided in `value`, the codec prepends the length byte automatically

**Common Uses:**
- **SP (Special Purpose):** Vendor-specific extensions
- **RE (Reserved Expansion):** Future ASTERIX extensions defined by EUROCONTROL

## Bits Element

The `<Bits>` element defines individual fields within a Fixed structure.

### Bit Range Specification

| Attribute | Description |
|-----------|-------------|
| `from` | Starting bit (high bit, 1-indexed from LSB) |
| `to` | Ending bit (low bit, inclusive) |
| `bit` | Single bit position (use instead of from/to) |

Bits are numbered from 1 (LSB) to N (MSB) within each octet group. For a 2-byte field, bit 16 is the MSB of the first byte, and bit 1 is the LSB of the second byte.

### Encoding Attribute

| Value | Description |
|-------|-------------|
| `unsigned` | Unsigned integer (default) |
| `signed` | Two's complement signed integer |
| `octal` | Octal representation (for Mode-3/A codes) |

```xml
<Bits from="16" to="1" encode="signed">
    <BitsShortName>Y</BitsShortName>
    <BitsUnit scale="0.0078125">NM</BitsUnit>
</Bits>
```

### Extension Indicator Attribute

| Attribute | Value | Description |
|-----------|-------|-------------|
| `fx` | `1` | This bit is the FX (Field Extension) indicator |

### Child Elements

| Element | Description |
|---------|-------------|
| `<BitsShortName>` | Field name (used in code, required) |
| `<BitsName>` | Human-readable field description |
| `<BitsUnit>` | Unit specification for quantities |
| `<BitsValue>` | Enumeration value mapping |
| `<BitsConst>` | Constant/reserved value (marks as spare) |
| `<BitsPresence>` | Subfield presence index (for Compound headers) |

### BitsUnit (Quantities)

Defines a scaled numeric value with a unit.

```xml
<Bits from="16" to="1">
    <BitsShortName>RHO</BitsShortName>
    <BitsUnit scale="0.0078125" min="0" max="512">NM</BitsUnit>
</Bits>
```

| Attribute | Description |
|-----------|-------------|
| `scale` | LSB scale factor (multiply raw value by this) |
| `min` | Minimum valid value (optional, for validation) |
| `max` | Maximum valid value (optional, for validation) |
| (text) | Unit string (e.g., "NM", "ft", "deg", "kt", "s") |

### BitsValue (Enumerations)

Maps integer values to human-readable descriptions.

```xml
<Bits from="3" to="2">
    <BitsShortName>SSRPSR</BitsShortName>
    <BitsValue val="0">No detection</BitsValue>
    <BitsValue val="1">Sole primary detection</BitsValue>
    <BitsValue val="2">Sole secondary detection</BitsValue>
    <BitsValue val="3">Combined detection</BitsValue>
</Bits>
```

### BitsConst (Reserved/Spare)

Marks bits as spare/reserved with a fixed value.

```xml
<Bits from="4" to="2">
    <BitsShortName>spare</BitsShortName>
    <BitsName>Spare bits set to 0</BitsName>
    <BitsConst>0</BitsConst>
</Bits>
```

Fields named "spare", "Spare", or "SPARE" are also automatically treated as spare fields.

## UAP (User Application Profile)

The UAP defines the mapping from FSPEC bits to data items.

```xml
<UAP>
    <UAPItem bit="1" frn="1">010</UAPItem>
    <UAPItem bit="2" frn="2">020</UAPItem>
    <UAPItem bit="3" frn="3">040</UAPItem>
    <UAPItem bit="4" frn="4">070</UAPItem>
    <UAPItem bit="5" frn="5">090</UAPItem>
    <UAPItem bit="6" frn="6">130</UAPItem>
    <UAPItem bit="7" frn="7">-</UAPItem>
    <UAPItem bit="8" frn="8">FX</UAPItem>
    <UAPItem bit="9" frn="9">220</UAPItem>
    <!-- ... -->
</UAP>
```

| Attribute | Description |
|-----------|-------------|
| `bit` | FSPEC bit position (1-indexed) |
| `frn` | Field Reference Number |
| (text) | Item number, `FX` for extension bit, or `-` for spare/reserved |

### Conditional UAPs

Some ASTERIX categories use different UAPs depending on message content. This typically occurs when a "Message Type" field determines the structure of remaining data items.

**How It Works:**

1. The codec reads the FSPEC and initial data items
2. Based on a condition (bit set, byte value, or item field value), it selects the appropriate UAP
3. Remaining items are decoded using the selected UAP's FRN mappings

**Condition Types:**

| Attribute | Description |
|-----------|-------------|
| `use_if_bit_set` | Select UAP if specified FSPEC bit (1-based FRN) is set |
| `use_if_byte_nr` + `is_set_to` | Select UAP if byte N (1-based) of the data block equals the specified value |
| `use_if_byte_nr` + `is_set_to` + `mask` | Select UAP if (byte N & mask) equals the specified value. N is 1-based. |
| `use_if_item` + `field` + `equals` | Select UAP if the specified item/field equals the value |
| `name` | Optional variant name for documentation (e.g., "plot", "track") |

**ByteEquals with Mask:**

When a discriminator field occupies only part of a byte (e.g., a 3-bit TYP field), use the `mask` attribute to compare only the relevant bits:

```xml
<!-- Select UAP if lower 3 bits of byte 3 equal 1 -->
<UAP use_if_byte_nr="3" is_set_to="1" mask="0x07">
    <!-- UAP entries -->
</UAP>

<!-- Decimal mask is also supported -->
<UAP use_if_byte_nr="3" is_set_to="2" mask="7">
    <!-- UAP entries -->
</UAP>
```

**ItemEquals (Item/Field-Based Selection):**

For more readable and maintainable specs, use `use_if_item` to select UAP based on a parsed item's field value. This approach doesn't require calculating byte positions:

```xml
<!-- Select UAP if Item 000's MsgType field equals 2 -->
<UAP use_if_item="000" field="MsgType" equals="2">
    <UAPItem frn="1">010</UAPItem>
    <UAPItem frn="2">000</UAPItem>
    <!-- ... -->
</UAP>
```

**Constraint:** When using `use_if_item`, the discriminator item must have the same structure in all UAP variants. The codec performs "bootstrap parsing" to decode the discriminator item first, then selects the UAP based on its field values.

**Basic Example:**

```xml
<!-- Default UAP (no conditions) -->
<UAP>
    <UAPItem bit="0" frn="1">010</UAPItem>
    <UAPItem bit="1" frn="2">020</UAPItem>
    <!-- ... -->
</UAP>

<!-- UAP used when FSPEC bit 3 is set -->
<UAP use_if_bit_set="3">
    <UAPItem bit="0" frn="1">010</UAPItem>
    <UAPItem bit="1" frn="2">030</UAPItem>  <!-- Different item! -->
    <!-- ... -->
</UAP>
```

**Real-World Example: Message Type Discriminator**

Many categories have a "Message Type" item (often I000) that determines the UAP. Consider a category where:
- Message Type 1 = North Marker message
- Message Type 2 = Sector Crossing message
- Message Type 3 = Status message

```xml
<!-- Message Type item (always first, 1 byte) -->
<DataItem id="000">
    <DataItemName>Message Type</DataItemName>
    <DataItemFormat>
        <Fixed length="1">
            <Bits from="8" to="1">
                <BitsShortName>MsgTyp</BitsShortName>
                <BitsValue val="1">North Marker message</BitsValue>
                <BitsValue val="2">Sector Crossing message</BitsValue>
                <BitsValue val="3">Status message</BitsValue>
            </Bits>
        </Fixed>
    </DataItemFormat>
</DataItem>

<!-- Default UAP for Message Type 1 (North Marker) -->
<UAP>
    <UAPItem bit="0" frn="1">010</UAPItem>  <!-- Data Source ID -->
    <UAPItem bit="1" frn="2">000</UAPItem>  <!-- Message Type -->
    <UAPItem bit="2" frn="3">030</UAPItem>  <!-- Time of Day -->
    <UAPItem bit="3" frn="4">020</UAPItem>  <!-- Sector Number -->
    <UAPItem bit="7" frn="FX">-</UAPItem>
</UAP>

<!-- UAP for Message Type 2 (Sector Crossing) -->
<!-- Byte 3 is the Message Type after FSPEC(1) + I010(2) -->
<UAP use_if_byte_nr="3" is_set_to="2">
    <UAPItem bit="0" frn="1">010</UAPItem>
    <UAPItem bit="1" frn="2">000</UAPItem>
    <UAPItem bit="2" frn="3">030</UAPItem>
    <UAPItem bit="3" frn="4">041</UAPItem>  <!-- Antenna Rotation Speed -->
    <UAPItem bit="7" frn="FX">-</UAPItem>
</UAP>

<!-- UAP for Message Type 3 (Status) -->
<UAP use_if_byte_nr="3" is_set_to="3">
    <UAPItem bit="0" frn="1">010</UAPItem>
    <UAPItem bit="1" frn="2">000</UAPItem>
    <UAPItem bit="2" frn="3">030</UAPItem>
    <UAPItem bit="3" frn="4">050</UAPItem>  <!-- Station Status -->
    <UAPItem bit="4" frn="5">060</UAPItem>  <!-- System Processing Mode -->
    <UAPItem bit="7" frn="FX">-</UAPItem>
</UAP>
```

**Calculating Byte Position for Variable-Length Items:**

When using `use_if_byte_nr`, the byte position is counted from the start of the data block (after the category header), including:
1. FSPEC bytes (variable length due to FX bits)
2. Preceding data item bytes

For a discriminator in a variable-length item, you need to account for the item's position. If I000 (Message Type) is at FRN 2, after a 2-byte I010:
- FSPEC: 1 byte (minimum, assuming no FX extension)
- I010: 2 bytes
- I000: byte 3 contains the message type

**Evaluation Order:**

Conditional UAPs are evaluated in document order. The first matching condition wins. If no conditions match, the default (unconditional) UAP is used.

**Library Handling:**

The codec stores conditions in `UapCondition` with types:
- `Type::BitSet` - checks if FSPEC bit N is set
- `Type::ByteEquals` - checks if (byte N & mask) equals a specific value
- `Type::ItemEquals` - checks if item field equals a specific value (requires bootstrap parsing)
- `Type::None` - default UAP (always matches)

## Complete Example

```xml
<?xml version="1.0" encoding="UTF-8"?>
<Asterix>
    <Category id="1" name="Transmission of Monoradar Data" ver="1.2">
        <DataItem id="010" rule="mandatory">
            <DataItemName>Data Source Identifier</DataItemName>
            <DataItemDefinition>Identification of the radar station from which
                the data are received.</DataItemDefinition>
            <DataItemFormat desc="Two-octets fixed length data item.">
                <Fixed length="2">
                    <Bits from="16" to="9">
                        <BitsShortName>SAC</BitsShortName>
                        <BitsName>System Area Code</BitsName>
                    </Bits>
                    <Bits from="8" to="1">
                        <BitsShortName>SIC</BitsShortName>
                        <BitsName>System Identification Code</BitsName>
                    </Bits>
                </Fixed>
            </DataItemFormat>
        </DataItem>

        <DataItem id="040" rule="mandatory">
            <DataItemName>Measured Position in Polar Coordinates</DataItemName>
            <DataItemDefinition>Measured position of an aircraft in local
                polar coordinates.</DataItemDefinition>
            <DataItemFormat desc="Four-octet fixed length Data Item.">
                <Fixed length="4">
                    <Bits from="32" to="17">
                        <BitsShortName>RHO</BitsShortName>
                        <BitsUnit max="512" scale="0.0078125">NM</BitsUnit>
                    </Bits>
                    <Bits from="16" to="1">
                        <BitsShortName>THETA</BitsShortName>
                        <BitsUnit scale="0.0054931640625">deg</BitsUnit>
                    </Bits>
                </Fixed>
            </DataItemFormat>
        </DataItem>

        <DataItem id="042" rule="optional">
            <DataItemName>Calculated Position in Cartesian Coordinates</DataItemName>
            <DataItemFormat desc="Four-octet fixed length Data Item.">
                <Fixed length="4">
                    <Bits from="32" to="17" encode="signed">
                        <BitsShortName>X</BitsShortName>
                        <BitsName>X component</BitsName>
                        <BitsUnit scale="0.015625">NM</BitsUnit>
                    </Bits>
                    <Bits from="16" to="1" encode="signed">
                        <BitsShortName>Y</BitsShortName>
                        <BitsName>Y component</BitsName>
                        <BitsUnit scale="0.015625">NM</BitsUnit>
                    </Bits>
                </Fixed>
            </DataItemFormat>
        </DataItem>

        <UAP>
            <UAPItem bit="1" frn="1">010</UAPItem>
            <UAPItem bit="2" frn="2">020</UAPItem>
            <UAPItem bit="3" frn="3">040</UAPItem>
            <UAPItem bit="4" frn="4">042</UAPItem>
            <UAPItem bit="5" frn="5">-</UAPItem>
            <UAPItem bit="6" frn="6">-</UAPItem>
            <UAPItem bit="7" frn="7">-</UAPItem>
            <UAPItem bit="8" frn="8">FX</UAPItem>
        </UAP>
    </Category>
</Asterix>
```

## Loading XML Specifications

```cpp
#include <sentrix/sentrix.hpp>

// Load from file (auto-detects format)
auto specs = sentrix::spec::SpecLoader::loadFile("my_category.xml");
if (!specs) {
    std::cerr << "Failed to load: " << specs.error().message() << "\n";
    return;
}

// Create codecs for all loaded categories
for (const auto& spec : *specs) {
    auto codec = sentrix::spec::SpecLoader::createCodec(spec);
    if (codec) {
        sentrix::codec::CategoryRegistry::instance().registerCodec(std::move(*codec));
    }
}

// Or load and create codecs in one step
auto codecs = sentrix::spec::SpecLoader::loadCodecs("my_category.xml");
if (codecs) {
    for (auto& codec : *codecs) {
        sentrix::codec::CategoryRegistry::instance().registerCodec(std::move(codec));
    }
}
```

## See Also

- [JSON Specification Format](spec-format-json.md) - Alternative JSON format from asterix-specs
- [Codecs](codecs.md) - Working with codecs and custom specifications
- [Simulator](simulator.md) - Testing with custom specifications
