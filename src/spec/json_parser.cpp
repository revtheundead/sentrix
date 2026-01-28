// SPDX-License-Identifier: MIT
// SENTRIX - JSON Spec Parser
//
// Expected format: {"categories": [{...}, {...}]}
// Each category object has: number, title, edition, catalogue, uap

#include <sentrix/spec/spec_loader.hpp>
#include <sentrix/spec/parser_common.hpp>
#include <sentrix/spec/spec_types.hpp>
#include <nlohmann/json.hpp>
#include <cmath>
#include <format>
#include <map>
#include <stdexcept>
#include <utility>

namespace sentrix::spec::detail {

using json = nlohmann::json;
using namespace keys;  // Import string constants

// ============================================================================
// Forward Declarations
// ============================================================================

static ItemVariation parseVariation(const json& j);
static ItemVariation parseRule(const json& j);
static std::vector<FieldSpec> parseGroupContents(const json& j);

/// Result of parsing a Dependent rule - default variation plus conditional variations
struct DependentParseResult {
    ItemVariation default_variation;
    std::vector<ConditionalVariation> conditional_variations;
};

/// Parse a Dependent rule with its cases
static DependentParseResult parseDependent(const json& j);

// ============================================================================
// Helper Functions
// ============================================================================

/// Parse an LSB expression - handles both simple numbers and complex structures
/// ASTERIX JSON format uses: NumDiv (division), NumInt (integer), NumPow (power)
static double parseLsb(const json& j) {
    if (j.is_number()) {
        return j.get<double>();
    }

    if (j.is_object()) {
        if (j.contains(kTag) && j[kTag].is_string()) {
            const auto& tag = j[kTag].get<std::string>();

            // Handle NumInt - simple integer value
            if (tag == "NumInt" && j.contains(kContents)) {
                return j[kContents].get<double>();
            }

            // Handle NumDiv - division: numerator / denominator
            if (tag == "NumDiv" && j.contains(kContents) && j[kContents].is_object()) {
                const auto& contents = j[kContents];
                double num = 1.0;
                double den = 1.0;
                if (contents.contains("numerator")) {
                    num = parseLsb(contents["numerator"]);
                }
                if (contents.contains("denominator")) {
                    den = parseLsb(contents["denominator"]);
                }
                // Return error instead of masking division by zero (Bug #6 fix)
                if (den == 0.0) {
                    throw std::runtime_error("LSB denominator cannot be zero");
                }
                return num / den;
            }

            // Handle NumPow - power: base ^ exponent
            if (tag == "NumPow" && j.contains(kContents) && j[kContents].is_object()) {
                const auto& contents = j[kContents];
                double base = 2.0;
                double exp_val = 0.0;
                if (contents.contains("base")) {
                    base = contents["base"].get<double>();
                }
                if (contents.contains("exponent")) {
                    exp_val = contents["exponent"].get<double>();
                }
                return std::pow(base, exp_val);
            }

            // Legacy format support
            if (tag == "UnitlessConstant" && j.contains(kContents)) {
                return parseLsb(j[kContents]);
            }
            if (tag == "Ratio" && j.contains(kContents) && j[kContents].is_array()) {
                double num = parseLsb(j[kContents][0]);
                double den = parseLsb(j[kContents][1]);
                if (den == 0.0) {
                    throw std::runtime_error("Ratio denominator cannot be zero");
                }
                return num / den;
            }
            if (tag == "Power" && j.contains(kContents) && j[kContents].is_array()) {
                double base = parseLsb(j[kContents][0]);
                double exp_val = parseLsb(j[kContents][1]);
                return std::pow(base, exp_val);
            }
            if (tag == "Integer" && j.contains(kContents)) {
                return j[kContents].get<double>();
            }
        }
    }

    return 1.0;
}

/// Parse signedness from ASTERIX JSON format
static bool parseSignedness(const json& j) {
    if (!j.is_object() || !j.contains(kTag) || !j[kTag].is_string()) {
        return false;
    }
    const auto& tag = j[kTag].get<std::string>();
    return tag == "Signed";
}

/// Parse constraints from ASTERIX JSON format
static void parseConstraints(const json& constraints, FieldContent& content) {
    if (!constraints.is_array()) {
        return;
    }

    for (const auto& constraint : constraints) {
        if (!constraint.is_object() || !constraint.contains(kTag) || !constraint[kTag].is_string()) {
            continue;
        }

        const auto& tag = constraint[kTag].get<std::string>();
        double value = 0.0;

        if (constraint.contains(kContents)) {
            value = parseLsb(constraint[kContents]);
        }

        if (tag == "GreaterThanOrEqualTo") {
            content.min_value = value;
        } else if (tag == "LessThanOrEqualTo") {
            content.max_value = value;
            content.max_exclusive = false;
        } else if (tag == "LessThan") {
            // Strict upper bound (exclusive)
            content.max_value = value;
            content.max_exclusive = true;
        }
    }
}

/// Parse content rule (innermost content descriptor)
/// Handles ASTERIX JSON format: ContentRaw, ContentTable, ContentQuantity, ContentInteger, ContentString, ContentBds
static FieldContent parseContentRule(const json& j) {
    FieldContent content;

    if (!j.is_object()) {
        return content;
    }

    // Check for tag-based ASTERIX JSON format
    if (j.contains(kTag) && j[kTag].is_string()) {
        const auto& tag = j[kTag].get<std::string>();

        if (tag == "ContentRaw") {
            content.type = ContentType::Raw;
        }
        else if (tag == "ContentTable") {
            content.type = ContentType::Table;
            if (j.contains(kContents) && j[kContents].is_array()) {
                for (const auto& entry : j[kContents]) {
                    if (entry.is_array() && entry.size() >= 2 && entry[1].is_string()) {
                        int64_t code = entry[0].get<int64_t>();
                        std::string meaning = entry[1].get<std::string>();
                        content.table_values.emplace_back(code, std::move(meaning));
                    }
                }
            }
        }
        else if (tag == "ContentQuantity") {
            content.type = ContentType::Quantity;
            if (j.contains(kContents) && j[kContents].is_object()) {
                const auto& c = j[kContents];
                if (c.contains("lsb")) {
                    content.lsb = parseLsb(c["lsb"]);
                }
                if (c.contains("unit") && c["unit"].is_string()) {
                    content.unit = c["unit"].get<std::string>();
                }
                if (c.contains("signedness")) {
                    content.is_signed = parseSignedness(c["signedness"]);
                }
                if (c.contains("constraints")) {
                    parseConstraints(c["constraints"], content);
                }
            }
        }
        else if (tag == "ContentInteger") {
            if (j.contains(kContents) && j[kContents].is_object()) {
                const auto& c = j[kContents];
                if (c.contains("signedness")) {
                    content.is_signed = parseSignedness(c["signedness"]);
                }
                content.type = content.is_signed ? ContentType::Signed : ContentType::Unsigned;
                if (c.contains("constraints")) {
                    parseConstraints(c["constraints"], content);
                }
            } else {
                content.type = ContentType::Unsigned;
            }
        }
        else if (tag == "ContentString") {
            content.type = ContentType::String;
            if (j.contains(kContents) && j[kContents].is_object()) {
                const auto& c = j[kContents];
                if (c.contains(kTag) && c[kTag].is_string()) {
                    const auto& str_tag = c[kTag].get<std::string>();
                    if (str_tag == "StringICAO") {
                        content.type = ContentType::StringICAO;
                    } else if (str_tag == "StringOctal") {
                        content.type = ContentType::StringOctal;
                    } else if (str_tag == "StringAscii") {
                        content.type = ContentType::String;
                    }
                }
            }
        }
        else if (tag == "ContentBds") {
            // BDS (Comm-B Data Source) - treat as raw for now
            content.type = ContentType::Raw;
        }
        else if (tag == "ContextFree" && j.contains(kContents)) {
            // Unwrap ContextFree
            return parseContentRule(j[kContents]);
        }

        return content;
    }

    // Legacy format support (type-based)
    if (j.contains("type") && j["type"].is_string()) {
        const auto& type = j["type"].get<std::string>();

        if (type == "Raw") {
            content.type = ContentType::Raw;
        }
        else if (type == "Integer") {
            if (j.contains("signed") && j["signed"].get<bool>()) {
                content.type = ContentType::Signed;
                content.is_signed = true;
            } else {
                content.type = ContentType::Unsigned;
            }
        }
        else if (type == "Quantity") {
            content.type = ContentType::Quantity;
            if (j.contains("lsb")) {
                content.lsb = parseLsb(j["lsb"]);
            }
            if (j.contains("unit") && j["unit"].is_string()) {
                content.unit = j["unit"].get<std::string>();
            }
            if (j.contains("signed")) {
                content.is_signed = j["signed"].get<bool>();
            }
            if (j.contains("min")) {
                content.min_value = j["min"].get<double>();
            }
            if (j.contains("max")) {
                content.max_value = j["max"].get<double>();
            }
        }
        else if (type == "Table") {
            content.type = ContentType::Table;
            if (j.contains("values") && j["values"].is_array()) {
                for (const auto& entry : j["values"]) {
                    if (entry.is_array() && entry.size() >= 2 && entry[1].is_string()) {
                        int64_t code = entry[0].get<int64_t>();
                        std::string meaning = entry[1].get<std::string>();
                        content.table_values.emplace_back(code, std::move(meaning));
                    }
                }
            }
        }
        else if (type == "String") {
            if (j.contains("variation") && j["variation"].is_string()) {
                const auto& var = j["variation"].get<std::string>();
                if (var == "StringICAO") {
                    content.type = ContentType::StringICAO;
                } else if (var == "StringOctal") {
                    content.type = ContentType::StringOctal;
                } else {
                    content.type = ContentType::String;
                }
            } else {
                content.type = ContentType::String;
            }
        }
    }

    return content;
}

/// Parse a single field/element from ASTERIX JSON format
/// Handles: Item wrapper, Spare, direct field objects
static FieldSpec parseField(const json& j) {
    FieldSpec field;

    // Handle null - represents FX bit position
    if (j.is_null()) {
        field.name = "FX";
        field.bit_size = 1;
        field.is_fx = true;
        return field;
    }

    // Check for tag-based format
    if (j.contains(kTag) && j[kTag].is_string()) {
        const auto& tag = j[kTag].get<std::string>();

        // Handle Spare tag
        if (tag == "Spare") {
            field.is_spare = true;
            field.name = "spare";
            if (j.contains(kContents)) {
                field.bit_size = static_cast<uint16_t>(j[kContents].get<int>());
            }
            return field;
        }

        // Handle Item wrapper - unwrap and parse inner contents
        if (tag == "Item" && j.contains(kContents)) {
            const auto& inner = j[kContents];
            if (inner.contains("name") && inner["name"].is_string()) {
                field.name = inner["name"].get<std::string>();
            }
            if (inner.contains("title") && inner["title"].is_string()) {
                field.title = inner["title"].get<std::string>();
            }
            if (inner.contains("rule")) {
                auto var = parseRule(inner["rule"]);
                field.bit_size = var.bit_size;
                field.content = var.content;
            }
            return field;
        }
    }

    // Direct field format (legacy or simple)
    if (j.contains("name") && j["name"].is_string()) {
        field.name = j["name"].get<std::string>();
    }
    if (j.contains("title") && j["title"].is_string()) {
        field.title = j["title"].get<std::string>();
    }
    if (j.contains("spare") && j["spare"].get<bool>()) {
        field.is_spare = true;
    }

    // Handle Sentrix format "variation"
    if (j.contains("variation")) {
        const auto& var = j["variation"];
        if (var.contains("size")) {
            field.bit_size = static_cast<uint16_t>(var["size"].get<int>());
        }
        if (var.contains("content")) {
            field.content = parseContentRule(var["content"]);
        }
    }
    // Handle ASTERIX JSON format "rule" -> "contents" -> Element
    else if (j.contains("rule")) {
        auto var = parseRule(j["rule"]);
        field.bit_size = var.bit_size;
        field.content = var.content;
    }

    return field;
}

/// Parse group contents (array of fields)
static std::vector<FieldSpec> parseGroupContents(const json& j) {
    std::vector<FieldSpec> fields;

    if (!j.is_array()) {
        return fields;
    }

    for (const auto& item : j) {
        auto field = parseField(item);
        fields.push_back(std::move(field));
    }

    return fields;
}

/// Parse extended variation (FX continuation)
/// ASTERIX JSON format: Array with Items/Spares, terminated by null for each octet
static ItemVariation parseExtended(const json& j) {
    ItemVariation var;
    var.type = VariationType::Extended;

    if (!j.is_array()) {
        return var;
    }

    // ASTERIX JSON Extended format: [Item, Item, Spare, null, Item, Item, null, ...]
    // Each null marks the end of an octet (with implicit FX bit)
    std::vector<FieldSpec> current_octet;
    bool first_octet = true;

    for (const auto& item : j) {
        if (item.is_null()) {
            // End of octet - add implicit FX bit
            current_octet.push_back(FieldSpec::fx());

            if (first_octet) {
                var.fields = std::move(current_octet);
                first_octet = false;
            } else {
                var.extensions.push_back(std::move(current_octet));
            }
            current_octet.clear();
        } else {
            // Parse field and add to current octet
            auto field = parseField(item);
            if (field.bit_size > 0 || field.is_fx || field.is_spare) {
                current_octet.push_back(std::move(field));
            }
        }
    }

    // Handle case where array doesn't end with null
    if (!current_octet.empty()) {
        current_octet.push_back(FieldSpec::fx());
        if (first_octet) {
            var.fields = std::move(current_octet);
        } else {
            var.extensions.push_back(std::move(current_octet));
        }
    }

    // Calculate bit size (first octet only for Extended type)
    var.bit_size = 0;
    for (const auto& f : var.fields) {
        var.bit_size += f.bit_size;
    }

    return var;
}

/// Parse repetitive variation
/// ASTERIX JSON format: {type: {tag: "RepetitiveFx"|"RepetitiveRegular", ...}, variation: {...}}
static ItemVariation parseRepetitive(const json& j) {
    ItemVariation var;
    var.type = VariationType::Repetitive;
    var.counter_bits = 8;

    // Check for ASTERIX JSON format with type object
    if (j.contains("type") && j["type"].is_object()) {
        const auto& type_obj = j["type"];
        if (type_obj.contains(kTag) && type_obj[kTag].is_string()) {
            const auto& rep_tag = type_obj[kTag].get<std::string>();

            if (rep_tag == "RepetitiveFx") {
                // FX-based repetition - no explicit counter
                var.counter_bits = 0;  // Uses FX mechanism
            } else if (rep_tag == "RepetitiveRegular") {
                // Regular repetition with counter byte
                if (type_obj.contains(kContents) && type_obj[kContents].is_object()) {
                    const auto& contents = type_obj[kContents];
                    if (contents.contains("byteSize")) {
                        var.counter_bits = static_cast<uint8_t>(contents["byteSize"].get<int>() * 8);
                    }
                }
            }
        }
    }

    // Legacy format support
    if (j.contains("rep")) {
        var.counter_bits = static_cast<uint8_t>(j["rep"].get<int>());
    }

    // Parse the repeated item variation
    if (j.contains("variation")) {
        auto inner = parseVariation(j["variation"]);
        var.repeated_item = std::make_unique<ItemVariation>(std::move(inner));

        if (var.repeated_item) {
            var.repetitive_item_size = var.repeated_item->bit_size;
        }
    }

    return var;
}

/// Parse compound variation (sub-FSPEC)
static ItemVariation parseCompound(const json& j) {
    ItemVariation var;
    var.type = VariationType::Compound;

    if (!j.is_array()) {
        return var;
    }

    for (const auto& subfield_json : j) {
        SubItem subfield;

        if (subfield_json.is_null()) {
            subfield.is_spare = true;
            subfield.name = "FX";
            var.subfields.push_back(std::move(subfield));
            continue;
        }

        // Handle ASTERIX JSON "Item" format: {"tag": "Item", "contents": {"name": ..., "rule": ...}}
        if (subfield_json.contains(kTag) && subfield_json[kTag].is_string()) {
            std::string tag = subfield_json[kTag].get<std::string>();

            if (tag == "Spare") {
                subfield.is_spare = true;
                subfield.name = "spare";
                if (subfield_json.contains(kContents)) {
                    // Spare bits size is in contents (integer)
                    // We don't need to store it for spare subfields in compound
                }
                var.subfields.push_back(std::move(subfield));
                continue;
            }

            if (tag == "Item" && subfield_json.contains(kContents)) {
                const auto& contents = subfield_json[kContents];
                if (contents.contains("name") && contents["name"].is_string()) {
                    subfield.name = contents["name"].get<std::string>();
                }
                if (contents.contains("title") && contents["title"].is_string()) {
                    subfield.title = contents["title"].get<std::string>();
                }
                // Parse the rule as the variation
                if (contents.contains("rule")) {
                    subfield.variation = std::make_unique<ItemVariation>(
                        parseRule(contents["rule"])
                    );
                }
                var.subfields.push_back(std::move(subfield));
                continue;
            }
        }

        // Legacy/simple format: {"name": ..., "variation": ...}
        if (subfield_json.contains("name") && subfield_json["name"].is_string()) {
            subfield.name = subfield_json["name"].get<std::string>();
        }
        if (subfield_json.contains("title") && subfield_json["title"].is_string()) {
            subfield.title = subfield_json["title"].get<std::string>();
        }
        if (subfield_json.contains("spare") && subfield_json["spare"].get<bool>()) {
            subfield.is_spare = true;
        }

        if (subfield_json.contains("variation")) {
            subfield.variation = std::make_unique<ItemVariation>(
                parseVariation(subfield_json["variation"])
            );
        }

        var.subfields.push_back(std::move(subfield));
    }

    return var;
}

/// Parse any variation type
/// ASTERIX JSON format uses tag-based type identification
static ItemVariation parseVariation(const json& j) {
    ItemVariation var;

    if (!j.is_object()) {
        return var;
    }

    std::string type_str;
    if (j.contains(kTag) && j[kTag].is_string()) {
        type_str = j[kTag].get<std::string>();
    } else if (j.contains("type") && j["type"].is_string()) {
        type_str = j["type"].get<std::string>();
    }

    if (type_str == "Element") {
        var.type = VariationType::Element;

        // ASTERIX JSON format variant 1: {tag: "Element", contents: {bitSize: N, rule: {...}}}
        if (j.contains(kContents) && j[kContents].is_object()) {
            const auto& contents = j[kContents];
            if (contents.contains("bitSize")) {
                var.bit_size = static_cast<uint16_t>(contents["bitSize"].get<int>());
            }
            if (contents.contains("rule")) {
                // Parse the rule to get content type
                auto rule_var = parseRule(contents["rule"]);
                var.content = rule_var.content;
            }
        }
        // ASTERIX JSON format variant 2: {tag: "Element", bitSize: N, rule: {...}}
        // (bitSize at same level as tag, not nested in contents)
        else if (j.contains("bitSize")) {
            var.bit_size = static_cast<uint16_t>(j["bitSize"].get<int>());
            if (j.contains("rule")) {
                auto rule_var = parseRule(j["rule"]);
                var.content = rule_var.content;
            }
        }
        // Legacy format with "size" key
        else if (j.contains("size")) {
            var.bit_size = static_cast<uint16_t>(j["size"].get<int>());
        }
        if (j.contains("content")) {
            var.content = parseContentRule(j["content"]);
        }

        // Create a synthetic field so encodeGroupFields can iterate over it.
        // Element items have a single value with bit_size bits.
        if (var.bit_size > 0) {
            FieldSpec elem_field;
            elem_field.name = "value";
            elem_field.bit_size = var.bit_size;
            elem_field.content = var.content;
            var.fields.push_back(std::move(elem_field));
        }
    }
    else if (type_str == "Group") {
        var.type = VariationType::Group;
        if (j.contains(kContents)) {
            var.fields = parseGroupContents(j[kContents]);
            var.bit_size = 0;
            for (const auto& f : var.fields) {
                var.bit_size += f.bit_size;
            }
        }
    }
    else if (type_str == "Extended") {
        if (j.contains(kContents)) {
            var = parseExtended(j[kContents]);
        } else {
            var.type = VariationType::Extended;
        }
    }
    else if (type_str == "Repetitive") {
        // ASTERIX JSON format: {tag: "Repetitive", contents: {type: {...}, variation: {...}}}
        if (j.contains(kContents) && j[kContents].is_object()) {
            var = parseRepetitive(j[kContents]);
        } else {
            var = parseRepetitive(j);
        }
    }
    else if (type_str == "Compound") {
        if (j.contains(kContents)) {
            var = parseCompound(j[kContents]);
        } else {
            var.type = VariationType::Compound;
        }
    }
    else if (type_str == "Explicit") {
        var.type = VariationType::Explicit;
        // Check for inner SpecialPurpose or ReservedExpansion
        if (j.contains(kContents) && j[kContents].is_object()) {
            const auto& inner = j[kContents];
            if (inner.contains(kTag) && inner[kTag].is_string()) {
                const auto& inner_tag = inner[kTag].get<std::string>();
                if (inner_tag == "SpecialPurpose" || inner_tag == "ReservedExpansion") {
                    // Mark as explicit - content is application-defined
                    var.type = VariationType::Explicit;
                }
            }
        }
    }
    else if (type_str == "SpecialPurpose" || type_str == "ReservedExpansion") {
        // Direct special purpose or reserved expansion
        var.type = VariationType::Explicit;
    }

    return var;
}

/// Forward declaration for recursive condition parsing
static ItemCondition parseConditionObject(const json& j, const FieldReference& base_ref);

/// Parse a FieldReference from a path
/// ASTERIX JSON uses nested arrays: [["150", "IM"]] or [["380", "IAS", "IM"]]
/// We also support flat arrays for convenience: ["020", "MsgType"]
static FieldReference parseFieldRefFromPath(const json& path_arr) {
    FieldReference ref;
    if (!path_arr.is_array() || path_arr.empty()) {
        return ref;
    }

    // Check if this is a nested array format (ASTERIX standard) or flat array
    const json* inner_arr = &path_arr;
    if (path_arr[0].is_array()) {
        // Nested format: [["150", "IM"]] - use first inner array
        inner_arr = &path_arr[0];
        if (inner_arr->empty()) {
            return ref;
        }
    }

    // First element is the item number
    if (!(*inner_arr)[0].is_string()) {
        return ref;
    }
    std::string item_str = (*inner_arr)[0].get<std::string>();
    ref.item_number = parseItemNumber(item_str);

    // Remaining elements are the field path
    for (size_t i = 1; i < inner_arr->size(); ++i) {
        if ((*inner_arr)[i].is_string()) {
            ref.path.push_back((*inner_arr)[i].get<std::string>());
        }
    }

    return ref;
}

/// Parse a condition from JSON
/// Supports multiple formats:
///   - Integer: FieldEquals with base_ref
///   - Array of integers: FieldIn with base_ref (single value = FieldEquals)
///   - Object with "type": Extended condition types
///
/// Object format examples:
///   {"type": "equals", "value": 0}
///   {"type": "equals", "path": ["020", "Flags"], "value": 1}
///   {"type": "in", "values": [1, 2, 3]}
///   {"type": "range", "min": 10, "max": 20}
///   {"type": "bitSet", "mask": 128}
///   {"type": "and", "conditions": [...]}
///   {"type": "or", "conditions": [...]}
///   {"type": "not", "condition": {...}}
static ItemCondition parseConditionObject(const json& j, const FieldReference& base_ref) {
    // Simple integer value -> FieldEquals
    if (j.is_number_integer()) {
        return ItemCondition::fieldEquals(base_ref, j.get<int64_t>());
    }

    // Array of values -> FieldIn or FieldEquals
    if (j.is_array()) {
        if (j.size() == 1 && j[0].is_number_integer()) {
            return ItemCondition::fieldEquals(base_ref, j[0].get<int64_t>());
        }

        std::vector<int64_t> values;
        for (const auto& v : j) {
            if (v.is_number_integer()) {
                values.push_back(v.get<int64_t>());
            }
        }
        if (!values.empty()) {
            return ItemCondition::fieldIn(base_ref, std::move(values));
        }
        return ItemCondition::none();
    }

    // Object with "type" field -> Extended condition
    if (j.is_object() && j.contains("type") && j["type"].is_string()) {
        std::string type = j["type"].get<std::string>();

        // Determine which field reference to use
        FieldReference ref = base_ref;
        if (j.contains("path")) {
            ref = parseFieldRefFromPath(j["path"]);
        }

        if (type == "equals" || type == "fieldEquals") {
            int64_t value = j.value("value", int64_t{0});
            return ItemCondition::fieldEquals(ref, value);
        }
        else if (type == "in" || type == "fieldIn") {
            std::vector<int64_t> values;
            if (j.contains("values") && j["values"].is_array()) {
                for (const auto& v : j["values"]) {
                    if (v.is_number_integer()) {
                        values.push_back(v.get<int64_t>());
                    }
                }
            }
            return ItemCondition::fieldIn(ref, std::move(values));
        }
        else if (type == "range" || type == "fieldRange") {
            int64_t min_val = j.value("min", int64_t{0});
            int64_t max_val = j.value("max", int64_t{0});
            return ItemCondition::fieldRange(ref, min_val, max_val);
        }
        else if (type == "bitSet" || type == "fieldBitSet") {
            uint64_t mask = j.value("mask", uint64_t{0});
            return ItemCondition::fieldBitSet(ref, mask);
        }
        else if (type == "and") {
            std::vector<ItemCondition> subs;
            if (j.contains("conditions") && j["conditions"].is_array()) {
                for (const auto& sub : j["conditions"]) {
                    subs.push_back(parseConditionObject(sub, base_ref));
                }
            }
            return ItemCondition::andCondition(std::move(subs));
        }
        else if (type == "or") {
            std::vector<ItemCondition> subs;
            if (j.contains("conditions") && j["conditions"].is_array()) {
                for (const auto& sub : j["conditions"]) {
                    subs.push_back(parseConditionObject(sub, base_ref));
                }
            }
            return ItemCondition::orCondition(std::move(subs));
        }
        else if (type == "not") {
            if (j.contains("condition")) {
                return ItemCondition::notCondition(
                    parseConditionObject(j["condition"], base_ref));
            }
            return ItemCondition::none();
        }
    }

    return ItemCondition::none();
}

/// Parse a Dependent rule
/// ASTERIX JSON format:
/// {
///   "tag": "Dependent",
///   "contents": {
///     "path": ["080", "IM"],
///     "cases": [
///       [[0], {...rule...}],                    // FieldEquals (legacy array format)
///       [[1, 2], {...rule...}],                 // FieldIn (legacy array format)
///       [{"type": "range", "min": 10, "max": 20}, {...rule...}],  // FieldRange
///       [{"type": "bitSet", "mask": 128}, {...rule...}],          // FieldBitSet
///       [{"type": "and", "conditions": [...]}, {...rule...}],     // And
///       [{"type": "or", "conditions": [...]}, {...rule...}],      // Or
///       [{"type": "not", "condition": {...}}, {...rule...}]       // Not
///     ],
///     "default": {...rule...}  // optional
///   }
/// }
static DependentParseResult parseDependent(const json& j) {
    DependentParseResult result;

    if (!j.is_object() || !j.contains(kContents) || !j[kContents].is_object()) {
        return result;
    }

    const auto& contents = j[kContents];

    // Parse the path to create a base FieldReference
    FieldReference base_ref;
    if (contents.contains("path") && contents["path"].is_array()) {
        base_ref = parseFieldRefFromPath(contents["path"]);
    }

    // Parse cases array
    if (contents.contains("cases") && contents["cases"].is_array()) {
        for (const auto& case_entry : contents["cases"]) {
            if (!case_entry.is_array() || case_entry.size() < 2) {
                continue;
            }

            ConditionalVariation cv;

            // Parse condition using the unified condition parser
            cv.condition = parseConditionObject(case_entry[0], base_ref);

            // Parse the variation for this case
            cv.variation = parseRule(case_entry[1]);
            result.conditional_variations.push_back(std::move(cv));
        }
    }

    // Parse default case
    if (contents.contains("default")) {
        result.default_variation = parseRule(contents["default"]);
    } else if (!result.conditional_variations.empty()) {
        // If no explicit default, use the first case as the default
        // This maintains backwards compatibility
        result.default_variation = result.conditional_variations[0].variation.clone();
    }

    return result;
}

/// Parse a rule (ContextFree or Dependent)
/// ASTERIX JSON format: {tag: "ContextFree", contents: {...}} or {tag: "Dependent", contents: {...}}
static ItemVariation parseRule(const json& j) {
    if (!j.is_object()) {
        return ItemVariation{};
    }

    std::string tag;
    if (j.contains(kTag) && j[kTag].is_string()) {
        tag = j[kTag].get<std::string>();
    }

    if (tag == "ContextFree" && j.contains(kContents)) {
        const auto& contents = j[kContents];

        // Check if contents is a variation type
        if (contents.is_object() && contents.contains(kTag) && contents[kTag].is_string()) {
            const auto& inner_tag = contents[kTag].get<std::string>();

            // If it's a content type, extract content directly
            if (inner_tag.find("Content") == 0) {
                ItemVariation var;
                var.type = VariationType::Element;
                var.content = parseContentRule(contents);
                return var;
            }

            // Otherwise parse as variation
            return parseVariation(contents);
        }

        return parseVariation(contents);
    }
    else if (tag == "Dependent") {
        // For Dependent rules, parse and return the default variation
        // (Conditional variations are captured at the DataItemSpec level)
        auto result = parseDependent(j);
        return std::move(result.default_variation);
    }

    // Fallback
    if (j.contains(kContents)) {
        return parseVariation(j[kContents]);
    }

    return parseVariation(j);
}

/// Parse a single data item
static DataItemSpec parseDataItem(const json& j) {
    DataItemSpec item;

    if (j.contains("name") && j["name"].is_string()) {
        const auto& name = j["name"].get<std::string>();
        item.number = parseItemNumber(name);  // Handles SP, RE, RFS and numeric
        item.name = name;
    }

    if (j.contains("title") && j["title"].is_string()) {
        item.title = j["title"].get<std::string>();
    }

    if (j.contains("documentation")) {
        const auto& doc = j["documentation"];
        if (doc.contains("definition") && doc["definition"].is_string()) {
            item.definition = doc["definition"].get<std::string>();
        }
        if (doc.contains("remark") && doc["remark"].is_string()) {
            item.remark = doc["remark"].get<std::string>();
        }
    }

    if (j.contains("rule")) {
        const auto& rule = j["rule"];

        // Check if this is a Dependent rule
        if (rule.is_object() && rule.contains(kTag) && rule[kTag].is_string() &&
            rule[kTag].get<std::string>() == "Dependent") {
            // Parse as Dependent with conditional variations
            auto result = parseDependent(rule);
            item.variation = std::move(result.default_variation);
            item.conditional_variations = std::move(result.conditional_variations);
        } else {
            // Regular rule (ContextFree or other)
            item.variation = parseRule(rule);
        }
    }

    return item;
}

/// Parse UAP entry array
/// ASTERIX JSON format: [{tag: "UapItem", contents: "010"}, {tag: "UapItemSpare"}, ...]
static std::vector<UapEntry> parseUapEntries(const json& entries) {
    std::vector<UapEntry> uap;

    if (!entries.is_array()) {
        return uap;
    }

    uint8_t frn = 1;
    for (const auto& entry : entries) {
        if (entry.is_null()) {
            // Null represents FX position
            uap.push_back(UapEntry::fx(frn));
        } else if (entry.is_string()) {
            // Simple string format (legacy)
            const auto& name = entry.get<std::string>();
            if (!name.empty()) {
                uint16_t item_num = parseItemNumber(name);
                // Note: item_num == 0 is valid for item "000" (Message Type)
                uap.emplace_back(frn, item_num);
            }
        } else if (entry.is_object() && entry.contains(kTag) && entry[kTag].is_string()) {
            const auto& tag = entry[kTag].get<std::string>();

            if (tag == "UapItem") {
                // Regular item reference
                if (entry.contains(kContents) && entry[kContents].is_string()) {
                    const auto& item_name = entry[kContents].get<std::string>();
                    if (!item_name.empty()) {
                        uint16_t item_num = parseItemNumber(item_name);
                        // Note: item_num == 0 is valid for item "000" (Message Type)
                        uap.emplace_back(frn, item_num);
                    }
                }
            } else if (tag == "UapItemSpare") {
                // Spare position - reserved for future use, no item mapping
                uap.push_back(UapEntry::spare(frn));
            } else if (tag == "UapItemRFS") {
                // RFS (Random Field Sequencing) - maps to special RFS item
                uap.emplace_back(frn, special_items::RFS);
            }
        }
        ++frn;
    }

    return uap;
}

/// Parse a UAP condition from JSON
/// Formats:
///   {"type": "ByteEquals", "byte": N, "value": V, "mask": M}
///   {"type": "BitSet", "bit": N}
///   {"type": "ItemEquals", "item": "000", "field": "TYP", "value": V}
static UapCondition parseUapCondition(const json& cond_json) {
    if (!cond_json.is_object() || !cond_json.contains("type")) {
        return UapCondition::none();
    }

    // Ensure "type" is a string before accessing
    if (!cond_json["type"].is_string()) {
        return UapCondition::none();
    }

    std::string type = cond_json["type"].get<std::string>();

    if (type == "ByteEquals") {
        uint8_t byte_nr = static_cast<uint8_t>(cond_json.value("byte", 0));
        uint8_t value = static_cast<uint8_t>(cond_json.value("value", 0));
        uint8_t mask = static_cast<uint8_t>(cond_json.value("mask", 0xFF));
        return UapCondition::byteEquals(byte_nr, value, mask);
    } else if (type == "BitSet") {
        uint8_t bit = static_cast<uint8_t>(cond_json.value("bit", 0));
        return UapCondition::bitSet(bit);
    } else if (type == "ItemEquals") {
        std::string item_str = cond_json.value("item", "");
        std::string field = cond_json.value("field", "");
        int64_t value = cond_json.value("value", 0);
        uint16_t item_num = parseItemNumber(item_str);
        return UapCondition::itemEquals(item_num, field, value);
    }

    return UapCondition::none();
}

/// Parse UAP (User Application Profile)
/// ASTERIX JSON format: {tag: "Uap", contents: [...]} or {tag: "Uap", contents: {cases: [...]}}
static std::vector<UapEntry> parseUap(const json& j, std::vector<ConditionalUap>& conditional_uaps) {
    std::vector<UapEntry> uap;

    if (!j.is_object()) {
        return uap;
    }

    // Check for Uaps tag (multiple UAPs)
    // Structure: {tag: "Uaps", contents: {cases: [["name", [...]], ...], selector: {...}}}
    // Or new selector format: {tag: "Uaps", contents: {selector: {item: "000", field: "TYP"},
    //                                                  cases: [{value: 1, uap: "uap_track"}, ...],
    //                                                  default: "uap_default"}}
    if (j.contains(kTag) && j[kTag].is_string() && j[kTag].get<std::string>() == "Uaps" && j.contains(kContents)) {
        const auto& uaps_contents = j[kContents];

        // Check for new selector-based format (with separate item/field strings)
        if (uaps_contents.is_object() && uaps_contents.contains("selector") &&
            uaps_contents["selector"].is_object()) {
            const auto& selector = uaps_contents["selector"];

            // Handle selector format - can be either:
            // 1. New format: {"item": "020", "field": "TYP"}
            // 2. Legacy format: {"item": ["020", "TYP"], "cases": [[0, "plot"], [1, "track"]]}
            std::string sel_item;
            std::string sel_field;

            if (selector.contains("item")) {
                if (selector["item"].is_array() && selector["item"].size() >= 2 &&
                    selector["item"][0].is_string() && selector["item"][1].is_string()) {
                    // Legacy format: item is ["itemNumber", "fieldName"]
                    sel_item = selector["item"][0].get<std::string>();
                    sel_field = selector["item"][1].get<std::string>();
                } else if (selector["item"].is_string()) {
                    // New format: item is a string
                    sel_item = selector["item"].get<std::string>();
                    sel_field = selector.value("field", "");
                }
            }
            uint16_t sel_item_num = parseItemNumber(sel_item);

            // Build map of UAP name -> entries from cases at uaps_contents level
            std::map<std::string, std::vector<UapEntry>> uap_map;

            // Check for named UAP definitions in "uaps" key
            if (uaps_contents.contains("uaps") && uaps_contents["uaps"].is_object()) {
                for (const auto& [name, entries_json] : uaps_contents["uaps"].items()) {
                    if (entries_json.is_array()) {
                        uap_map[name] = parseUapEntries(entries_json);
                    }
                }
            }

            // Build UAP map from uaps_contents["cases"] if it has format [["name", [...entries...]], ...]
            if (uap_map.empty() && uaps_contents.contains("cases") && uaps_contents["cases"].is_array()) {
                for (const auto& case_entry : uaps_contents["cases"]) {
                    if (case_entry.is_array() && case_entry.size() >= 2 &&
                        case_entry[0].is_string() && case_entry[1].is_array()) {
                        std::string name = case_entry[0].get<std::string>();
                        uap_map[name] = parseUapEntries(case_entry[1]);
                    }
                }
            }

            // Parse the value->name mapping from selector["cases"] or uaps_contents["cases"]
            // selector["cases"] has format [[value, "name"], ...]
            // uaps_contents["cases"] with objects has format [{value: N, uap: "name"}, ...]
            const json* selector_cases = nullptr;
            if (selector.contains("cases") && selector["cases"].is_array()) {
                selector_cases = &selector["cases"];
            } else if (uaps_contents.contains("cases") && uaps_contents["cases"].is_array()) {
                // Check if cases are objects (new format) or arrays (need to iterate differently)
                const auto& cases = uaps_contents["cases"];
                if (!cases.empty() && cases[0].is_object()) {
                    selector_cases = &cases;
                }
            }

            if (selector_cases) {
                for (const auto& case_entry : *selector_cases) {
                    if (case_entry.is_object()) {
                        // New format: {value: N, uap: "name"}
                        int64_t value = case_entry.value("value", 0);
                        std::string uap_name = case_entry.value("uap", "");

                        // Check if there's an inline uap definition
                        if (case_entry.contains("entries") && case_entry["entries"].is_array()) {
                            auto entries = parseUapEntries(case_entry["entries"]);
                            auto condition = UapCondition::itemEquals(sel_item_num, sel_field, value);
                            conditional_uaps.emplace_back(uap_name, condition, std::move(entries));
                        } else if (!uap_name.empty() && uap_map.contains(uap_name)) {
                            auto condition = UapCondition::itemEquals(sel_item_num, sel_field, value);
                            conditional_uaps.emplace_back(uap_name, condition, uap_map[uap_name]);
                        }
                    } else if (case_entry.is_array() && case_entry.size() >= 2) {
                        // Legacy format: [value, "uapName"]
                        int64_t value = 0;
                        std::string uap_name;

                        if (case_entry[0].is_number()) {
                            value = case_entry[0].get<int64_t>();
                        }
                        if (case_entry[1].is_string()) {
                            uap_name = case_entry[1].get<std::string>();
                        }

                        if (!uap_name.empty() && uap_map.contains(uap_name)) {
                            auto condition = UapCondition::itemEquals(sel_item_num, sel_field, value);
                            conditional_uaps.emplace_back(uap_name, condition, uap_map[uap_name]);
                        }
                    }
                }
            }

            // Set default UAP
            if (uaps_contents.contains("default") && uaps_contents["default"].is_string()) {
                std::string default_name = uaps_contents["default"].get<std::string>();
                if (uap_map.contains(default_name)) {
                    uap = uap_map[default_name];
                }
            } else if (!uap_map.empty()) {
                // Use the first entry as the default UAP
                uap = uap_map.begin()->second;
            }

            return uap;
        }

        // Check for condition-based cases format:
        // {cases: [{condition: {...}, uap: "name"}, ...]}
        if (uaps_contents.is_object() && uaps_contents.contains("cases")) {
            const auto& cases = uaps_contents["cases"];
            if (cases.is_array() && !cases.empty()) {
                // Check if first element has "condition" field (new format)
                if (cases[0].is_object() && cases[0].contains("condition")) {
                    // Build UAP map if present
                    std::map<std::string, std::vector<UapEntry>> uap_map;
                    if (uaps_contents.contains("uaps") && uaps_contents["uaps"].is_object()) {
                        for (const auto& [name, entries_json] : uaps_contents["uaps"].items()) {
                            if (entries_json.is_array()) {
                                uap_map[name] = parseUapEntries(entries_json);
                            }
                        }
                    }

                    for (const auto& case_entry : cases) {
                        if (case_entry.is_object() && case_entry.contains("condition")) {
                            auto condition = parseUapCondition(case_entry["condition"]);
                            std::string uap_name = case_entry.value("uap", "");

                            if (case_entry.contains("entries") && case_entry["entries"].is_array()) {
                                auto entries = parseUapEntries(case_entry["entries"]);
                                conditional_uaps.emplace_back(uap_name, condition, std::move(entries));
                            } else if (!uap_name.empty() && uap_map.contains(uap_name)) {
                                conditional_uaps.emplace_back(uap_name, condition, uap_map[uap_name]);
                            }
                        }
                    }

                    // Set default UAP
                    if (uaps_contents.contains("default") && uaps_contents["default"].is_string()) {
                        std::string default_name = uaps_contents["default"].get<std::string>();
                        if (uap_map.contains(default_name)) {
                            uap = uap_map[default_name];
                        }
                    }

                    return uap;
                }
            }
        }

        // Legacy format: contents can be an object with "cases" key, or directly an array
        const json* cases_array = nullptr;
        if (uaps_contents.is_object() && uaps_contents.contains("cases")) {
            cases_array = &uaps_contents["cases"];
        } else if (uaps_contents.is_array()) {
            cases_array = &uaps_contents;
        }

        if (cases_array && cases_array->is_array()) {
            bool first = true;
            for (const auto& uap_variant : *cases_array) {
                if (uap_variant.is_array() && uap_variant.size() >= 2 &&
                    uap_variant[0].is_string()) {
                    // Format: ["name", [...entries...]]
                    std::string variant_name = uap_variant[0].get<std::string>();
                    auto entries = parseUapEntries(uap_variant[1]);
                    if (first) {
                        uap = std::move(entries);
                        first = false;
                    } else {
                        conditional_uaps.emplace_back(std::move(variant_name), std::move(entries));
                    }
                }
            }
        }
        return uap;
    }

    // Check for Uap tag
    if (j.contains(kTag) && j[kTag].is_string() && j[kTag].get<std::string>() == "Uap" && j.contains(kContents)) {
        const auto& contents = j[kContents];

        // Check for cases format: {cases: [["plot", [...]], ["track", [...]]]}
        if (contents.is_object() && contents.contains("cases")) {
            const auto& cases = contents["cases"];
            if (cases.is_array()) {
                bool first = true;
                for (const auto& case_entry : cases) {
                    if (case_entry.is_array() && case_entry.size() >= 2 &&
                        case_entry[0].is_string()) {
                        // Format: ["case_name", [...entries...]]
                        std::string case_name = case_entry[0].get<std::string>();
                        auto entries = parseUapEntries(case_entry[1]);
                        if (first) {
                            uap = std::move(entries);
                            first = false;
                        } else {
                            conditional_uaps.emplace_back(std::move(case_name), std::move(entries));
                        }
                    }
                }
            }
            return uap;
        }

        // Simple array format
        if (contents.is_array()) {
            return parseUapEntries(contents);
        }
    }

    // Legacy format - direct array
    if (j.is_array()) {
        return parseUapEntries(j);
    }

    return uap;
}

/// Parse a single category object
static Result<SpecDocument> parseSingleCategory(const json& cat_json) {
    SpecDocument doc;
    doc.source_format = SpecFormat::AsterixJson;

    if (cat_json.contains("number")) {
        doc.category = static_cast<uint8_t>(cat_json["number"].get<int>());
    }

    if (cat_json.contains("edition")) {
        const auto& ed = cat_json["edition"];
        if (ed.contains("major")) {
            doc.edition.major = static_cast<uint8_t>(ed["major"].get<int>());
        }
        if (ed.contains("minor")) {
            doc.edition.minor = static_cast<uint8_t>(ed["minor"].get<int>());
        }
    }

    if (cat_json.contains("title") && cat_json["title"].is_string()) {
        doc.title = cat_json["title"].get<std::string>();
    }

    if (cat_json.contains("preamble") && cat_json["preamble"].is_string()) {
        doc.preamble = cat_json["preamble"].get<std::string>();
    }

    // Check for catalogue at top level or inside contents
    const json* catalogue_ptr = nullptr;
    const json* uap_ptr = nullptr;

    if (cat_json.contains("contents")) {
        const auto& contents = cat_json["contents"];
        if (contents.contains("catalogue")) {
            catalogue_ptr = &contents["catalogue"];
        }
        if (contents.contains("uap")) {
            uap_ptr = &contents["uap"];
        }
    }

    if (cat_json.contains("catalogue")) {
        catalogue_ptr = &cat_json["catalogue"];
    }
    if (cat_json.contains("uap")) {
        uap_ptr = &cat_json["uap"];
    }

    if (catalogue_ptr && catalogue_ptr->is_array()) {
        for (const auto& item_json : *catalogue_ptr) {
            auto item = parseDataItem(item_json);
            // Note: item.number == 0 is valid (e.g., I000 = Message Type)
            // Only skip items that failed to parse (indicated by empty name AND number 0)
            if (item.number > 0 || !item.name.empty()) {
                doc.items.emplace(item.number, std::move(item));
            }
        }
    }

    if (uap_ptr) {
        doc.uap = parseUap(*uap_ptr, doc.conditional_uaps);
    }

    return doc;
}

// ============================================================================
// Main Parser Function - Unified format expecting {"categories": [...]}
// ============================================================================

Result<std::vector<SpecDocument>> parseAsterixJson(std::string_view content) {
    try {
        auto j = json::parse(content);
        std::vector<SpecDocument> docs;

        // Expect {"categories": [...]} format
        if (!j.is_object() || !j.contains("categories") || !j["categories"].is_array()) {
            return std::unexpected(Error(
                ErrorCode::ParseError,
                "ASTERIX JSON must have format: {\"categories\": [...]}"
            ));
        }

        for (const auto& cat_json : j["categories"]) {
            auto result = parseSingleCategory(cat_json);
            if (result && result->category > 0) {
                docs.push_back(std::move(*result));
            }
        }

        if (docs.empty()) {
            return std::unexpected(Error(
                ErrorCode::ParseError,
                "No valid categories found in ASTERIX JSON"
            ));
        }

        return docs;

    } catch (const json::parse_error& e) {
        return std::unexpected(Error(
            ErrorCode::ParseError,
            std::format("JSON parse error: {}", e.what())
        ));
    } catch (const json::type_error& e) {
        return std::unexpected(Error(
            ErrorCode::ParseError,
            std::format("JSON type error: {}", e.what())
        ));
    } catch (const std::exception& e) {
        return std::unexpected(Error(
            ErrorCode::ParseError,
            std::format("Error parsing ASTERIX JSON: {}", e.what())
        ));
    }
}

} // namespace sentrix::spec::detail
