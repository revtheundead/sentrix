// SPDX-License-Identifier: MIT
// SENTRIX - Specification Validation Tests

#include <catch2/catch_test_macros.hpp>

#include <sentrix/spec/spec_validator.hpp>
#include <sentrix/spec/spec_document.hpp>
#include <cmath>
#include <limits>

using namespace sentrix;
using namespace sentrix::spec;

// ============================================================================
// Helper Functions
// ============================================================================

namespace {

/// Create a simple SpecDocument for testing
SpecDocument createValidationTestSpec() {
    SpecDocument spec;
    spec.category = 200;
    spec.edition = {1, 0};
    spec.title = "Test Spec";
    return spec;
}

/// Add a simple fixed item to spec
void addFixedItem(SpecDocument& spec, uint16_t num, uint16_t bit_size) {
    DataItemSpec item;
    item.number = num;
    item.name = "I" + std::to_string(num);
    item.variation.type = VariationType::Element;
    item.variation.bit_size = bit_size;
    spec.items[num] = std::move(item);
    spec.uap.push_back({static_cast<uint8_t>(spec.uap.size() + 1), num});
}

/// Add a compound item to spec
void addCompoundItem(SpecDocument& spec, uint16_t num, std::vector<SubItem> subfields) {
    DataItemSpec item;
    item.number = num;
    item.name = "I" + std::to_string(num);
    item.variation.type = VariationType::Compound;
    item.variation.subfields = std::move(subfields);
    spec.items[num] = std::move(item);
    spec.uap.push_back({static_cast<uint8_t>(spec.uap.size() + 1), num});
}

/// Add a repetitive item to spec
void addRepetitiveItem(SpecDocument& spec, uint16_t num, uint8_t counter_bits,
                       std::unique_ptr<ItemVariation> repeated) {
    DataItemSpec item;
    item.number = num;
    item.name = "I" + std::to_string(num);
    item.variation.type = VariationType::Repetitive;
    item.variation.counter_bits = counter_bits;
    item.variation.repeated_item = std::move(repeated);
    spec.items[num] = std::move(item);
    spec.uap.push_back({static_cast<uint8_t>(spec.uap.size() + 1), num});
}

} // namespace

// ============================================================================
// Basic Validation Tests
// ============================================================================

TEST_CASE("SpecValidator basic validation", "[validation][basic]") {
    SECTION("valid simple spec passes") {
        auto spec = createValidationTestSpec();
        addFixedItem(spec, 10, 16);

        auto result = SpecValidator::validate(spec);
        REQUIRE(result.valid);
        REQUIRE(result.errors.empty());
    }

    SECTION("empty items is error") {
        SpecDocument spec;
        spec.category = 200;

        auto result = SpecValidator::validate(spec);
        REQUIRE_FALSE(result.valid);
        REQUIRE_FALSE(result.errors.empty());
    }

    SECTION("category 0 is warning") {
        SpecDocument spec;
        spec.category = 0;
        addFixedItem(spec, 10, 16);

        auto result = SpecValidator::validate(spec);
        // Category 0 is a warning, not an error
        REQUIRE_FALSE(result.warnings.empty());
    }

    SECTION("empty UAP is warning") {
        SpecDocument spec;
        spec.category = 200;

        DataItemSpec item;
        item.number = 10;
        item.variation.type = VariationType::Element;
        item.variation.bit_size = 16;
        spec.items[10] = std::move(item);
        // Don't add to UAP

        auto result = SpecValidator::validate(spec);
        REQUIRE_FALSE(result.warnings.empty());
    }
}

// ============================================================================
// Compound Item Validation Tests
// ============================================================================

TEST_CASE("validateItems compound rules", "[validation][compound]") {
    SECTION("rejects empty subfields") {
        auto spec = createValidationTestSpec();

        // Add compound with no subfields
        DataItemSpec item;
        item.number = 110;
        item.name = "I110";
        item.variation.type = VariationType::Compound;
        item.variation.subfields.clear();  // Empty!
        spec.items[110] = std::move(item);
        spec.uap.push_back({1, 110});

        auto result = SpecValidator::validateItems(spec);
        REQUIRE_FALSE(result.valid);
        REQUIRE_FALSE(result.errors.empty());

        // Check error mentions compound
        bool found_compound_error = false;
        for (const auto& err : result.errors) {
            if (err.find("Compound") != std::string::npos ||
                err.find("compound") != std::string::npos ||
                err.find("subfield") != std::string::npos) {
                found_compound_error = true;
                break;
            }
        }
        REQUIRE(found_compound_error);
    }

    SECTION("rejects non-spare subfield without variation") {
        auto spec = createValidationTestSpec();

        // Add compound with subfield missing variation
        DataItemSpec item;
        item.number = 110;
        item.name = "I110";
        item.variation.type = VariationType::Compound;

        SubItem sf;
        sf.name = "TIS";
        sf.is_spare = false;
        sf.variation = nullptr;  // Missing!
        item.variation.subfields.push_back(std::move(sf));

        spec.items[110] = std::move(item);
        spec.uap.push_back({1, 110});

        auto result = SpecValidator::validateItems(spec);
        REQUIRE_FALSE(result.valid);
    }

    SECTION("accepts spare subfield without variation") {
        auto spec = createValidationTestSpec();

        DataItemSpec item;
        item.number = 110;
        item.name = "I110";
        item.variation.type = VariationType::Compound;

        SubItem spare_sf;
        spare_sf.name = "spare";
        spare_sf.is_spare = true;
        spare_sf.variation = nullptr;  // OK for spare
        item.variation.subfields.push_back(std::move(spare_sf));

        // Add a valid non-spare subfield too
        SubItem valid_sf;
        valid_sf.name = "TIS";
        valid_sf.is_spare = false;
        valid_sf.variation = std::make_unique<ItemVariation>();
        valid_sf.variation->type = VariationType::Element;
        valid_sf.variation->bit_size = 8;
        item.variation.subfields.push_back(std::move(valid_sf));

        spec.items[110] = std::move(item);
        spec.uap.push_back({1, 110});

        auto result = SpecValidator::validateItems(spec);
        REQUIRE(result.valid);
    }
}

// ============================================================================
// Repetitive Item Validation Tests
// ============================================================================

TEST_CASE("validateItems repetitive rules", "[validation][repetitive]") {
    SECTION("rejects counter_bits > 64") {
        auto spec = createValidationTestSpec();

        DataItemSpec item;
        item.number = 80;
        item.name = "I080";
        item.variation.type = VariationType::Repetitive;
        item.variation.counter_bits = 65;  // Invalid!
        item.variation.repeated_item = std::make_unique<ItemVariation>();
        item.variation.repeated_item->type = VariationType::Element;
        item.variation.repeated_item->bit_size = 8;

        spec.items[80] = std::move(item);
        spec.uap.push_back({1, 80});

        auto result = SpecValidator::validateItems(spec);
        REQUIRE_FALSE(result.valid);
    }

    SECTION("rejects null repeated_item when counter_bits > 0") {
        auto spec = createValidationTestSpec();

        DataItemSpec item;
        item.number = 80;
        item.name = "I080";
        item.variation.type = VariationType::Repetitive;
        item.variation.counter_bits = 8;
        item.variation.repeated_item = nullptr;  // Missing!

        spec.items[80] = std::move(item);
        spec.uap.push_back({1, 80});

        auto result = SpecValidator::validateItems(spec);
        REQUIRE_FALSE(result.valid);
    }

    SECTION("accepts counter_bits = 0 (RepetitiveFx)") {
        auto spec = createValidationTestSpec();

        DataItemSpec item;
        item.number = 80;
        item.name = "I080";
        item.variation.type = VariationType::Repetitive;
        item.variation.counter_bits = 0;  // RepetitiveFx format

        spec.items[80] = std::move(item);
        spec.uap.push_back({1, 80});

        auto result = SpecValidator::validateItems(spec);
        REQUIRE(result.valid);
    }
}

// ============================================================================
// Field Content Validation Tests
// ============================================================================

TEST_CASE("validateItems field content", "[validation][content]") {
    SECTION("rejects LSB of zero") {
        auto spec = createValidationTestSpec();

        DataItemSpec item;
        item.number = 20;
        item.name = "I020";
        item.variation.type = VariationType::Element;
        item.variation.bit_size = 24;
        item.variation.content.type = ContentType::Quantity;
        item.variation.content.lsb = 0.0;  // Invalid!

        spec.items[20] = std::move(item);
        spec.uap.push_back({1, 20});

        auto result = SpecValidator::validateItems(spec);
        REQUIRE_FALSE(result.valid);
    }

    SECTION("rejects NaN LSB") {
        auto spec = createValidationTestSpec();

        DataItemSpec item;
        item.number = 20;
        item.name = "I020";
        item.variation.type = VariationType::Element;
        item.variation.bit_size = 24;
        item.variation.content.type = ContentType::Quantity;
        item.variation.content.lsb = std::numeric_limits<double>::quiet_NaN();

        spec.items[20] = std::move(item);
        spec.uap.push_back({1, 20});

        auto result = SpecValidator::validateItems(spec);
        REQUIRE_FALSE(result.valid);
    }

    SECTION("rejects Inf LSB") {
        auto spec = createValidationTestSpec();

        DataItemSpec item;
        item.number = 20;
        item.name = "I020";
        item.variation.type = VariationType::Element;
        item.variation.bit_size = 24;
        item.variation.content.type = ContentType::Quantity;
        item.variation.content.lsb = std::numeric_limits<double>::infinity();

        spec.items[20] = std::move(item);
        spec.uap.push_back({1, 20});

        auto result = SpecValidator::validateItems(spec);
        REQUIRE_FALSE(result.valid);
    }

    SECTION("warns on empty table") {
        auto spec = createValidationTestSpec();

        DataItemSpec item;
        item.number = 30;
        item.name = "I030";
        item.variation.type = VariationType::Element;
        item.variation.bit_size = 8;
        item.variation.content.type = ContentType::Table;
        item.variation.content.table_values.clear();  // Empty table

        spec.items[30] = std::move(item);
        spec.uap.push_back({1, 30});

        auto result = SpecValidator::validateItems(spec);
        // Empty table is a warning, not an error
        REQUIRE(result.valid);
        REQUIRE_FALSE(result.warnings.empty());
    }

    SECTION("accepts valid quantity") {
        auto spec = createValidationTestSpec();

        DataItemSpec item;
        item.number = 20;
        item.name = "I020";
        item.variation.type = VariationType::Element;
        item.variation.bit_size = 24;
        item.variation.content.type = ContentType::Quantity;
        item.variation.content.lsb = 1.0 / 128.0;
        item.variation.content.unit = "s";

        spec.items[20] = std::move(item);
        spec.uap.push_back({1, 20});

        auto result = SpecValidator::validateItems(spec);
        REQUIRE(result.valid);
    }
}

// ============================================================================
// Element Validation Tests
// ============================================================================

TEST_CASE("validateItems element rules", "[validation][element]") {
    SECTION("rejects zero bit_size element") {
        auto spec = createValidationTestSpec();

        DataItemSpec item;
        item.number = 10;
        item.name = "I010";
        item.variation.type = VariationType::Element;
        item.variation.bit_size = 0;  // Invalid!
        item.variation.fields.clear();  // No fields either

        spec.items[10] = std::move(item);
        spec.uap.push_back({1, 10});

        auto result = SpecValidator::validateItems(spec);
        REQUIRE_FALSE(result.valid);
    }

    SECTION("accepts element with fields but no bit_size") {
        auto spec = createValidationTestSpec();

        DataItemSpec item;
        item.number = 10;
        item.name = "I010";
        item.variation.type = VariationType::Group;
        item.variation.bit_size = 0;  // Will be calculated from fields

        FieldSpec sac;
        sac.name = "SAC";
        sac.bit_size = 8;
        item.variation.fields.push_back(sac);

        FieldSpec sic;
        sic.name = "SIC";
        sic.bit_size = 8;
        item.variation.fields.push_back(sic);

        spec.items[10] = std::move(item);
        spec.uap.push_back({1, 10});

        auto result = SpecValidator::validateItems(spec);
        REQUIRE(result.valid);
    }
}

// ============================================================================
// Full Validation Tests
// ============================================================================

TEST_CASE("SpecValidator::validate full", "[validation][full]") {
    SECTION("validates all aspects") {
        auto spec = createValidationTestSpec();

        // Add valid items
        addFixedItem(spec, 10, 16);

        // Add compound with valid subfield
        DataItemSpec compound;
        compound.number = 110;
        compound.name = "I110";
        compound.variation.type = VariationType::Compound;

        SubItem sf;
        sf.name = "TIS";
        sf.variation = std::make_unique<ItemVariation>();
        sf.variation->type = VariationType::Element;
        sf.variation->bit_size = 8;
        compound.variation.subfields.push_back(std::move(sf));

        spec.items[110] = std::move(compound);
        spec.uap.push_back({2, 110});

        auto result = SpecValidator::validate(spec);
        REQUIRE(result.valid);
    }
}
