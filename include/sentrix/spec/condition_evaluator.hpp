// SPDX-License-Identifier: MIT
// SENTRIX - Condition Evaluator for Conditional Item Variations

#pragma once

#include <sentrix/spec/spec_types.hpp>
#include <sentrix/codec/data_item.hpp>
#include <cstdint>
#include <optional>
#include <unordered_map>

namespace sentrix::spec {

/// Evaluates ItemCondition against previously decoded items
class ConditionEvaluator {
public:
    /// Map of item number to parsed data item (uses pointers to avoid copying)
    using DecodedItems = std::unordered_map<uint16_t, const codec::ParsedDataItem*>;

    /// Evaluate a condition against decoded items
    /// @param condition The condition to evaluate
    /// @param decoded_items Map of item number to parsed data item
    /// @return true if condition is satisfied, false otherwise
    [[nodiscard]] static bool evaluate(
        const ItemCondition& condition,
        const DecodedItems& decoded_items);

    /// Get field value from decoded items using a field reference
    /// @param ref The field reference (item number + field path)
    /// @param decoded_items Map of item number to parsed data item
    /// @return The field value as int64_t if found, nullopt otherwise
    [[nodiscard]] static std::optional<int64_t> getFieldValue(
        const FieldReference& ref,
        const DecodedItems& decoded_items);

private:
    /// Evaluate field equals condition
    [[nodiscard]] static bool evaluateFieldEquals(
        const ItemCondition& cond,
        const DecodedItems& items);

    /// Evaluate field in condition
    [[nodiscard]] static bool evaluateFieldIn(
        const ItemCondition& cond,
        const DecodedItems& items);

    /// Evaluate field range condition
    [[nodiscard]] static bool evaluateFieldRange(
        const ItemCondition& cond,
        const DecodedItems& items);

    /// Evaluate field bit set condition
    [[nodiscard]] static bool evaluateFieldBitSet(
        const ItemCondition& cond,
        const DecodedItems& items);
};

} // namespace sentrix::spec
