// SPDX-License-Identifier: MIT
// SENTRIX - Conditional Item Variations Tests

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <sentrix/spec/spec_types.hpp>
#include <sentrix/spec/spec_document.hpp>
#include <sentrix/spec/condition_evaluator.hpp>
#include <sentrix/spec/spec_validator.hpp>
#include <sentrix/spec/spec_loader.hpp>
#include <sentrix/spec/generic_codec.hpp>
#include <sentrix/codec/data_item.hpp>
#include <sentrix/codec/field_id.hpp>

using namespace sentrix;
using namespace sentrix::spec;
// Don't use 'using namespace sentrix::codec' to avoid ambiguity with
// ItemCondition and ConditionType which exist in both spec and codec namespaces.
// Use specific using declarations for non-ambiguous types only.
using sentrix::codec::ParsedDataItem;
using sentrix::codec::FieldId;
using sentrix::codec::fieldId;
using sentrix::codec::ParseContext;

// ============================================================================
// FieldReference Tests
// ============================================================================

TEST_CASE("FieldReference parsing", "[conditional][field_reference]") {
    SECTION("simple reference 080/IM") {
        auto ref = FieldReference::parse("080/IM");
        REQUIRE(ref.has_value());
        REQUIRE(ref->item_number == 80);
        REQUIRE(ref->path.size() == 1);
        REQUIRE(ref->path[0] == "IM");
        REQUIRE(ref->isValid());
    }

    SECTION("item 0 reference 000/MsgType") {
        // Item 0 (I000) is valid and used in CAT253 for Message Type
        auto ref = FieldReference::parse("000/MsgType");
        REQUIRE(ref.has_value());
        REQUIRE(ref->item_number == 0);
        REQUIRE(ref->path.size() == 1);
        REQUIRE(ref->path[0] == "MsgType");
        REQUIRE(ref->isValid());
    }

    SECTION("nested reference 380/IAS/IM") {
        auto ref = FieldReference::parse("380/IAS/IM");
        REQUIRE(ref.has_value());
        REQUIRE(ref->item_number == 380);
        REQUIRE(ref->path.size() == 2);
        REQUIRE(ref->path[0] == "IAS");
        REQUIRE(ref->path[1] == "IM");
    }

    SECTION("leading zeros 020/MsgType") {
        auto ref = FieldReference::parse("020/MsgType");
        REQUIRE(ref.has_value());
        REQUIRE(ref->item_number == 20);
        REQUIRE(ref->path[0] == "MsgType");
    }

    SECTION("invalid - empty string") {
        auto ref = FieldReference::parse("");
        REQUIRE_FALSE(ref.has_value());
    }

    SECTION("invalid - no path") {
        auto ref = FieldReference::parse("080");
        REQUIRE_FALSE(ref.has_value());
    }

    SECTION("invalid - non-numeric item") {
        auto ref = FieldReference::parse("abc/IM");
        REQUIRE_FALSE(ref.has_value());
    }

    SECTION("toString roundtrip") {
        auto ref = FieldReference::parse("020/MsgType");
        REQUIRE(ref.has_value());
        std::string str = ref->toString();
        REQUIRE(str == "20/MsgType");
    }
}

// ============================================================================
// ParseContext Iteration Tests
// ============================================================================

TEST_CASE("ParseContext iteration", "[codec][parse_context]") {
    ParseContext ctx(cat(48));

    SECTION("empty context") {
        REQUIRE(ctx.parsedItemCount() == 0);
        REQUIRE(ctx.parsedItems().empty());
    }

    SECTION("single item") {
        ParsedDataItem item;
        item.number = di(10);
        item.fields[fieldId("SAC")] = FieldValue(static_cast<uint64_t>(25));
        ctx.addParsedItem(di(10), item);

        REQUIRE(ctx.parsedItemCount() == 1);
        REQUIRE(ctx.parsedItems().size() == 1);
        REQUIRE(ctx.parsedItems().contains(di(10)));
    }

    SECTION("multiple items") {
        ParsedDataItem item1;
        item1.number = di(10);
        ctx.addParsedItem(di(10), item1);

        ParsedDataItem item2;
        item2.number = di(20);
        ctx.addParsedItem(di(20), item2);

        ParsedDataItem item3;
        item3.number = di(140);
        ctx.addParsedItem(di(140), item3);

        REQUIRE(ctx.parsedItemCount() == 3);

        // Verify all items can be iterated
        std::vector<uint16_t> found_items;
        for (const auto& [num, _] : ctx.parsedItems()) {
            found_items.push_back(value(num));
        }
        std::sort(found_items.begin(), found_items.end());
        REQUIRE(found_items == std::vector<uint16_t>{10, 20, 140});
    }

    SECTION("item 0 is accessible") {
        // I000 (item number 0) should be storable and retrievable
        ParsedDataItem item;
        item.number = di(0);
        item.fields[fieldId("MsgType")] = FieldValue(static_cast<uint64_t>(1));
        ctx.addParsedItem(di(0), item);

        REQUIRE(ctx.parsedItemCount() == 1);
        REQUIRE(ctx.getItemByNumber(di(0)) != nullptr);
        auto msgtype = ctx.getField<uint64_t>(di(0), "MsgType");
        REQUIRE(msgtype.has_value());
        REQUIRE(*msgtype == 1);
    }
}

// ============================================================================
// Nested Path Navigation Tests
// ============================================================================

TEST_CASE("ConditionEvaluator nested path navigation", "[conditional][evaluator][nested]") {
    ConditionEvaluator::DecodedItems items;

    // Create compound item I380 with nested subfields stored as prefixed names
    // e.g., fields["IAS.IM"] for the IM field inside IAS subfield
    ParsedDataItem item380;
    item380.number = di(380);
    item380.fields[fieldId("IAS.IM")] = FieldValue(static_cast<uint64_t>(1));
    item380.fields[fieldId("IAS.IAS")] = FieldValue(450.0);
    item380.fields[fieldId("TAS.TAS")] = FieldValue(420.0);
    items[380] = &item380;

    SECTION("nested path IAS.IM") {
        FieldReference ref;
        ref.item_number = 380;
        ref.path = {"IAS", "IM"};

        auto val = ConditionEvaluator::getFieldValue(ref, items);
        REQUIRE(val.has_value());
        REQUIRE(*val == 1);
    }

    SECTION("nested path IAS.IAS") {
        FieldReference ref;
        ref.item_number = 380;
        ref.path = {"IAS", "IAS"};

        auto val = ConditionEvaluator::getFieldValue(ref, items);
        REQUIRE(val.has_value());
        REQUIRE(*val == 450);  // Truncated from double
    }

    SECTION("nested path TAS.TAS") {
        FieldReference ref;
        ref.item_number = 380;
        ref.path = {"TAS", "TAS"};

        auto val = ConditionEvaluator::getFieldValue(ref, items);
        REQUIRE(val.has_value());
        REQUIRE(*val == 420);
    }

    SECTION("missing nested path returns nullopt") {
        FieldReference ref;
        ref.item_number = 380;
        ref.path = {"NONEXISTENT", "FIELD"};

        auto val = ConditionEvaluator::getFieldValue(ref, items);
        REQUIRE_FALSE(val.has_value());
    }

    SECTION("condition evaluation with nested path") {
        FieldReference ref;
        ref.item_number = 380;
        ref.path = {"IAS", "IM"};

        auto cond = ItemCondition::fieldEquals(ref, 1);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);

        auto cond_miss = ItemCondition::fieldEquals(ref, 0);
        REQUIRE(ConditionEvaluator::evaluate(cond_miss, items) == false);
    }
}

// ============================================================================
// ItemCondition Factory Methods Tests
// ============================================================================

TEST_CASE("ItemCondition factory methods", "[conditional][item_condition]") {
    FieldReference ref;
    ref.item_number = 20;
    ref.path = {"MsgType"};

    SECTION("none condition") {
        auto cond = ItemCondition::none();
        REQUIRE(cond.type == ConditionType::None);
        REQUIRE(cond.isAlwaysTrue());
    }

    SECTION("fieldEquals") {
        auto cond = ItemCondition::fieldEquals(ref, 42);
        REQUIRE(cond.type == ConditionType::FieldEquals);
        REQUIRE(cond.field_ref.item_number == 20);
        REQUIRE(cond.equals_value == 42);
    }

    SECTION("fieldIn") {
        auto cond = ItemCondition::fieldIn(ref, {1, 2, 3});
        REQUIRE(cond.type == ConditionType::FieldIn);
        REQUIRE(cond.in_values.size() == 3);
        REQUIRE(cond.in_values[0] == 1);
        REQUIRE(cond.in_values[2] == 3);
    }

    SECTION("fieldRange") {
        auto cond = ItemCondition::fieldRange(ref, 10, 20);
        REQUIRE(cond.type == ConditionType::FieldRange);
        REQUIRE(cond.range_min == 10);
        REQUIRE(cond.range_max == 20);
    }

    SECTION("fieldBitSet") {
        auto cond = ItemCondition::fieldBitSet(ref, 0x80);
        REQUIRE(cond.type == ConditionType::FieldBitSet);
        REQUIRE(cond.bit_mask == 0x80);
    }

    SECTION("andCondition") {
        auto c1 = ItemCondition::fieldEquals(ref, 1);
        auto c2 = ItemCondition::fieldEquals(ref, 2);
        auto cond = ItemCondition::andCondition({c1, c2});
        REQUIRE(cond.type == ConditionType::And);
        REQUIRE(cond.sub_conditions.size() == 2);
    }

    SECTION("orCondition") {
        auto c1 = ItemCondition::fieldEquals(ref, 1);
        auto c2 = ItemCondition::fieldEquals(ref, 2);
        auto cond = ItemCondition::orCondition({c1, c2});
        REQUIRE(cond.type == ConditionType::Or);
        REQUIRE(cond.sub_conditions.size() == 2);
    }

    SECTION("notCondition") {
        auto c1 = ItemCondition::fieldEquals(ref, 1);
        auto cond = ItemCondition::notCondition(c1);
        REQUIRE(cond.type == ConditionType::Not);
        REQUIRE(cond.sub_conditions.size() == 1);
    }
}

// ============================================================================
// ConditionEvaluator Tests
// ============================================================================

TEST_CASE("ConditionEvaluator basic conditions", "[conditional][evaluator]") {
    // Create mock decoded items
    ConditionEvaluator::DecodedItems items;

    // Create I020 with MsgType=2 and Flags=5
    ParsedDataItem item020;
    item020.number = di(20);
    item020.fields[fieldId("MsgType")] = FieldValue(static_cast<uint64_t>(2));
    item020.fields[fieldId("Flags")] = FieldValue(static_cast<uint64_t>(5));
    items[20] = &item020;

    FieldReference ref_msgtype;
    ref_msgtype.item_number = 20;
    ref_msgtype.path = {"MsgType"};

    FieldReference ref_flags;
    ref_flags.item_number = 20;
    ref_flags.path = {"Flags"};

    SECTION("None condition always true") {
        auto cond = ItemCondition::none();
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }

    SECTION("FieldEquals - match") {
        auto cond = ItemCondition::fieldEquals(ref_msgtype, 2);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }

    SECTION("FieldEquals - no match") {
        auto cond = ItemCondition::fieldEquals(ref_msgtype, 3);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == false);
    }

    SECTION("FieldIn - match") {
        auto cond = ItemCondition::fieldIn(ref_msgtype, {1, 2, 3});
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }

    SECTION("FieldIn - no match") {
        auto cond = ItemCondition::fieldIn(ref_msgtype, {0, 1, 3});
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == false);
    }

    SECTION("FieldRange - in range") {
        auto cond = ItemCondition::fieldRange(ref_msgtype, 0, 5);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }

    SECTION("FieldRange - at lower boundary") {
        auto cond = ItemCondition::fieldRange(ref_msgtype, 2, 5);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }

    SECTION("FieldRange - at upper boundary") {
        auto cond = ItemCondition::fieldRange(ref_msgtype, 0, 2);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }

    SECTION("FieldRange - out of range") {
        auto cond = ItemCondition::fieldRange(ref_msgtype, 3, 5);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == false);
    }

    SECTION("FieldBitSet - bit is set") {
        // Flags=5 = 0b0101, so bit 0 and bit 2 are set
        auto cond = ItemCondition::fieldBitSet(ref_flags, 0x01);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }

    SECTION("FieldBitSet - bit is not set") {
        // Flags=5 = 0b0101, bit 1 is not set
        auto cond = ItemCondition::fieldBitSet(ref_flags, 0x02);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == false);
    }

    SECTION("FieldBitSet - multiple bits any set") {
        // Flags=5 = 0b0101, mask 0x05 matches all set bits
        auto cond = ItemCondition::fieldBitSet(ref_flags, 0x05);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }
}

TEST_CASE("ConditionEvaluator composite conditions", "[conditional][evaluator]") {
    ConditionEvaluator::DecodedItems items;

    ParsedDataItem item020;
    item020.number = di(20);
    item020.fields[fieldId("MsgType")] = FieldValue(static_cast<uint64_t>(2));
    item020.fields[fieldId("Flags")] = FieldValue(static_cast<uint64_t>(5));
    items[20] = &item020;

    FieldReference ref_msgtype;
    ref_msgtype.item_number = 20;
    ref_msgtype.path = {"MsgType"};

    FieldReference ref_flags;
    ref_flags.item_number = 20;
    ref_flags.path = {"Flags"};

    SECTION("And - all true") {
        auto c1 = ItemCondition::fieldEquals(ref_msgtype, 2);
        auto c2 = ItemCondition::fieldEquals(ref_flags, 5);
        auto cond = ItemCondition::andCondition({c1, c2});
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }

    SECTION("And - one false") {
        auto c1 = ItemCondition::fieldEquals(ref_msgtype, 2);
        auto c2 = ItemCondition::fieldEquals(ref_flags, 0);  // Wrong
        auto cond = ItemCondition::andCondition({c1, c2});
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == false);
    }

    SECTION("And - empty (vacuous truth)") {
        auto cond = ItemCondition::andCondition({});
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }

    SECTION("Or - first true") {
        auto c1 = ItemCondition::fieldEquals(ref_msgtype, 2);
        auto c2 = ItemCondition::fieldEquals(ref_msgtype, 99);
        auto cond = ItemCondition::orCondition({c1, c2});
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }

    SECTION("Or - second true") {
        auto c1 = ItemCondition::fieldEquals(ref_msgtype, 99);
        auto c2 = ItemCondition::fieldEquals(ref_msgtype, 2);
        auto cond = ItemCondition::orCondition({c1, c2});
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }

    SECTION("Or - all false") {
        auto c1 = ItemCondition::fieldEquals(ref_msgtype, 98);
        auto c2 = ItemCondition::fieldEquals(ref_msgtype, 99);
        auto cond = ItemCondition::orCondition({c1, c2});
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == false);
    }

    SECTION("Or - empty (vacuous false)") {
        auto cond = ItemCondition::orCondition({});
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == false);
    }

    SECTION("Not - negates true") {
        auto c1 = ItemCondition::fieldEquals(ref_msgtype, 2);
        auto cond = ItemCondition::notCondition(c1);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == false);
    }

    SECTION("Not - negates false") {
        auto c1 = ItemCondition::fieldEquals(ref_msgtype, 99);
        auto cond = ItemCondition::notCondition(c1);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }

    SECTION("Complex nested - (MsgType==2 AND Flags==5) OR MsgType==99") {
        auto c1 = ItemCondition::fieldEquals(ref_msgtype, 2);
        auto c2 = ItemCondition::fieldEquals(ref_flags, 5);
        auto c3 = ItemCondition::fieldEquals(ref_msgtype, 99);

        auto and_cond = ItemCondition::andCondition({c1, c2});
        auto cond = ItemCondition::orCondition({and_cond, c3});

        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }

    SECTION("Complex nested - NOT (MsgType==99)") {
        auto inner = ItemCondition::fieldEquals(ref_msgtype, 99);
        auto cond = ItemCondition::notCondition(inner);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == true);
    }
}

TEST_CASE("ConditionEvaluator missing field handling", "[conditional][evaluator]") {
    ConditionEvaluator::DecodedItems items;

    // No items - everything should fail gracefully
    FieldReference ref;
    ref.item_number = 20;
    ref.path = {"MsgType"};

    SECTION("missing item - FieldEquals returns false") {
        auto cond = ItemCondition::fieldEquals(ref, 0);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == false);
    }

    SECTION("missing field - FieldIn returns false") {
        auto cond = ItemCondition::fieldIn(ref, {0, 1, 2});
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == false);
    }

    SECTION("missing field - FieldRange returns false") {
        auto cond = ItemCondition::fieldRange(ref, 0, 100);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == false);
    }

    SECTION("missing field - FieldBitSet returns false") {
        auto cond = ItemCondition::fieldBitSet(ref, 0xFF);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == false);
    }

    // Add item but missing field
    ParsedDataItem item020;
    item020.number = di(20);
    item020.fields[fieldId("OtherField")] = FieldValue(static_cast<uint64_t>(5));
    items[20] = &item020;

    SECTION("existing item, missing field - returns false") {
        auto cond = ItemCondition::fieldEquals(ref, 0);
        REQUIRE(ConditionEvaluator::evaluate(cond, items) == false);
    }
}

TEST_CASE("ConditionEvaluator getFieldValue", "[conditional][evaluator]") {
    ConditionEvaluator::DecodedItems items;

    ParsedDataItem item;
    item.number = di(20);
    item.fields[fieldId("UInt")] = FieldValue(static_cast<uint64_t>(42));
    item.fields[fieldId("Int")] = FieldValue(static_cast<int64_t>(-10));
    item.fields[fieldId("Double")] = FieldValue(3.14);
    items[20] = &item;

    FieldReference ref_uint;
    ref_uint.item_number = 20;
    ref_uint.path = {"UInt"};

    FieldReference ref_int;
    ref_int.item_number = 20;
    ref_int.path = {"Int"};

    FieldReference ref_double;
    ref_double.item_number = 20;
    ref_double.path = {"Double"};

    SECTION("uint64_t value") {
        auto val = ConditionEvaluator::getFieldValue(ref_uint, items);
        REQUIRE(val.has_value());
        REQUIRE(*val == 42);
    }

    SECTION("int64_t value") {
        auto val = ConditionEvaluator::getFieldValue(ref_int, items);
        REQUIRE(val.has_value());
        REQUIRE(*val == -10);
    }

    SECTION("double value (truncated to int)") {
        auto val = ConditionEvaluator::getFieldValue(ref_double, items);
        REQUIRE(val.has_value());
        REQUIRE(*val == 3);
    }
}

// ============================================================================
// SpecValidator Tests
// ============================================================================

TEST_CASE("SpecValidator conditional dependencies", "[conditional][validator]") {
    SECTION("valid dependency - lower FRN first") {
        SpecDocument spec;
        spec.category = 253;

        // I020 at FRN 2
        DataItemSpec item020;
        item020.number = 20;
        item020.name = "020";
        spec.items[20] = std::move(item020);

        // I100 at FRN 5 depends on I020
        DataItemSpec item100;
        item100.number = 100;
        item100.name = "100";

        FieldReference ref;
        ref.item_number = 20;
        ref.path = {"MsgType"};

        ConditionalVariation cv;
        cv.condition = ItemCondition::fieldEquals(ref, 0);
        cv.variation.type = VariationType::Element;
        cv.variation.bit_size = 16;
        item100.conditional_variations.push_back(std::move(cv));

        spec.items[100] = std::move(item100);

        // UAP: I020 at FRN 2, I100 at FRN 5
        spec.uap.push_back(UapEntry{1, 10});   // FRN 1 - I010
        spec.uap.push_back(UapEntry{2, 20});   // FRN 2 - I020
        spec.uap.push_back(UapEntry{3, 30});   // FRN 3 - I030
        spec.uap.push_back(UapEntry{4, 40});   // FRN 4 - I040
        spec.uap.push_back(UapEntry{5, 100});  // FRN 5 - I100

        auto result = SpecValidator::validateConditionalDependencies(spec);
        REQUIRE(result.valid);
        REQUIRE(result.errors.empty());
    }

    SECTION("invalid dependency - higher FRN first") {
        SpecDocument spec;
        spec.category = 253;

        // I020 at FRN 5 (comes AFTER I100)
        DataItemSpec item020;
        item020.number = 20;
        item020.name = "020";
        spec.items[20] = std::move(item020);

        // I100 at FRN 2 depends on I020 (which is at higher FRN - invalid!)
        DataItemSpec item100;
        item100.number = 100;
        item100.name = "100";

        FieldReference ref;
        ref.item_number = 20;
        ref.path = {"MsgType"};

        ConditionalVariation cv;
        cv.condition = ItemCondition::fieldEquals(ref, 0);
        cv.variation.type = VariationType::Element;
        cv.variation.bit_size = 16;
        item100.conditional_variations.push_back(std::move(cv));

        spec.items[100] = std::move(item100);

        // UAP: I100 at FRN 2, I020 at FRN 5 (wrong order!)
        spec.uap.push_back(UapEntry{1, 10});   // FRN 1 - I010
        spec.uap.push_back(UapEntry{2, 100});  // FRN 2 - I100
        spec.uap.push_back(UapEntry{3, 30});   // FRN 3 - I030
        spec.uap.push_back(UapEntry{4, 40});   // FRN 4 - I040
        spec.uap.push_back(UapEntry{5, 20});   // FRN 5 - I020

        auto result = SpecValidator::validateConditionalDependencies(spec);
        REQUIRE_FALSE(result.valid);
        REQUIRE(result.errors.size() >= 1);
    }

    SECTION("invalid dependency - referenced item doesn't exist") {
        SpecDocument spec;
        spec.category = 253;

        // I100 depends on I020, but I020 doesn't exist
        DataItemSpec item100;
        item100.number = 100;
        item100.name = "100";

        FieldReference ref;
        ref.item_number = 20;  // Doesn't exist!
        ref.path = {"MsgType"};

        ConditionalVariation cv;
        cv.condition = ItemCondition::fieldEquals(ref, 0);
        cv.variation.type = VariationType::Element;
        cv.variation.bit_size = 16;
        item100.conditional_variations.push_back(std::move(cv));

        spec.items[100] = std::move(item100);
        spec.uap.push_back(UapEntry{1, 100});  // FRN 1 - I100

        auto result = SpecValidator::validateConditionalDependencies(spec);
        REQUIRE_FALSE(result.valid);
        REQUIRE(result.errors.size() >= 1);
    }
}

// ============================================================================
// ConditionalVariation Clone Tests
// ============================================================================

TEST_CASE("ConditionalVariation clone", "[conditional][clone]") {
    ConditionalVariation cv;

    FieldReference ref;
    ref.item_number = 20;
    ref.path = {"MsgType"};

    cv.condition = ItemCondition::fieldEquals(ref, 2);
    cv.variation.type = VariationType::Element;
    cv.variation.bit_size = 16;

    auto cloned = cv.clone();

    REQUIRE(cloned.condition.type == ConditionType::FieldEquals);
    REQUIRE(cloned.condition.field_ref.item_number == 20);
    REQUIRE(cloned.condition.equals_value == 2);
    REQUIRE(cloned.variation.type == VariationType::Element);
    REQUIRE(cloned.variation.bit_size == 16);
}

// ============================================================================
// DataItemSpec with Conditional Variations Tests
// ============================================================================

TEST_CASE("DataItemSpec conditional variations", "[conditional][data_item_spec]") {
    DataItemSpec item;
    item.number = 100;
    item.name = "100";
    item.variation.type = VariationType::Element;
    item.variation.bit_size = 8;  // Default

    REQUIRE_FALSE(item.hasConditionalVariations());

    FieldReference ref;
    ref.item_number = 20;
    ref.path = {"MsgType"};

    // Add conditional variation
    ConditionalVariation cv;
    cv.condition = ItemCondition::fieldEquals(ref, 0);
    cv.variation.type = VariationType::Element;
    cv.variation.bit_size = 16;
    item.conditional_variations.push_back(std::move(cv));

    REQUIRE(item.hasConditionalVariations());

    // Clone preserves conditional variations
    auto cloned = item.clone();
    REQUIRE(cloned.hasConditionalVariations());
    REQUIRE(cloned.conditional_variations.size() == 1);
    REQUIRE(cloned.conditional_variations[0].variation.bit_size == 16);
}

// ============================================================================
// Integration: Load CAT253 from JSON spec
// ============================================================================

#ifdef TEST_DATA_DIR

TEST_CASE("Load CAT253 with conditionals from JSON", "[conditional][integration][json]") {
    std::string path = std::string(TEST_DATA_DIR) + "/extensive_categories.json";
    auto result = SpecLoader::loadFile(path);

    if (!result.has_value()) {
        FAIL("Parse error: " << result.error().message());
    }
    REQUIRE(result.has_value());
    REQUIRE(result->size() > 0);

    // Find CAT253
    const SpecDocument* cat253 = nullptr;
    for (const auto& spec : *result) {
        if (spec.category == 253) {
            cat253 = &spec;
            break;
        }
    }

    REQUIRE(cat253 != nullptr);
    REQUIRE(cat253->title == "Service Messages with Conditional Variations");

    // Check I100 has conditional variations
    auto it = cat253->items.find(100);
    REQUIRE(it != cat253->items.end());
    REQUIRE(it->second.hasConditionalVariations());
    REQUIRE(it->second.conditional_variations.size() >= 4);  // 4 cases: 0,1,2,3

    // Check I200 has conditional variations
    auto it200 = cat253->items.find(200);
    REQUIRE(it200 != cat253->items.end());
    REQUIRE(it200->second.hasConditionalVariations());
}

TEST_CASE("Load CAT253 with conditionals from XML", "[conditional][integration][xml]") {
    std::string path = std::string(TEST_DATA_DIR) + "/extensive_categories.xml";
    auto result = SpecLoader::loadFile(path, SpecFormat::AsterixXml);

    REQUIRE(result.has_value());
    REQUIRE(result->size() > 0);

    // Find CAT253
    const SpecDocument* cat253 = nullptr;
    for (const auto& spec : *result) {
        if (spec.category == 253) {
            cat253 = &spec;
            break;
        }
    }

    REQUIRE(cat253 != nullptr);

    // Check I100 has conditional variations
    auto it = cat253->items.find(100);
    REQUIRE(it != cat253->items.end());
    REQUIRE(it->second.hasConditionalVariations());

    // Check I200 has conditional variations
    auto it200 = cat253->items.find(200);
    REQUIRE(it200 != cat253->items.end());
    REQUIRE(it200->second.hasConditionalVariations());
}

TEST_CASE("CAT253 conditional decode - MsgType variations", "[conditional][integration][decode]") {
    std::string path = std::string(TEST_DATA_DIR) + "/extensive_categories.json";
    auto spec_result = SpecLoader::loadFile(path);
    REQUIRE(spec_result.has_value());

    // Find CAT253
    SpecDocument* cat253 = nullptr;
    for (auto& spec : *spec_result) {
        if (spec.category == 253) {
            cat253 = &spec;
            break;
        }
    }
    REQUIRE(cat253 != nullptr);

    // Create codec
    GenericCodec codec(cat253->clone());

    SECTION("MsgType=0 - Simple Status (2 bytes)") {
        // FSPEC: I010, I020, I100 (bits 7,6,3)
        // FRN 1 = I010, FRN 2 = I020, FRN 5 = I100
        std::vector<uint8_t> record = {
            0xE8,              // FSPEC: bits 7,6,5,3 = I010, I020, I030, I100
            0x19, 0x64,        // I010: SAC=25, SIC=100
            0x00,              // I020: MsgType=0 (bits 7-4), Flags=0 (bits 3-0)
            0x42,              // I030: SID=0x42
            0xAB, 0xCD         // I100: Status=0xAB, Spare=0xCD (2 bytes for MsgType=0)
        };

        auto result = codec.decode(record);
        REQUIRE(result.has_value());

        // Verify I100 was decoded with 2-byte format
        auto* item100 = result->getItem(di(100));
        REQUIRE(item100 != nullptr);

        auto status = item100->get<uint64_t>("Status");
        REQUIRE(status.has_value());
        REQUIRE(*status == 0xAB);
    }

    SECTION("MsgType=1 - Extended Status (4 bytes)") {
        std::vector<uint8_t> record = {
            0xE8,              // FSPEC
            0x19, 0x64,        // I010
            0x10,              // I020: MsgType=1 (0x10 >> 4 = 1)
            0x42,              // I030
            0x12, 0x34, 0x56, 0x78  // I100: ExtStatus=0x1234, ExtCode=0x5678
        };

        auto result = codec.decode(record);
        REQUIRE(result.has_value());

        auto* item100 = result->getItem(di(100));
        REQUIRE(item100 != nullptr);

        auto ext_status = item100->get<uint64_t>("ExtStatus");
        REQUIRE(ext_status.has_value());
        REQUIRE(*ext_status == 0x1234);

        auto ext_code = item100->get<uint64_t>("ExtCode");
        REQUIRE(ext_code.has_value());
        REQUIRE(*ext_code == 0x5678);
    }

    SECTION("MsgType=2 - Alert Message (6 bytes)") {
        std::vector<uint8_t> record = {
            0xE8,              // FSPEC
            0x19, 0x64,        // I010
            0x20,              // I020: MsgType=2
            0x42,              // I030
            0x02, 0x00, 0x01, 0x11, 0x22, 0x33  // I100: AlertLevel=2, AlertCode=1, AlertData=0x112233
        };

        auto result = codec.decode(record);
        REQUIRE(result.has_value());

        auto* item100 = result->getItem(di(100));
        REQUIRE(item100 != nullptr);

        auto alert_level = item100->get<uint64_t>("AlertLevel");
        REQUIRE(alert_level.has_value());
        REQUIRE(*alert_level == 2);  // Error level
    }

    SECTION("MsgType=3 - Detailed Report (8 bytes)") {
        std::vector<uint8_t> record = {
            0xE8,              // FSPEC
            0x19, 0x64,        // I010
            0x30,              // I020: MsgType=3
            0x42,              // I030
            0xFF, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07  // I100: 8 bytes
        };

        auto result = codec.decode(record);
        REQUIRE(result.has_value());

        auto* item100 = result->getItem(di(100));
        REQUIRE(item100 != nullptr);

        auto report_type = item100->get<uint64_t>("ReportType");
        REQUIRE(report_type.has_value());
        REQUIRE(*report_type == 0xFF);
    }
}

TEST_CASE("CAT253 JSON parsing - verify condition types", "[conditional][integration][json]") {
    std::string path = std::string(TEST_DATA_DIR) + "/extensive_categories.json";
    auto result = SpecLoader::loadFile(path);
    REQUIRE(result.has_value());

    // Find CAT253
    const SpecDocument* cat253 = nullptr;
    for (const auto& spec : *result) {
        if (spec.category == 253) {
            cat253 = &spec;
            break;
        }
    }
    REQUIRE(cat253 != nullptr);

    SECTION("I100 conditional variations have correct types") {
        auto it = cat253->items.find(100);
        REQUIRE(it != cat253->items.end());
        REQUIRE(it->second.hasConditionalVariations());

        // I100 depends on I020/MsgType with cases [0], [1], [2], [3]
        // These should be FieldEquals conditions
        for (const auto& cv : it->second.conditional_variations) {
            // All conditions should reference item 20
            REQUIRE(cv.condition.field_ref.item_number == 20);
            REQUIRE(cv.condition.field_ref.path.size() == 1);
            REQUIRE(cv.condition.field_ref.path[0] == "MsgType");

            // Single values -> FieldEquals, multiple values -> FieldIn
            REQUIRE((cv.condition.type == ConditionType::FieldEquals ||
                     cv.condition.type == ConditionType::FieldIn));
        }
    }

    SECTION("I200 conditional variations have correct field reference") {
        auto it = cat253->items.find(200);
        REQUIRE(it != cat253->items.end());
        REQUIRE(it->second.hasConditionalVariations());

        // I200 depends on I020/Flags
        for (const auto& cv : it->second.conditional_variations) {
            REQUIRE(cv.condition.field_ref.item_number == 20);
            REQUIRE(cv.condition.field_ref.path.size() == 1);
            REQUIRE(cv.condition.field_ref.path[0] == "Flags");
        }
    }
}

#endif // TEST_DATA_DIR

// ============================================================================
// JSON Condition Parsing Tests
// ============================================================================

// Helper to create a minimal spec with a Dependent item
// Uses raw JSON strings to avoid nlohmann/json dependency in tests
static std::string makeSpecJson(const std::string& cases_json, const std::string& path_json) {
    return R"({"categories":[{
        "number":254,
        "title":"Test Spec",
        "edition":{"major":1,"minor":0},
        "date":{"day":1,"month":1,"year":2024},
        "preamble":null,
        "catalogue":[
            {"name":"010","title":"Test Item 010",
                "documentation":{"definition":null,"description":null,"remark":null},
                "rule":{"tag":"ContextFree","contents":{"tag":"Element","contents":{
                    "bitSize":8,"rule":{"tag":"ContextFree","contents":{"tag":"ContentRaw","contents":[]}}
                }}}
            },
            {"name":"020","title":"Control Item",
                "documentation":{"definition":null,"description":null,"remark":null},
                "rule":{"tag":"ContextFree","contents":{"tag":"Group","contents":[
                    {"name":"Value","title":"Value",
                        "documentation":{"definition":null,"description":null,"remark":null},
                        "rule":{"tag":"ContextFree","contents":{"tag":"Element","contents":{
                            "bitSize":8,"rule":{"tag":"ContextFree","contents":{"tag":"ContentRaw","contents":[]}}
                        }}}
                    }
                ]}}
            },
            {"name":"100","title":"Dependent Item",
                "documentation":{"definition":null,"description":null,"remark":null},
                "rule":{"tag":"Dependent","contents":{
                    "path":)" + path_json + R"(,
                    "cases":)" + cases_json + R"(,
                    "default":{"tag":"ContextFree","contents":{"tag":"Element","contents":{
                        "bitSize":8,"rule":{"tag":"ContextFree","contents":{"tag":"ContentRaw","contents":[]}}
                    }}}
                }}
            }
        ],
        "uap":{"tag":"Uap","contents":[
            {"tag":"UapItem","contents":"010"},
            {"tag":"UapItem","contents":"020"},
            {"tag":"UapItem","contents":"100"}
        ]}
    }]})";
}

// Element rule JSON for 16-bit element
static const char* ELEMENT_RULE_16 = R"({"tag":"ContextFree","contents":{"tag":"Element","contents":{"bitSize":16,"rule":{"tag":"ContextFree","contents":{"tag":"ContentRaw","contents":[]}}}}})";

TEST_CASE("JSON parsing extended condition formats", "[conditional][json][parser]") {
    SECTION("Legacy format - single value array [0]") {
        std::string cases = std::string("[[[0],") + ELEMENT_RULE_16 + "]]";
        std::string spec_str = makeSpecJson(cases, R"([["020","Value"]])");
        auto result = SpecLoader::loadString(spec_str, SpecFormat::AsterixJson);

        if (!result.has_value()) {
            FAIL("Parse error: " << result.error().message() << "\nJSON preview: " << spec_str.substr(0, 500));
        }
        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        auto it = (*result)[0].items.find(100);
        REQUIRE(it != (*result)[0].items.end());
        REQUIRE(it->second.conditional_variations.size() == 1);
        REQUIRE(it->second.conditional_variations[0].condition.type == ConditionType::FieldEquals);
        REQUIRE(it->second.conditional_variations[0].condition.equals_value == 0);
    }

    SECTION("Legacy format - multiple values array [1, 2, 3]") {
        std::string cases = std::string("[[[1,2,3],") + ELEMENT_RULE_16 + "]]";
        std::string spec_str = makeSpecJson(cases, R"([["020","Value"]])");
        auto result = SpecLoader::loadString(spec_str, SpecFormat::AsterixJson);

        REQUIRE(result.has_value());
        REQUIRE(result->size() == 1);

        auto it = (*result)[0].items.find(100);
        REQUIRE(it != (*result)[0].items.end());
        REQUIRE(it->second.conditional_variations.size() == 1);
        REQUIRE(it->second.conditional_variations[0].condition.type == ConditionType::FieldIn);
        REQUIRE(it->second.conditional_variations[0].condition.in_values.size() == 3);
        REQUIRE(it->second.conditional_variations[0].condition.in_values[0] == 1);
        REQUIRE(it->second.conditional_variations[0].condition.in_values[1] == 2);
        REQUIRE(it->second.conditional_variations[0].condition.in_values[2] == 3);
    }

    SECTION("Extended format - type equals") {
        std::string cases = std::string(R"([[{"type":"equals","value":5},)") + ELEMENT_RULE_16 + "]]";
        std::string spec_str = makeSpecJson(cases, R"([["020","Value"]])");
        auto result = SpecLoader::loadString(spec_str, SpecFormat::AsterixJson);

        REQUIRE(result.has_value());
        auto it = (*result)[0].items.find(100);
        REQUIRE(it != (*result)[0].items.end());
        REQUIRE(it->second.conditional_variations.size() == 1);
        REQUIRE(it->second.conditional_variations[0].condition.type == ConditionType::FieldEquals);
        REQUIRE(it->second.conditional_variations[0].condition.equals_value == 5);
    }

    SECTION("Extended format - type in") {
        std::string cases = std::string(R"([[{"type":"in","values":[10,20,30]},)") + ELEMENT_RULE_16 + "]]";
        std::string spec_str = makeSpecJson(cases, R"([["020","Value"]])");
        auto result = SpecLoader::loadString(spec_str, SpecFormat::AsterixJson);

        REQUIRE(result.has_value());
        auto it = (*result)[0].items.find(100);
        REQUIRE(it != (*result)[0].items.end());
        REQUIRE(it->second.conditional_variations.size() == 1);
        REQUIRE(it->second.conditional_variations[0].condition.type == ConditionType::FieldIn);
        REQUIRE(it->second.conditional_variations[0].condition.in_values == std::vector<int64_t>{10, 20, 30});
    }

    SECTION("Extended format - type range") {
        std::string cases = std::string(R"([[{"type":"range","min":10,"max":50},)") + ELEMENT_RULE_16 + "]]";
        std::string spec_str = makeSpecJson(cases, R"([["020","Value"]])");
        auto result = SpecLoader::loadString(spec_str, SpecFormat::AsterixJson);

        REQUIRE(result.has_value());
        auto it = (*result)[0].items.find(100);
        REQUIRE(it != (*result)[0].items.end());
        REQUIRE(it->second.conditional_variations.size() == 1);
        REQUIRE(it->second.conditional_variations[0].condition.type == ConditionType::FieldRange);
        REQUIRE(it->second.conditional_variations[0].condition.range_min == 10);
        REQUIRE(it->second.conditional_variations[0].condition.range_max == 50);
    }

    SECTION("Extended format - type bitSet") {
        std::string cases = std::string(R"([[{"type":"bitSet","mask":128},)") + ELEMENT_RULE_16 + "]]";
        std::string spec_str = makeSpecJson(cases, R"([["020","Value"]])");
        auto result = SpecLoader::loadString(spec_str, SpecFormat::AsterixJson);

        REQUIRE(result.has_value());
        auto it = (*result)[0].items.find(100);
        REQUIRE(it != (*result)[0].items.end());
        REQUIRE(it->second.conditional_variations.size() == 1);
        REQUIRE(it->second.conditional_variations[0].condition.type == ConditionType::FieldBitSet);
        REQUIRE(it->second.conditional_variations[0].condition.bit_mask == 128);
    }

    SECTION("Extended format - type and") {
        std::string cases = std::string(R"([[{"type":"and","conditions":[{"type":"equals","value":1},{"type":"equals","value":2}]},)") + ELEMENT_RULE_16 + "]]";
        std::string spec_str = makeSpecJson(cases, R"([["020","Value"]])");
        auto result = SpecLoader::loadString(spec_str, SpecFormat::AsterixJson);

        REQUIRE(result.has_value());
        auto it = (*result)[0].items.find(100);
        REQUIRE(it != (*result)[0].items.end());
        REQUIRE(it->second.conditional_variations.size() == 1);
        REQUIRE(it->second.conditional_variations[0].condition.type == ConditionType::And);
        REQUIRE(it->second.conditional_variations[0].condition.sub_conditions.size() == 2);
        REQUIRE(it->second.conditional_variations[0].condition.sub_conditions[0].type == ConditionType::FieldEquals);
        REQUIRE(it->second.conditional_variations[0].condition.sub_conditions[1].type == ConditionType::FieldEquals);
    }

    SECTION("Extended format - type or") {
        std::string cases = std::string(R"([[{"type":"or","conditions":[{"type":"equals","value":100},{"type":"range","min":200,"max":300}]},)") + ELEMENT_RULE_16 + "]]";
        std::string spec_str = makeSpecJson(cases, R"([["020","Value"]])");
        auto result = SpecLoader::loadString(spec_str, SpecFormat::AsterixJson);

        REQUIRE(result.has_value());
        auto it = (*result)[0].items.find(100);
        REQUIRE(it != (*result)[0].items.end());
        REQUIRE(it->second.conditional_variations.size() == 1);
        REQUIRE(it->second.conditional_variations[0].condition.type == ConditionType::Or);
        REQUIRE(it->second.conditional_variations[0].condition.sub_conditions.size() == 2);
        REQUIRE(it->second.conditional_variations[0].condition.sub_conditions[0].type == ConditionType::FieldEquals);
        REQUIRE(it->second.conditional_variations[0].condition.sub_conditions[1].type == ConditionType::FieldRange);
    }

    SECTION("Extended format - type not") {
        std::string cases = std::string(R"([[{"type":"not","condition":{"type":"equals","value":0}},)") + ELEMENT_RULE_16 + "]]";
        std::string spec_str = makeSpecJson(cases, R"([["020","Value"]])");
        auto result = SpecLoader::loadString(spec_str, SpecFormat::AsterixJson);

        REQUIRE(result.has_value());
        auto it = (*result)[0].items.find(100);
        REQUIRE(it != (*result)[0].items.end());
        REQUIRE(it->second.conditional_variations.size() == 1);
        REQUIRE(it->second.conditional_variations[0].condition.type == ConditionType::Not);
        REQUIRE(it->second.conditional_variations[0].condition.sub_conditions.size() == 1);
        REQUIRE(it->second.conditional_variations[0].condition.sub_conditions[0].type == ConditionType::FieldEquals);
        REQUIRE(it->second.conditional_variations[0].condition.sub_conditions[0].equals_value == 0);
    }

    SECTION("Extended format - nested complex condition") {
        // (value == 1 AND (value in [2,3] OR bitSet 0x40)) OR NOT range(10,20)
        std::string complex_cond = R"({"type":"or","conditions":[{"type":"and","conditions":[{"type":"equals","value":1},{"type":"or","conditions":[{"type":"in","values":[2,3]},{"type":"bitSet","mask":64}]}]},{"type":"not","condition":{"type":"range","min":10,"max":20}}]})";
        std::string cases = "[[" + complex_cond + "," + ELEMENT_RULE_16 + "]]";
        std::string spec_str = makeSpecJson(cases, R"([["020","Value"]])");
        auto result = SpecLoader::loadString(spec_str, SpecFormat::AsterixJson);

        REQUIRE(result.has_value());
        auto it = (*result)[0].items.find(100);
        REQUIRE(it != (*result)[0].items.end());
        REQUIRE(it->second.conditional_variations.size() == 1);

        const auto& top = it->second.conditional_variations[0].condition;
        REQUIRE(top.type == ConditionType::Or);
        REQUIRE(top.sub_conditions.size() == 2);

        // First: AND condition
        REQUIRE(top.sub_conditions[0].type == ConditionType::And);
        REQUIRE(top.sub_conditions[0].sub_conditions.size() == 2);

        // Second: NOT condition
        REQUIRE(top.sub_conditions[1].type == ConditionType::Not);
        REQUIRE(top.sub_conditions[1].sub_conditions[0].type == ConditionType::FieldRange);
    }
}
