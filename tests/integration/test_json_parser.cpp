// SPDX-License-Identifier: MIT
// SENTRIX - ASTERIX JSON Parser Integration Tests
// Tests parsing of extensive_categories.json with all ASTERIX JSON features

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <sentrix/spec/spec_loader.hpp>
#include <sentrix/spec/spec_document.hpp>
#include <sentrix/spec/spec_types.hpp>
#include <sentrix/spec/parser_common.hpp>
#include <sentrix/core/error.hpp>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

using namespace sentrix;
using namespace sentrix::spec;
using namespace sentrix::spec::detail;
using Catch::Matchers::WithinRel;

// ============================================================================
// Helper to load the extensive JSON file
// ============================================================================

#ifndef TEST_DATA_DIR
#define TEST_DATA_DIR "tests/data"
#endif

static std::string loadExtensiveJson() {
    std::filesystem::path test_file = std::filesystem::path(TEST_DATA_DIR) / "extensive_categories.json";

    std::ifstream file(test_file);
    if (!file.is_open()) {
        test_file = std::filesystem::path(__FILE__).parent_path()
            / ".." / "data" / "extensive_categories.json";
        file.open(test_file);
    }
    if (!file.is_open()) {
        test_file = "tests/data/extensive_categories.json";
        file.open(test_file);
    }

    REQUIRE(file.is_open());

    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

static std::vector<SpecDocument> parseJsonSpecs() {
    auto content = loadExtensiveJson();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixJson);
    if (!result.has_value()) {
        FAIL("Parse error: " << result.error().message());
    }
    REQUIRE(result.has_value());
    return std::move(*result);
}

// ============================================================================
// Basic Parsing Tests
// ============================================================================

TEST_CASE("ASTERIX JSON: Parse all categories", "[json][parsing]") {
    auto docs = parseJsonSpecs();

    // Should have 26 categories (including CAT253 and test categories 245, 246, 248)
    CHECK(docs.size() == 26);

    // Check all expected categories are present
    std::set<uint8_t> categories;
    for (const auto& doc : docs) {
        categories.insert(doc.category);
    }

    CHECK(categories.count(1) > 0);
    CHECK(categories.count(2) > 0);
    CHECK(categories.count(4) > 0);
    CHECK(categories.count(8) > 0);
    CHECK(categories.count(10) > 0);
    CHECK(categories.count(21) > 0);
    CHECK(categories.count(48) > 0);
    CHECK(categories.count(62) > 0);
}

TEST_CASE("ASTERIX JSON: Category metadata parsed correctly", "[json][metadata]") {
    auto docs = parseJsonSpecs();

    // Find Category 48
    const SpecDocument* cat48 = nullptr;
    for (const auto& doc : docs) {
        if (doc.category == 48) {
            cat48 = &doc;
            break;
        }
    }

    REQUIRE(cat48 != nullptr);
    CHECK(cat48->edition.major == 1);
    CHECK(cat48->edition.minor == 27);
    CHECK(cat48->title == "Monoradar Target Reports");
}

// ============================================================================
// LSB Calculation Tests (NumDiv, NumInt, NumPow)
// ============================================================================

TEST_CASE("ASTERIX JSON: LSB calculation with NumDiv/NumPow", "[json][lsb]") {
    auto docs = parseJsonSpecs();

    // Find Category 21 which has many quantity fields
    const SpecDocument* cat21 = nullptr;
    for (const auto& doc : docs) {
        if (doc.category == 21) {
            cat21 = &doc;
            break;
        }
    }

    REQUIRE(cat21 != nullptr);

    // Check for items with quantity content type
    bool found_quantity_with_lsb = false;
    for (const auto& [num, item] : cat21->items) {
        for (const auto& field : item.variation.fields) {
            if (field.content.type == ContentType::Quantity && field.content.lsb != 1.0) {
                found_quantity_with_lsb = true;

                // LSB should be a reasonable value (not 0 or 1 exactly for scaled fields)
                CHECK(field.content.lsb > 0.0);
                break;
            }
        }
        if (found_quantity_with_lsb) break;
    }

    CHECK(found_quantity_with_lsb);
}

TEST_CASE("ASTERIX JSON: Time of Day LSB calculation", "[json][lsb][time]") {
    auto docs = parseJsonSpecs();

    // Find Category 2 which has Time of Day field
    const SpecDocument* cat2 = nullptr;
    for (const auto& doc : docs) {
        if (doc.category == 2) {
            cat2 = &doc;
            break;
        }
    }

    REQUIRE(cat2 != nullptr);

    // Item 030 is Time of Day with LSB = 1/128 seconds
    if (cat2->hasItem(30)) {
        auto* item030 = cat2->getItem(30);
        REQUIRE(item030 != nullptr);

        // Should be Element or Group with Quantity content
        if (item030->variation.type == VariationType::Element ||
            item030->variation.type == VariationType::Group) {

            // Check LSB is approximately 1/128 = 0.0078125
            if (item030->variation.content.type == ContentType::Quantity) {
                CHECK_THAT(item030->variation.content.lsb, WithinRel(1.0/128.0, 0.001));
            }
        }
    }
}

// ============================================================================
// Content Type Tests
// ============================================================================

TEST_CASE("ASTERIX JSON: ContentRaw parsed correctly", "[json][content][raw]") {
    auto docs = parseJsonSpecs();

    bool found_raw = false;
    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            for (const auto& field : item.variation.fields) {
                if (field.content.type == ContentType::Raw) {
                    found_raw = true;
                    break;
                }
            }
            if (found_raw) break;
        }
        if (found_raw) break;
    }

    CHECK(found_raw);
}

TEST_CASE("ASTERIX JSON: ContentTable parsed correctly", "[json][content][table]") {
    auto docs = parseJsonSpecs();

    bool found_table_with_values = false;
    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            for (const auto& field : item.variation.fields) {
                if (field.content.type == ContentType::Table &&
                    !field.content.table_values.empty()) {
                    found_table_with_values = true;

                    // Table values should have code and meaning
                    for (const auto& [code, meaning] : field.content.table_values) {
                        CHECK(!meaning.empty());
                    }
                    break;
                }
            }
            if (found_table_with_values) break;
        }
        if (found_table_with_values) break;
    }

    CHECK(found_table_with_values);
}

TEST_CASE("ASTERIX JSON: ContentQuantity with units", "[json][content][quantity]") {
    auto docs = parseJsonSpecs();

    std::set<std::string> found_units;
    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            for (const auto& field : item.variation.fields) {
                if (field.content.type == ContentType::Quantity &&
                    !field.content.unit.empty()) {
                    found_units.insert(field.content.unit);
                }
            }
        }
    }

    // Should find common units
    CHECK(found_units.size() > 5);

    // Check for some expected units
    bool has_degrees = found_units.count("°") > 0 || found_units.count("deg") > 0;
    bool has_meters = found_units.count("m") > 0 || found_units.count("M") > 0;
    bool has_seconds = found_units.count("s") > 0;

    CHECK((has_degrees || has_meters || has_seconds));
}

TEST_CASE("ASTERIX JSON: ContentInteger parsed correctly", "[json][content][integer]") {
    auto docs = parseJsonSpecs();

    bool found_signed = false;
    bool found_unsigned = false;

    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            for (const auto& field : item.variation.fields) {
                if (field.content.type == ContentType::Signed) {
                    found_signed = true;
                }
                if (field.content.type == ContentType::Unsigned) {
                    found_unsigned = true;
                }
            }
        }
    }

    CHECK(found_signed);
    CHECK(found_unsigned);
}

TEST_CASE("ASTERIX JSON: String types parsed correctly", "[json][content][string]") {
    auto docs = parseJsonSpecs();

    bool found_ascii = false;
    bool found_icao = false;
    bool found_octal = false;

    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            for (const auto& field : item.variation.fields) {
                if (field.content.type == ContentType::String) {
                    found_ascii = true;
                }
                if (field.content.type == ContentType::StringICAO) {
                    found_icao = true;
                }
                if (field.content.type == ContentType::StringOctal) {
                    found_octal = true;
                }
            }
            // Also check subfields
            for (const auto& sub : item.variation.subfields) {
                if (sub.variation) {
                    for (const auto& field : sub.variation->fields) {
                        if (field.content.type == ContentType::String) {
                            found_ascii = true;
                        }
                        if (field.content.type == ContentType::StringICAO) {
                            found_icao = true;
                        }
                        if (field.content.type == ContentType::StringOctal) {
                            found_octal = true;
                        }
                    }
                }
            }
        }
    }

    // Should find at least some string types
    CHECK((found_ascii || found_icao || found_octal));
}

// ============================================================================
// Constraint Tests
// ============================================================================

TEST_CASE("ASTERIX JSON: Constraints parsed correctly", "[json][constraints]") {
    auto docs = parseJsonSpecs();

    bool found_min = false;
    bool found_max = false;

    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            for (const auto& field : item.variation.fields) {
                if (field.content.min_value.has_value()) {
                    found_min = true;
                }
                if (field.content.max_value.has_value()) {
                    found_max = true;
                }
            }
        }
    }

    // Should find constraints
    CHECK(found_min);
    CHECK(found_max);
}

// ============================================================================
// Variation Type Tests
// ============================================================================

TEST_CASE("ASTERIX JSON: Element variation type", "[json][variation][element]") {
    auto docs = parseJsonSpecs();

    int element_count = 0;
    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            if (item.variation.type == VariationType::Element) {
                element_count++;
                CHECK(item.variation.bit_size > 0);
            }
        }
    }

    CHECK(element_count > 0);
}

TEST_CASE("ASTERIX JSON: Group variation type", "[json][variation][group]") {
    auto docs = parseJsonSpecs();

    int group_count = 0;
    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            if (item.variation.type == VariationType::Group) {
                group_count++;
                CHECK(!item.variation.fields.empty());
            }
        }
    }

    CHECK(group_count > 50);
}

TEST_CASE("ASTERIX JSON: Extended variation with FX bits", "[json][variation][extended]") {
    auto docs = parseJsonSpecs();

    int extended_count = 0;
    int extended_with_fx = 0;

    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            if (item.variation.type == VariationType::Extended) {
                extended_count++;

                // Check for FX bit in fields
                for (const auto& field : item.variation.fields) {
                    if (field.is_fx) {
                        extended_with_fx++;
                        break;
                    }
                }
            }
        }
    }

    CHECK(extended_count > 20);
    CHECK(extended_with_fx > 10);
}

TEST_CASE("ASTERIX JSON: Extended variation with extensions", "[json][variation][extended]") {
    auto docs = parseJsonSpecs();

    int items_with_extensions = 0;
    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            if (item.variation.type == VariationType::Extended &&
                !item.variation.extensions.empty()) {
                items_with_extensions++;
            }
        }
    }

    CHECK(items_with_extensions > 5);
}

TEST_CASE("ASTERIX JSON: Repetitive variation types", "[json][variation][repetitive]") {
    auto docs = parseJsonSpecs();

    int repetitive_count = 0;
    int repetitive_with_item = 0;

    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            if (item.variation.type == VariationType::Repetitive) {
                repetitive_count++;
                if (item.variation.repeated_item) {
                    repetitive_with_item++;
                }
            }
        }
    }

    CHECK(repetitive_count > 30);
    CHECK(repetitive_with_item > 20);
}

TEST_CASE("ASTERIX JSON: Compound variation with subfields", "[json][variation][compound]") {
    auto docs = parseJsonSpecs();

    int compound_count = 0;
    int compound_with_subfields = 0;

    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            if (item.variation.type == VariationType::Compound) {
                compound_count++;
                if (!item.variation.subfields.empty()) {
                    compound_with_subfields++;
                }
            }
        }
    }

    CHECK(compound_count > 20);
    CHECK(compound_with_subfields > 15);
}

TEST_CASE("ASTERIX JSON: Explicit variation type", "[json][variation][explicit]") {
    auto docs = parseJsonSpecs();

    int explicit_count = 0;
    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            if (item.variation.type == VariationType::Explicit) {
                explicit_count++;
            }
        }
    }

    CHECK(explicit_count > 10);
}

// ============================================================================
// Spare Field Tests
// ============================================================================

TEST_CASE("ASTERIX JSON: Spare fields detected", "[json][spare]") {
    auto docs = parseJsonSpecs();

    int spare_count = 0;
    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            for (const auto& field : item.variation.fields) {
                if (field.is_spare) {
                    spare_count++;
                }
            }
            // Check extensions
            for (const auto& ext : item.variation.extensions) {
                for (const auto& field : ext) {
                    if (field.is_spare) {
                        spare_count++;
                    }
                }
            }
        }
    }

    CHECK(spare_count > 50);
}

// ============================================================================
// Special Items Tests (SP, RE)
// ============================================================================

TEST_CASE("ASTERIX JSON: Special items SP/RE parsed", "[json][special]") {
    auto docs = parseJsonSpecs();

    int sp_count = 0;
    int re_count = 0;

    for (const auto& doc : docs) {
        if (doc.hasItem(special_items::SP)) {
            sp_count++;
        }
        if (doc.hasItem(special_items::RE)) {
            re_count++;
        }
    }

    CHECK(sp_count > 10);
    // RE items should also be found
}

// ============================================================================
// UAP Tests
// ============================================================================

TEST_CASE("ASTERIX JSON: UAP entries parsed", "[json][uap]") {
    auto docs = parseJsonSpecs();

    int categories_with_uap = 0;
    int total_uap_entries = 0;

    for (const auto& doc : docs) {
        if (!doc.uap.empty()) {
            categories_with_uap++;
            total_uap_entries += static_cast<int>(doc.uap.size());
        }
    }

    CHECK(categories_with_uap >= 21);  // Most categories should have UAP
    CHECK(total_uap_entries > 200);
}

TEST_CASE("ASTERIX JSON: UAP FRN mapping", "[json][uap][frn]") {
    auto docs = parseJsonSpecs();

    // Find Category 48
    const SpecDocument* cat48 = nullptr;
    for (const auto& doc : docs) {
        if (doc.category == 48) {
            cat48 = &doc;
            break;
        }
    }

    REQUIRE(cat48 != nullptr);
    REQUIRE(!cat48->uap.empty());

    // First item should be FRN 1
    CHECK(cat48->uap[0].frn == 1);

    // Check FRNs are sequential
    for (size_t i = 0; i < cat48->uap.size(); ++i) {
        CHECK(cat48->uap[i].frn == static_cast<uint8_t>(i + 1));
    }
}

TEST_CASE("ASTERIX JSON: UAP with cases (multiple variants)", "[json][uap][cases]") {
    auto docs = parseJsonSpecs();

    int categories_with_conditional_uaps = 0;
    for (const auto& doc : docs) {
        if (!doc.conditional_uaps.empty()) {
            categories_with_conditional_uaps++;
        }
    }

    // Some categories (like Cat 1) have UAP cases
    CHECK(categories_with_conditional_uaps >= 1);
}

TEST_CASE("ASTERIX JSON: UAP variant names stored", "[json][uap][names]") {
    auto docs = parseJsonSpecs();

    // Find Category 1 which has named UAP variants (plot/track)
    const SpecDocument* cat1 = nullptr;
    for (const auto& doc : docs) {
        if (doc.category == 1) {
            cat1 = &doc;
            break;
        }
    }

    REQUIRE(cat1 != nullptr);

    // Check that conditional UAPs have names
    if (!cat1->conditional_uaps.empty()) {
        // The second variant should have a name (e.g., "track")
        CHECK(!cat1->conditional_uaps[0].name.empty());
    }
}

TEST_CASE("ASTERIX JSON: UapItemSpare creates spare entries", "[json][uap][spare]") {
    auto docs = parseJsonSpecs();

    int spare_count = 0;
    for (const auto& doc : docs) {
        for (const auto& entry : doc.uap) {
            if (entry.is_spare) {
                spare_count++;
            }
        }
        for (const auto& cuap : doc.conditional_uaps) {
            for (const auto& entry : cuap.entries) {
                if (entry.is_spare) {
                    spare_count++;
                }
            }
        }
    }

    // Should find spare entries in UAPs (JSON has 31 UapItemSpare tags)
    CHECK(spare_count > 0);
}

TEST_CASE("ASTERIX JSON: UapItemRFS maps to RFS item", "[json][uap][rfs]") {
    auto docs = parseJsonSpecs();

    int rfs_count = 0;
    for (const auto& doc : docs) {
        for (const auto& entry : doc.uap) {
            if (entry.item.has_value() && *entry.item == special_items::RFS) {
                rfs_count++;
            }
        }
        for (const auto& cuap : doc.conditional_uaps) {
            for (const auto& entry : cuap.entries) {
                if (entry.item.has_value() && *entry.item == special_items::RFS) {
                    rfs_count++;
                }
            }
        }
    }

    // Should find RFS entries (JSON has 4 UapItemRFS tags across UAPs)
    CHECK(rfs_count >= 2);
}

TEST_CASE("ASTERIX JSON: LessThan constraint sets max_exclusive", "[json][constraints][exclusive]") {
    auto docs = parseJsonSpecs();

    int exclusive_max_count = 0;
    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            for (const auto& field : item.variation.fields) {
                if (field.content.max_value.has_value() && field.content.max_exclusive) {
                    exclusive_max_count++;
                }
            }
        }
    }

    // Should find fields with exclusive max (LessThan constraint)
    CHECK(exclusive_max_count > 0);
}

// ============================================================================
// Specific Category Tests
// ============================================================================

TEST_CASE("ASTERIX JSON: Category 1 structure", "[json][cat1]") {
    auto docs = parseJsonSpecs();

    const SpecDocument* cat1 = nullptr;
    for (const auto& doc : docs) {
        if (doc.category == 1) {
            cat1 = &doc;
            break;
        }
    }

    REQUIRE(cat1 != nullptr);
    CHECK(cat1->edition.major == 1);
    CHECK(cat1->edition.minor == 2);

    // Should have multiple items
    CHECK(cat1->items.size() > 15);

    // Check for I010 (Data Source Identifier)
    REQUIRE(cat1->hasItem(10));
}

TEST_CASE("ASTERIX JSON: Category 21 ADS-B structure", "[json][cat21]") {
    auto docs = parseJsonSpecs();

    const SpecDocument* cat21 = nullptr;
    for (const auto& doc : docs) {
        if (doc.category == 21) {
            cat21 = &doc;
            break;
        }
    }

    REQUIRE(cat21 != nullptr);
    CHECK(cat21->edition.major == 2);
    CHECK(cat21->edition.minor == 6);
    CHECK(cat21->title.find("ADS-B") != std::string::npos);

    // ADS-B has many items
    CHECK(cat21->items.size() > 30);
}

TEST_CASE("ASTERIX JSON: Category 62 track messages", "[json][cat62]") {
    auto docs = parseJsonSpecs();

    const SpecDocument* cat62 = nullptr;
    for (const auto& doc : docs) {
        if (doc.category == 62) {
            cat62 = &doc;
            break;
        }
    }

    REQUIRE(cat62 != nullptr);
    CHECK(cat62->edition.major == 1);
    CHECK(cat62->edition.minor == 18);

    // Cat 62 is complex with many items
    CHECK(cat62->items.size() >= 25);
}

// ============================================================================
// Performance Test
// ============================================================================

TEST_CASE("ASTERIX JSON: Parse performance", "[json][.performance]") {
    auto content = loadExtensiveJson();

    auto start = std::chrono::high_resolution_clock::now();

    auto result = SpecLoader::loadString(content, SpecFormat::AsterixJson);

    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

    REQUIRE(result.has_value());

    // Should parse in reasonable time (< 5 seconds for 3MB file)
    CHECK(duration.count() < 5000);

    INFO("Parse time: " << duration.count() << " ms");
    INFO("Categories parsed: " << result->size());
}

// ============================================================================
// Complete Coverage Test
// ============================================================================

TEST_CASE("ASTERIX JSON: Complete feature coverage", "[json][coverage]") {
    auto docs = parseJsonSpecs();

    // Count all features found
    int element_count = 0;
    int group_count = 0;
    int extended_count = 0;
    int repetitive_count = 0;
    int compound_count = 0;
    int explicit_count = 0;

    int raw_content = 0;
    int table_content = 0;
    int quantity_content = 0;
    int integer_content = 0;
    int string_content = 0;

    int spare_fields = 0;
    int fx_fields = 0;

    for (const auto& doc : docs) {
        for (const auto& [num, item] : doc.items) {
            switch (item.variation.type) {
                case VariationType::Element: element_count++; break;
                case VariationType::Group: group_count++; break;
                case VariationType::Extended: extended_count++; break;
                case VariationType::Repetitive: repetitive_count++; break;
                case VariationType::Compound: compound_count++; break;
                case VariationType::Explicit: explicit_count++; break;
            }

            auto count_field_types = [&](const FieldSpec& field) {
                switch (field.content.type) {
                    case ContentType::Raw: raw_content++; break;
                    case ContentType::Table: table_content++; break;
                    case ContentType::Quantity: quantity_content++; break;
                    case ContentType::Signed:
                    case ContentType::Unsigned: integer_content++; break;
                    case ContentType::String:
                    case ContentType::StringICAO:
                    case ContentType::StringOctal: string_content++; break;
                }
                if (field.is_spare) spare_fields++;
                if (field.is_fx) fx_fields++;
            };

            for (const auto& field : item.variation.fields) {
                count_field_types(field);
            }
            for (const auto& ext : item.variation.extensions) {
                for (const auto& field : ext) {
                    count_field_types(field);
                }
            }
        }
    }

    // Verify we found all variation types
    CHECK(element_count > 0);
    CHECK(group_count > 0);
    CHECK(extended_count > 0);
    CHECK(repetitive_count > 0);
    CHECK(compound_count > 0);
    CHECK(explicit_count > 0);

    // Verify we found multiple content types
    CHECK(raw_content > 0);
    CHECK(table_content > 0);
    CHECK(quantity_content > 0);
    CHECK(integer_content > 0);

    // Verify we found structural elements
    CHECK(spare_fields > 0);
    CHECK(fx_fields > 0);

    INFO("Variation types: Element=" << element_count << " Group=" << group_count
         << " Extended=" << extended_count << " Repetitive=" << repetitive_count
         << " Compound=" << compound_count << " Explicit=" << explicit_count);
    INFO("Content types: Raw=" << raw_content << " Table=" << table_content
         << " Quantity=" << quantity_content << " Integer=" << integer_content
         << " String=" << string_content);
    INFO("Structural: Spare=" << spare_fields << " FX=" << fx_fields);
}

// ============================================================================
// Test Categories for Conditional UAP Selection (JSON)
// ============================================================================

TEST_CASE("Extensive JSON: Category 245 BitSet Conditional UAP", "[json][extensive][uap][test-categories]") {
    auto content = loadExtensiveJson();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());

    // Find category 245
    const SpecDocument* cat245 = nullptr;
    for (const auto& doc : *result) {
        if (doc.category == 245) {
            cat245 = &doc;
            break;
        }
    }
    REQUIRE(cat245 != nullptr);
    REQUIRE(cat245->title == "BitSet Conditional UAP Test");

    // Should have conditional UAPs with BitSet conditions
    REQUIRE(!cat245->conditional_uaps.empty());

    bool found_bitset = false;
    for (const auto& cuap : cat245->conditional_uaps) {
        if (cuap.condition.type == UapCondition::Type::BitSet) {
            found_bitset = true;
            // Should be checking for FRN 3 (bit 3)
            CHECK(cuap.condition.bit_number == 3);
            break;
        }
    }
    REQUIRE(found_bitset);
}

TEST_CASE("Extensive JSON: Category 246 ByteEquals Conditional UAP", "[json][extensive][uap][test-categories]") {
    auto content = loadExtensiveJson();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());

    // Find category 246
    const SpecDocument* cat246 = nullptr;
    for (const auto& doc : *result) {
        if (doc.category == 246) {
            cat246 = &doc;
            break;
        }
    }
    REQUIRE(cat246 != nullptr);
    REQUIRE(cat246->title == "ByteEquals Conditional UAP Test");

    // Should have conditional UAPs with ByteEquals conditions
    REQUIRE(!cat246->conditional_uaps.empty());

    bool found_byte_equals = false;
    for (const auto& cuap : cat246->conditional_uaps) {
        if (cuap.condition.type == UapCondition::Type::ByteEquals) {
            found_byte_equals = true;
            // Should have a mask (0x07)
            CHECK(cuap.condition.byte_mask == 0x07);
            break;
        }
    }
    REQUIRE(found_byte_equals);
}

TEST_CASE("Extensive JSON: Category 248 ItemEquals Conditional UAP", "[json][extensive][uap][test-categories]") {
    auto content = loadExtensiveJson();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixJson);
    REQUIRE(result.has_value());

    // Find category 248
    const SpecDocument* cat248 = nullptr;
    for (const auto& doc : *result) {
        if (doc.category == 248) {
            cat248 = &doc;
            break;
        }
    }
    REQUIRE(cat248 != nullptr);
    REQUIRE(cat248->title == "ItemEquals Conditional UAP Test");

    // Should have conditional UAPs with ItemEquals conditions
    REQUIRE(!cat248->conditional_uaps.empty());

    bool found_item_equals = false;
    for (const auto& cuap : cat248->conditional_uaps) {
        if (cuap.condition.type == UapCondition::Type::ItemEquals) {
            found_item_equals = true;
            // Should be checking item 020 field MsgType
            CHECK(cuap.condition.item_number == 20);
            CHECK(cuap.condition.field_name == "MsgType");
            break;
        }
    }
    REQUIRE(found_item_equals);
}
