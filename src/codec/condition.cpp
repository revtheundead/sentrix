// SPDX-License-Identifier: MIT
// SENTRIX - Conditional Field Selection Implementation

#include <sentrix/codec/condition.hpp>
#include <sentrix/codec/data_item.hpp>
#include <algorithm>

namespace sentrix::codec {

namespace {

/// Get field value from parse context using a CodecFieldRef.
/// Returns nullopt if the field is not found or is not a numeric type.
std::optional<int64_t> getFieldValue(const ParseContext& ctx, const CodecFieldRef& ref) {
    if (!ref.isValid()) {
        return std::nullopt;
    }

    // Get the parsed item
    const auto* item = ctx.getItemByNumber(ref.item);
    if (!item) {
        return std::nullopt;
    }

    // Build the full field path for lookup
    // For simple fields, path is just {"FieldName"}
    // For nested fields (compound), path is {"SubItem", "Field"} -> "SubItem.Field"
    std::string full_path;
    for (size_t i = 0; i < ref.path.size(); ++i) {
        if (i > 0) {
            full_path += '.';
        }
        full_path += ref.path[i];
    }

    // Look up the field by its computed ID
    FieldId id = fieldId(full_path);
    auto it = item->fields.find(id);
    if (it == item->fields.end()) {
        return std::nullopt;
    }

    // Try to convert to int64_t
    const auto& value = it->second;

    // Handle different value types
    if (auto* u = value.get<uint64_t>()) {
        return static_cast<int64_t>(*u);
    }
    if (auto* i = value.get<int64_t>()) {
        return *i;
    }
    if (auto* b = value.get<bool>()) {
        return *b ? 1 : 0;
    }
    if (auto* d = value.get<double>()) {
        return static_cast<int64_t>(*d);
    }

    return std::nullopt;
}

} // anonymous namespace

// ============================================================================
// ItemCondition::evaluate
// ============================================================================

bool ItemCondition::evaluate(const ParseContext& ctx) const {
    switch (type) {
        case ConditionType::None:
            return true;

        case ConditionType::FieldEquals: {
            auto val = getFieldValue(ctx, field_ref);
            return val.has_value() && *val == equals_value;
        }

        case ConditionType::FieldIn: {
            auto val = getFieldValue(ctx, field_ref);
            if (!val) {
                return false;
            }
            return std::find(in_values.begin(), in_values.end(), *val) != in_values.end();
        }

        case ConditionType::FieldRange: {
            auto val = getFieldValue(ctx, field_ref);
            return val.has_value() && *val >= range_min && *val <= range_max;
        }

        case ConditionType::FieldBitSet: {
            auto val = getFieldValue(ctx, field_ref);
            return val.has_value() && (static_cast<uint64_t>(*val) & bit_mask) != 0;
        }

        case ConditionType::And:
            return std::all_of(sub_conditions.begin(), sub_conditions.end(),
                [&ctx](const ItemCondition& c) { return c.evaluate(ctx); });

        case ConditionType::Or:
            return std::any_of(sub_conditions.begin(), sub_conditions.end(),
                [&ctx](const ItemCondition& c) { return c.evaluate(ctx); });

        case ConditionType::Not:
            return !sub_conditions.empty() && !sub_conditions[0].evaluate(ctx);
    }

    return false;
}

} // namespace sentrix::codec
