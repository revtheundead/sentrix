// SPDX-License-Identifier: MIT
// SENTRIX - Specification Validator Implementation

#include <sentrix/spec/spec_validator.hpp>
#include <cmath>
#include <format>

namespace sentrix::spec {

std::vector<FieldReference> SpecValidator::collectFieldReferences(
    const ItemCondition& condition)
{
    std::vector<FieldReference> refs;

    switch (condition.type) {
        case ConditionType::None:
            break;

        case ConditionType::FieldEquals:
        case ConditionType::FieldIn:
        case ConditionType::FieldRange:
        case ConditionType::FieldBitSet:
            if (condition.field_ref.isValid()) {
                refs.push_back(condition.field_ref);
            }
            break;

        case ConditionType::And:
        case ConditionType::Or:
            for (const auto& sub : condition.sub_conditions) {
                auto sub_refs = collectFieldReferences(sub);
                refs.insert(refs.end(), sub_refs.begin(), sub_refs.end());
            }
            break;

        case ConditionType::Not:
            if (!condition.sub_conditions.empty()) {
                auto sub_refs = collectFieldReferences(condition.sub_conditions.front());
                refs.insert(refs.end(), sub_refs.begin(), sub_refs.end());
            }
            break;
    }

    return refs;
}

ValidationResult SpecValidator::validateConditionalDependencies(
    const SpecDocument& spec)
{
    ValidationResult result;

    for (const auto& [item_num, item] : spec.items) {
        if (item.conditional_variations.empty()) {
            continue;
        }

        // Get the FRN for this item
        uint8_t this_frn = spec.getFrnForItem(item_num);
        if (this_frn == 0) {
            result.addWarning(std::format(
                "Item {} has conditional variations but is not in UAP",
                item_num));
            continue;
        }

        for (size_t cv_idx = 0; cv_idx < item.conditional_variations.size(); ++cv_idx) {
            const auto& cv = item.conditional_variations[cv_idx];
            auto refs = collectFieldReferences(cv.condition);

            for (const auto& ref : refs) {
                // Check referenced item exists
                if (!spec.hasItem(ref.item_number)) {
                    result.addError(std::format(
                        "Item {} condition {} references non-existent item {}",
                        item_num, cv_idx, ref.item_number));
                    continue;
                }

                // Check dependency ordering (referenced item must have lower FRN)
                uint8_t dep_frn = spec.getFrnForItem(ref.item_number);

                if (dep_frn == 0) {
                    result.addWarning(std::format(
                        "Item {} condition {} references item {} which is not in UAP",
                        item_num, cv_idx, ref.item_number));
                } else if (dep_frn >= this_frn) {
                    result.addError(std::format(
                        "Item {} (FRN {}) depends on item {} (FRN {}), "
                        "but dependency must come first in UAP",
                        item_num, this_frn, ref.item_number, dep_frn));
                }
            }
        }
    }

    return result;
}

void SpecValidator::validateFieldContent(const FieldContent& content,
                                          const std::string& context,
                                          ValidationResult& result) {
    // Check LSB for Quantity type
    if (content.type == ContentType::Quantity) {
        if (content.lsb == 0.0) {
            result.addError(std::format("{}: Quantity LSB is zero (division by zero)", context));
        }
        if (!std::isfinite(content.lsb)) {
            result.addError(std::format("{}: Quantity LSB is not finite (NaN or Inf)", context));
        }
    }

    // Warn on empty table
    if (content.type == ContentType::Table) {
        if (content.table_values.empty()) {
            result.addWarning(std::format("{}: Table content has no values defined", context));
        }
    }
}

void SpecValidator::validateFieldSpec(const FieldSpec& field,
                                       const std::string& context,
                                       ValidationResult& result) {
    std::string field_ctx = context + "/" + (field.name.empty() ? "<unnamed>" : field.name);

    // Warn on empty field name (allowed but suspicious)
    if (field.name.empty() && !field.is_spare && !field.is_fx) {
        result.addWarning(std::format("{}: Field has empty name", context));
    }

    // Check bit_size for non-spare, non-fx fields
    if (!field.is_spare && !field.is_fx && field.bit_size == 0) {
        result.addWarning(std::format("{}: Field '{}' has zero bit_size", context, field.name));
    }

    // Validate field content
    validateFieldContent(field.content, field_ctx, result);
}

void SpecValidator::validateCompoundItem(const ItemVariation& var,
                                          const std::string& context,
                                          ValidationResult& result) {
    // Compound items must have at least one subfield
    if (var.subfields.empty()) {
        result.addError(std::format("{}: Compound item has no subfields defined", context));
        return;
    }

    // Each non-spare subfield must have a variation
    for (size_t i = 0; i < var.subfields.size(); ++i) {
        const auto& sf = var.subfields[i];
        std::string sf_ctx = std::format("{}/subfield[{}]:{}", context, i,
                                          sf.name.empty() ? "<unnamed>" : sf.name);

        if (!sf.is_spare && !sf.variation) {
            result.addError(std::format("{}: Non-spare subfield has no variation defined", sf_ctx));
        }

        // Recursively validate subfield variation
        if (sf.variation) {
            validateVariation(*sf.variation, sf_ctx, result);
        }
    }
}

void SpecValidator::validateRepetitiveItem(const ItemVariation& var,
                                            const std::string& context,
                                            ValidationResult& result) {
    // counter_bits must be in valid range
    // Note: counter_bits == 0 is valid (RepetitiveFx format uses FX bits instead)
    if (var.counter_bits > 64) {
        result.addError(std::format("{}: Repetitive counter_bits ({}) exceeds 64",
                                     context, var.counter_bits));
    }

    // Regular repetitive (counter_bits > 0) must have repeated_item defined
    if (var.counter_bits > 0 && !var.repeated_item) {
        result.addError(std::format("{}: Repetitive item has no repeated_item definition", context));
    }

    // Recursively validate repeated_item if present
    if (var.repeated_item) {
        validateVariation(*var.repeated_item, context + "/repeated_item", result);
    }
}

void SpecValidator::validateVariation(const ItemVariation& var,
                                       const std::string& context,
                                       ValidationResult& result) {
    switch (var.type) {
        case VariationType::Element:
            // Element must have non-zero bit_size
            if (var.bit_size == 0 && var.fields.empty()) {
                result.addError(std::format("{}: Element has zero bit_size", context));
            }
            // Validate element content
            validateFieldContent(var.content, context, result);
            break;

        case VariationType::Group:
            // Group must have fields
            if (var.fields.empty() && var.items.empty()) {
                result.addWarning(std::format("{}: Group has no fields defined", context));
            }
            // Validate each field
            for (size_t i = 0; i < var.fields.size(); ++i) {
                validateFieldSpec(var.fields[i], std::format("{}/field[{}]", context, i), result);
            }
            // Validate nested items
            for (size_t i = 0; i < var.items.size(); ++i) {
                const auto& item = var.items[i];
                if (item.variation) {
                    validateVariation(*item.variation,
                                       std::format("{}/item[{}]:{}", context, i, item.name),
                                       result);
                }
            }
            break;

        case VariationType::Extended:
            // Validate primary fields
            for (size_t i = 0; i < var.fields.size(); ++i) {
                validateFieldSpec(var.fields[i], std::format("{}/primary[{}]", context, i), result);
            }
            // Validate extension fields
            for (size_t ext_idx = 0; ext_idx < var.extensions.size(); ++ext_idx) {
                for (size_t i = 0; i < var.extensions[ext_idx].size(); ++i) {
                    validateFieldSpec(var.extensions[ext_idx][i],
                                       std::format("{}/ext[{}]/field[{}]", context, ext_idx, i),
                                       result);
                }
            }
            break;

        case VariationType::Repetitive:
            validateRepetitiveItem(var, context, result);
            break;

        case VariationType::Compound:
            validateCompoundItem(var, context, result);
            break;

        case VariationType::Explicit:
            // Explicit items have few constraints
            break;
    }
}

ValidationResult SpecValidator::validateItems(const SpecDocument& spec) {
    ValidationResult result;

    for (const auto& [item_num, item] : spec.items) {
        std::string context = std::format("I{:03d}", item_num);

        // Validate the default variation
        validateVariation(item.variation, context, result);

        // Validate conditional variations
        for (size_t i = 0; i < item.conditional_variations.size(); ++i) {
            validateVariation(item.conditional_variations[i].variation,
                               std::format("{}/cond[{}]", context, i),
                               result);
        }
    }

    return result;
}

ValidationResult SpecValidator::validate(const SpecDocument& spec) {
    ValidationResult result;

    // Validate basic structure
    if (spec.category == 0) {
        result.addWarning("Specification has category 0");
    }

    if (spec.items.empty()) {
        result.addError("Specification has no data items");
    }

    if (spec.uap.empty()) {
        result.addWarning("Specification has no UAP entries");
    }

    // Validate conditional dependencies
    auto dep_result = validateConditionalDependencies(spec);

    // Merge results
    for (auto& warn : dep_result.warnings) {
        result.addWarning(std::move(warn));
    }
    for (auto& err : dep_result.errors) {
        result.addError(std::move(err));
    }

    // Validate item definitions
    auto item_result = validateItems(spec);

    // Merge results
    for (auto& warn : item_result.warnings) {
        result.addWarning(std::move(warn));
    }
    for (auto& err : item_result.errors) {
        result.addError(std::move(err));
    }

    return result;
}

} // namespace sentrix::spec
