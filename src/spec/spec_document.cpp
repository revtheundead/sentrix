// SPDX-License-Identifier: MIT
// SENTRIX - Specification Document Implementation

#include <sentrix/spec/spec_document.hpp>
#include <charconv>
#include <sstream>

namespace sentrix::spec {

// ============================================================================
// FieldReference
// ============================================================================

std::optional<FieldReference> FieldReference::parse(std::string_view ref_str) {
    if (ref_str.empty()) {
        return std::nullopt;
    }

    FieldReference ref;
    std::string current;
    bool has_item_number = false;  // Track parsing state instead of checking == 0

    for (size_t i = 0; i <= ref_str.size(); ++i) {
        char ch = (i < ref_str.size()) ? ref_str[i] : '/';
        if (ch == '/') {
            if (!current.empty()) {
                if (!has_item_number) {
                    // First component is the item number
                    auto result = std::from_chars(current.data(),
                                                  current.data() + current.size(),
                                                  ref.item_number);
                    if (result.ec != std::errc{}) {
                        return std::nullopt;  // Invalid item number
                    }
                    has_item_number = true;
                } else {
                    // Subsequent components are path elements
                    ref.path.push_back(std::move(current));
                }
                current.clear();
            }
        } else {
            current += ch;
        }
    }

    if (!has_item_number || ref.path.empty()) {
        return std::nullopt;
    }

    return ref;
}

std::string FieldReference::toString() const {
    std::ostringstream oss;
    oss << item_number;
    for (const auto& p : path) {
        oss << "/" << p;
    }
    return oss.str();
}

// ============================================================================
// ItemCondition
// ============================================================================

ItemCondition ItemCondition::none() {
    return ItemCondition{};
}

ItemCondition ItemCondition::fieldEquals(FieldReference ref, int64_t value) {
    ItemCondition cond;
    cond.type = ConditionType::FieldEquals;
    cond.field_ref = std::move(ref);
    cond.equals_value = value;
    return cond;
}

ItemCondition ItemCondition::fieldIn(FieldReference ref, std::vector<int64_t> values) {
    ItemCondition cond;
    cond.type = ConditionType::FieldIn;
    cond.field_ref = std::move(ref);
    cond.in_values = std::move(values);
    return cond;
}

ItemCondition ItemCondition::fieldRange(FieldReference ref, int64_t min, int64_t max) {
    ItemCondition cond;
    cond.type = ConditionType::FieldRange;
    cond.field_ref = std::move(ref);
    cond.range_min = min;
    cond.range_max = max;
    return cond;
}

ItemCondition ItemCondition::fieldBitSet(FieldReference ref, uint64_t mask) {
    ItemCondition cond;
    cond.type = ConditionType::FieldBitSet;
    cond.field_ref = std::move(ref);
    cond.bit_mask = mask;
    return cond;
}

ItemCondition ItemCondition::andCondition(std::vector<ItemCondition> subs) {
    ItemCondition cond;
    cond.type = ConditionType::And;
    cond.sub_conditions = std::move(subs);
    return cond;
}

ItemCondition ItemCondition::orCondition(std::vector<ItemCondition> subs) {
    ItemCondition cond;
    cond.type = ConditionType::Or;
    cond.sub_conditions = std::move(subs);
    return cond;
}

ItemCondition ItemCondition::notCondition(ItemCondition sub) {
    ItemCondition cond;
    cond.type = ConditionType::Not;
    cond.sub_conditions.push_back(std::move(sub));
    return cond;
}

// ============================================================================
// ConditionalVariation
// ============================================================================

ConditionalVariation ConditionalVariation::clone() const {
    ConditionalVariation copy;
    copy.condition = condition;  // ItemCondition is copyable
    copy.variation = variation.clone();
    return copy;
}

// ============================================================================
// SubItem
// ============================================================================

SubItem SubItem::clone() const {
    SubItem copy;
    copy.name = name;
    copy.title = title;
    copy.is_spare = is_spare;
    if (variation) {
        copy.variation = std::make_unique<ItemVariation>(variation->clone());
    }
    return copy;
}

// ============================================================================
// ItemVariation
// ============================================================================

ItemVariation ItemVariation::clone() const {
    ItemVariation copy;
    copy.type = type;
    copy.bit_size = bit_size;
    copy.content = content;
    copy.fields = fields;
    copy.extensions = extensions;
    copy.counter_bits = counter_bits;
    copy.repetitive_item_size = repetitive_item_size;

    // Deep copy items
    copy.items.reserve(items.size());
    for (const auto& item : items) {
        copy.items.push_back(item.clone());
    }

    // Deep copy repeated_item
    if (repeated_item) {
        copy.repeated_item = std::make_unique<ItemVariation>(repeated_item->clone());
    }

    // Deep copy subfields
    copy.subfields.reserve(subfields.size());
    for (const auto& sf : subfields) {
        copy.subfields.push_back(sf.clone());
    }

    return copy;
}

ItemVariation ItemVariation::element(uint16_t bits, FieldContent content) {
    ItemVariation v;
    v.type = VariationType::Element;
    v.bit_size = bits;
    v.content = std::move(content);
    return v;
}

ItemVariation ItemVariation::group(std::vector<FieldSpec> group_fields) {
    ItemVariation v;
    v.type = VariationType::Group;
    v.fields = std::move(group_fields);

    // Calculate total bit size
    v.bit_size = 0;
    for (const auto& f : v.fields) {
        v.bit_size += f.bit_size;
    }

    return v;
}

ItemVariation ItemVariation::extended(std::vector<FieldSpec> primary,
                                       std::vector<std::vector<FieldSpec>> exts) {
    ItemVariation v;
    v.type = VariationType::Extended;
    v.fields = std::move(primary);
    v.extensions = std::move(exts);
    return v;
}

ItemVariation ItemVariation::repetitive(uint16_t item_size_bits,
                                         std::vector<FieldSpec> item_fields) {
    ItemVariation v;
    v.type = VariationType::Repetitive;
    v.repetitive_item_size = item_size_bits;
    v.repeated_item = std::make_unique<ItemVariation>(group(std::move(item_fields)));
    return v;
}

ItemVariation ItemVariation::compound(std::vector<SubItem> subs) {
    ItemVariation v;
    v.type = VariationType::Compound;
    v.subfields = std::move(subs);
    return v;
}

ItemVariation ItemVariation::explicit_item() {
    ItemVariation v;
    v.type = VariationType::Explicit;
    return v;
}

// ============================================================================
// DataItemSpec
// ============================================================================

DataItemSpec DataItemSpec::clone() const {
    DataItemSpec copy;
    copy.number = number;
    copy.name = name;
    copy.title = title;
    copy.definition = definition;
    copy.remark = remark;
    copy.mandatory = mandatory;
    copy.variation = variation.clone();

    // Clone conditional variations
    copy.conditional_variations.reserve(conditional_variations.size());
    for (const auto& cv : conditional_variations) {
        copy.conditional_variations.push_back(cv.clone());
    }

    return copy;
}

// ============================================================================
// SpecDocument
// ============================================================================

SpecDocument SpecDocument::clone() const {
    SpecDocument copy;
    copy.category = category;
    copy.edition = edition;
    copy.title = title;
    copy.preamble = preamble;
    copy.uap = uap;
    copy.conditional_uaps = conditional_uaps;  // Also copy conditional UAPs
    copy.source_format = source_format;
    copy.source_path = source_path;

    // Deep copy items
    for (const auto& [num, item] : items) {
        copy.items.emplace(num, item.clone());
    }

    return copy;
}

} // namespace sentrix::spec
