# JSON Specification Format

This document describes the JSON format for defining ASTERIX category specifications in SENTRIX. This format originates from the [asterix-specs](https://zoranbosnjak.github.io/asterix-specs/) project, which provides machine-readable ASTERIX definitions.

## Overview

JSON specification files contain a root object with a `categories` array. Each element defines a complete ASTERIX category specification.

```json
{
  "categories": [
    {
      "number": 48,
      "title": "Monoradar Target Reports",
      "edition": { "major": 1, "minor": 32 },
      "catalogue": [ /* Data item definitions */ ],
      "uap": { /* UAP definition */ }
    }
  ]
}
```

## Category Object

| Field | Type | Description |
|-------|------|-------------|
| `number` | integer | Category number (1-255) |
| `title` | string | Human-readable category name |
| `edition` | object | Version with `major` and `minor` fields |
| `date` | object | Publication date (`day`, `month`, `year`) |
| `preamble` | string | Category description text |
| `catalogue` | array | Array of data item definitions |
| `uap` | object | User Application Profile definition |

## Data Item (Catalogue Entry)

Each entry in the `catalogue` array defines a data item.

```json
{
  "name": "010",
  "title": "Data Source Identifier",
  "documentation": {
    "definition": "Identification of the radar station.",
    "description": null,
    "remark": "Note: SACs are listed in Part 1, Table 2."
  },
  "rule": {
    "tag": "ContextFree",
    "contents": { /* Variation definition */ }
  }
}
```

| Field | Type | Description |
|-------|------|-------------|
| `name` | string | Item number as string (e.g., "010", "040", "SP") |
| `title` | string | Human-readable item name |
| `documentation` | object | Definition, description, and remarks |
| `rule` | object | Tagged structure containing the variation |

## Rule Wrappers

Rules wrap variations with context information. The parser handles these automatically:

| Tag | Description |
|-----|-------------|
| `ContextFree` | Standard unconditional rule (most common) |
| `Dependent` | Conditional rule with multiple variations |

```json
{
  "tag": "ContextFree",
  "contents": { /* Variation */ }
}
```

## Variation Types

Variations define the structure of data items and their fields.

### Element

A single field with a specific bit size and content interpretation.

```json
{
  "tag": "Element",
  "contents": {
    "bitSize": 8,
    "rule": {
      "tag": "ContextFree",
      "contents": {
        "tag": "ContentRaw",
        "contents": []
      }
    }
  }
}
```

| Field | Type | Description |
|-------|------|-------------|
| `bitSize` | integer | Size in bits |
| `rule` | object | Content interpretation rule |

### Group

A sequence of named sub-items, decoded in order.

```json
{
  "tag": "Group",
  "contents": [
    {
      "tag": "Item",
      "contents": {
        "name": "SAC",
        "title": "System Area Code",
        "documentation": { "definition": null, "description": null, "remark": null },
        "rule": {
          "tag": "ContextFree",
          "contents": {
            "tag": "Element",
            "contents": { "bitSize": 8, "rule": { /* ... */ } }
          }
        }
      }
    },
    {
      "tag": "Item",
      "contents": { "name": "SIC", /* ... */ }
    }
  ]
}
```

The `contents` array contains elements with these tags:

| Tag | Description |
|-----|-------------|
| `Item` | Named sub-item with its own variation |
| `Spare` | Unused bits (value is bit count) |

### Extended

Variable-length structure using FX (Field Extension) bits. Each octet contains 7 data bits plus an FX bit.

```json
{
  "tag": "Extended",
  "contents": [
    { "tag": "Item", "contents": { "name": "TYP", /* 1 bit */ } },
    { "tag": "Item", "contents": { "name": "SIM", /* 1 bit */ } },
    { "tag": "Item", "contents": { "name": "SSRPSR", /* 2 bits */ } },
    { "tag": "Item", "contents": { "name": "ANT", /* 1 bit */ } },
    { "tag": "Item", "contents": { "name": "SPI", /* 1 bit */ } },
    { "tag": "Item", "contents": { "name": "RAB", /* 1 bit */ } },
    null,
    { "tag": "Item", "contents": { "name": "TST", /* 1 bit */ } },
    { "tag": "Item", "contents": { "name": "DS1DS2", /* 2 bits */ } },
    { "tag": "Spare", "contents": 4 },
    null
  ]
}
```

- `null` marks the FX bit position (end of an octet)
- `{ "tag": "Spare", "contents": N }` represents N spare bits
- Processing continues to the next octet if FX=1

### Repetitive

Count-prefixed repeated data. The wire format includes a repetition count (REP) field followed by that many repetitions of the inner structure.

```json
{
  "tag": "Repetitive",
  "contents": {
    "type": {
      "tag": "RepetitiveRegular",
      "contents": { "byteSize": 1 }
    },
    "variation": {
      "tag": "Group",
      "contents": [ /* Fields that repeat */ ]
    }
  }
}
```

| Type Tag | Description |
|----------|-------------|
| `RepetitiveRegular` | Count field followed by repeated items |
| `RepetitiveFx` | FX-bit continuation (no explicit count) |

For `RepetitiveRegular`, `byteSize` specifies the REP field size in bytes:

| byteSize | Max Repetitions | Use Case |
|----------|-----------------|----------|
| 1 | 255 | Standard ASTERIX (most common) |
| 2 | 65,535 | Extended repetition counts |

The REP field is implicit and handled automatically by the codec—the JSON only defines the structure that repeats. For example, if `byteSize` is 1 and the wire data is `03 AA BB CC DD EE FF`, the `03` is the repetition count (3 items) and the remaining bytes are three 2-byte items.

### Compound

A Compound item contains optional subfields, each controlled by a presence bit in a sub-FSPEC. This allows variable-length encoding where only present subfields are transmitted.

**Wire Format:**
```
[Sub-FSPEC (1+ bytes)] [Subfield 1 if present] [Subfield 2 if present] ...
```

The sub-FSPEC uses FX-bit extension—bit 1 of each octet indicates whether another FSPEC octet follows (same as the main message FSPEC).

**JSON Structure:**

The `contents` array lists subfields in FSPEC bit order. `null` entries mark FX bit positions (every 8th position).

```json
{
  "tag": "Compound",
  "contents": [
    {
      "name": "TC",
      "title": "Time to Conflict",
      "documentation": { "definition": "Time to conflict in seconds", "description": null, "remark": null },
      "rule": {
        "tag": "ContextFree",
        "contents": {
          "tag": "Element",
          "contents": { "bitSize": 24, "rule": { "tag": "ContextFree", "contents": { "tag": "ContentQuantity", "contents": { "lsb": 0.125, "unit": "s", "signedness": { "tag": "Unsigned" } } } } }
        }
      }
    },
    {
      "name": "TCA",
      "title": "Time to Closest Approach",
      "documentation": { "definition": null, "description": null, "remark": null },
      "rule": {
        "tag": "ContextFree",
        "contents": {
          "tag": "Element",
          "contents": { "bitSize": 24, "rule": { /* ... */ } }
        }
      }
    },
    null,
    {
      "name": "CHS",
      "title": "Current Horizontal Separation",
      "rule": { /* ... */ }
    },
    null
  ]
}
```

**Array Position Mapping:**

| Index | Sub-FSPEC Bit | Content |
|-------|---------------|---------|
| 0 | Bit 8 (octet 1) | Subfield 1: TC |
| 1 | Bit 7 (octet 1) | Subfield 2: TCA |
| 2 | Bit 1 (octet 1) | `null` = FX bit |
| 3 | Bit 8 (octet 2) | Subfield 3: CHS |
| 4 | Bit 1 (octet 2) | `null` = FX bit |

**Wire Data Example:**

With subfields TC and CHS present (indices 0 and 3):
```
Sub-FSPEC: 0x81 0x80
  - Octet 1: 0x81 = bit 8 set (TC present), FX=1 (more follows)
  - Octet 2: 0x80 = bit 8 set (CHS present), FX=0 (end)
Subfield TC: 3 bytes
Subfield CHS: N bytes
```

With only TCA present (index 1):
```
Sub-FSPEC: 0x40
  - Octet 1: 0x40 = bit 7 set (TCA present), FX=0 (end)
Subfield TCA: 3 bytes
```

**Key Points:**
- Each non-null element defines an optional subfield with its own variation
- `null` marks FX bit positions (must appear at indices 6, 13, 20, ... for standard 7+1 FSPEC)
- Subfields only appear in the wire data if their presence bit is set
- Subfields can be any variation type: Element, Group, Extended, Repetitive, or nested Compound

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

```json
{
  "name": "SP",
  "title": "Special Purpose Field",
  "rule": {
    "tag": "ContextFree",
    "contents": {
      "tag": "Explicit",
      "contents": {
        "tag": "SpecialPurpose",
        "contents": []
      }
    }
  }
}
```

Inner tags indicate the item type:
- `SpecialPurpose` - Vendor-specific extensions (SP)
- `ReservedExpansion` - Future ASTERIX extensions (RE)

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

**Note:** The JSON format's inner tag (`SpecialPurpose` or `ReservedExpansion`) is metadata only—the wire format and codec handling are identical for both.

## Content Types

Content definitions specify how to interpret field bits.

### ContentRaw

Uninterpreted bits (raw data).

```json
{
  "tag": "ContentRaw",
  "contents": []
}
```

### ContentInteger

Integer value with optional signedness.

```json
{
  "tag": "ContentInteger",
  "contents": {
    "signedness": { "tag": "Unsigned", "contents": [] },
    "constraints": []
  }
}
```

Signedness tags: `Unsigned` or `Signed`.

### ContentTable

Enumeration mapping values to descriptions.

```json
{
  "tag": "ContentTable",
  "contents": [
    [0, "No detection"],
    [1, "Sole primary detection"],
    [2, "Sole secondary detection"],
    [3, "Combined detection"]
  ]
}
```

Each entry is a `[value, description]` pair.

### ContentQuantity

Scaled numeric value with unit.

```json
{
  "tag": "ContentQuantity",
  "contents": {
    "lsb": { "tag": "NumPow", "contents": { "base": 2, "power": -7 } },
    "signedness": { "tag": "Unsigned", "contents": [] },
    "unit": "NM",
    "constraints": [
      { "tag": "GreaterThanOrEqualTo", "contents": { "tag": "NumInt", "contents": 0 } },
      { "tag": "LessThan", "contents": { "tag": "NumInt", "contents": 256 } }
    ]
  }
}
```

| Field | Description |
|-------|-------------|
| `lsb` | Least significant bit value (scale factor) |
| `signedness` | `Unsigned` or `Signed` |
| `unit` | Unit string (e.g., "NM", "ft", "deg", "kt") |
| `constraints` | Optional min/max constraints |

#### LSB Expressions

| Tag | Format | Example | Result |
|-----|--------|---------|--------|
| `NumInt` | `{"tag": "NumInt", "contents": N}` | `{"contents": 25}` | 25 |
| `NumPow` | `{"tag": "NumPow", "contents": {"base": B, "power": P}}` | `{"base": 2, "power": -14}` | 2^-14 |
| `NumDiv` | `{"tag": "NumDiv", "contents": {"numerator": N, "denominator": D}}` | - | N/D |

#### Constraint Types

| Tag | Description |
|-----|-------------|
| `GreaterThanOrEqualTo` | Minimum value (inclusive) |
| `LessThanOrEqualTo` | Maximum value (inclusive) |
| `LessThan` | Maximum value (exclusive) |

### ContentString

String data with encoding specification.

```json
{
  "tag": "ContentString",
  "contents": { "tag": "StringICAO", "contents": [] }
}
```

| Inner Tag | Description |
|-----------|-------------|
| `StringAscii` | Standard ASCII encoding |
| `StringICAO` | ICAO 6-bit character encoding (A-Z, 0-9, space) |
| `StringOctal` | Octal representation (for Mode-3/A codes) |

### ContentBds

BDS (Comm-B Data Selector) register data. Treated as raw data.

```json
{
  "tag": "ContentBds",
  "contents": { /* BDS type info */ }
}
```

## UAP Definition

The User Application Profile maps FSPEC bits to data items.

### Simple UAP

```json
{
  "uap": {
    "tag": "Uap",
    "contents": [
      "010",
      "020",
      "040",
      "070",
      "090",
      "130",
      null,
      null,
      "220",
      "240"
    ]
  }
}
```

- Each string is a data item name from the catalogue
- `null` marks FX bit positions (every 8th entry)
- Items appear in FSPEC bit order

### Multiple UAPs (Conditional)

Some ASTERIX categories use different UAPs depending on message content. This typically occurs when a "Message Type" field determines the structure of remaining data items.

**How It Works:**

1. The codec reads the FSPEC and initial data items
2. Based on a selector condition (typically a field value), it selects the appropriate UAP variant
3. Remaining items are decoded using the selected UAP's FRN mappings

**Named UAP Variants:**

The `Uaps` tag (note the 's') defines multiple named UAP variants:

```json
{
  "uap": {
    "tag": "Uaps",
    "contents": [
      ["plot", ["010", "020", "040", null, "070", "090", null]],
      ["track", ["010", "020", "042", null, "161", "200", null]]
    ]
  }
}
```

Or with explicit structure:

```json
{
  "uap": {
    "tag": "Uaps",
    "contents": {
      "cases": [
        ["plot", ["010", "020", "040", null, "070", "090", null]],
        ["track", ["010", "020", "042", null, "161", "200", null]]
      ]
    }
  }
}
```

**Real-World Example: Message Type Discriminator**

Consider Category 34 (Transmission of Monoradar Service Messages) where different message types have different structures:

```json
{
  "number": 34,
  "title": "Monoradar Service Messages",
  "catalogue": [
    {
      "name": "000",
      "title": "Message Type",
      "rule": {
        "tag": "ContextFree",
        "contents": {
          "tag": "Element",
          "contents": {
            "bitSize": 8,
            "rule": {
              "tag": "ContextFree",
              "contents": {
                "tag": "ContentTable",
                "contents": [
                  [1, "North Marker message"],
                  [2, "Sector Crossing message"],
                  [3, "Geographical Filtering message"],
                  [4, "Jamming Strobe message"]
                ]
              }
            }
          }
        }
      }
    },
    {
      "name": "010",
      "title": "Data Source Identifier",
      "rule": { "tag": "ContextFree", "contents": { "tag": "Group", "contents": [
        {"tag": "Item", "contents": {"name": "SAC", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}},
        {"tag": "Item", "contents": {"name": "SIC", "rule": {"tag": "ContextFree", "contents": {"tag": "Element", "contents": {"bitSize": 8}}}}}
      ]}}
    },
    {
      "name": "020",
      "title": "Sector Number",
      "rule": { "tag": "ContextFree", "contents": { "tag": "Element", "contents": { "bitSize": 8 }}}
    },
    {
      "name": "041",
      "title": "Antenna Rotation Speed",
      "rule": { "tag": "ContextFree", "contents": { "tag": "Element", "contents": { "bitSize": 16 }}}
    }
  ],
  "uap": {
    "tag": "Uaps",
    "contents": [
      ["north_marker", ["010", "000", "030", "020", null]],
      ["sector_crossing", ["010", "000", "030", "041", null]],
      ["geo_filtering", ["010", "000", "030", null]],
      ["jamming_strobe", ["010", "000", "030", "050", null]]
    ]
  }
}
```

**Selection Logic:**

The library processes UAP variants as follows:
1. The first variant becomes the default UAP
2. Additional variants are stored as conditional UAPs
3. During decoding, the codec typically uses the default UAP unless application logic selects a specific variant

**Selector Mechanism (Item/Field-Based):**

For automatic UAP selection during decoding, use the `selector` mechanism with `item` and `field`:

```json
{
  "uap": {
    "tag": "Uaps",
    "contents": {
      "selector": {
        "item": "000",
        "field": "MsgType"
      },
      "uaps": {
        "default_uap": ["010", "000", "030", "020", null],
        "north_marker": ["010", "000", "030", "020", null],
        "sector_crossing": ["010", "000", "030", "041", null]
      },
      "cases": [
        {"value": 1, "uap": "north_marker"},
        {"value": 2, "uap": "sector_crossing"}
      ],
      "default": "default_uap"
    }
  }
}
```

The `selector` specifies which item and field to check. The `cases` array maps field values to UAP names defined in `uaps`. The `default` specifies which UAP to use when no case matches.

**Constraint:** The discriminator item (specified in `selector.item`) must have the same structure in all UAP variants.

**Condition-Based Selection (ByteEquals, BitSet):**

For more complex conditions, use the condition-based format:

```json
{
  "uap": {
    "tag": "Uaps",
    "contents": {
      "uaps": {
        "default_uap": ["010", "000", null],
        "type_a_uap": ["010", "000", "020", null]
      },
      "cases": [
        {
          "condition": {
            "type": "ByteEquals",
            "byte": 4,
            "value": 1,
            "mask": 7
          },
          "uap": "type_a_uap"
        },
        {
          "condition": {
            "type": "BitSet",
            "bit": 3
          },
          "uap": "type_a_uap"
        }
      ],
      "default": "default_uap"
    }
  }
}
```

**Condition Types:**

| Type | Fields | Description |
|------|--------|-------------|
| `ByteEquals` | `byte`, `value`, `mask` (optional) | Check if (byte & mask) == value. `byte` is 1-based position from start of data block. |
| `BitSet` | `bit` | Check if FSPEC bit N is set. `bit` is 1-based FRN number. |
| `ItemEquals` | `item`, `field`, `value` | Check if item field equals value |

**Library Handling:**

The library stores named variants in `conditional_uaps` with:
- `name` - Variant identifier (e.g., "plot", "track", "north_marker")
- `entries` - UAP entry list for this variant
- `condition` - Condition for selecting this UAP (`ByteEquals`, `BitSet`, `ItemEquals`, or `None`)

During decoding, the codec evaluates conditions in order and uses the first matching UAP. If no condition matches, the default UAP is used.

## Complete Example

```json
{
  "categories": [
    {
      "number": 1,
      "title": "Transmission of Monoradar Data Target Reports",
      "edition": { "major": 1, "minor": 2 },
      "date": { "day": 1, "month": 8, "year": 2011 },
      "preamble": "Surveillance data exchange.\n",
      "catalogue": [
        {
          "name": "010",
          "title": "Data Source Identifier",
          "documentation": {
            "definition": "Identification of the radar station.",
            "description": null,
            "remark": null
          },
          "rule": {
            "tag": "ContextFree",
            "contents": {
              "tag": "Group",
              "contents": [
                {
                  "tag": "Item",
                  "contents": {
                    "name": "SAC",
                    "title": "System Area Code",
                    "documentation": { "definition": null, "description": null, "remark": null },
                    "rule": {
                      "tag": "ContextFree",
                      "contents": {
                        "tag": "Element",
                        "contents": {
                          "bitSize": 8,
                          "rule": {
                            "tag": "ContextFree",
                            "contents": { "tag": "ContentRaw", "contents": [] }
                          }
                        }
                      }
                    }
                  }
                },
                {
                  "tag": "Item",
                  "contents": {
                    "name": "SIC",
                    "title": "System Identification Code",
                    "documentation": { "definition": null, "description": null, "remark": null },
                    "rule": {
                      "tag": "ContextFree",
                      "contents": {
                        "tag": "Element",
                        "contents": {
                          "bitSize": 8,
                          "rule": {
                            "tag": "ContextFree",
                            "contents": { "tag": "ContentRaw", "contents": [] }
                          }
                        }
                      }
                    }
                  }
                }
              ]
            }
          }
        },
        {
          "name": "040",
          "title": "Measured Position in Polar Coordinates",
          "documentation": {
            "definition": "Measured position in local polar coordinates.",
            "description": null,
            "remark": null
          },
          "rule": {
            "tag": "ContextFree",
            "contents": {
              "tag": "Group",
              "contents": [
                {
                  "tag": "Item",
                  "contents": {
                    "name": "RHO",
                    "title": "Range",
                    "documentation": { "definition": null, "description": null, "remark": null },
                    "rule": {
                      "tag": "ContextFree",
                      "contents": {
                        "tag": "Element",
                        "contents": {
                          "bitSize": 16,
                          "rule": {
                            "tag": "ContextFree",
                            "contents": {
                              "tag": "ContentQuantity",
                              "contents": {
                                "constraints": [],
                                "lsb": { "tag": "NumPow", "contents": { "base": 2, "power": -7 } },
                                "signedness": { "tag": "Unsigned", "contents": [] },
                                "unit": "NM"
                              }
                            }
                          }
                        }
                      }
                    }
                  }
                },
                {
                  "tag": "Item",
                  "contents": {
                    "name": "THETA",
                    "title": "Azimuth",
                    "documentation": { "definition": null, "description": null, "remark": null },
                    "rule": {
                      "tag": "ContextFree",
                      "contents": {
                        "tag": "Element",
                        "contents": {
                          "bitSize": 16,
                          "rule": {
                            "tag": "ContextFree",
                            "contents": {
                              "tag": "ContentQuantity",
                              "contents": {
                                "constraints": [],
                                "lsb": { "tag": "NumPow", "contents": { "base": 2, "power": -16 } },
                                "signedness": { "tag": "Unsigned", "contents": [] },
                                "unit": "°"
                              }
                            }
                          }
                        }
                      }
                    }
                  }
                }
              ]
            }
          }
        }
      ],
      "uap": {
        "tag": "Uap",
        "contents": [ "010", "020", "040", "070", "090", "130", null, null ]
      }
    }
  ]
}
```

## Loading JSON Specifications

```cpp
#include <sentrix/sentrix.hpp>

// Load from file (auto-detects format)
auto specs = sentrix::spec::SpecLoader::loadFile("my_category.json");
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
auto codecs = sentrix::spec::SpecLoader::loadCodecs("my_category.json");
if (codecs) {
    for (auto& codec : *codecs) {
        sentrix::codec::CategoryRegistry::instance().registerCodec(std::move(codec));
    }
}
```

## See Also

- [XML Specification Format](spec-format-xml.md) - Alternative XML format
- [Codecs](codecs.md) - Working with codecs and custom specifications
- [Simulator](simulator.md) - Testing with custom specifications
