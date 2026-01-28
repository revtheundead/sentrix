// SPDX-License-Identifier: MIT
// SENTRIX - Data Item Definitions

#pragma once

#include <sentrix/codec/condition.hpp>
#include <sentrix/codec/field_id.hpp>
#include <sentrix/core/error.hpp>
#include <sentrix/core/types.hpp>
#include <sentrix/utils/bit_reader.hpp>
#include <sentrix/utils/bit_writer.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

namespace sentrix::codec {

// Forward declarations
class ParseContext;
struct DataItemDef;

// ============================================================================
// Decode Warnings
// ============================================================================

/// Types of warnings that can occur during decoding
enum class DecodeWarningType {
    UnexpectedFxBit,      ///< FX=1 but no extension defined in spec
    TruncatedData,        ///< Item ended earlier than expected
    InvalidFieldValue,    ///< Value out of expected range
    ExtraData,            ///< Unexpected trailing data
    InvalidTableValue,    ///< Value not found in table definition
    ReservedBitsSet,      ///< Spare/reserved bits are non-zero
    CounterOverflow,      ///< Repetition counter exceeds reasonable limit
    MalformedFspec        ///< FSPEC structure is malformed
};

/// A warning generated during decoding (non-fatal issue)
struct DecodeWarning {
    DecodeWarningType type;           ///< Warning category
    DataItemNumber item;              ///< Item that caused the warning
    std::string message;              ///< Human-readable description
    size_t byte_offset = 0;           ///< Byte offset in data where warning occurred

    DecodeWarning() = default;
    DecodeWarning(DecodeWarningType t, DataItemNumber i, std::string msg, size_t offset = 0)
        : type(t), item(i), message(std::move(msg)), byte_offset(offset) {}
};

// ============================================================================
// Parsed Data Item
// ============================================================================

struct ParsedDataItem {
    DataItemNumber number;
    std::string_view name;
    std::vector<uint8_t> raw_data;
    std::unordered_map<FieldId, FieldValue> fields;  // FieldId keys for zero-allocation

    // Field access by name (computes hash at call site, optimized away if constexpr)
    template<typename T>
    [[nodiscard]] std::optional<T> get(std::string_view field_name) const {
        return getById<T>(fieldId(field_name));
    }

    // Field access by pre-computed FieldId (fastest, zero allocation)
    template<typename T>
    [[nodiscard]] std::optional<T> getById(FieldId id) const {
        auto it = fields.find(id);
        if (it == fields.end()) return std::nullopt;
        if (auto* val = it->second.get<T>()) {
            return *val;
        }
        return std::nullopt;
    }

    // Check field presence by name
    [[nodiscard]] bool has(std::string_view field_name) const {
        return hasById(fieldId(field_name));
    }

    // Check field presence by pre-computed FieldId
    [[nodiscard]] bool hasById(FieldId id) const {
        return fields.contains(id);
    }

    // For dynamic items: get the entire variant value
    std::optional<FieldValue> value;
};

// ============================================================================
// Transparent Hash and Equality for Heterogeneous Lookup
// ============================================================================

/// Hash functor supporting heterogeneous lookup (string_view -> string map)
struct StringHash {
    using is_transparent = void;
    [[nodiscard]] size_t operator()(std::string_view sv) const noexcept {
        return std::hash<std::string_view>{}(sv);
    }
    [[nodiscard]] size_t operator()(const std::string& s) const noexcept {
        return std::hash<std::string_view>{}(s);
    }
};

/// Equality functor supporting heterogeneous lookup
struct StringEqual {
    using is_transparent = void;
    [[nodiscard]] bool operator()(std::string_view lhs, std::string_view rhs) const noexcept {
        return lhs == rhs;
    }
};

// ============================================================================
// Parse Context: Passed through parsing for context-dependent items
// ============================================================================

class ParseContext {
public:
    explicit ParseContext(Category cat) : category_(cat) {}

    [[nodiscard]] Category category() const noexcept { return category_; }

    // Store parsed item for later context lookups (stores a copy to avoid dangling pointers)
    void addParsedItem(DataItemNumber num, const ParsedDataItem& item) {
        parsed_items_[num] = item;
    }

    // Get previously parsed item by number
    [[nodiscard]] const ParsedDataItem* getItemByNumber(DataItemNumber num) const {
        auto it = parsed_items_.find(num);
        return it != parsed_items_.end() ? &it->second : nullptr;
    }

    // Get field from previously parsed item
    template<typename T>
    [[nodiscard]] std::optional<T> getField(DataItemNumber num,
                                            std::string_view field) const {
        if (auto* item = getItemByNumber(num)) {
            return item->get<T>(field);
        }
        return std::nullopt;
    }

    // Custom context data (for category-specific needs)
    template<typename T>
    void set(std::string_view key, T value) {
        // Use insert_or_assign to avoid allocation when key already exists
        auto it = custom_data_.find(key);
        if (it != custom_data_.end()) {
            it->second = FieldValue(std::move(value));
        } else {
            custom_data_.emplace(std::string(key), FieldValue(std::move(value)));
        }
    }

    template<typename T>
    [[nodiscard]] std::optional<T> get(std::string_view key) const {
        auto it = custom_data_.find(key);  // Heterogeneous lookup - no allocation
        if (it != custom_data_.end()) {
            if (auto* val = it->second.get<T>()) {
                return *val;
            }
        }
        return std::nullopt;
    }

    /// Get all parsed items for iteration
    [[nodiscard]] const std::unordered_map<DataItemNumber, ParsedDataItem>&
    parsedItems() const noexcept { return parsed_items_; }

    /// Get count of parsed items
    [[nodiscard]] size_t parsedItemCount() const noexcept { return parsed_items_.size(); }

    // ========================================================================
    // Decode Warnings
    // ========================================================================

    /// Add a warning during decoding
    void addWarning(DecodeWarning warning) {
        warnings_.push_back(std::move(warning));
    }

    /// Add a warning with convenience parameters
    void addWarning(DecodeWarningType type, DataItemNumber item,
                    std::string message, size_t offset = 0) {
        warnings_.emplace_back(type, item, std::move(message), offset);
    }

    /// Get all warnings collected during parsing
    [[nodiscard]] const std::vector<DecodeWarning>& warnings() const noexcept {
        return warnings_;
    }

    /// Check if any warnings were generated
    [[nodiscard]] bool hasWarnings() const noexcept {
        return !warnings_.empty();
    }

    /// Get warning count
    [[nodiscard]] size_t warningCount() const noexcept {
        return warnings_.size();
    }

    /// Clear all warnings
    void clearWarnings() noexcept {
        warnings_.clear();
    }

private:
    Category category_;
    std::unordered_map<DataItemNumber, ParsedDataItem> parsed_items_;  // Stored by value to avoid dangling pointers
    std::unordered_map<std::string, FieldValue, StringHash, StringEqual> custom_data_;  // Heterogeneous lookup
    std::vector<DecodeWarning> warnings_;
};

// ============================================================================
// Field Definition within a Data Item
// ============================================================================

struct FieldDef {
    std::string_view name;
    size_t bit_offset = 0;      // Offset from start of data item (or sub-item)
    size_t bit_size = 0;        // Size in bits
    FieldType type = FieldType::Unsigned;

    // For scaled numeric types
    double scale = 1.0;
    double offset = 0.0;

    // Metadata
    std::string_view unit;
    std::string_view description;

    // For enums: value -> name mapping (optional)
    std::span<const std::pair<int, std::string_view>> enum_values = {};

    // Parse this field from reader into FieldValue
    [[nodiscard]] Result<FieldValue> parse(utils::BitReader& reader) const;

    // Encode this field from FieldValue
    Result<void> encode(utils::BitWriter& writer, const FieldValue& value) const;
};

// ============================================================================
// Conditional Field Set: A set of fields with a condition for when to use them
// ============================================================================

/// A set of fields that apply when a condition is met.
/// Used for data items that have different field layouts based on runtime
/// conditions (e.g., message type field values).
struct ConditionalFieldSet {
    ItemCondition condition;           ///< Condition for when to use this field set
    std::span<const FieldDef> fields;  ///< Fields to use when condition is met
    size_t fixed_size = 0;             ///< Override size if different from default (0 = use def.fixed_size)

    ConditionalFieldSet() = default;

    ConditionalFieldSet(ItemCondition cond, std::span<const FieldDef> flds, size_t size = 0)
        : condition(std::move(cond)), fields(flds), fixed_size(size) {}
};

// ============================================================================
// Data Item Parser Function Types
// ============================================================================

// Standard parser: reads bytes based on item type
using ItemParser = std::function<Result<ParsedDataItem>(
    utils::BitReader& reader,
    const DataItemDef& def,
    ParseContext& ctx
)>;

// Dynamic parser: for items whose structure depends on context (CAT253 DI100)
using DynamicParser = std::function<Result<ParsedDataItem>(
    utils::BitReader& reader,
    const DataItemDef& def,
    const ParseContext& ctx
)>;

// Size calculator: for variable-size items
using SizeCalculator = std::function<Result<size_t>(
    utils::BitReader& reader,
    const DataItemDef& def
)>;

// Encoder function
using ItemEncoder = std::function<Result<void>(
    utils::BitWriter& writer,
    const ParsedDataItem& item,
    const DataItemDef& def
)>;

// ============================================================================
// Data Item Definition
// ============================================================================

struct DataItemDef {
    DataItemNumber number;         // DI number (e.g., 010, 140)
    FieldRefNumber frn;            // FSPEC position (1-based)
    std::string_view name;
    std::string_view description;
    DataItemType type = DataItemType::Fixed;

    // For Fixed type: size in bytes
    size_t fixed_size = 0;

    // For Repetitive type: size of each repeated item
    size_t repetitive_item_size = 0;

    // For Compound type: sub-item definitions
    std::span<const DataItemDef> sub_items = {};

    // Field definitions within this item (default fields)
    std::span<const FieldDef> fields = {};

    // Conditional field sets (checked in order, first match wins)
    // If a condition matches, its fields are used instead of the default fields.
    // Falls back to default fields if no condition matches.
    std::span<const ConditionalFieldSet> conditional_fields = {};

    // Custom parsers and encoders (extension points)
    // - custom_parser: Override default parsing for this item
    // - dynamic_parser: Required for Dynamic type items
    // - size_calculator: Required for Compound/Dynamic types without fixed size
    // - custom_encoder: Override default encoding for this item
    ItemParser custom_parser = {};
    DynamicParser dynamic_parser = {};
    SizeCalculator size_calculator = {};
    ItemEncoder custom_encoder = {};

    // Is this a mandatory item?
    bool mandatory = false;

    // ========================================================================
    // Parsing helpers
    // ========================================================================

    // Calculate size of this item (for fixed types, or peek for variable)
    [[nodiscard]] Result<size_t> calculateSize(utils::BitReader& reader) const;

    // Parse this item
    [[nodiscard]] Result<ParsedDataItem> parse(utils::BitReader& reader,
                                               ParseContext& ctx) const;

    // Encode this item (uses default field set)
    [[nodiscard]] Result<void> encode(utils::BitWriter& writer,
                                      const ParsedDataItem& item) const;

    // Encode this item with context (supports conditional field selection)
    [[nodiscard]] Result<void> encode(utils::BitWriter& writer,
                                      const ParsedDataItem& item,
                                      const ParseContext& ctx) const;
};

// ============================================================================
// Standard Parsers for Common Item Types
// ============================================================================

namespace parsers {

// Fixed-size item parser
Result<ParsedDataItem> parseFixed(utils::BitReader& reader,
                                  const DataItemDef& def,
                                  ParseContext& ctx);

// Extended item parser (FX bit continuation)
Result<ParsedDataItem> parseExtended(utils::BitReader& reader,
                                     const DataItemDef& def,
                                     ParseContext& ctx);

// Variable-length item parser (1-byte length prefix)
Result<ParsedDataItem> parseVariable(utils::BitReader& reader,
                                     const DataItemDef& def,
                                     ParseContext& ctx);

// Repetitive item parser (1-byte count prefix)
Result<ParsedDataItem> parseRepetitive(utils::BitReader& reader,
                                       const DataItemDef& def,
                                       ParseContext& ctx);

// Compound item parser (sub-FSPEC + sub-items)
Result<ParsedDataItem> parseCompound(utils::BitReader& reader,
                                     const DataItemDef& def,
                                     ParseContext& ctx);

// Explicit item parser (length prefix + data)
Result<ParsedDataItem> parseExplicit(utils::BitReader& reader,
                                     const DataItemDef& def,
                                     ParseContext& ctx);

// Get parser for item type
[[nodiscard]] ItemParser getParserForType(DataItemType type);

} // namespace parsers

// ============================================================================
// Standard Encoders for Common Item Types
// ============================================================================

namespace encoders {

Result<void> encodeFixed(utils::BitWriter& writer,
                         const ParsedDataItem& item,
                         const DataItemDef& def);

Result<void> encodeExtended(utils::BitWriter& writer,
                            const ParsedDataItem& item,
                            const DataItemDef& def);

Result<void> encodeVariable(utils::BitWriter& writer,
                            const ParsedDataItem& item,
                            const DataItemDef& def);

Result<void> encodeRepetitive(utils::BitWriter& writer,
                              const ParsedDataItem& item,
                              const DataItemDef& def);

Result<void> encodeCompound(utils::BitWriter& writer,
                            const ParsedDataItem& item,
                            const DataItemDef& def);

} // namespace encoders

// ============================================================================
// Data Item Definition Builder (for cleaner codec definitions)
// ============================================================================

class DataItemDefBuilder {
public:
    DataItemDefBuilder& number(uint16_t num) {
        def_.number = di(num);
        return *this;
    }

    DataItemDefBuilder& frn(uint8_t f) {
        def_.frn = sentrix::frn(f);
        return *this;
    }

    DataItemDefBuilder& name(std::string_view n) {
        def_.name = n;
        return *this;
    }

    DataItemDefBuilder& description(std::string_view d) {
        def_.description = d;
        return *this;
    }

    DataItemDefBuilder& type(DataItemType t) {
        def_.type = t;
        return *this;
    }

    DataItemDefBuilder& fixedSize(size_t size) {
        def_.type = DataItemType::Fixed;
        def_.fixed_size = size;
        return *this;
    }

    DataItemDefBuilder& repetitiveItemSize(size_t size) {
        def_.type = DataItemType::Repetitive;
        def_.repetitive_item_size = size;
        return *this;
    }

    DataItemDefBuilder& fields(std::span<const FieldDef> f) {
        def_.fields = f;
        return *this;
    }

    DataItemDefBuilder& subItems(std::span<const DataItemDef> items) {
        def_.type = DataItemType::Compound;
        def_.sub_items = items;
        return *this;
    }

    DataItemDefBuilder& mandatory(bool m = true) {
        def_.mandatory = m;
        return *this;
    }

    DataItemDefBuilder& customParser(ItemParser parser) {
        def_.custom_parser = std::move(parser);
        return *this;
    }

    DataItemDefBuilder& dynamicParser(DynamicParser parser) {
        def_.type = DataItemType::Dynamic;
        def_.dynamic_parser = std::move(parser);
        return *this;
    }

    [[nodiscard]] DataItemDef build() const { return def_; }

private:
    DataItemDef def_{};
};

} // namespace sentrix::codec
