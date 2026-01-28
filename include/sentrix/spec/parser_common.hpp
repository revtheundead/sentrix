// SPDX-License-Identifier: MIT
// SENTRIX - Common Parser Utilities
// Shared utilities for ASTERIX JSON and XML parsers

#pragma once

#include <sentrix/spec/spec_document.hpp>
#include <sentrix/spec/spec_types.hpp>
#include <cmath>
#include <string>
#include <string_view>
#include <unordered_map>

namespace sentrix::spec::detail {

// ============================================================================
// JSON Key Constants - Compile-time string keys for JSON parsing
// ============================================================================

namespace keys {
    // Common keys
    inline constexpr std::string_view kCategories = "categories";
    inline constexpr std::string_view kFormat = "format";
    inline constexpr std::string_view kType = "type";
    inline constexpr std::string_view kTag = "tag";
    inline constexpr std::string_view kContents = "contents";
    inline constexpr std::string_view kName = "name";
    inline constexpr std::string_view kTitle = "title";
    inline constexpr std::string_view kNumber = "number";
    inline constexpr std::string_view kSize = "size";
    inline constexpr std::string_view kFields = "fields";
    inline constexpr std::string_view kItems = "items";
    inline constexpr std::string_view kTypes = "types";
    inline constexpr std::string_view kUap = "uap";

    // ASTERIX JSON specific
    inline constexpr std::string_view kCatalogue = "catalogue";
    inline constexpr std::string_view kEdition = "edition";
    inline constexpr std::string_view kMajor = "major";
    inline constexpr std::string_view kMinor = "minor";
    inline constexpr std::string_view kRule = "rule";
    inline constexpr std::string_view kVariation = "variation";
    inline constexpr std::string_view kDocumentation = "documentation";
    inline constexpr std::string_view kDefinition = "definition";
    inline constexpr std::string_view kRemark = "remark";
    inline constexpr std::string_view kPreamble = "preamble";

    // Field/item keys
    inline constexpr std::string_view kCategory = "category";
    inline constexpr std::string_view kVersion = "version";
    inline constexpr std::string_view kBits = "bits";
    inline constexpr std::string_view kSpare = "spare";
    inline constexpr std::string_view kFx = "fx";
    inline constexpr std::string_view kLsb = "lsb";
    inline constexpr std::string_view kUnit = "unit";
    inline constexpr std::string_view kMin = "min";
    inline constexpr std::string_view kMax = "max";
    inline constexpr std::string_view kValues = "values";
    inline constexpr std::string_view kMandatory = "mandatory";
    inline constexpr std::string_view kFrn = "frn";
    inline constexpr std::string_view kRef = "$ref";
    inline constexpr std::string_view kSubfields = "subfields";
    inline constexpr std::string_view kCounterBits = "counter_bits";
    inline constexpr std::string_view kItemSize = "item_size";
    inline constexpr std::string_view kRep = "rep";

    // Content type strings
    inline constexpr std::string_view kRaw = "Raw";
    inline constexpr std::string_view kElement = "Element";
    inline constexpr std::string_view kGroup = "Group";
    inline constexpr std::string_view kExtended = "Extended";
    inline constexpr std::string_view kRepetitive = "Repetitive";
    inline constexpr std::string_view kCompound = "Compound";
    inline constexpr std::string_view kExplicit = "Explicit";
    inline constexpr std::string_view kInteger = "Integer";
    inline constexpr std::string_view kQuantity = "Quantity";
    inline constexpr std::string_view kTable = "Table";
    inline constexpr std::string_view kString = "String";
    inline constexpr std::string_view kSigned = "signed";
    inline constexpr std::string_view kUnsigned = "unsigned";

    // UAP tag
    inline constexpr std::string_view kUapTag = "Uap";
    inline constexpr std::string_view kContextFree = "ContextFree";
    inline constexpr std::string_view kDependent = "Dependent";
    inline constexpr std::string_view kDefault = "default";
}

// ============================================================================
// Content Type Mapping - Common mappings for all parsers
// ============================================================================

/// Map string type name to ContentType
inline ContentType mapContentType(std::string_view type_str) {
    static const std::unordered_map<std::string_view, ContentType> mapping = {
        {"Raw", ContentType::Raw},
        {"raw", ContentType::Raw},
        {"Integer", ContentType::Unsigned},
        {"Unsigned", ContentType::Unsigned},
        {"uint", ContentType::Unsigned},
        {"unsigned", ContentType::Unsigned},
        {"Signed", ContentType::Signed},
        {"int", ContentType::Signed},
        {"signed", ContentType::Signed},
        {"Quantity", ContentType::Quantity},
        {"float", ContentType::Quantity},
        {"ufloat", ContentType::Quantity},
        {"sfloat", ContentType::Quantity},
        {"Table", ContentType::Table},
        {"table", ContentType::Table},
        {"enum", ContentType::Table},
        {"String", ContentType::String},
        {"string", ContentType::String},
        {"ascii", ContentType::String},
        {"ASCII", ContentType::String},
        {"StringICAO", ContentType::StringICAO},
        {"icao", ContentType::StringICAO},
        {"6bitschar", ContentType::StringICAO},
        {"StringOctal", ContentType::StringOctal},
        {"octal", ContentType::StringOctal},
        {"hex", ContentType::Unsigned},
    };

    auto it = mapping.find(type_str);
    return (it != mapping.end()) ? it->second : ContentType::Raw;
}

/// Map string type name to VariationType
inline VariationType mapVariationType(std::string_view type_str) {
    static const std::unordered_map<std::string_view, VariationType> mapping = {
        {"Element", VariationType::Element},
        {"element", VariationType::Element},
        {"Group", VariationType::Group},
        {"group", VariationType::Group},
        {"Fixed", VariationType::Group},
        {"fixed", VariationType::Group},
        {"Extended", VariationType::Extended},
        {"extended", VariationType::Extended},
        {"Variable", VariationType::Extended},
        {"variable", VariationType::Extended},
        {"Repetitive", VariationType::Repetitive},
        {"repetitive", VariationType::Repetitive},
        {"Compound", VariationType::Compound},
        {"compound", VariationType::Compound},
        {"Explicit", VariationType::Explicit},
        {"explicit", VariationType::Explicit},
    };

    auto it = mapping.find(type_str);
    return (it != mapping.end()) ? it->second : VariationType::Group;
}

/// Check if a type string indicates a signed type
inline bool isSignedType(std::string_view type_str) {
    return type_str == "int" || type_str == "signed" || type_str == "sfloat" ||
           type_str == "Signed";
}

// ============================================================================
// LSB Expression Parsing - Common utilities for scaling factors
// ============================================================================

/// Parse an LSB expression string like "180/2^23" or a direct number string
inline double parseLsbExpression(std::string_view expr) {
    if (expr.empty()) {
        return 1.0;
    }

    try {
        std::string expr_str(expr);

        // Check for division
        size_t slash_pos = expr_str.find('/');
        if (slash_pos == std::string::npos) {
            return std::stod(expr_str);
        }

        double numerator = std::stod(expr_str.substr(0, slash_pos));
        std::string denom_str = expr_str.substr(slash_pos + 1);

        // Check for exponentiation in denominator
        size_t caret_pos = denom_str.find('^');
        if (caret_pos != std::string::npos) {
            double base = std::stod(denom_str.substr(0, caret_pos));
            double exp_val = std::stod(denom_str.substr(caret_pos + 1));
            double denominator = std::pow(base, exp_val);
            if (denominator == 0.0) return 1.0;
            return numerator / denominator;
        }

        double denominator = std::stod(denom_str);
        if (denominator == 0.0) return 1.0;
        return numerator / denominator;
    } catch (const std::exception&) {
        return 1.0;
    }
}

// ============================================================================
// Version Parsing - Common utilities for version strings
// ============================================================================

/// Parse a version string like "1.0" into major/minor components
inline Version parseVersionString(std::string_view ver_str) {
    Version ver{0, 0};

    if (ver_str.empty()) {
        return ver;
    }

    size_t dot_pos = ver_str.find('.');
    if (dot_pos != std::string::npos) {
        try {
            ver.major = static_cast<uint8_t>(std::stoi(std::string(ver_str.substr(0, dot_pos))));
            ver.minor = static_cast<uint8_t>(std::stoi(std::string(ver_str.substr(dot_pos + 1))));
        } catch (...) {
            // Keep defaults
        }
    } else {
        try {
            ver.major = static_cast<uint8_t>(std::stoi(std::string(ver_str)));
        } catch (...) {
            // Keep defaults
        }
    }

    return ver;
}

// ============================================================================
// Item Number Parsing - Parse item numbers from string identifiers
// ============================================================================

/// Special item numbers for non-numeric items
namespace special_items {
    inline constexpr uint16_t SP = 65534;   ///< Special Purpose Field
    inline constexpr uint16_t RE = 65533;   ///< Reserved Expansion Field
    inline constexpr uint16_t RFS = 65532;  ///< Random Field Sequencing

    /// Check if an item number is a special item
    inline constexpr bool isSpecial(uint16_t num) {
        return num >= 65532;
    }

    /// Get the name for a special item number
    inline std::string_view getName(uint16_t num) {
        switch (num) {
            case SP: return "SP";
            case RE: return "RE";
            case RFS: return "RFS";
            default: return "";
        }
    }
}

/// Parse an item number from a string like "010", "140", "SP", "RE", "RFS"
inline uint16_t parseItemNumber(std::string_view item_str) {
    if (item_str.empty()) {
        return 0;
    }

    // Check for special non-numeric items
    if (item_str == "SP" || item_str == "sp") {
        return special_items::SP;
    }
    if (item_str == "RE" || item_str == "re") {
        return special_items::RE;
    }
    if (item_str == "RFS" || item_str == "rfs") {
        return special_items::RFS;
    }

    try {
        return static_cast<uint16_t>(std::stoi(std::string(item_str)));
    } catch (...) {
        return 0;
    }
}

// ============================================================================
// Variation Builder - Fluent API for building ItemVariation objects
// ============================================================================

class VariationBuilder {
public:
    VariationBuilder() = default;

    /// Set the variation type
    VariationBuilder& type(VariationType t) {
        var_.type = t;
        return *this;
    }

    /// Set the bit size
    VariationBuilder& bitSize(uint16_t size) {
        var_.bit_size = size;
        return *this;
    }

    /// Add a field
    VariationBuilder& addField(FieldSpec field) {
        var_.fields.push_back(std::move(field));
        return *this;
    }

    /// Add an FX field
    VariationBuilder& addFxField() {
        var_.fields.push_back(FieldSpec::fx());
        return *this;
    }

    /// Add an extension octet
    VariationBuilder& addExtension(std::vector<FieldSpec> fields) {
        var_.extensions.push_back(std::move(fields));
        return *this;
    }

    /// Add a subfield (for compound items)
    VariationBuilder& addSubfield(SubItem subfield) {
        var_.subfields.push_back(std::move(subfield));
        return *this;
    }

    /// Set counter bits (for repetitive items)
    VariationBuilder& counterBits(uint8_t bits) {
        var_.counter_bits = bits;
        return *this;
    }

    /// Set repetitive item size
    VariationBuilder& repetitiveItemSize(uint16_t size) {
        var_.repetitive_item_size = size;
        return *this;
    }

    /// Set the repeated item (for repetitive items)
    VariationBuilder& repeatedItem(ItemVariation inner) {
        var_.repeated_item = std::make_unique<ItemVariation>(std::move(inner));
        return *this;
    }

    /// Set content type
    VariationBuilder& content(FieldContent c) {
        var_.content = std::move(c);
        return *this;
    }

    /// Calculate bit size from fields
    VariationBuilder& calculateBitSize() {
        var_.bit_size = 0;
        for (const auto& f : var_.fields) {
            var_.bit_size += f.bit_size;
        }
        return *this;
    }

    /// Build and return the variation
    ItemVariation build() {
        return std::move(var_);
    }

    /// Build and return a unique_ptr to the variation
    std::unique_ptr<ItemVariation> buildPtr() {
        return std::make_unique<ItemVariation>(std::move(var_));
    }

private:
    ItemVariation var_;
};

// ============================================================================
// Field Builder - Fluent API for building FieldSpec objects
// ============================================================================

class FieldBuilder {
public:
    FieldBuilder() = default;

    /// Set the field name
    FieldBuilder& name(std::string n) {
        field_.name = std::move(n);
        return *this;
    }

    /// Set the field title
    FieldBuilder& title(std::string t) {
        field_.title = std::move(t);
        return *this;
    }

    /// Set the bit size
    FieldBuilder& bitSize(uint16_t size) {
        field_.bit_size = size;
        return *this;
    }

    /// Mark as spare
    FieldBuilder& spare(bool is_spare = true) {
        field_.is_spare = is_spare;
        return *this;
    }

    /// Mark as FX bit
    FieldBuilder& fx(bool is_fx = true) {
        field_.is_fx = is_fx;
        return *this;
    }

    /// Set presence index (for Compound header bits)
    FieldBuilder& presenceIndex(uint8_t index) {
        field_.presence_index = index;
        return *this;
    }

    /// Set content type
    FieldBuilder& contentType(ContentType type) {
        field_.content.type = type;
        return *this;
    }

    /// Set signed flag
    FieldBuilder& isSigned(bool is_signed) {
        field_.content.is_signed = is_signed;
        return *this;
    }

    /// Set LSB scale
    FieldBuilder& lsb(double value) {
        field_.content.lsb = value;
        return *this;
    }

    /// Set unit
    FieldBuilder& unit(std::string u) {
        field_.content.unit = std::move(u);
        return *this;
    }

    /// Set min value
    FieldBuilder& minValue(double val) {
        field_.content.min_value = val;
        return *this;
    }

    /// Set max value
    FieldBuilder& maxValue(double val) {
        field_.content.max_value = val;
        return *this;
    }

    /// Add a table value
    FieldBuilder& addTableValue(int64_t code, std::string meaning) {
        field_.content.table_values.emplace_back(code, std::move(meaning));
        return *this;
    }

    /// Build and return the field
    FieldSpec build() {
        return std::move(field_);
    }

private:
    FieldSpec field_;
};

// ============================================================================
// DataItem Builder - Fluent API for building DataItemSpec objects
// ============================================================================

class DataItemBuilder {
public:
    DataItemBuilder() = default;

    /// Set the item number
    DataItemBuilder& number(uint16_t n) {
        item_.number = n;
        return *this;
    }

    /// Set the item name
    DataItemBuilder& name(std::string n) {
        item_.name = std::move(n);
        return *this;
    }

    /// Set the item title
    DataItemBuilder& title(std::string t) {
        item_.title = std::move(t);
        return *this;
    }

    /// Set the item definition
    DataItemBuilder& definition(std::string d) {
        item_.definition = std::move(d);
        return *this;
    }

    /// Set the remark
    DataItemBuilder& remark(std::string r) {
        item_.remark = std::move(r);
        return *this;
    }

    /// Mark as mandatory
    DataItemBuilder& mandatory(bool is_mandatory = true) {
        item_.mandatory = is_mandatory;
        return *this;
    }

    /// Set the variation
    DataItemBuilder& variation(ItemVariation var) {
        item_.variation = std::move(var);
        return *this;
    }

    /// Build and return the item
    DataItemSpec build() {
        return std::move(item_);
    }

private:
    DataItemSpec item_;
};

} // namespace sentrix::spec::detail
