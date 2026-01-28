// SPDX-License-Identifier: MIT
// SENTRIX - Specification Types

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sentrix::spec {

// ============================================================================
// Specification Format
// ============================================================================

/// Supported specification file formats
enum class SpecFormat {
    Auto,           ///< Auto-detect from content/extension
    AsterixJson,    ///< JSON format (from asterix-specs)
    AsterixXml      ///< XML format
};

/// Convert SpecFormat to string
[[nodiscard]] inline constexpr const char* toString(SpecFormat format) noexcept {
    switch (format) {
        case SpecFormat::Auto: return "Auto";
        case SpecFormat::AsterixJson: return "AsterixJson";
        case SpecFormat::AsterixXml: return "AsterixXml";
    }
    return "Unknown";
}

// ============================================================================
// Field Content Types
// ============================================================================

/// How to interpret field bits
enum class ContentType {
    Raw,            ///< Uninterpreted bits
    Unsigned,       ///< Unsigned integer
    Signed,         ///< Signed integer (two's complement)
    Quantity,       ///< Scaled numeric (float) with LSB
    Table,          ///< Enumeration with value mapping
    String,         ///< ASCII string
    StringICAO,     ///< ICAO 6-bit character encoding
    StringOctal     ///< Octal representation
};

// ============================================================================
// Variation Types
// ============================================================================

/// ASTERIX data item structure types
enum class VariationType {
    Element,        ///< Single field
    Group,          ///< Sequence of fields
    Extended,       ///< FX-bit continuation pattern
    Repetitive,     ///< Count-prefixed repeated items
    Compound,       ///< Sub-FSPEC with optional subfields
    Explicit        ///< Length-prefixed raw data
};

/// Convert VariationType to string
[[nodiscard]] inline constexpr const char* toString(VariationType type) noexcept {
    switch (type) {
        case VariationType::Element: return "Element";
        case VariationType::Group: return "Group";
        case VariationType::Extended: return "Extended";
        case VariationType::Repetitive: return "Repetitive";
        case VariationType::Compound: return "Compound";
        case VariationType::Explicit: return "Explicit";
    }
    return "Unknown";
}

// ============================================================================
// Conditional Item Variation Types
// ============================================================================

/// Reference to a field in a previously-decoded item
struct FieldReference {
    uint16_t item_number = 0;           ///< Item containing the field (e.g., 80 for I080)
    std::vector<std::string> path;      ///< Path to field (e.g., {"IM"} or {"IAS", "IM"})

    /// Parse from string like "080/IM" or "380/IAS/IM"
    static std::optional<FieldReference> parse(std::string_view ref_str);

    /// Convert to string for debugging
    [[nodiscard]] std::string toString() const;

    /// Check if reference is valid (item 0 is valid, e.g., I000 Message Type)
    [[nodiscard]] bool isValid() const noexcept { return !path.empty(); }
};

/// Condition types for selecting variations
enum class ConditionType {
    None,           ///< No condition (always true)
    FieldEquals,    ///< field == value
    FieldIn,        ///< field in {value1, value2, ...}
    FieldRange,     ///< min <= field <= max
    FieldBitSet,    ///< (field & mask) != 0
    And,            ///< All sub-conditions must be true
    Or,             ///< Any sub-condition must be true
    Not             ///< Negate sub-condition
};

/// A condition for selecting a variation
struct ItemCondition {
    ConditionType type = ConditionType::None;

    // For field-based conditions
    FieldReference field_ref;

    // For FieldEquals
    int64_t equals_value = 0;

    // For FieldIn
    std::vector<int64_t> in_values;

    // For FieldRange
    int64_t range_min = 0;
    int64_t range_max = 0;

    // For FieldBitSet
    uint64_t bit_mask = 0;

    // For And/Or/Not - sub-conditions
    std::vector<ItemCondition> sub_conditions;

    /// Check if this condition is always true (no condition)
    [[nodiscard]] bool isAlwaysTrue() const noexcept { return type == ConditionType::None; }

    // Factory methods
    static ItemCondition none();
    static ItemCondition fieldEquals(FieldReference ref, int64_t value);
    static ItemCondition fieldIn(FieldReference ref, std::vector<int64_t> values);
    static ItemCondition fieldRange(FieldReference ref, int64_t min, int64_t max);
    static ItemCondition fieldBitSet(FieldReference ref, uint64_t mask);
    static ItemCondition andCondition(std::vector<ItemCondition> subs);
    static ItemCondition orCondition(std::vector<ItemCondition> subs);
    static ItemCondition notCondition(ItemCondition sub);
};

} // namespace sentrix::spec
