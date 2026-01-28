// SPDX-License-Identifier: MIT
// SENTRIX - XML Spec Parser

#include <sentrix/spec/spec_loader.hpp>
#include <sentrix/spec/parser_common.hpp>
#include <sentrix/spec/spec_types.hpp>
#include <pugixml.hpp>
#include <algorithm>
#include <format>
#include <stdexcept>
#include <vector>
#include <utility>

namespace sentrix::spec::detail {

// ============================================================================
// Forward Declarations
// ============================================================================

static ItemVariation parseFixed(pugi::xml_node fixed_node);
static ItemVariation parseVariable(pugi::xml_node var_node);
static ItemVariation parseRepetitive(pugi::xml_node rep_node);
static ItemVariation parseCompound(pugi::xml_node comp_node);
static ItemVariation parseExplicit(pugi::xml_node exp_node);

// ============================================================================
// Helper Functions
// ============================================================================

/// Parse bits element to create a field
static FieldSpec parseBitsElement(pugi::xml_node bits_node) {
    FieldBuilder builder;

    // Get bit range - supports both "from/to" and single "bit" attribute
    int from = bits_node.attribute("from").as_int(-1);
    int to = bits_node.attribute("to").as_int(-1);

    if (from >= 0 && to >= 0) {
        // Range specified: can be either from="16" to="9" (high to low)
        // or from="17" to="24" (low to high) - handle both
        int bit_count = (from > to) ? (from - to + 1) : (to - from + 1);
        builder.bitSize(static_cast<uint16_t>(bit_count));
    } else {
        // Single bit or unspecified - default to 1 bit
        // Handles both bit="8" attribute and missing attributes
        builder.bitSize(1);
    }

    // Get encoding
    std::string encode = bits_node.attribute("encode").as_string("unsigned");

    // Get name from BitsShortName or generate one
    std::string field_name;
    if (auto short_name = bits_node.child("BitsShortName")) {
        field_name = short_name.text().get();
        builder.name(field_name);
    }

    if (auto name_node = bits_node.child("BitsName")) {
        builder.title(name_node.text().get());
    }

    // Check for BitsConst (spare/reserved bits with fixed values)
    if (bits_node.child("BitsConst")) {
        builder.spare(true);
    }
    // Also check if name indicates spare field
    if (field_name == "spare" || field_name == "Spare" || field_name == "SPARE") {
        builder.spare(true);
    }

    // Check for BitsPresence (Compound header bit indicating subfield presence)
    if (auto presence_node = bits_node.child("BitsPresence")) {
        try {
            int presence_val = std::stoi(presence_node.text().get());
            if (presence_val > 0 && presence_val <= 255) {
                builder.presenceIndex(static_cast<uint8_t>(presence_val));
            }
        } catch (const std::exception&) {
            // Invalid presence value - ignore
        }
    }

    // Parse content based on encoding using common mapping
    ContentType content_type = mapContentType(encode);
    builder.contentType(content_type);
    builder.isSigned(encode == "signed");

    // Parse unit if present
    if (auto unit_node = bits_node.child("BitsUnit")) {
        builder.contentType(ContentType::Quantity);
        builder.unit(unit_node.text().get());

        if (auto scale = unit_node.attribute("scale")) {
            builder.lsb(scale.as_double(1.0));
        }
        if (auto min_attr = unit_node.attribute("min")) {
            builder.minValue(min_attr.as_double());
        }
        if (auto max_attr = unit_node.attribute("max")) {
            builder.maxValue(max_attr.as_double());
        }
    }

    // Parse enumeration values if present
    bool has_table_values = false;
    for (auto value_node : bits_node.children("BitsValue")) {
        int64_t val = value_node.attribute("val").as_llong(0);
        std::string meaning = value_node.text().get();
        builder.addTableValue(val, std::move(meaning));
        has_table_values = true;
    }

    if (has_table_values) {
        builder.contentType(ContentType::Table);
    }

    return builder.build();
}

/// Helper struct for tracking bit positions during parsing
struct BitField {
    int high_bit;  // Starting bit (MSB side of the field)
    int low_bit;   // Ending bit (LSB side of the field)
    FieldSpec field;
};

/// Parse fields from a Fixed node with bit gap detection and filling
/// @param fixed_node The Fixed XML node
/// @param total_bits Total bits expected (from length attribute * 8)
/// @param check_fx Whether to detect and mark FX bits (for Variable items)
/// @return Vector of FieldSpec with gap-filling spare fields inserted
static std::vector<FieldSpec> parseFixedFields(
    pugi::xml_node fixed_node,
    int total_bits,
    bool check_fx = false)
{
    std::vector<BitField> bit_fields;
    std::vector<FieldSpec> result_fields;

    for (auto bits_node : fixed_node.children("Bits")) {
        auto field = parseBitsElement(bits_node);

        // Check for FX bit if requested
        if (check_fx) {
            if (bits_node.attribute("fx").as_int(0) == 1 ||
                field.name == "FX" || field.name == "fx") {
                field.is_fx = true;
            }
        }

        int from = bits_node.attribute("from").as_int(-1);
        int to = bits_node.attribute("to").as_int(-1);
        int single_bit = bits_node.attribute("bit").as_int(-1);

        int high_bit, low_bit;
        if (from >= 0 && to >= 0) {
            high_bit = std::max(from, to);
            low_bit = std::min(from, to);
        } else if (single_bit >= 0) {
            high_bit = single_bit;
            low_bit = single_bit;
        } else {
            // No bit position specified - can't determine position
            // Just add field without position tracking (fallback behavior)
            result_fields.push_back(std::move(field));
            continue;
        }

        bit_fields.push_back({high_bit, low_bit, std::move(field)});
    }

    // If no fields with positions, return the result fields (fallback)
    if (bit_fields.empty()) {
        return result_fields;
    }

    // Sort fields by bit position (highest first = MSB first)
    std::sort(bit_fields.begin(), bit_fields.end(),
              [](const BitField& a, const BitField& b) {
                  return a.high_bit > b.high_bit;
              });

    // Walk through bit positions and detect gaps
    // Stop once we've covered all bits (current_bit reaches 0)
    int current_bit = total_bits;  // Start at MSB

    for (auto& bf : bit_fields) {
        // Stop if we've already covered all bits
        if (current_bit <= 0) {
            break;
        }

        // Skip overlapping fields (fields that start below our current position)
        // This can happen with malformed XML that has overlapping bit ranges
        if (bf.high_bit < current_bit) {
            // Check for gap between current position and this field's high bit
            int gap_size = current_bit - bf.high_bit;
            if (gap_size > 0) {
                // Create a spare field to fill the gap
                FieldBuilder spare_builder;
                spare_builder.name("_gap_spare");
                spare_builder.bitSize(static_cast<uint16_t>(gap_size));
                spare_builder.spare(true);
                result_fields.push_back(spare_builder.build());
            }
        } else if (bf.high_bit > current_bit) {
            // This field starts above our current position - it overlaps with
            // a previously processed field. Skip it to avoid double-counting bits.
            continue;
        }

        // Clamp the field's low_bit to 1 (can't go below bit 1)
        int effective_low = std::max(bf.low_bit, 1);

        // Add the actual field
        result_fields.push_back(std::move(bf.field));

        // Move current position to just below this field
        current_bit = effective_low - 1;
    }

    // Check for trailing gap (bits remaining after last field)
    if (current_bit >= 1) {
        int gap_size = current_bit;
        FieldBuilder spare_builder;
        spare_builder.name("_trail_spare");
        spare_builder.bitSize(static_cast<uint16_t>(gap_size));
        spare_builder.spare(true);
        result_fields.push_back(spare_builder.build());
    }

    return result_fields;
}

/// Parse Fixed format with bit gap detection and filling
static ItemVariation parseFixed(pugi::xml_node fixed_node) {
    VariationBuilder builder;
    builder.type(VariationType::Group);

    int length_bytes = fixed_node.attribute("length").as_int(0);
    int total_bits = length_bytes * 8;
    builder.bitSize(static_cast<uint16_t>(total_bits));

    // Use helper to parse fields with gap filling
    auto fields = parseFixedFields(fixed_node, total_bits, false);
    for (auto& field : fields) {
        builder.addField(std::move(field));
    }

    return builder.build();
}

/// Parse Variable format (FX extended)
static ItemVariation parseVariable(pugi::xml_node var_node) {
    VariationBuilder builder;
    builder.type(VariationType::Extended);

    // Check if Variable contains Fixed children (standard structure)
    // <Variable><Fixed>...</Fixed><Fixed>...</Fixed></Variable>
    bool has_fixed_children = false;
    bool is_first_fixed = true;

    for (auto fixed_node : var_node.children("Fixed")) {
        has_fixed_children = true;

        int length_bytes = fixed_node.attribute("length").as_int(0);
        int total_bits = length_bytes * 8;

        // Use helper to parse fields with gap filling and FX detection
        auto octet_fields = parseFixedFields(fixed_node, total_bits, true);

        if (is_first_fixed) {
            // First Fixed element becomes primary fields
            builder.bitSize(static_cast<uint16_t>(total_bits));

            for (auto& f : octet_fields) {
                builder.addField(std::move(f));
            }
            is_first_fixed = false;
        } else {
            // Subsequent Fixed elements become extensions
            builder.addExtension(std::move(octet_fields));
        }
    }

    // Fallback: if no Fixed children, look for Bits directly under Variable
    // (some XML formats may have this structure)
    if (!has_fixed_children) {
        for (auto bits_node : var_node.children("Bits")) {
            auto field = parseBitsElement(bits_node);

            if (bits_node.attribute("fx").as_int(0) == 1 ||
                field.name == "FX" || field.name == "fx") {
                field.is_fx = true;
            }

            builder.addField(std::move(field));
        }
        // Calculate bit_size from fields for fallback case
        builder.calculateBitSize();
    }

    return builder.build();
}

/// Parse Repetitive format
/// Supports optional 'rep' attribute to specify counter size in bytes:
///   rep="1" (default) - 1-byte counter (0-255 repetitions)
///   rep="2" - 2-byte counter (0-65535 repetitions)
///   rep="0" - FX-based repetition (no explicit counter)
static ItemVariation parseRepetitive(pugi::xml_node rep_node) {
    VariationBuilder builder;
    builder.type(VariationType::Repetitive);

    // Parse rep attribute for counter size (in bytes), default is 1 byte (8 bits)
    int rep_bytes = rep_node.attribute("rep").as_int(1);
    if (rep_bytes < 0 || rep_bytes > 8) {
        rep_bytes = 1;  // Clamp to valid range
    }
    builder.counterBits(static_cast<uint8_t>(rep_bytes * 8));

    // Look for child which defines the repeated item structure
    // Can be Fixed, Variable, Compound, or other formats
    if (auto fixed = rep_node.child("Fixed")) {
        auto inner = parseFixed(fixed);
        builder.repetitiveItemSize(inner.bit_size);
        builder.repeatedItem(std::move(inner));
    } else if (auto variable = rep_node.child("Variable")) {
        auto inner = parseVariable(variable);
        builder.repetitiveItemSize(inner.bit_size);
        builder.repeatedItem(std::move(inner));
    } else if (auto compound = rep_node.child("Compound")) {
        auto inner = parseCompound(compound);
        builder.repetitiveItemSize(inner.bit_size);
        builder.repeatedItem(std::move(inner));
    } else if (auto explicit_node = rep_node.child("Explicit")) {
        auto inner = parseExplicit(explicit_node);
        builder.repeatedItem(std::move(inner));
    }

    return builder.build();
}

/// Parse Compound format
/// XML Compound structure:
///   <Compound>
///     <Variable>...</Variable>  ← Sub-FSPEC (presence indicator)
///     <Fixed>...</Fixed>        ← Subfield 1
///     <Fixed>...</Fixed>        ← Subfield 2
///     ...
///   </Compound>
///
/// The first <Variable> child is the sub-FSPEC which indicates which subfields
/// are present. We parse its fields (with BitsPresence indicators) into the
/// Compound's own fields, but don't add it as a subfield since the decoder
/// handles sub-FSPEC automatically.
static ItemVariation parseCompound(pugi::xml_node comp_node) {
    VariationBuilder builder;
    builder.type(VariationType::Compound);

    // Track if we've processed the sub-FSPEC
    bool processed_sub_fspec = false;

    // Each child element after the sub-FSPEC is a subfield
    for (auto child : comp_node.children()) {
        std::string child_name = child.name();

        // Check if this is the sub-FSPEC (first Variable with BitsPresence)
        if (child_name == "Variable" && !processed_sub_fspec) {
            // Verify this is indeed a sub-FSPEC by checking for BitsPresence
            bool has_presence_bits = false;
            for (auto fixed : child.children("Fixed")) {
                for (auto bits : fixed.children("Bits")) {
                    if (bits.child("BitsPresence")) {
                        has_presence_bits = true;
                        break;
                    }
                }
                if (has_presence_bits) break;
            }

            if (has_presence_bits) {
                // Parse the sub-FSPEC fields into the Compound's own fields
                // (for presence_index documentation), but don't add as subfield
                auto sub_fspec = parseVariable(child);
                for (auto& field : sub_fspec.fields) {
                    builder.addField(std::move(field));
                }
                // Also add extension fields
                for (auto& ext : sub_fspec.extensions) {
                    for (auto& field : ext) {
                        builder.addField(std::move(field));
                    }
                }
                processed_sub_fspec = true;
                continue;  // Don't add sub-FSPEC as a subfield
            }
        }

        if (child_name == "Fixed" || child_name == "Variable" ||
            child_name == "Repetitive" || child_name == "Compound") {

            SubItem subfield;
            subfield.name = child.attribute("name").as_string("");

            if (child_name == "Fixed") {
                subfield.variation = std::make_unique<ItemVariation>(parseFixed(child));
            } else if (child_name == "Variable") {
                subfield.variation = std::make_unique<ItemVariation>(parseVariable(child));
            } else if (child_name == "Repetitive") {
                subfield.variation = std::make_unique<ItemVariation>(parseRepetitive(child));
            } else if (child_name == "Compound") {
                subfield.variation = std::make_unique<ItemVariation>(parseCompound(child));
            }

            builder.addSubfield(std::move(subfield));
        }
    }

    return builder.build();
}

/// Parse Explicit format
static ItemVariation parseExplicit(pugi::xml_node exp_node) {
    (void)exp_node;  // Currently unused - Explicit items have opaque content
    return VariationBuilder().type(VariationType::Explicit).build();
}

// ============================================================================
// Conditional Variation Parsing
// ============================================================================

/// Forward declaration for recursive condition parsing
static ItemCondition parseConditionElement(pugi::xml_node node);

/// Parse variation from a child of a condition element
static ItemVariation parseVariationChild(pugi::xml_node parent_node) {
    for (auto child : parent_node.children()) {
        std::string_view name = child.name();
        if (name == "Fixed") {
            return parseFixed(child);
        } else if (name == "Variable") {
            return parseVariable(child);
        } else if (name == "Repetitive") {
            return parseRepetitive(child);
        } else if (name == "Compound") {
            return parseCompound(child);
        } else if (name == "Explicit") {
            return parseExplicit(child);
        }
    }
    return ItemVariation{};
}

/// Parse a condition from <When>, <FieldEquals>, <FieldIn>, <FieldRange>,
/// <FieldBitSet>, <And>, <Or>, <Not> elements
static ItemCondition parseConditionElement(pugi::xml_node node) {
    std::string_view name = node.name();

    if (name == "When" || name == "FieldEquals") {
        // Simple field equals condition
        // Attributes: ref="080/IM" value="0"
        auto ref_str = node.attribute("ref").as_string();
        auto value = node.attribute("value").as_llong();

        if (auto ref = FieldReference::parse(ref_str)) {
            return ItemCondition::fieldEquals(*ref, value);
        }
        return ItemCondition::none();
    }
    else if (name == "FieldIn") {
        // Field in set condition
        // Attributes: ref="080/IM"
        // Children: <Value>0</Value> <Value>1</Value>
        auto ref_str = node.attribute("ref").as_string();
        std::vector<int64_t> values;

        for (auto val_node : node.children("Value")) {
            values.push_back(val_node.text().as_llong());
        }

        if (auto ref = FieldReference::parse(ref_str)) {
            return ItemCondition::fieldIn(*ref, std::move(values));
        }
        return ItemCondition::none();
    }
    else if (name == "FieldRange") {
        // Field range condition
        // Attributes: ref="080/TYPE" min="3" max="10"
        auto ref_str = node.attribute("ref").as_string();
        auto min_val = node.attribute("min").as_llong();
        auto max_val = node.attribute("max").as_llong();

        if (auto ref = FieldReference::parse(ref_str)) {
            return ItemCondition::fieldRange(*ref, min_val, max_val);
        }
        return ItemCondition::none();
    }
    else if (name == "FieldBitSet") {
        // Field bit set condition
        // Attributes: ref="020/FLAGS" mask="0x80"
        auto ref_str = node.attribute("ref").as_string();
        auto mask = node.attribute("mask").as_ullong();

        if (auto ref = FieldReference::parse(ref_str)) {
            return ItemCondition::fieldBitSet(*ref, mask);
        }
        return ItemCondition::none();
    }
    else if (name == "And") {
        // Logical AND of sub-conditions
        std::vector<ItemCondition> subs;
        for (auto child : node.children()) {
            std::string_view child_name = child.name();
            if (child_name == "FieldEquals" || child_name == "FieldIn" ||
                child_name == "FieldRange" || child_name == "FieldBitSet" ||
                child_name == "And" || child_name == "Or" || child_name == "Not") {
                subs.push_back(parseConditionElement(child));
            }
        }
        return ItemCondition::andCondition(std::move(subs));
    }
    else if (name == "Or") {
        // Logical OR of sub-conditions
        std::vector<ItemCondition> subs;
        for (auto child : node.children()) {
            std::string_view child_name = child.name();
            if (child_name == "FieldEquals" || child_name == "FieldIn" ||
                child_name == "FieldRange" || child_name == "FieldBitSet" ||
                child_name == "And" || child_name == "Or" || child_name == "Not") {
                subs.push_back(parseConditionElement(child));
            }
        }
        return ItemCondition::orCondition(std::move(subs));
    }
    else if (name == "Not") {
        // Logical NOT of a sub-condition
        for (auto child : node.children()) {
            std::string_view child_name = child.name();
            if (child_name == "FieldEquals" || child_name == "FieldIn" ||
                child_name == "FieldRange" || child_name == "FieldBitSet" ||
                child_name == "And" || child_name == "Or" || child_name == "Not") {
                return ItemCondition::notCondition(parseConditionElement(child));
            }
        }
        return ItemCondition::none();
    }

    return ItemCondition::none();
}

/// Parse Conditional element containing When clauses and optional Default
/// Returns pair of (default_variation, conditional_variations)
static std::pair<ItemVariation, std::vector<ConditionalVariation>>
parseConditional(pugi::xml_node cond_node) {
    std::vector<ConditionalVariation> conditional_vars;
    ItemVariation default_var;

    for (auto child : cond_node.children()) {
        std::string_view name = child.name();

        if (name == "When") {
            ConditionalVariation cv;

            // Parse condition from When element
            // If When has ref/value attributes, it's a simple FieldEquals
            auto ref_attr = child.attribute("ref");
            auto val_attr = child.attribute("value");

            if (ref_attr && val_attr) {
                auto ref_str = ref_attr.as_string();
                auto value = val_attr.as_llong();

                if (auto ref = FieldReference::parse(ref_str)) {
                    cv.condition = ItemCondition::fieldEquals(*ref, value);
                }
            } else {
                // Look for nested condition elements
                for (auto cond_child : child.children()) {
                    std::string_view cond_name = cond_child.name();
                    if (cond_name == "FieldEquals" || cond_name == "FieldIn" ||
                        cond_name == "FieldRange" || cond_name == "FieldBitSet" ||
                        cond_name == "And" || cond_name == "Or" || cond_name == "Not") {
                        cv.condition = parseConditionElement(cond_child);
                        break;
                    }
                }
            }

            // Parse the variation inside <When>
            cv.variation = parseVariationChild(child);
            conditional_vars.push_back(std::move(cv));
        }
        else if (name == "Default") {
            default_var = parseVariationChild(child);
        }
    }

    // If no explicit default, use the first conditional variation as default
    if (default_var.type == VariationType::Element && default_var.bit_size == 0 &&
        !conditional_vars.empty()) {
        default_var = conditional_vars[0].variation.clone();
    }

    return {std::move(default_var), std::move(conditional_vars)};
}

/// Parse DataItemFormat to get variation
static ItemVariation parseDataItemFormat(pugi::xml_node format_node) {
    // Check for each format type
    if (auto fixed = format_node.child("Fixed")) {
        return parseFixed(fixed);
    }
    if (auto variable = format_node.child("Variable")) {
        return parseVariable(variable);
    }
    if (auto repetitive = format_node.child("Repetitive")) {
        return parseRepetitive(repetitive);
    }
    if (auto compound = format_node.child("Compound")) {
        return parseCompound(compound);
    }
    if (auto explicit_node = format_node.child("Explicit")) {
        return parseExplicit(explicit_node);
    }

    // Default to element
    return ItemVariation{};
}

/// Parse a single DataItem
static DataItemSpec parseDataItem(pugi::xml_node item_node) {
    DataItemSpec item;

    // Get item number from id attribute
    std::string id = item_node.attribute("id").as_string("");
    item.number = parseItemNumber(id);
    item.name = id;

    // Check if mandatory
    std::string rule = item_node.attribute("rule").as_string("");
    item.mandatory = (rule == "mandatory");

    // Get name and definition
    if (auto name_node = item_node.child("DataItemName")) {
        item.title = name_node.text().get();
    }
    if (auto def_node = item_node.child("DataItemDefinition")) {
        item.definition = def_node.text().get();
    }
    if (auto note_node = item_node.child("DataItemNote")) {
        item.remark = note_node.text().get();
    }

    // Parse format
    if (auto format_node = item_node.child("DataItemFormat")) {
        // Check for Conditional element
        if (auto cond_node = format_node.child("Conditional")) {
            auto [default_var, cond_vars] = parseConditional(cond_node);
            item.variation = std::move(default_var);
            item.conditional_variations = std::move(cond_vars);
        } else {
            item.variation = parseDataItemFormat(format_node);
        }
    }

    return item;
}

/// Parse UAP element
static std::vector<UapEntry> parseUapElement(pugi::xml_node uap_node) {
    std::vector<UapEntry> uap;

    for (auto item_node : uap_node.children("UAPItem")) {
        int frn_val = item_node.attribute("frn").as_int(0);
        std::string item_id = item_node.text().get();

        if (item_id.empty() || item_id == "-") {
            // FX bit or spare
            uap.push_back(UapEntry::fx(static_cast<uint8_t>(frn_val)));
        } else {
            // Note: item_num == 0 is valid for item "000" (Message Type)
            uint16_t item_num = parseItemNumber(item_id);
            uap.emplace_back(static_cast<uint8_t>(frn_val), item_num);
        }
    }

    return uap;
}

// ============================================================================
// Main Parser Function
// ============================================================================

/// Parse a single Category XML node into a SpecDocument
static Result<SpecDocument> parseCategoryNode(pugi::xml_node cat_node) {
    SpecDocument doc;
    doc.source_format = SpecFormat::AsterixXml;

    // Parse metadata
    doc.category = static_cast<uint8_t>(cat_node.attribute("id").as_int(0));
    doc.title = cat_node.attribute("name").as_string("");

    // Parse version
    doc.edition = parseVersionString(cat_node.attribute("ver").as_string(""));

    // Check for DataItemDescription container (common in some XML formats)
    auto items_container = cat_node.child("DataItemDescription");
    if (!items_container) {
        items_container = cat_node;  // Items directly under Category
    }

    // Parse all DataItem elements
    for (auto item_node : items_container.children("DataItem")) {
        auto item = parseDataItem(item_node);
        // Note: item.number == 0 is valid (e.g., I000 = Message Type)
        if (item.number > 0 || !item.name.empty()) {
            doc.items.emplace(item.number, std::move(item));
        }
    }

    // Parse all UAP elements (may have multiple with conditions)
    bool has_default_uap = false;
    for (auto uap_node : cat_node.children("UAP")) {
        auto entries = parseUapElement(uap_node);

        // Check for conditional attributes
        auto bit_set_attr = uap_node.attribute("use_if_bit_set");
        auto byte_nr_attr = uap_node.attribute("use_if_byte_nr");
        auto byte_val_attr = uap_node.attribute("is_set_to");
        auto mask_attr = uap_node.attribute("mask");
        auto item_attr = uap_node.attribute("use_if_item");
        auto field_attr = uap_node.attribute("field");
        auto equals_attr = uap_node.attribute("equals");

        if (bit_set_attr) {
            // Conditional UAP: use if specific bit is set
            auto condition = UapCondition::bitSet(
                static_cast<uint8_t>(bit_set_attr.as_int(0)));
            doc.conditional_uaps.emplace_back(condition, std::move(entries));
        } else if (item_attr && field_attr && equals_attr) {
            // Conditional UAP: use if item field equals value (ItemEquals)
            uint16_t item_num = parseItemNumber(item_attr.as_string(""));
            std::string field_name = field_attr.as_string("");
            int64_t field_value = equals_attr.as_llong(0);
            auto condition = UapCondition::itemEquals(item_num, field_name, field_value);
            doc.conditional_uaps.emplace_back(condition, std::move(entries));
        } else if (byte_nr_attr && byte_val_attr) {
            // Conditional UAP: use if specific byte equals value (optionally masked)
            uint8_t byte_nr = static_cast<uint8_t>(byte_nr_attr.as_int(0));
            uint8_t byte_val = static_cast<uint8_t>(byte_val_attr.as_int(0));
            uint8_t mask = 0xFF;
            if (mask_attr) {
                // Parse mask - support both decimal and hex (0x prefix)
                std::string mask_str = mask_attr.as_string("");
                if (mask_str.starts_with("0x") || mask_str.starts_with("0X")) {
                    mask = static_cast<uint8_t>(std::stoul(mask_str, nullptr, 16));
                } else {
                    mask = static_cast<uint8_t>(mask_attr.as_uint(0xFF));
                }
            }
            auto condition = UapCondition::byteEquals(byte_nr, byte_val, mask);
            doc.conditional_uaps.emplace_back(condition, std::move(entries));
        } else {
            // Default (unconditional) UAP
            if (!has_default_uap) {
                doc.uap = std::move(entries);
                has_default_uap = true;
            } else {
                // Additional unconditional UAP - store as conditional with no condition
                doc.conditional_uaps.emplace_back(std::move(entries));
            }
        }
    }

    return doc;
}

/// Parse ASTERIX XML format
/// Expected format: <Asterix><Category id="..." ver="...">...</Category></Asterix>
/// A single category file simply has one Category element inside the Asterix container.
Result<std::vector<SpecDocument>> parseAsterixXml(std::string_view content) {
    pugi::xml_document xml_doc;
    auto result = xml_doc.load_buffer(content.data(), content.size());

    if (!result) {
        return std::unexpected(Error(
            ErrorCode::ParseError,
            std::format("XML parse error: {} at offset {}",
                        result.description(), result.offset)
        ));
    }

    try {
        // Must have Asterix container
        auto asterix_node = xml_doc.child("Asterix");
        if (!asterix_node) {
            return std::unexpected(Error(
                ErrorCode::ParseError,
                "ASTERIX XML must have format: <Asterix><Category>...</Category></Asterix>"
            ));
        }

        std::vector<SpecDocument> docs;

        // Parse all Category children
        for (auto cat_node : asterix_node.children("Category")) {
            auto cat_result = parseCategoryNode(cat_node);
            if (cat_result) {
                docs.push_back(std::move(*cat_result));
            }
            // Continue on error - load as many as possible
        }

        if (docs.empty()) {
            return std::unexpected(Error(
                ErrorCode::ParseError,
                "No Category elements found in Asterix container"
            ));
        }

        return docs;

    } catch (const std::exception& e) {
        return std::unexpected(Error(
            ErrorCode::ParseError,
            std::format("Error parsing ASTERIX XML: {}", e.what())
        ));
    }
}

} // namespace sentrix::spec::detail
