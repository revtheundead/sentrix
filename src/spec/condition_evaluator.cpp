// SPDX-License-Identifier: MIT
// SENTRIX - Condition Evaluator Implementation

#include <sentrix/spec/condition_evaluator.hpp>
#include <sentrix/codec/field_id.hpp>
#include <algorithm>

namespace sentrix::spec {

namespace {

/// Helper to extract int64_t from a FieldValue
static std::optional<int64_t> extractInt64(const FieldValue& fv) {
    if (auto* v = fv.get<uint64_t>()) return static_cast<int64_t>(*v);
    if (auto* v = fv.get<int64_t>()) return *v;
    if (auto* v = fv.get<double>()) return static_cast<int64_t>(*v);
    return std::nullopt;
}

} // anonymous namespace

bool ConditionEvaluator::evaluate(
    const ItemCondition& condition,
    const DecodedItems& decoded_items)
{
    switch (condition.type) {
        case ConditionType::None:
            return true;  // No condition = always true

        case ConditionType::FieldEquals:
            return evaluateFieldEquals(condition, decoded_items);

        case ConditionType::FieldIn:
            return evaluateFieldIn(condition, decoded_items);

        case ConditionType::FieldRange:
            return evaluateFieldRange(condition, decoded_items);

        case ConditionType::FieldBitSet:
            return evaluateFieldBitSet(condition, decoded_items);

        case ConditionType::And:
            return std::ranges::all_of(condition.sub_conditions,
                [&](const auto& sub) { return evaluate(sub, decoded_items); });

        case ConditionType::Or:
            return std::ranges::any_of(condition.sub_conditions,
                [&](const auto& sub) { return evaluate(sub, decoded_items); });

        case ConditionType::Not:
            if (condition.sub_conditions.empty()) {
                return false;  // Empty Not = false (nothing to negate)
            }
            return !evaluate(condition.sub_conditions.front(), decoded_items);
    }

    return false;  // Unknown condition type
}

std::optional<int64_t> ConditionEvaluator::getFieldValue(
    const FieldReference& ref,
    const DecodedItems& decoded_items)
{
    // Find the item by number
    auto it = decoded_items.find(ref.item_number);
    if (it == decoded_items.end() || it->second == nullptr) {
        return std::nullopt;
    }

    const auto& item = *it->second;

    if (ref.path.empty()) {
        return std::nullopt;
    }

    // Simple path: single field name
    if (ref.path.size() == 1) {
        codec::FieldId fid = codec::fieldId(ref.path[0]);
        auto field_it = item.fields.find(fid);
        if (field_it == item.fields.end()) {
            return std::nullopt;
        }

        return extractInt64(field_it->second);
    }

    // Nested path (e.g., ["IAS", "IM"]) - compound items store fields with prefixed names
    // For example, a field path ["IAS", "IM"] is stored as "IAS.IM" in the fields map

    // Build prefixed name (e.g., "IAS.IM" from ["IAS", "IM"])
    std::string prefixed_name;
    for (size_t i = 0; i < ref.path.size(); ++i) {
        if (i > 0) prefixed_name += '.';
        prefixed_name += ref.path[i];
    }

    codec::FieldId fid = codec::fieldId(prefixed_name);
    auto field_it = item.fields.find(fid);
    if (field_it != item.fields.end()) {
        return extractInt64(field_it->second);
    }

    // Fallback: try last path element only (for simple subfield references)
    codec::FieldId last_fid = codec::fieldId(ref.path.back());
    field_it = item.fields.find(last_fid);
    if (field_it != item.fields.end()) {
        return extractInt64(field_it->second);
    }

    return std::nullopt;
}

bool ConditionEvaluator::evaluateFieldEquals(
    const ItemCondition& cond,
    const DecodedItems& items)
{
    auto value = getFieldValue(cond.field_ref, items);
    return value.has_value() && *value == cond.equals_value;
}

bool ConditionEvaluator::evaluateFieldIn(
    const ItemCondition& cond,
    const DecodedItems& items)
{
    auto value = getFieldValue(cond.field_ref, items);
    if (!value) {
        return false;
    }
    return std::ranges::find(cond.in_values, *value) != cond.in_values.end();
}

bool ConditionEvaluator::evaluateFieldRange(
    const ItemCondition& cond,
    const DecodedItems& items)
{
    auto value = getFieldValue(cond.field_ref, items);
    return value.has_value() &&
           *value >= cond.range_min &&
           *value <= cond.range_max;
}

bool ConditionEvaluator::evaluateFieldBitSet(
    const ItemCondition& cond,
    const DecodedItems& items)
{
    auto value = getFieldValue(cond.field_ref, items);
    return value.has_value() &&
           (static_cast<uint64_t>(*value) & cond.bit_mask) != 0;
}

} // namespace sentrix::spec
