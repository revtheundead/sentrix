// SPDX-License-Identifier: MIT
// SENTRIX - Codec Builder for Fluent Codec Construction

#pragma once

#include <sentrix/codec/codec_base.hpp>
#include <sentrix/codec/condition.hpp>
#include <sentrix/codec/data_item.hpp>
#include <sentrix/core/error.hpp>
#include <sentrix/core/types.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sentrix::codec {

// Forward declaration
class CodecBuilder;

// ============================================================================
// ConditionalItemBuilder: Builder for conditional data items
//
// Used to define data items with field variations that depend on runtime
// conditions (e.g., message type field values).
//
// Example usage:
//
//   auto codec = CodecBuilder::create(cat(253), {1, 0})
//       .addFixedItem(di(20), frn(1), "Message Type", 1, MsgTypeFields)
//       .addConditionalFixedItem(di(100), frn(5), "Conditional Data")
//           .defaultVariation(2, StatusFields)
//           .whenFieldEquals(di(20), "MsgType", 1, 4, ExtStatusFields)
//           .endConditional()
//       .build();
// ============================================================================

class ConditionalItemBuilder {
public:
    /// Create a new conditional item builder
    /// @param parent The parent CodecBuilder
    /// @param base_def The base data item definition (type and metadata)
    ConditionalItemBuilder(CodecBuilder& parent, DataItemDef base_def);

    // ========================================================================
    // Variation configuration
    // ========================================================================

    /// Set the default (unconditional) field set.
    /// Used when no conditional variation matches.
    /// @param size Size in bytes for the default variation
    /// @param fields Field definitions for the default variation
    ConditionalItemBuilder& defaultVariation(size_t size, std::span<const FieldDef> fields);

    /// Add a conditional variation with a custom condition.
    /// Conditions are checked in order; first match wins.
    /// @param condition The condition to check
    /// @param size Size in bytes for this variation
    /// @param fields Field definitions for this variation
    ConditionalItemBuilder& when(ItemCondition condition, size_t size,
                                  std::span<const FieldDef> fields);

    /// Convenience: Add a variation when a field equals a specific value.
    /// @param item Data item number containing the condition field
    /// @param field Field name to check
    /// @param value Value to compare against
    /// @param size Size in bytes for this variation
    /// @param fields Field definitions for this variation
    ConditionalItemBuilder& whenFieldEquals(DataItemNumber item, std::string_view field,
                                             int64_t value, size_t size,
                                             std::span<const FieldDef> fields);

    /// Convenience: Add a variation when a field is in a set of values.
    /// @param item Data item number containing the condition field
    /// @param field Field name to check
    /// @param values Set of values to check membership
    /// @param size Size in bytes for this variation
    /// @param fields Field definitions for this variation
    ConditionalItemBuilder& whenFieldIn(DataItemNumber item, std::string_view field,
                                         std::vector<int64_t> values, size_t size,
                                         std::span<const FieldDef> fields);

    /// Convenience: Add a variation when a field is within a range.
    /// @param item Data item number containing the condition field
    /// @param field Field name to check
    /// @param min Minimum value (inclusive)
    /// @param max Maximum value (inclusive)
    /// @param size Size in bytes for this variation
    /// @param fields Field definitions for this variation
    ConditionalItemBuilder& whenFieldRange(DataItemNumber item, std::string_view field,
                                            int64_t min, int64_t max, size_t size,
                                            std::span<const FieldDef> fields);

    /// Finish the conditional item and return to the parent builder.
    /// Adds the completed conditional item to the codec.
    CodecBuilder& endConditional();

private:
    CodecBuilder& parent_;
    DataItemDef def_;
    std::vector<ConditionalFieldSet> conditionals_;
};

// ============================================================================
// CodecBuilder: Fluent API for constructing category codecs
//
// Supports two modes:
// 1. Create: Build a new codec from scratch
// 2. Extend: Build a codec based on an existing one (copy and modify)
//
// Example usage:
//
//   // Create new category
//   auto codec = CodecBuilder::create(cat(199), {1, 0})
//       .withName("Custom Category 199")
//       .withDescription("My custom ASTERIX category")
//       .addFixedItem(di(10), frn(1), "Data Source Identifier", 2, I010_Fields)
//       .addFixedItem(di(20), frn(2), "Target Report Descriptor", 1, I020_Fields)
//       .build();
//
//   // Extend existing category
//   auto* base = CategoryRegistry::instance().getCodec(cat(48));
//   auto extended = CodecBuilder::extend(*base)
//       .withName("Extended CAT048")
//       .addFixedItem(di(500), frn(29), "Custom Extension", 4, customFields)
//       .removeItem(di(253))
//       .build();
// ============================================================================

class CodecBuilder {
public:
    // ========================================================================
    // Custom hooks for decode/encode
    // ========================================================================

    using PostDecodeHook = std::function<Result<void>(Message&, ParseContext&)>;
    using PreEncodeHook = std::function<Result<void>(const Message&, Fspec&)>;

    // ========================================================================
    // Factory methods
    // ========================================================================

    // Create a new codec from scratch
    static CodecBuilder create(Category cat, Version edition);

    // Extend an existing codec (copies all items)
    static CodecBuilder extend(const ICategoryCodec& base);

    // ========================================================================
    // Metadata configuration
    // ========================================================================

    // Set codec name
    CodecBuilder& withName(std::string_view name);

    // Set codec description
    CodecBuilder& withDescription(std::string_view desc);

    // ========================================================================
    // Data item management
    // ========================================================================

    // Add a data item definition
    CodecBuilder& addItem(DataItemDef def);

    // Add a fixed-size data item (convenience method)
    CodecBuilder& addFixedItem(
        DataItemNumber num,
        FieldRefNumber frn,
        std::string_view name,
        size_t size,
        std::span<const FieldDef> fields,
        std::string_view description = "");

    // Add an extended data item (FX bit continuation)
    CodecBuilder& addExtendedItem(
        DataItemNumber num,
        FieldRefNumber frn,
        std::string_view name,
        std::span<const FieldDef> fields,
        std::string_view description = "");

    // Add a variable-length data item (1-byte length prefix)
    CodecBuilder& addVariableItem(
        DataItemNumber num,
        FieldRefNumber frn,
        std::string_view name,
        std::span<const FieldDef> fields,
        std::string_view description = "");

    // Add a repetitive data item (1-byte count prefix)
    CodecBuilder& addRepetitiveItem(
        DataItemNumber num,
        FieldRefNumber frn,
        std::string_view name,
        size_t item_size,
        std::span<const FieldDef> fields,
        std::string_view description = "");

    // Add a compound data item (sub-FSPEC + sub-items)
    CodecBuilder& addCompoundItem(
        DataItemNumber num,
        FieldRefNumber frn,
        std::string_view name,
        std::span<const DataItemDef> sub_items,
        std::string_view description = "");

    // Add an explicit data item (length prefix + data)
    CodecBuilder& addExplicitItem(
        DataItemNumber num,
        FieldRefNumber frn,
        std::string_view name,
        std::span<const FieldDef> fields,
        std::string_view description = "");

    // Add an item with custom parser
    CodecBuilder& addCustomItem(
        DataItemNumber num,
        FieldRefNumber frn,
        std::string_view name,
        ItemParser parser,
        std::string_view description = "");

    // ========================================================================
    // Conditional item builders
    // ========================================================================

    /// Start building a conditional Fixed item.
    /// Use the returned builder to configure field variations.
    /// @param num Data item number
    /// @param frn Field reference number (FSPEC position)
    /// @param name Item name
    /// @param description Optional description
    ConditionalItemBuilder addConditionalFixedItem(
        DataItemNumber num,
        FieldRefNumber frn,
        std::string_view name,
        std::string_view description = "");

    /// Start building a conditional Extended item.
    /// Use the returned builder to configure field variations.
    /// @param num Data item number
    /// @param frn Field reference number (FSPEC position)
    /// @param name Item name
    /// @param description Optional description
    ConditionalItemBuilder addConditionalExtendedItem(
        DataItemNumber num,
        FieldRefNumber frn,
        std::string_view name,
        std::string_view description = "");

    // ========================================================================
    // Item modification (extend mode)
    // ========================================================================

    // Remove an item by number
    CodecBuilder& removeItem(DataItemNumber num);

    // Modify an existing item
    CodecBuilder& modifyItem(
        DataItemNumber num,
        std::function<void(DataItemDef&)> modifier);

    // Replace an item entirely
    CodecBuilder& replaceItem(DataItemNumber num, DataItemDef new_def);

    // Set item as mandatory
    CodecBuilder& setMandatory(DataItemNumber num, bool mandatory = true);

    // ========================================================================
    // Custom hooks
    // ========================================================================

    // Add post-decode hook (called after standard decoding)
    CodecBuilder& onPostDecode(PostDecodeHook hook);

    // Add pre-encode hook (called before standard encoding)
    CodecBuilder& onPreEncode(PreEncodeHook hook);

    // ========================================================================
    // Build
    // ========================================================================

    // Build the codec with validation
    // Returns error details on failure (e.g., missing category, duplicate FRNs)
    [[nodiscard]] Result<std::unique_ptr<ICategoryCodec>> build();

    // Friend class for conditional item builder
    friend class ConditionalItemBuilder;

private:
    CodecBuilder() = default;

    /// Add a completed conditional item from the ConditionalItemBuilder.
    /// Called by ConditionalItemBuilder::endConditional().
    void addCompletedConditionalItem(DataItemDef def,
                                      std::vector<ConditionalFieldSet> conditionals);

    std::optional<Category> category_;
    Version edition_{};
    std::string name_;
    std::string description_;
    std::vector<DataItemDef> items_;
    std::unordered_map<DataItemNumber, std::vector<ConditionalFieldSet>> conditional_items_;
    PostDecodeHook post_decode_hook_;
    PreEncodeHook pre_encode_hook_;
};

// ============================================================================
// BuiltCodec: Implementation of ICategoryCodec created by CodecBuilder
//
// Internal implementation - not for direct use.
// This class owns all field definitions and sub-item definitions to ensure
// memory safety when extending existing codecs.
// ============================================================================

class BuiltCodec : public ICategoryCodec {
public:
    // Storage for owned conditional field set data
    struct OwnedConditionalFieldSetData {
        ItemCondition condition;
        std::vector<FieldDef> fields;
        size_t fixed_size = 0;
    };

    // Storage for owned field definitions (keyed by item number)
    struct OwnedItemData {
        std::vector<FieldDef> fields;
        std::vector<DataItemDef> sub_items;
        // Recursive storage for sub-item fields
        std::vector<std::unique_ptr<OwnedItemData>> sub_item_data;
        // Storage for conditional field sets
        std::vector<OwnedConditionalFieldSetData> conditional_data;
        // Vector to back the span (points into conditional_data)
        std::vector<ConditionalFieldSet> conditional_field_sets;
    };

    BuiltCodec(
        Category category,
        Version edition,
        std::string name,
        std::string description,
        std::vector<DataItemDef> items,
        std::unordered_map<DataItemNumber, std::vector<ConditionalFieldSet>> conditional_items,
        CodecBuilder::PostDecodeHook post_decode_hook,
        CodecBuilder::PreEncodeHook pre_encode_hook);

    // Non-copyable (due to self-referential spans)
    BuiltCodec(const BuiltCodec&) = delete;
    BuiltCodec& operator=(const BuiltCodec&) = delete;

    // Movable with care (spans need rebinding - disabled for safety)
    BuiltCodec(BuiltCodec&&) = delete;
    BuiltCodec& operator=(BuiltCodec&&) = delete;

    // ========================================================================
    // ICategoryCodec interface
    // ========================================================================

    [[nodiscard]] Category category() const noexcept override { return category_; }
    [[nodiscard]] Version edition() const noexcept override { return edition_; }
    [[nodiscard]] std::string_view name() const noexcept override { return name_; }
    [[nodiscard]] std::string_view description() const noexcept override {
        return description_;
    }

    [[nodiscard]] std::span<const DataItemDef> dataItemDefs() const override {
        return items_;
    }

protected:
    [[nodiscard]] Result<void> postDecode(
        Message& message, ParseContext& ctx) const override;

    [[nodiscard]] Result<void> preEncode(
        const Message& message, Fspec& fspec) const override;

private:
    // Deep copy fields and sub-items, updating spans to point to owned storage
    void initializeOwnedData();
    void copyItemData(DataItemDef& item, OwnedItemData& storage);

    Category category_;
    Version edition_;
    std::string name_;
    std::string description_;
    std::vector<DataItemDef> items_;
    std::unordered_map<DataItemNumber, std::vector<ConditionalFieldSet>> conditional_items_;
    CodecBuilder::PostDecodeHook post_decode_hook_;
    CodecBuilder::PreEncodeHook pre_encode_hook_;

    // Owned storage for field definitions (indexed by item position in items_)
    std::vector<std::unique_ptr<OwnedItemData>> owned_data_;
};

} // namespace sentrix::codec
