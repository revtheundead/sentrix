// SPDX-License-Identifier: MIT
// SENTRIX - Conditional Field Selection for Coded Categories

#pragma once

#include <sentrix/core/types.hpp>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sentrix::codec {

// Forward declaration
class ParseContext;

// ============================================================================
// CodecFieldRef: Reference to a field in a previously-decoded item
// ============================================================================

/// Reference to a field in a previously-decoded item.
/// Used to check conditions based on fields from earlier items in the message.
struct CodecFieldRef {
    DataItemNumber item;              ///< Item containing the field
    std::vector<std::string> path;    ///< Path to field (e.g., {"IM"} or {"IAS", "IM"})

    CodecFieldRef() : item(di(0)) {}
    CodecFieldRef(DataItemNumber num, std::vector<std::string> p)
        : item(num), path(std::move(p)) {}

    /// Create a reference to a simple field
    /// @param item_num The data item number (e.g., di(20))
    /// @param field_name The field name (e.g., "MsgType")
    static CodecFieldRef field(DataItemNumber item_num, std::string_view field_name) {
        return CodecFieldRef(item_num, {std::string(field_name)});
    }

    /// Create a reference to a nested field
    /// @param item_num The data item number
    /// @param path_parts Path components (e.g., {"IAS", "IM"})
    static CodecFieldRef nested(DataItemNumber item_num,
                                 std::initializer_list<std::string_view> path_parts) {
        std::vector<std::string> path;
        path.reserve(path_parts.size());
        for (auto part : path_parts) {
            path.emplace_back(part);
        }
        return CodecFieldRef(item_num, std::move(path));
    }

    /// Check if the reference is valid (non-empty path)
    [[nodiscard]] bool isValid() const noexcept {
        return !path.empty();
    }
};

// ============================================================================
// ConditionType: Types of conditions for selecting field variations
// ============================================================================

/// Types of conditions for selecting field variations.
/// These match the condition types in the spec-based system.
enum class ConditionType {
    None,           ///< No condition (always true) - default variation
    FieldEquals,    ///< field == value
    FieldIn,        ///< field in {value1, value2, ...}
    FieldRange,     ///< min <= field <= max
    FieldBitSet,    ///< (field & mask) != 0
    And,            ///< All sub-conditions true
    Or,             ///< Any sub-condition true
    Not             ///< Negate sub-condition
};

// ============================================================================
// ItemCondition: A condition for selecting a field variation
// ============================================================================

/// A condition for selecting a field variation.
/// Conditions are evaluated against the ParseContext to determine which
/// field set to use for parsing/encoding a data item.
struct ItemCondition {
    ConditionType type = ConditionType::None;

    CodecFieldRef field_ref;
    int64_t equals_value = 0;
    std::vector<int64_t> in_values;
    int64_t range_min = 0;
    int64_t range_max = 0;
    uint64_t bit_mask = 0;
    std::vector<ItemCondition> sub_conditions;

    // ========================================================================
    // Factory methods for creating conditions
    // ========================================================================

    /// Create a condition that always evaluates to true (no condition)
    static ItemCondition none() {
        ItemCondition c;
        c.type = ConditionType::None;
        return c;
    }

    /// Create a field equality condition
    /// @param ref Reference to the field to check
    /// @param value The value to compare against
    static ItemCondition fieldEquals(CodecFieldRef ref, int64_t value) {
        ItemCondition c;
        c.type = ConditionType::FieldEquals;
        c.field_ref = std::move(ref);
        c.equals_value = value;
        return c;
    }

    /// Create a field-in-set condition
    /// @param ref Reference to the field to check
    /// @param values Set of values to check membership
    static ItemCondition fieldIn(CodecFieldRef ref, std::vector<int64_t> values) {
        ItemCondition c;
        c.type = ConditionType::FieldIn;
        c.field_ref = std::move(ref);
        c.in_values = std::move(values);
        return c;
    }

    /// Create a field range condition (inclusive)
    /// @param ref Reference to the field to check
    /// @param min Minimum value (inclusive)
    /// @param max Maximum value (inclusive)
    static ItemCondition fieldRange(CodecFieldRef ref, int64_t min, int64_t max) {
        ItemCondition c;
        c.type = ConditionType::FieldRange;
        c.field_ref = std::move(ref);
        c.range_min = min;
        c.range_max = max;
        return c;
    }

    /// Create a bit mask condition
    /// @param ref Reference to the field to check
    /// @param mask Bit mask to apply
    static ItemCondition fieldBitSet(CodecFieldRef ref, uint64_t mask) {
        ItemCondition c;
        c.type = ConditionType::FieldBitSet;
        c.field_ref = std::move(ref);
        c.bit_mask = mask;
        return c;
    }

    /// Create an AND condition (all sub-conditions must be true)
    /// @param subs Vector of sub-conditions
    static ItemCondition andCondition(std::vector<ItemCondition> subs) {
        ItemCondition c;
        c.type = ConditionType::And;
        c.sub_conditions = std::move(subs);
        return c;
    }

    /// Create an OR condition (any sub-condition must be true)
    /// @param subs Vector of sub-conditions
    static ItemCondition orCondition(std::vector<ItemCondition> subs) {
        ItemCondition c;
        c.type = ConditionType::Or;
        c.sub_conditions = std::move(subs);
        return c;
    }

    /// Create a NOT condition (negates the sub-condition)
    /// @param sub The condition to negate
    static ItemCondition notCondition(ItemCondition sub) {
        ItemCondition c;
        c.type = ConditionType::Not;
        c.sub_conditions.push_back(std::move(sub));
        return c;
    }

    // ========================================================================
    // Evaluation
    // ========================================================================

    /// Evaluate this condition against a parse context.
    /// @param ctx The parse context containing previously parsed items
    /// @return true if the condition is satisfied, false otherwise
    [[nodiscard]] bool evaluate(const ParseContext& ctx) const;
};

} // namespace sentrix::codec
