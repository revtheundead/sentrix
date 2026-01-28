// SPDX-License-Identifier: MIT
// SENTRIX - Specification Document

#pragma once

#include <sentrix/core/types.hpp>
#include <sentrix/spec/spec_types.hpp>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace sentrix::spec {

// ============================================================================
// Forward Declarations
// ============================================================================

struct ItemVariation;

// ============================================================================
// Field Content
// ============================================================================

/// Field content interpretation and parameters
struct FieldContent {
    ContentType type = ContentType::Raw;

    // For Quantity (scaled numeric)
    double lsb = 1.0;               ///< Least significant bit value
    std::string unit;               ///< Unit string (e.g., "deg", "ft", "kt")
    bool is_signed = false;         ///< Whether the raw value is signed
    std::optional<double> min_value;
    std::optional<double> max_value;
    bool max_exclusive = false;     ///< If true, max_value is exclusive (LessThan vs LessThanOrEqualTo)

    // For Table (enumeration)
    std::vector<std::pair<int64_t, std::string>> table_values;

    // Default constructor
    FieldContent() = default;

    // Constructor from ContentType
    explicit FieldContent(ContentType t) : type(t) {}

    // Convenience constructors
    static FieldContent raw() { return FieldContent{ContentType::Raw}; }

    static FieldContent unsigned_int() {
        FieldContent c;
        c.type = ContentType::Unsigned;
        return c;
    }

    static FieldContent signed_int() {
        FieldContent c;
        c.type = ContentType::Signed;
        return c;
    }

    static FieldContent quantity(double lsb_value, std::string_view unit_str = "",
                                  bool signed_val = false) {
        FieldContent c;
        c.type = ContentType::Quantity;
        c.lsb = lsb_value;
        c.unit = unit_str;
        c.is_signed = signed_val;
        return c;
    }

    static FieldContent string() {
        return FieldContent{ContentType::String};
    }

    static FieldContent icao_string() {
        return FieldContent{ContentType::StringICAO};
    }
};

// ============================================================================
// Field Specification
// ============================================================================

/// Single field within a data item
struct FieldSpec {
    std::string name;               ///< Field name (e.g., "SAC", "LAT")
    std::string title;              ///< Human-readable title
    uint16_t bit_size = 0;          ///< Size in bits
    bool is_spare = false;          ///< Whether this is a spare (unused) field
    bool is_fx = false;             ///< Whether this is an FX (extension) bit
    uint8_t presence_index = 0;     ///< For Compound: which subfield this bit indicates (1-indexed, 0=none)
    FieldContent content;           ///< How to interpret the bits

    // Default constructor
    FieldSpec() = default;

    // Convenience constructor
    FieldSpec(std::string_view field_name, uint16_t bits,
              FieldContent field_content = FieldContent::raw())
        : name(field_name), bit_size(bits), content(std::move(field_content)) {}

    // Create a spare field
    static FieldSpec spare(uint16_t bits) {
        FieldSpec f;
        f.name = "spare";
        f.bit_size = bits;
        f.is_spare = true;
        return f;
    }

    // Create an FX bit
    static FieldSpec fx() {
        FieldSpec f;
        f.name = "FX";
        f.bit_size = 1;
        f.is_fx = true;
        return f;
    }
};

// ============================================================================
// Sub-Item (for Group, Compound)
// ============================================================================

/// Item within a compound or group structure
struct SubItem {
    std::string name;               ///< Sub-item name
    std::string title;              ///< Human-readable title
    bool is_spare = false;          ///< Whether this is a spare subfield
    std::unique_ptr<ItemVariation> variation;

    // Default constructor
    SubItem() = default;

    // Move constructor and assignment
    SubItem(SubItem&&) noexcept = default;
    SubItem& operator=(SubItem&&) noexcept = default;

    // No copy (due to unique_ptr)
    SubItem(const SubItem&) = delete;
    SubItem& operator=(const SubItem&) = delete;

    // Deep copy helper
    [[nodiscard]] SubItem clone() const;
};

// ============================================================================
// Item Variation
// ============================================================================

/// Data item structure variation
struct ItemVariation {
    VariationType type = VariationType::Element;

    // For Element - single field
    uint16_t bit_size = 0;
    FieldContent content;

    // For Group - sequence of fields
    std::vector<FieldSpec> fields;

    // For Group, Extended - sequence of sub-items (used when items have nested structure)
    std::vector<SubItem> items;

    // For Extended - primary octet fields followed by extension octets
    // Each extension is a set of fields for one octet (7 bits + FX)
    std::vector<std::vector<FieldSpec>> extensions;

    // For Repetitive
    uint8_t counter_bits = 8;       ///< Bits for repetition count (usually 8)
    uint16_t repetitive_item_size = 0;  ///< Size of each repeated item in bits
    std::unique_ptr<ItemVariation> repeated_item;

    // For Compound - subfield definitions (indexed by sub-FRN)
    std::vector<SubItem> subfields;

    // Default constructor
    ItemVariation() = default;

    // Move constructor and assignment
    ItemVariation(ItemVariation&&) noexcept = default;
    ItemVariation& operator=(ItemVariation&&) noexcept = default;

    // No copy (due to unique_ptr)
    ItemVariation(const ItemVariation&) = delete;
    ItemVariation& operator=(const ItemVariation&) = delete;

    // Deep copy helper
    [[nodiscard]] ItemVariation clone() const;

    // Convenience factory methods
    static ItemVariation element(uint16_t bits, FieldContent content = FieldContent::raw());
    static ItemVariation group(std::vector<FieldSpec> fields);
    static ItemVariation extended(std::vector<FieldSpec> primary,
                                   std::vector<std::vector<FieldSpec>> exts = {});
    static ItemVariation repetitive(uint16_t item_size_bits,
                                     std::vector<FieldSpec> item_fields);
    static ItemVariation compound(std::vector<SubItem> subs);
    static ItemVariation explicit_item();
};

// ============================================================================
// Conditional Variation
// ============================================================================

/// A variation with its selection condition
struct ConditionalVariation {
    ItemCondition condition;
    ItemVariation variation;

    ConditionalVariation() = default;
    ConditionalVariation(ConditionalVariation&&) noexcept = default;
    ConditionalVariation& operator=(ConditionalVariation&&) noexcept = default;

    // No copy (due to ItemVariation with unique_ptr)
    ConditionalVariation(const ConditionalVariation&) = delete;
    ConditionalVariation& operator=(const ConditionalVariation&) = delete;

    [[nodiscard]] ConditionalVariation clone() const;
};

// ============================================================================
// Data Item Specification
// ============================================================================

/// Complete data item definition
struct DataItemSpec {
    uint16_t number = 0;            ///< Item number (e.g., 10, 40, 130)
    std::string name;               ///< Short name (e.g., "I010", "I040")
    std::string title;              ///< Human-readable title
    std::string definition;         ///< Technical definition
    std::string remark;             ///< Additional notes
    bool mandatory = false;         ///< Whether this item is mandatory

    ItemVariation variation;        ///< Default structure definition
    std::vector<ConditionalVariation> conditional_variations;  ///< Conditional variations

    /// Check if this item has conditional variations
    [[nodiscard]] bool hasConditionalVariations() const noexcept {
        return !conditional_variations.empty();
    }

    // Default constructor
    DataItemSpec() = default;

    // Move constructor and assignment
    DataItemSpec(DataItemSpec&&) noexcept = default;
    DataItemSpec& operator=(DataItemSpec&&) noexcept = default;

    // No copy (due to ItemVariation)
    DataItemSpec(const DataItemSpec&) = delete;
    DataItemSpec& operator=(const DataItemSpec&) = delete;

    // Deep copy helper
    [[nodiscard]] DataItemSpec clone() const;
};

// ============================================================================
// UAP Entry
// ============================================================================

/// User Application Profile entry (FRN to item mapping)
struct UapEntry {
    uint8_t frn = 0;                ///< Field Reference Number (1-based)
    std::optional<uint16_t> item;   ///< Item number, nullopt for FX/spare position
    bool is_spare = false;          ///< Whether this is a spare (reserved) position

    UapEntry() = default;
    UapEntry(uint8_t f, uint16_t i) : frn(f), item(i) {}

    /// Create an FX (extension indicator) position
    static UapEntry fx(uint8_t f) { return UapEntry{f, std::nullopt, false}; }

    /// Create a spare (reserved for future use) position
    static UapEntry spare(uint8_t f) { return UapEntry{f, std::nullopt, true}; }

private:
    UapEntry(uint8_t f, std::nullopt_t, bool spare) : frn(f), item(std::nullopt), is_spare(spare) {}
};

/// Condition for selecting a UAP variant
struct UapCondition {
    /// Condition type
    enum class Type {
        None,           ///< Default UAP (no condition)
        BitSet,         ///< Use if specific FSPEC bit is set
        ByteEquals,     ///< Use if specific byte equals value (optionally masked)
        ItemEquals      ///< Use if specific item field equals value
    };

    Type type = Type::None;
    uint8_t bit_number = 0;         ///< For BitSet: which FSPEC bit (1-based)
    uint8_t byte_number = 0;        ///< For ByteEquals: which byte (1-based)
    uint8_t byte_value = 0;         ///< For ByteEquals: expected value
    uint8_t byte_mask = 0xFF;       ///< For ByteEquals: mask to apply before comparison

    // For ItemEquals: select UAP based on item field value
    uint16_t item_number = 0;       ///< Item number containing discriminator field (e.g., 0 for I000)
    std::string field_name;         ///< Field name within item (e.g., "TYP", "MsgType")
    int64_t field_value = 0;        ///< Expected field value

    /// Check if this is the default (unconditional) UAP
    [[nodiscard]] bool isDefault() const { return type == Type::None; }

    /// Create default (unconditional) condition
    static UapCondition none() { return UapCondition{}; }

    /// Create bit-set condition
    static UapCondition bitSet(uint8_t bit) {
        UapCondition c;
        c.type = Type::BitSet;
        c.bit_number = bit;
        return c;
    }

    /// Create byte-equals condition (with optional mask)
    static UapCondition byteEquals(uint8_t byte_nr, uint8_t value, uint8_t mask = 0xFF) {
        UapCondition c;
        c.type = Type::ByteEquals;
        c.byte_number = byte_nr;
        c.byte_value = value;
        c.byte_mask = mask;
        return c;
    }

    /// Create item-equals condition
    static UapCondition itemEquals(uint16_t item, std::string_view field, int64_t value) {
        UapCondition c;
        c.type = Type::ItemEquals;
        c.item_number = item;
        c.field_name = field;
        c.field_value = value;
        return c;
    }
};

/// A UAP variant with optional condition
struct ConditionalUap {
    std::string name;               ///< Variant name (e.g., "plot", "track")
    UapCondition condition;
    std::vector<UapEntry> entries;

    ConditionalUap() = default;

    /// Construct with entries only (no name, no condition)
    explicit ConditionalUap(std::vector<UapEntry> e)
        : condition(UapCondition::none()), entries(std::move(e)) {}

    /// Construct with condition and entries (no name) - used by XML parser
    ConditionalUap(UapCondition c, std::vector<UapEntry> e)
        : condition(c), entries(std::move(e)) {}

    /// Construct with name and entries (no condition) - used by JSON parser
    ConditionalUap(std::string n, std::vector<UapEntry> e)
        : name(std::move(n)), condition(UapCondition::none()), entries(std::move(e)) {}

    /// Construct with name, condition, and entries (full)
    ConditionalUap(std::string n, UapCondition c, std::vector<UapEntry> e)
        : name(std::move(n)), condition(c), entries(std::move(e)) {}
};

// ============================================================================
// Specification Document
// ============================================================================

/// Complete ASTERIX category specification
struct SpecDocument {
    // Metadata
    uint8_t category = 0;           ///< Category number (e.g., 21, 48)
    Version edition;                ///< Edition/version
    std::string title;              ///< Category title
    std::string preamble;           ///< Description/preamble

    // Data items indexed by item number
    std::unordered_map<uint16_t, DataItemSpec> items;

    // UAP definition (ordered list of FRN -> item mappings)
    // The default UAP (used when no conditional UAPs match)
    std::vector<UapEntry> uap;

    // Conditional UAPs (for categories with multiple UAP variants)
    // These are checked in order; first matching condition wins
    std::vector<ConditionalUap> conditional_uaps;

    // Source information (for debugging/logging)
    SpecFormat source_format = SpecFormat::Auto;
    std::string source_path;

    // Default constructor
    SpecDocument() = default;

    // Move constructor and assignment
    SpecDocument(SpecDocument&&) noexcept = default;
    SpecDocument& operator=(SpecDocument&&) noexcept = default;

    // No copy (due to DataItemSpec)
    SpecDocument(const SpecDocument&) = delete;
    SpecDocument& operator=(const SpecDocument&) = delete;

    // Deep copy helper
    [[nodiscard]] SpecDocument clone() const;

    // ========================================================================
    // Accessors
    // ========================================================================

    /// Get item by number (nullptr if not found)
    [[nodiscard]] const DataItemSpec* getItem(uint16_t number) const {
        auto it = items.find(number);
        return it != items.end() ? &it->second : nullptr;
    }

    /// Get item by FRN (nullptr if not found)
    /// Searches both the default UAP and all conditional UAPs
    [[nodiscard]] const DataItemSpec* getItemByFrn(uint8_t frn) const {
        // Check default UAP first
        for (const auto& entry : uap) {
            if (entry.frn == frn && entry.item.has_value()) {
                return getItem(*entry.item);
            }
        }
        // Check conditional UAPs
        for (const auto& cuap : conditional_uaps) {
            for (const auto& entry : cuap.entries) {
                if (entry.frn == frn && entry.item.has_value()) {
                    return getItem(*entry.item);
                }
            }
        }
        return nullptr;
    }

    /// Check if an item exists
    [[nodiscard]] bool hasItem(uint16_t number) const {
        return items.contains(number);
    }

    /// Get the FRN for an item number (0 if not in UAP)
    /// Searches both the default UAP and all conditional UAPs
    [[nodiscard]] uint8_t getFrnForItem(uint16_t number) const {
        // Check default UAP first
        for (const auto& entry : uap) {
            if (entry.item.has_value() && *entry.item == number) {
                return entry.frn;
            }
        }
        // Check conditional UAPs
        for (const auto& cuap : conditional_uaps) {
            for (const auto& entry : cuap.entries) {
                if (entry.item.has_value() && *entry.item == number) {
                    return entry.frn;
                }
            }
        }
        return 0;
    }
};

// ============================================================================
// Specification Overrides (for profile customization)
// ============================================================================

/// Override action for an item
struct ItemOverride {
    enum class Action { Replace, Modify, Disable };

    uint16_t item_number = 0;
    Action action = Action::Replace;

    // For Replace/Modify
    std::optional<std::string> new_name;
    std::unique_ptr<ItemVariation> new_variation;

    ItemOverride() = default;
    ItemOverride(ItemOverride&&) noexcept = default;
    ItemOverride& operator=(ItemOverride&&) noexcept = default;
};

/// Item to add to a specification
struct ItemAddition {
    DataItemSpec item;
    uint8_t frn = 0;                ///< Where to insert in UAP
};

/// Profile overrides for customizing a base specification
struct SpecOverrides {
    std::string profile_name;
    std::string description;

    std::vector<ItemOverride> overrides;
    std::vector<uint16_t> disabled_items;
    std::vector<ItemAddition> additions;

    SpecOverrides() = default;
    SpecOverrides(SpecOverrides&&) noexcept = default;
    SpecOverrides& operator=(SpecOverrides&&) noexcept = default;
};

} // namespace sentrix::spec
