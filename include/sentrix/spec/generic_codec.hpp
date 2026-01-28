// SPDX-License-Identifier: MIT
// SENTRIX - Generic Codec (Runtime Specification Interpreter)

#pragma once

#include <sentrix/codec/codec_base.hpp>
#include <sentrix/codec/data_item.hpp>
#include <sentrix/spec/spec_document.hpp>
#include <sentrix/utils/bit_reader.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace sentrix::spec {

// ============================================================================
// GenericCodec
// ============================================================================

/// Runtime codec that interprets a SpecDocument
///
/// This codec decodes/encodes ASTERIX messages based on a specification
/// loaded at runtime, rather than being hardcoded for a specific category.
class GenericCodec : public codec::ICategoryCodec {
public:
    /// Construct from a specification document
    /// @param spec The specification to use (takes ownership via move)
    explicit GenericCodec(SpecDocument spec);

    /// Construct from a specification document pointer
    /// @param spec The specification to use (shared ownership)
    explicit GenericCodec(std::shared_ptr<const SpecDocument> spec);

    ~GenericCodec() override = default;

    // Non-copyable
    GenericCodec(const GenericCodec&) = delete;
    GenericCodec& operator=(const GenericCodec&) = delete;

    // Movable
    GenericCodec(GenericCodec&&) noexcept = default;
    GenericCodec& operator=(GenericCodec&&) noexcept = default;

    // ========================================================================
    // ICategoryCodec interface
    // ========================================================================

    [[nodiscard]] Category category() const noexcept override;
    [[nodiscard]] Version edition() const noexcept override;
    [[nodiscard]] std::string_view name() const noexcept override;
    [[nodiscard]] std::string_view description() const noexcept override;

    [[nodiscard]] std::span<const codec::DataItemDef> dataItemDefs() const override;

    // ========================================================================
    // Decoding with UAP selection
    // ========================================================================

    /// Decode a single record with dynamic UAP selection
    /// Overrides base class to support conditional UAPs
    [[nodiscard]] Result<codec::Message> decode(std::span<const uint8_t> record_data) const override;

    // ========================================================================
    // Spec access
    // ========================================================================

    /// Get the underlying specification document
    [[nodiscard]] const SpecDocument& spec() const noexcept { return *spec_; }

private:
    /// Build DataItemDef array from spec
    void buildDataItemDefs();

    /// Convert a SpecDocument item to a DataItemDef
    [[nodiscard]] codec::DataItemDef convertItemDef(
        const DataItemSpec& item_spec,
        uint8_t frn
    ) const;

    /// Create parser function for a variation
    [[nodiscard]] codec::ItemParser createParser(
        const ItemVariation& variation,
        const DataItemSpec& item_spec
    ) const;

    /// Create encoder function for a variation
    [[nodiscard]] codec::ItemEncoder createEncoder(
        const ItemVariation& variation,
        const DataItemSpec& item_spec
    ) const;

    // ========================================================================
    // UAP Selection Helpers
    // ========================================================================

    /// Check if any UAP has conditions that require evaluation
    [[nodiscard]] bool hasConditionalUaps() const;

    /// Check if any UAP has ItemEquals conditions (requiring bootstrap parsing)
    [[nodiscard]] bool hasItemEqualsConditions() const;

    /// Evaluate a UAP condition against message data
    /// @param condition The condition to evaluate
    /// @param data Raw record data (for ByteEquals)
    /// @param fspec Parsed FSPEC (for BitSet conditions, may be nullptr)
    /// @param parsed_items Parsed items (for ItemEquals)
    [[nodiscard]] bool evaluateUapCondition(
        const UapCondition& condition,
        std::span<const uint8_t> data,
        const codec::Fspec* fspec,
        const std::unordered_map<DataItemNumber, codec::ParsedDataItem>& parsed_items
    ) const;

    /// Select the appropriate UAP based on conditions
    /// Returns a pointer to the UAP entries to use (either default or conditional)
    [[nodiscard]] const std::vector<UapEntry>* selectUap(
        std::span<const uint8_t> data,
        const codec::Fspec* fspec,
        const std::unordered_map<DataItemNumber, codec::ParsedDataItem>& parsed_items
    ) const;

    /// Parse a single discriminator item for bootstrap parsing
    /// Used by ItemEquals conditions to evaluate field values
    [[nodiscard]] Result<codec::ParsedDataItem> parseDiscriminatorItem(
        utils::BitReader& reader,
        uint16_t item_number,
        uint8_t frn
    ) const;

    /// Build item definitions from a specific UAP (for dynamic UAP selection)
    [[nodiscard]] std::vector<codec::DataItemDef> buildItemDefsForUap(
        const std::vector<UapEntry>& uap_entries
    ) const;

    std::shared_ptr<const SpecDocument> spec_;
    std::vector<codec::DataItemDef> item_defs_;
    std::string name_storage_;          // Storage for name() return
    std::string description_storage_;   // Storage for description() return
};

} // namespace sentrix::spec
