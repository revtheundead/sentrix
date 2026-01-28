// SPDX-License-Identifier: MIT
// SENTRIX - Codec Builder Implementation

#include <sentrix/codec/codec_builder.hpp>
#include <sentrix/codec/condition.hpp>
#include <algorithm>
#include <set>

namespace sentrix::codec {

// ============================================================================
// ConditionalItemBuilder implementation
// ============================================================================

ConditionalItemBuilder::ConditionalItemBuilder(CodecBuilder& parent, DataItemDef base_def)
    : parent_(parent)
    , def_(std::move(base_def)) {
}

ConditionalItemBuilder& ConditionalItemBuilder::defaultVariation(
    size_t size, std::span<const FieldDef> fields) {
    def_.fixed_size = size;
    def_.fields = fields;
    return *this;
}

ConditionalItemBuilder& ConditionalItemBuilder::when(
    ItemCondition condition, size_t size, std::span<const FieldDef> fields) {
    conditionals_.emplace_back(std::move(condition), fields, size);
    return *this;
}

ConditionalItemBuilder& ConditionalItemBuilder::whenFieldEquals(
    DataItemNumber item, std::string_view field,
    int64_t value, size_t size, std::span<const FieldDef> fields) {
    auto ref = CodecFieldRef::field(item, field);
    return when(ItemCondition::fieldEquals(std::move(ref), value), size, fields);
}

ConditionalItemBuilder& ConditionalItemBuilder::whenFieldIn(
    DataItemNumber item, std::string_view field,
    std::vector<int64_t> values, size_t size, std::span<const FieldDef> fields) {
    auto ref = CodecFieldRef::field(item, field);
    return when(ItemCondition::fieldIn(std::move(ref), std::move(values)), size, fields);
}

ConditionalItemBuilder& ConditionalItemBuilder::whenFieldRange(
    DataItemNumber item, std::string_view field,
    int64_t min, int64_t max, size_t size, std::span<const FieldDef> fields) {
    auto ref = CodecFieldRef::field(item, field);
    return when(ItemCondition::fieldRange(std::move(ref), min, max), size, fields);
}

CodecBuilder& ConditionalItemBuilder::endConditional() {
    parent_.addCompletedConditionalItem(std::move(def_), std::move(conditionals_));
    return parent_;
}

// ============================================================================
// CodecBuilder: Factory methods
// ============================================================================

CodecBuilder CodecBuilder::create(Category cat, Version edition) {
    CodecBuilder builder;
    builder.category_ = cat;
    builder.edition_ = edition;
    return builder;
}

CodecBuilder CodecBuilder::extend(const ICategoryCodec& base) {
    CodecBuilder builder;
    builder.category_ = base.category();
    builder.edition_ = base.edition();
    builder.name_ = std::string(base.name());
    builder.description_ = std::string(base.description());

    // Copy all item definitions
    auto defs = base.dataItemDefs();
    builder.items_.reserve(defs.size());
    for (const auto& def : defs) {
        builder.items_.push_back(def);
    }

    return builder;
}

// ============================================================================
// CodecBuilder: Metadata configuration
// ============================================================================

CodecBuilder& CodecBuilder::withName(std::string_view name) {
    name_ = std::string(name);
    return *this;
}

CodecBuilder& CodecBuilder::withDescription(std::string_view desc) {
    description_ = std::string(desc);
    return *this;
}

// ============================================================================
// CodecBuilder: Data item management
// ============================================================================

CodecBuilder& CodecBuilder::addItem(DataItemDef def) {
    items_.push_back(std::move(def));
    return *this;
}

CodecBuilder& CodecBuilder::addFixedItem(
    DataItemNumber num,
    FieldRefNumber frn_val,
    std::string_view name,
    size_t size,
    std::span<const FieldDef> fields,
    std::string_view description) {

    DataItemDef def{};
    def.number = num;
    def.frn = frn_val;
    def.name = name;
    def.description = description;
    def.type = DataItemType::Fixed;
    def.fixed_size = size;
    def.fields = fields;

    return addItem(std::move(def));
}

CodecBuilder& CodecBuilder::addExtendedItem(
    DataItemNumber num,
    FieldRefNumber frn_val,
    std::string_view name,
    std::span<const FieldDef> fields,
    std::string_view description) {

    DataItemDef def{};
    def.number = num;
    def.frn = frn_val;
    def.name = name;
    def.description = description;
    def.type = DataItemType::Extended;
    def.fields = fields;

    return addItem(std::move(def));
}

CodecBuilder& CodecBuilder::addVariableItem(
    DataItemNumber num,
    FieldRefNumber frn_val,
    std::string_view name,
    std::span<const FieldDef> fields,
    std::string_view description) {

    DataItemDef def{};
    def.number = num;
    def.frn = frn_val;
    def.name = name;
    def.description = description;
    def.type = DataItemType::Variable;
    def.fields = fields;

    return addItem(std::move(def));
}

CodecBuilder& CodecBuilder::addRepetitiveItem(
    DataItemNumber num,
    FieldRefNumber frn_val,
    std::string_view name,
    size_t item_size,
    std::span<const FieldDef> fields,
    std::string_view description) {

    DataItemDef def{};
    def.number = num;
    def.frn = frn_val;
    def.name = name;
    def.description = description;
    def.type = DataItemType::Repetitive;
    def.repetitive_item_size = item_size;
    def.fields = fields;

    return addItem(std::move(def));
}

CodecBuilder& CodecBuilder::addCompoundItem(
    DataItemNumber num,
    FieldRefNumber frn_val,
    std::string_view name,
    std::span<const DataItemDef> sub_items,
    std::string_view description) {

    DataItemDef def{};
    def.number = num;
    def.frn = frn_val;
    def.name = name;
    def.description = description;
    def.type = DataItemType::Compound;
    def.sub_items = sub_items;

    return addItem(std::move(def));
}

CodecBuilder& CodecBuilder::addExplicitItem(
    DataItemNumber num,
    FieldRefNumber frn_val,
    std::string_view name,
    std::span<const FieldDef> fields,
    std::string_view description) {

    DataItemDef def{};
    def.number = num;
    def.frn = frn_val;
    def.name = name;
    def.description = description;
    def.type = DataItemType::Explicit;
    def.fields = fields;

    return addItem(std::move(def));
}

CodecBuilder& CodecBuilder::addCustomItem(
    DataItemNumber num,
    FieldRefNumber frn_val,
    std::string_view name,
    ItemParser parser,
    std::string_view description) {

    DataItemDef def{};
    def.number = num;
    def.frn = frn_val;
    def.name = name;
    def.description = description;
    def.custom_parser = std::move(parser);

    return addItem(std::move(def));
}

// ============================================================================
// CodecBuilder: Conditional item builders
// ============================================================================

ConditionalItemBuilder CodecBuilder::addConditionalFixedItem(
    DataItemNumber num,
    FieldRefNumber frn_val,
    std::string_view name,
    std::string_view description) {

    DataItemDef def{};
    def.number = num;
    def.frn = frn_val;
    def.name = name;
    def.description = description;
    def.type = DataItemType::Fixed;

    return ConditionalItemBuilder(*this, std::move(def));
}

ConditionalItemBuilder CodecBuilder::addConditionalExtendedItem(
    DataItemNumber num,
    FieldRefNumber frn_val,
    std::string_view name,
    std::string_view description) {

    DataItemDef def{};
    def.number = num;
    def.frn = frn_val;
    def.name = name;
    def.description = description;
    def.type = DataItemType::Extended;

    return ConditionalItemBuilder(*this, std::move(def));
}

void CodecBuilder::addCompletedConditionalItem(
    DataItemDef def,
    std::vector<ConditionalFieldSet> conditionals) {

    // Store the conditionals as a span - BuiltCodec will copy and own them
    // For now, we create temporary storage that will be copied in build()
    // The conditionals vector will be moved into the items_ storage approach
    // Actually, we need to handle this differently since spans don't own data

    // We'll store the conditional field sets in a way that BuiltCodec can copy
    // For now, we set the span to the vector's data temporarily
    // The actual ownership will be handled in BuiltCodec::initializeOwnedData
    items_.push_back(std::move(def));

    // Store conditionals in a separate structure that BuiltCodec will use
    conditional_items_[items_.back().number] = std::move(conditionals);
}

// ============================================================================
// CodecBuilder: Item modification
// ============================================================================

CodecBuilder& CodecBuilder::removeItem(DataItemNumber num) {
    items_.erase(
        std::remove_if(items_.begin(), items_.end(),
            [num](const DataItemDef& def) { return def.number == num; }),
        items_.end());
    return *this;
}

CodecBuilder& CodecBuilder::modifyItem(
    DataItemNumber num,
    std::function<void(DataItemDef&)> modifier) {

    for (auto& def : items_) {
        if (def.number == num) {
            modifier(def);
            break;
        }
    }
    return *this;
}

CodecBuilder& CodecBuilder::replaceItem(DataItemNumber num, DataItemDef new_def) {
    for (auto& def : items_) {
        if (def.number == num) {
            def = std::move(new_def);
            return *this;
        }
    }
    // If not found, add as new
    return addItem(std::move(new_def));
}

CodecBuilder& CodecBuilder::setMandatory(DataItemNumber num, bool mandatory) {
    return modifyItem(num, [mandatory](DataItemDef& def) {
        def.mandatory = mandatory;
    });
}

// ============================================================================
// CodecBuilder: Custom hooks
// ============================================================================

CodecBuilder& CodecBuilder::onPostDecode(PostDecodeHook hook) {
    post_decode_hook_ = std::move(hook);
    return *this;
}

CodecBuilder& CodecBuilder::onPreEncode(PreEncodeHook hook) {
    pre_encode_hook_ = std::move(hook);
    return *this;
}

// ============================================================================
// CodecBuilder: Build
// ============================================================================

Result<std::unique_ptr<ICategoryCodec>> CodecBuilder::build() {
    // Validate category - use optional to distinguish "not set" from "set to 0"
    if (!category_.has_value()) {
        return std::unexpected(
            SENTRIX_ERROR(ErrorCode::InvalidArgument, "Category not set"));
    }

    Category cat = *category_;

    // Validate name
    if (name_.empty()) {
        name_ = std::format("Category {}", value(cat));
    }

    // Validate FRN uniqueness
    std::set<uint8_t> seen_frns;
    for (const auto& item : items_) {
        auto frn_val = value(item.frn);
        if (frn_val != 0 && seen_frns.contains(frn_val)) {
            return std::unexpected(
                SENTRIX_ERROR(ErrorCode::InvalidArgument,
                    std::format("Duplicate FRN {} in category {}", frn_val, value(cat))));
        }
        if (frn_val != 0) {
            seen_frns.insert(frn_val);
        }
    }

    // Sort items by FRN for consistent ordering
    std::sort(items_.begin(), items_.end(),
        [](const DataItemDef& a, const DataItemDef& b) {
            return value(a.frn) < value(b.frn);
        });

    return std::make_unique<BuiltCodec>(
        cat,
        edition_,
        std::move(name_),
        std::move(description_),
        std::move(items_),
        std::move(conditional_items_),
        std::move(post_decode_hook_),
        std::move(pre_encode_hook_)
    );
}

// ============================================================================
// BuiltCodec implementation
// ============================================================================

BuiltCodec::BuiltCodec(
    Category category,
    Version edition,
    std::string name,
    std::string description,
    std::vector<DataItemDef> items,
    std::unordered_map<DataItemNumber, std::vector<ConditionalFieldSet>> conditional_items,
    CodecBuilder::PostDecodeHook post_decode_hook,
    CodecBuilder::PreEncodeHook pre_encode_hook)
    : category_(category)
    , edition_(edition)
    , name_(std::move(name))
    , description_(std::move(description))
    , items_(std::move(items))
    , conditional_items_(std::move(conditional_items))
    , post_decode_hook_(std::move(post_decode_hook))
    , pre_encode_hook_(std::move(pre_encode_hook)) {

    // Deep copy all field definitions to owned storage
    initializeOwnedData();
}

void BuiltCodec::initializeOwnedData() {
    owned_data_.reserve(items_.size());

    for (auto& item : items_) {
        auto storage = std::make_unique<OwnedItemData>();
        copyItemData(item, *storage);
        owned_data_.push_back(std::move(storage));
    }
}

void BuiltCodec::copyItemData(DataItemDef& item, OwnedItemData& storage) {
    // Copy field definitions if present
    if (!item.fields.empty()) {
        storage.fields.assign(item.fields.begin(), item.fields.end());
        // Update span to point to owned storage
        item.fields = std::span<const FieldDef>(storage.fields);
    }

    // Copy sub-items if present (for compound items)
    if (!item.sub_items.empty()) {
        storage.sub_items.assign(item.sub_items.begin(), item.sub_items.end());
        storage.sub_item_data.reserve(storage.sub_items.size());

        // Recursively copy sub-item field data
        for (auto& sub_item : storage.sub_items) {
            auto sub_storage = std::make_unique<OwnedItemData>();
            copyItemData(sub_item, *sub_storage);
            storage.sub_item_data.push_back(std::move(sub_storage));
        }

        // Update span to point to owned storage
        item.sub_items = std::span<const DataItemDef>(storage.sub_items);
    }

    // Copy conditional field sets if present
    auto cond_it = conditional_items_.find(item.number);
    if (cond_it != conditional_items_.end() && !cond_it->second.empty()) {
        // First, copy the conditional data with owned fields
        storage.conditional_data.reserve(cond_it->second.size());
        storage.conditional_field_sets.reserve(cond_it->second.size());

        for (const auto& cfs : cond_it->second) {
            OwnedConditionalFieldSetData owned_cfs;
            owned_cfs.condition = cfs.condition;
            owned_cfs.fields.assign(cfs.fields.begin(), cfs.fields.end());
            owned_cfs.fixed_size = cfs.fixed_size;
            storage.conditional_data.push_back(std::move(owned_cfs));
        }

        // Now create the ConditionalFieldSet entries pointing to owned data
        for (auto& owned_cfs : storage.conditional_data) {
            storage.conditional_field_sets.emplace_back(
                owned_cfs.condition,
                std::span<const FieldDef>(owned_cfs.fields),
                owned_cfs.fixed_size
            );
        }

        // Update the item's span to point to owned storage
        item.conditional_fields = std::span<const ConditionalFieldSet>(storage.conditional_field_sets);
    }
}

Result<void> BuiltCodec::postDecode(Message& message, ParseContext& ctx) const {
    // Call base implementation first
    auto base_result = ICategoryCodec::postDecode(message, ctx);
    if (!base_result) {
        return base_result;
    }

    // Call custom hook if set
    if (post_decode_hook_) {
        return post_decode_hook_(message, ctx);
    }

    return {};
}

Result<void> BuiltCodec::preEncode(const Message& message, Fspec& fspec) const {
    // Call base implementation first
    auto base_result = ICategoryCodec::preEncode(message, fspec);
    if (!base_result) {
        return base_result;
    }

    // Call custom hook if set
    if (pre_encode_hook_) {
        return pre_encode_hook_(message, fspec);
    }

    return {};
}

} // namespace sentrix::codec
