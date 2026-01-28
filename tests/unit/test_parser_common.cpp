// SPDX-License-Identifier: MIT
// SENTRIX - Parser Common Utilities Unit Tests

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <sentrix/spec/parser_common.hpp>

using namespace sentrix::spec;
using namespace sentrix::spec::detail;
using Catch::Approx;

// ============================================================================
// LSB Expression Parsing Tests
// ============================================================================

TEST_CASE("parseLsbExpression parses LSB expressions", "[spec][parser][lsb]") {
    SECTION("parses simple numbers") {
        REQUIRE(parseLsbExpression("1.0") == Approx(1.0));
        REQUIRE(parseLsbExpression("0.25") == Approx(0.25));
        REQUIRE(parseLsbExpression("128") == Approx(128.0));
    }

    SECTION("parses division expressions") {
        REQUIRE(parseLsbExpression("1/128") == Approx(1.0 / 128.0));
        REQUIRE(parseLsbExpression("180/360") == Approx(0.5));
    }

    SECTION("parses power expressions") {
        // 180/2^23 is common for lat/lon
        REQUIRE(parseLsbExpression("180/2^23") == Approx(180.0 / 8388608.0));
        REQUIRE(parseLsbExpression("1/2^7") == Approx(1.0 / 128.0));
        REQUIRE(parseLsbExpression("360/2^16") == Approx(360.0 / 65536.0));
    }

    SECTION("handles empty string") {
        REQUIRE(parseLsbExpression("") == Approx(1.0));
    }

    SECTION("handles invalid expressions gracefully") {
        // Invalid expressions should return default of 1.0
        REQUIRE(parseLsbExpression("invalid") == Approx(1.0));
        REQUIRE(parseLsbExpression("abc/def") == Approx(1.0));
    }

    SECTION("handles division by zero") {
        REQUIRE(parseLsbExpression("1/0") == Approx(1.0));
        REQUIRE(parseLsbExpression("100/2^0") == Approx(100.0));  // 2^0 = 1, so 100/1 = 100
    }
}

// ============================================================================
// Version String Parsing Tests
// ============================================================================

TEST_CASE("parseVersionString parses version strings", "[spec][parser][version]") {
    SECTION("parses major.minor format") {
        auto v = parseVersionString("1.5");
        REQUIRE(v.major == 1);
        REQUIRE(v.minor == 5);
    }

    SECTION("parses version with zero minor") {
        auto v = parseVersionString("2.0");
        REQUIRE(v.major == 2);
        REQUIRE(v.minor == 0);
    }

    SECTION("parses two-digit versions") {
        auto v = parseVersionString("12.34");
        REQUIRE(v.major == 12);
        REQUIRE(v.minor == 34);
    }

    SECTION("parses major-only version") {
        auto v = parseVersionString("3");
        REQUIRE(v.major == 3);
        REQUIRE(v.minor == 0);
    }

    SECTION("handles empty string") {
        auto v = parseVersionString("");
        REQUIRE(v.major == 0);
        REQUIRE(v.minor == 0);
    }

    SECTION("handles invalid input") {
        auto v = parseVersionString("invalid");
        REQUIRE(v.major == 0);
        REQUIRE(v.minor == 0);
    }
}

// ============================================================================
// Item Number Parsing Tests
// ============================================================================

TEST_CASE("parseItemNumber parses item numbers", "[spec][parser][itemnum]") {
    SECTION("parses numeric strings") {
        REQUIRE(parseItemNumber("10") == 10);
        REQUIRE(parseItemNumber("140") == 140);
        REQUIRE(parseItemNumber("010") == 10);  // Leading zeros
    }

    SECTION("parses three-digit items") {
        REQUIRE(parseItemNumber("500") == 500);
    }

    SECTION("handles empty string") {
        REQUIRE(parseItemNumber("") == 0);
    }

    SECTION("handles invalid input") {
        REQUIRE(parseItemNumber("abc") == 0);
        REQUIRE(parseItemNumber("I010") == 0);  // Common mistake
    }
}

// ============================================================================
// Content Type Mapping Tests
// ============================================================================

TEST_CASE("mapContentType maps type strings", "[spec][parser][content]") {
    SECTION("maps raw types") {
        REQUIRE(mapContentType("Raw") == ContentType::Raw);
        REQUIRE(mapContentType("raw") == ContentType::Raw);
    }

    SECTION("maps unsigned types") {
        REQUIRE(mapContentType("Unsigned") == ContentType::Unsigned);
        REQUIRE(mapContentType("unsigned") == ContentType::Unsigned);
        REQUIRE(mapContentType("uint") == ContentType::Unsigned);
        REQUIRE(mapContentType("Integer") == ContentType::Unsigned);
    }

    SECTION("maps signed types") {
        REQUIRE(mapContentType("Signed") == ContentType::Signed);
        REQUIRE(mapContentType("signed") == ContentType::Signed);
        REQUIRE(mapContentType("int") == ContentType::Signed);
    }

    SECTION("maps quantity types") {
        REQUIRE(mapContentType("Quantity") == ContentType::Quantity);
        REQUIRE(mapContentType("float") == ContentType::Quantity);
        REQUIRE(mapContentType("ufloat") == ContentType::Quantity);
        REQUIRE(mapContentType("sfloat") == ContentType::Quantity);
    }

    SECTION("maps table types") {
        REQUIRE(mapContentType("Table") == ContentType::Table);
        REQUIRE(mapContentType("table") == ContentType::Table);
        REQUIRE(mapContentType("enum") == ContentType::Table);
    }

    SECTION("maps string types") {
        REQUIRE(mapContentType("String") == ContentType::String);
        REQUIRE(mapContentType("string") == ContentType::String);
        REQUIRE(mapContentType("StringICAO") == ContentType::StringICAO);
        REQUIRE(mapContentType("icao") == ContentType::StringICAO);
        REQUIRE(mapContentType("6bitschar") == ContentType::StringICAO);
        REQUIRE(mapContentType("StringOctal") == ContentType::StringOctal);
        REQUIRE(mapContentType("octal") == ContentType::StringOctal);
    }

    SECTION("defaults to Raw for unknown types") {
        REQUIRE(mapContentType("unknown") == ContentType::Raw);
        REQUIRE(mapContentType("") == ContentType::Raw);
    }
}

// ============================================================================
// Variation Type Mapping Tests
// ============================================================================

TEST_CASE("mapVariationType maps variation strings", "[spec][parser][variation]") {
    SECTION("maps element types") {
        REQUIRE(mapVariationType("Element") == VariationType::Element);
        REQUIRE(mapVariationType("element") == VariationType::Element);
    }

    SECTION("maps group/fixed types") {
        REQUIRE(mapVariationType("Group") == VariationType::Group);
        REQUIRE(mapVariationType("group") == VariationType::Group);
        REQUIRE(mapVariationType("Fixed") == VariationType::Group);
        REQUIRE(mapVariationType("fixed") == VariationType::Group);
    }

    SECTION("maps extended/variable types") {
        REQUIRE(mapVariationType("Extended") == VariationType::Extended);
        REQUIRE(mapVariationType("extended") == VariationType::Extended);
        REQUIRE(mapVariationType("Variable") == VariationType::Extended);
        REQUIRE(mapVariationType("variable") == VariationType::Extended);
    }

    SECTION("maps repetitive types") {
        REQUIRE(mapVariationType("Repetitive") == VariationType::Repetitive);
        REQUIRE(mapVariationType("repetitive") == VariationType::Repetitive);
    }

    SECTION("maps compound types") {
        REQUIRE(mapVariationType("Compound") == VariationType::Compound);
        REQUIRE(mapVariationType("compound") == VariationType::Compound);
    }

    SECTION("maps explicit types") {
        REQUIRE(mapVariationType("Explicit") == VariationType::Explicit);
        REQUIRE(mapVariationType("explicit") == VariationType::Explicit);
    }

    SECTION("defaults to Group for unknown types") {
        REQUIRE(mapVariationType("unknown") == VariationType::Group);
        REQUIRE(mapVariationType("") == VariationType::Group);
    }
}

// ============================================================================
// isSignedType Tests
// ============================================================================

TEST_CASE("isSignedType identifies signed types", "[spec][parser][signed]") {
    SECTION("identifies signed types") {
        REQUIRE(isSignedType("int") == true);
        REQUIRE(isSignedType("signed") == true);
        REQUIRE(isSignedType("sfloat") == true);
        REQUIRE(isSignedType("Signed") == true);
    }

    SECTION("identifies unsigned types") {
        REQUIRE(isSignedType("uint") == false);
        REQUIRE(isSignedType("unsigned") == false);
        REQUIRE(isSignedType("ufloat") == false);
        REQUIRE(isSignedType("Unsigned") == false);
        REQUIRE(isSignedType("float") == false);
        REQUIRE(isSignedType("") == false);
    }
}

// ============================================================================
// VariationBuilder Tests
// ============================================================================

TEST_CASE("VariationBuilder builds variations", "[spec][parser][builder]") {
    SECTION("builds element variation") {
        auto var = VariationBuilder()
            .type(VariationType::Element)
            .bitSize(8)
            .build();

        REQUIRE(var.type == VariationType::Element);
        REQUIRE(var.bit_size == 8);
    }

    SECTION("builds group with fields") {
        auto var = VariationBuilder()
            .type(VariationType::Group)
            .bitSize(16)
            .addField(FieldBuilder().name("SAC").bitSize(8).build())
            .addField(FieldBuilder().name("SIC").bitSize(8).build())
            .build();

        REQUIRE(var.type == VariationType::Group);
        REQUIRE(var.bit_size == 16);
        REQUIRE(var.fields.size() == 2);
        REQUIRE(var.fields[0].name == "SAC");
        REQUIRE(var.fields[1].name == "SIC");
    }

    SECTION("builds extended with FX") {
        auto var = VariationBuilder()
            .type(VariationType::Extended)
            .addField(FieldBuilder().name("DATA").bitSize(7).build())
            .addFxField()
            .build();

        REQUIRE(var.type == VariationType::Extended);
        REQUIRE(var.fields.size() == 2);
        REQUIRE(var.fields[1].is_fx == true);
    }

    SECTION("builds repetitive with counter") {
        auto inner = VariationBuilder()
            .type(VariationType::Group)
            .bitSize(16)
            .build();

        auto var = VariationBuilder()
            .type(VariationType::Repetitive)
            .counterBits(8)
            .repetitiveItemSize(16)
            .repeatedItem(std::move(inner))
            .build();

        REQUIRE(var.type == VariationType::Repetitive);
        REQUIRE(var.counter_bits == 8);
        REQUIRE(var.repetitive_item_size == 16);
        REQUIRE(var.repeated_item != nullptr);
    }

    SECTION("calculates bit size from fields") {
        auto var = VariationBuilder()
            .type(VariationType::Group)
            .addField(FieldBuilder().bitSize(8).build())
            .addField(FieldBuilder().bitSize(16).build())
            .addField(FieldBuilder().bitSize(8).build())
            .calculateBitSize()
            .build();

        REQUIRE(var.bit_size == 32);
    }
}

// ============================================================================
// FieldBuilder Tests
// ============================================================================

TEST_CASE("FieldBuilder builds fields", "[spec][parser][builder]") {
    SECTION("builds basic field") {
        auto field = FieldBuilder()
            .name("TEST")
            .title("Test Field")
            .bitSize(8)
            .build();

        REQUIRE(field.name == "TEST");
        REQUIRE(field.title == "Test Field");
        REQUIRE(field.bit_size == 8);
    }

    SECTION("builds spare field") {
        auto field = FieldBuilder()
            .name("spare")
            .bitSize(4)
            .spare(true)
            .build();

        REQUIRE(field.is_spare == true);
    }

    SECTION("builds FX field") {
        auto field = FieldBuilder()
            .name("FX")
            .bitSize(1)
            .fx(true)
            .build();

        REQUIRE(field.is_fx == true);
    }

    SECTION("builds quantity field") {
        auto field = FieldBuilder()
            .name("LAT")
            .bitSize(24)
            .contentType(ContentType::Quantity)
            .isSigned(true)
            .lsb(180.0 / 8388608.0)
            .unit("deg")
            .minValue(-90.0)
            .maxValue(90.0)
            .build();

        REQUIRE(field.content.type == ContentType::Quantity);
        REQUIRE(field.content.is_signed == true);
        REQUIRE(field.content.lsb == Approx(180.0 / 8388608.0));
        REQUIRE(field.content.unit == "deg");
        REQUIRE(field.content.min_value == Approx(-90.0));
        REQUIRE(field.content.max_value == Approx(90.0));
    }

    SECTION("builds table field") {
        auto field = FieldBuilder()
            .name("STATUS")
            .bitSize(2)
            .contentType(ContentType::Table)
            .addTableValue(0, "Normal")
            .addTableValue(1, "Alert")
            .addTableValue(2, "Warning")
            .build();

        REQUIRE(field.content.type == ContentType::Table);
        REQUIRE(field.content.table_values.size() == 3);
        REQUIRE(field.content.table_values[0].first == 0);
        REQUIRE(field.content.table_values[0].second == "Normal");
    }
}

// ============================================================================
// DataItemBuilder Tests
// ============================================================================

TEST_CASE("DataItemBuilder builds data items", "[spec][parser][builder]") {
    SECTION("builds basic item") {
        auto item = DataItemBuilder()
            .number(10)
            .name("I010")
            .title("Data Source Identifier")
            .definition("Identification of the system sending the data")
            .build();

        REQUIRE(item.number == 10);
        REQUIRE(item.name == "I010");
        REQUIRE(item.title == "Data Source Identifier");
        REQUIRE(item.definition == "Identification of the system sending the data");
    }

    SECTION("builds mandatory item") {
        auto item = DataItemBuilder()
            .number(10)
            .mandatory(true)
            .build();

        REQUIRE(item.mandatory == true);
    }

    SECTION("builds item with variation") {
        auto var = VariationBuilder()
            .type(VariationType::Group)
            .bitSize(16)
            .addField(FieldBuilder().name("SAC").bitSize(8).build())
            .addField(FieldBuilder().name("SIC").bitSize(8).build())
            .build();

        auto item = DataItemBuilder()
            .number(10)
            .name("I010")
            .variation(std::move(var))
            .build();

        REQUIRE(item.variation.type == VariationType::Group);
        REQUIRE(item.variation.bit_size == 16);
        REQUIRE(item.variation.fields.size() == 2);
    }

    SECTION("builds item with remark") {
        auto item = DataItemBuilder()
            .number(10)
            .remark("This is a note")
            .build();

        REQUIRE(item.remark == "This is a note");
    }
}

// ============================================================================
// Key Constants Tests
// ============================================================================

TEST_CASE("Key constants are defined correctly", "[spec][parser][keys]") {
    using namespace keys;

    SECTION("common keys are defined") {
        REQUIRE(kCategories == "categories");
        REQUIRE(kFormat == "format");
        REQUIRE(kType == "type");
        REQUIRE(kName == "name");
        REQUIRE(kTitle == "title");
    }

    SECTION("ASTERIX JSON keys are defined") {
        REQUIRE(kCatalogue == "catalogue");
        REQUIRE(kEdition == "edition");
        REQUIRE(kMajor == "major");
        REQUIRE(kMinor == "minor");
    }

    SECTION("Sentrix keys are defined") {
        REQUIRE(kCategory == "category");
        REQUIRE(kVersion == "version");
        REQUIRE(kBits == "bits");
        REQUIRE(kFx == "fx");
        REQUIRE(kLsb == "lsb");
    }

    SECTION("content type strings are defined") {
        REQUIRE(kRaw == "Raw");
        REQUIRE(kElement == "Element");
        REQUIRE(kGroup == "Group");
        REQUIRE(kExtended == "Extended");
        REQUIRE(kRepetitive == "Repetitive");
    }
}
