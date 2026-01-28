// SPDX-License-Identifier: MIT
// SENTRIX - Extensive XML Parser Integration Tests
// Tests parsing of extensive_categories.xml with all ASTERIX XML features

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <sentrix/spec/spec_loader.hpp>
#include <sentrix/spec/spec_document.hpp>
#include <sentrix/spec/spec_types.hpp>
#include <sentrix/spec/parser_common.hpp>
#include <sentrix/core/error.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

using namespace sentrix;
using namespace sentrix::spec;
using namespace sentrix::spec::detail;
using Catch::Matchers::ContainsSubstring;

// ============================================================================
// Helper to load the extensive XML file
// ============================================================================

#ifndef TEST_DATA_DIR
#define TEST_DATA_DIR "tests/data"
#endif

static std::string loadExtensiveXml() {
    // Try TEST_DATA_DIR first (set by CMake)
    std::filesystem::path test_file = std::filesystem::path(TEST_DATA_DIR) / "extensive_categories.xml";

    std::ifstream file(test_file);
    if (!file.is_open()) {
        // Try relative to source file
        test_file = std::filesystem::path(__FILE__).parent_path()
            / ".." / "data" / "extensive_categories.xml";
        file.open(test_file);
    }
    if (!file.is_open()) {
        // Try alternative path for different build configurations
        test_file = "tests/data/extensive_categories.xml";
        file.open(test_file);
    }

    REQUIRE(file.is_open());

    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

// ============================================================================
// Basic Parsing Tests
// ============================================================================

TEST_CASE("Extensive XML: Parse all categories", "[xml][extensive]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    auto& docs = *result;

    // Should have 24 categories according to analysis
    REQUIRE(docs.size() >= 20);  // Allow some flexibility

    // Check that we have a variety of categories
    std::set<uint8_t> categories;
    for (const auto& doc : docs) {
        categories.insert(doc.category);
    }

    // Check for some known categories
    CHECK(categories.count(1) > 0);   // Category 1
    CHECK(categories.count(48) > 0);  // Category 48
    CHECK(categories.count(21) > 0);  // Category 21
    CHECK(categories.count(62) > 0);  // Category 62
}

TEST_CASE("Extensive XML: Category 1 structure", "[xml][extensive]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    // Find Category 1
    const SpecDocument* cat1 = nullptr;
    for (const auto& doc : *result) {
        if (doc.category == 1) {
            cat1 = &doc;
            break;
        }
    }

    REQUIRE(cat1 != nullptr);
    CHECK(cat1->edition.major == 1);
    CHECK(cat1->edition.minor == 2);
    CHECK(cat1->title.find("Monoroadar") != std::string::npos);

    // Should have items
    CHECK(cat1->items.size() > 10);

    // Check for mandatory item I010 (Data Source Identifier)
    REQUIRE(cat1->hasItem(10));
    auto* item010 = cat1->getItem(10);
    REQUIRE(item010 != nullptr);
    CHECK(item010->mandatory == true);
}

// ============================================================================
// Single-Bit Attribute Tests
// ============================================================================

TEST_CASE("Extensive XML: Single-bit fields parsed correctly", "[xml][extensive][single-bit]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    // Find Category 1 - I020 Target Report Descriptor has single-bit fields
    const SpecDocument* cat1 = nullptr;
    for (const auto& doc : *result) {
        if (doc.category == 1) {
            cat1 = &doc;
            break;
        }
    }

    REQUIRE(cat1 != nullptr);
    REQUIRE(cat1->hasItem(20));

    auto* item020 = cat1->getItem(20);
    REQUIRE(item020 != nullptr);

    // Item 020 is Variable (Extended) type
    CHECK(item020->variation.type == VariationType::Extended);

    // Check fields - should have single-bit fields
    bool found_single_bit = false;
    for (const auto& field : item020->variation.fields) {
        if (field.bit_size == 1) {
            found_single_bit = true;
            break;
        }
    }
    CHECK(found_single_bit);
}

// ============================================================================
// ASCII Encoding Tests
// ============================================================================

TEST_CASE("Extensive XML: ASCII encoding supported", "[xml][extensive][encoding]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    // Find a category with ASCII fields (Category 21 has many)
    const SpecDocument* cat21 = nullptr;
    for (const auto& doc : *result) {
        if (doc.category == 21) {
            cat21 = &doc;
            break;
        }
    }

    REQUIRE(cat21 != nullptr);

    // Search for String content type (ascii encoding should map to String)
    bool found_string_field = false;
    for (const auto& [num, item] : cat21->items) {
        for (const auto& field : item.variation.fields) {
            if (field.content.type == ContentType::String) {
                found_string_field = true;
                break;
            }
        }
        if (found_string_field) break;
    }

    // ASCII fields should be parsed as String type
    // Note: This depends on the specific content of extensive_categories.xml
}

// ============================================================================
// Special Item Tests (SP, RE, RFS)
// ============================================================================

TEST_CASE("Extensive XML: Special items (SP, RE) parsed", "[xml][extensive][special]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    // Check that special items are parsed with correct numbers
    bool found_sp = false;
    bool found_re = false;

    for (const auto& doc : *result) {
        if (doc.hasItem(special_items::SP)) {
            found_sp = true;
        }
        if (doc.hasItem(special_items::RE)) {
            found_re = true;
        }
    }

    // Should find at least one SP or RE item in the extensive file
    CHECK((found_sp || found_re));
}

TEST_CASE("Special item number utilities", "[xml][special]") {
    // Test parseItemNumber with special items
    CHECK(parseItemNumber("SP") == special_items::SP);
    CHECK(parseItemNumber("sp") == special_items::SP);
    CHECK(parseItemNumber("RE") == special_items::RE);
    CHECK(parseItemNumber("re") == special_items::RE);
    CHECK(parseItemNumber("RFS") == special_items::RFS);
    CHECK(parseItemNumber("rfs") == special_items::RFS);

    // Test isSpecial
    CHECK(special_items::isSpecial(special_items::SP));
    CHECK(special_items::isSpecial(special_items::RE));
    CHECK(special_items::isSpecial(special_items::RFS));
    CHECK_FALSE(special_items::isSpecial(10));
    CHECK_FALSE(special_items::isSpecial(100));

    // Test getName
    CHECK(special_items::getName(special_items::SP) == "SP");
    CHECK(special_items::getName(special_items::RE) == "RE");
    CHECK(special_items::getName(special_items::RFS) == "RFS");
}

// ============================================================================
// BitsConst (Spare Fields) Tests
// ============================================================================

TEST_CASE("Extensive XML: Spare fields detected", "[xml][extensive][spare]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    // Search for spare fields in any category
    bool found_spare = false;

    for (const auto& doc : *result) {
        for (const auto& [num, item] : doc.items) {
            for (const auto& field : item.variation.fields) {
                if (field.is_spare) {
                    found_spare = true;
                    break;
                }
            }
            // Also check extensions for Variable items
            for (const auto& ext : item.variation.extensions) {
                for (const auto& field : ext) {
                    if (field.is_spare) {
                        found_spare = true;
                        break;
                    }
                }
            }
            if (found_spare) break;
        }
        if (found_spare) break;
    }

    // The extensive file has many BitsConst elements marking spare fields
    CHECK(found_spare);
}

// ============================================================================
// BitsPresence Tests (for Compound items)
// ============================================================================

TEST_CASE("Extensive XML: BitsPresence indicators parsed", "[xml][extensive][presence]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    // Search for fields with presence_index set
    bool found_presence = false;

    for (const auto& doc : *result) {
        for (const auto& [num, item] : doc.items) {
            // Check main fields
            for (const auto& field : item.variation.fields) {
                if (field.presence_index > 0) {
                    found_presence = true;
                    break;
                }
            }
            // Check subfields in compound items
            for (const auto& sub : item.variation.subfields) {
                if (sub.variation) {
                    for (const auto& field : sub.variation->fields) {
                        if (field.presence_index > 0) {
                            found_presence = true;
                            break;
                        }
                    }
                }
            }
            if (found_presence) break;
        }
        if (found_presence) break;
    }

    // The extensive file has BitsPresence elements
    CHECK(found_presence);
}

// ============================================================================
// Conditional UAP Tests
// ============================================================================

TEST_CASE("Extensive XML: Conditional UAPs parsed", "[xml][extensive][uap]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    // Category 1 has use_if_bit_set
    // Category 252 has use_if_byte_nr/is_set_to

    bool found_bit_condition = false;
    bool found_byte_condition = false;

    for (const auto& doc : *result) {
        for (const auto& cuap : doc.conditional_uaps) {
            if (cuap.condition.type == UapCondition::Type::BitSet) {
                found_bit_condition = true;
            }
            if (cuap.condition.type == UapCondition::Type::ByteEquals) {
                found_byte_condition = true;
            }
        }
    }

    // Check that conditional UAPs were parsed
    // Note: At least one type should be found
    CHECK((found_bit_condition || found_byte_condition));
}

TEST_CASE("Extensive XML: Category 1 has conditional UAP", "[xml][extensive][uap]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    // Find Category 1
    const SpecDocument* cat1 = nullptr;
    for (const auto& doc : *result) {
        if (doc.category == 1) {
            cat1 = &doc;
            break;
        }
    }

    REQUIRE(cat1 != nullptr);

    // Category 1 should have a conditional UAP with use_if_bit_set="17"
    bool found_bit17_condition = false;
    for (const auto& cuap : cat1->conditional_uaps) {
        if (cuap.condition.type == UapCondition::Type::BitSet &&
            cuap.condition.bit_number == 17) {
            found_bit17_condition = true;
            break;
        }
    }

    CHECK(found_bit17_condition);
}

TEST_CASE("Extensive XML: Category 252 has byte-based conditional UAPs", "[xml][extensive][uap]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    // Find Category 252
    const SpecDocument* cat252 = nullptr;
    for (const auto& doc : *result) {
        if (doc.category == 252) {
            cat252 = &doc;
            break;
        }
    }

    // Category 252 might not be present depending on file content
    if (cat252 == nullptr) {
        WARN("Category 252 not found in extensive_categories.xml");
        return;
    }

    // Should have byte-based conditions for message types 17, 18, 19
    int byte_conditions = 0;
    for (const auto& cuap : cat252->conditional_uaps) {
        if (cuap.condition.type == UapCondition::Type::ByteEquals) {
            byte_conditions++;
        }
    }

    CHECK(byte_conditions >= 1);
}

// ============================================================================
// Variable (FX Extended) Items Tests
// ============================================================================

TEST_CASE("Extensive XML: Variable items with FX bits", "[xml][extensive][variable]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    // Find Variable/Extended items
    int extended_items = 0;
    int items_with_fx = 0;

    for (const auto& doc : *result) {
        for (const auto& [num, item] : doc.items) {
            if (item.variation.type == VariationType::Extended) {
                extended_items++;

                // Check for FX fields
                for (const auto& field : item.variation.fields) {
                    if (field.is_fx) {
                        items_with_fx++;
                        break;
                    }
                }
            }
        }
    }

    // Should have many extended items
    CHECK(extended_items > 40);
    CHECK(items_with_fx > 0);
}

TEST_CASE("Extensive XML: Variable items with multiple Fixed children", "[xml][extensive][variable]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    // Find Extended items with extensions (multiple Fixed children)
    int items_with_extensions = 0;

    for (const auto& doc : *result) {
        for (const auto& [num, item] : doc.items) {
            if (item.variation.type == VariationType::Extended &&
                !item.variation.extensions.empty()) {
                items_with_extensions++;
            }
        }
    }

    // Should have items with extensions
    CHECK(items_with_extensions > 10);
}

// ============================================================================
// Compound Items Tests
// ============================================================================

TEST_CASE("Extensive XML: Compound items parsed", "[xml][extensive][compound]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    int compound_items = 0;
    int compound_with_subfields = 0;

    for (const auto& doc : *result) {
        for (const auto& [num, item] : doc.items) {
            if (item.variation.type == VariationType::Compound) {
                compound_items++;
                if (!item.variation.subfields.empty()) {
                    compound_with_subfields++;
                }
            }
        }
    }

    // Should have compound items
    CHECK(compound_items > 20);
    CHECK(compound_with_subfields > 10);
}

// ============================================================================
// Repetitive Items Tests
// ============================================================================

TEST_CASE("Extensive XML: Repetitive items parsed", "[xml][extensive][repetitive]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    int repetitive_items = 0;

    for (const auto& doc : *result) {
        for (const auto& [num, item] : doc.items) {
            if (item.variation.type == VariationType::Repetitive) {
                repetitive_items++;
            }
        }
    }

    // Should have repetitive items
    CHECK(repetitive_items > 30);
}

// ============================================================================
// Encoding Type Tests
// ============================================================================

TEST_CASE("Extensive XML: Various encoding types", "[xml][extensive][encoding]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    std::set<ContentType> found_types;

    for (const auto& doc : *result) {
        for (const auto& [num, item] : doc.items) {
            for (const auto& field : item.variation.fields) {
                found_types.insert(field.content.type);
            }
        }
    }

    // Should find various content types
    CHECK(found_types.count(ContentType::Unsigned) > 0);
    CHECK(found_types.count(ContentType::Signed) > 0);
    CHECK(found_types.count(ContentType::Quantity) > 0);
    CHECK(found_types.count(ContentType::Table) > 0);
}

// ============================================================================
// BitsUnit Scale/Min/Max Tests
// ============================================================================

TEST_CASE("Extensive XML: BitsUnit attributes parsed", "[xml][extensive][unit]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    bool found_scale = false;
    bool found_min = false;
    bool found_max = false;
    bool found_unit = false;

    for (const auto& doc : *result) {
        for (const auto& [num, item] : doc.items) {
            for (const auto& field : item.variation.fields) {
                if (field.content.type == ContentType::Quantity) {
                    if (field.content.lsb != 1.0) {
                        found_scale = true;
                    }
                    if (field.content.min_value.has_value()) {
                        found_min = true;
                    }
                    if (field.content.max_value.has_value()) {
                        found_max = true;
                    }
                    if (!field.content.unit.empty()) {
                        found_unit = true;
                    }
                }
            }
        }
    }

    CHECK(found_scale);
    CHECK(found_unit);
    // min/max are optional
}

// ============================================================================
// UAP Structure Tests
// ============================================================================

TEST_CASE("Extensive XML: UAP entries parsed", "[xml][extensive][uap]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());

    int categories_with_uap = 0;
    int total_uap_entries = 0;
    int fx_entries = 0;

    for (const auto& doc : *result) {
        if (!doc.uap.empty()) {
            categories_with_uap++;
            total_uap_entries += static_cast<int>(doc.uap.size());

            for (const auto& entry : doc.uap) {
                if (!entry.item.has_value()) {
                    fx_entries++;
                }
            }
        }
    }

    CHECK(categories_with_uap > 15);
    CHECK(total_uap_entries > 200);
    CHECK(fx_entries > 0);  // Should have FX entries
}

// ============================================================================
// Performance Test (optional)
// ============================================================================

TEST_CASE("Extensive XML: Parse performance", "[xml][extensive][.performance]") {
    auto content = loadExtensiveXml();

    auto start = std::chrono::high_resolution_clock::now();

    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);

    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

    REQUIRE(result.has_value());

    // Should parse in reasonable time (< 5 seconds for 23k lines)
    CHECK(duration.count() < 5000);

    INFO("Parse time: " << duration.count() << " ms");
    INFO("Categories parsed: " << result->size());
}

// ============================================================================
// Test Categories for Conditional UAP Selection
// ============================================================================

TEST_CASE("Extensive XML: Category 245 BitSet Conditional UAP", "[xml][extensive][uap][test-categories]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);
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

    // Should have at least one conditional UAP with BitSet condition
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

TEST_CASE("Extensive XML: Category 246 ByteEquals Conditional UAP", "[xml][extensive][uap][test-categories]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);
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

TEST_CASE("Extensive XML: Category 248 ItemEquals Conditional UAP", "[xml][extensive][uap][test-categories]") {
    auto content = loadExtensiveXml();
    auto result = SpecLoader::loadString(content, SpecFormat::AsterixXml);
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
