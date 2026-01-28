// SPDX-License-Identifier: MIT
// SENTRIX - Conditional Codec Unit Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/codec/codec_builder.hpp>
#include <sentrix/codec/condition.hpp>
#include <sentrix/codec/data_item.hpp>
#include <sentrix/core/transceiver.hpp>
#include <sentrix/utils/bit_reader.hpp>
#include <sentrix/utils/bit_writer.hpp>

using namespace sentrix;
// Use fully qualified codec namespace types to avoid ambiguity with spec types
using sentrix::codec::CodecBuilder;
using sentrix::codec::CodecFieldRef;
using sentrix::codec::ConditionalFieldSet;
using sentrix::codec::ConditionalItemBuilder;
using sentrix::codec::DataItemDef;
using sentrix::codec::FieldDef;
using sentrix::codec::fieldId;
using sentrix::codec::ICategoryCodec;
using sentrix::codec::ItemCondition;
using sentrix::codec::ConditionType;
using sentrix::codec::ItemParser;
using sentrix::codec::Message;
using sentrix::codec::ParseContext;
using sentrix::codec::ParsedDataItem;

// ============================================================================
// Test field definitions
// ============================================================================

// Message type field (1 byte)
inline constexpr std::array<FieldDef, 1> MsgTypeFields {{
    { "MsgType", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "Message Type" }
}};

// Status fields - 2 bytes
inline constexpr std::array<FieldDef, 1> StatusFields {{
    { "STATUS", 0, 16, FieldType::Unsigned, 1.0, 0.0, "", "Status Value" }
}};

// Extended status fields - 4 bytes
inline constexpr std::array<FieldDef, 2> ExtStatusFields {{
    { "STATUS", 0, 16, FieldType::Unsigned, 1.0, 0.0, "", "Status Value" },
    { "EXT_DATA", 16, 16, FieldType::Unsigned, 1.0, 0.0, "", "Extended Data" }
}};

// Compact fields - 1 byte
inline constexpr std::array<FieldDef, 1> CompactFields {{
    { "COMPACT", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "Compact Value" }
}};

// ============================================================================
// ItemCondition evaluation tests
// ============================================================================

TEST_CASE("ItemCondition evaluation", "[codec][condition]") {
    // Set up a parse context with a pre-parsed item
    ParseContext ctx(cat(253));

    // Create a parsed item with MsgType = 5
    ParsedDataItem msgTypeItem;
    msgTypeItem.number = di(20);
    msgTypeItem.name = "Message Type";
    msgTypeItem.fields[fieldId("MsgType")] = FieldValue(static_cast<uint64_t>(5));
    ctx.addParsedItem(di(20), msgTypeItem);

    SECTION("None always returns true") {
        auto cond = ItemCondition::none();
        REQUIRE(cond.evaluate(ctx) == true);
    }

    SECTION("FieldEquals matches exact value") {
        auto ref = CodecFieldRef::field(di(20), "MsgType");

        auto condMatch = ItemCondition::fieldEquals(ref, 5);
        REQUIRE(condMatch.evaluate(ctx) == true);

        auto condNoMatch = ItemCondition::fieldEquals(ref, 3);
        REQUIRE(condNoMatch.evaluate(ctx) == false);
    }

    SECTION("FieldEquals returns false for missing field") {
        auto ref = CodecFieldRef::field(di(20), "NonExistent");
        auto cond = ItemCondition::fieldEquals(ref, 5);
        REQUIRE(cond.evaluate(ctx) == false);
    }

    SECTION("FieldEquals returns false for missing item") {
        auto ref = CodecFieldRef::field(di(999), "MsgType");
        auto cond = ItemCondition::fieldEquals(ref, 5);
        REQUIRE(cond.evaluate(ctx) == false);
    }

    SECTION("FieldIn matches any value in set") {
        auto ref = CodecFieldRef::field(di(20), "MsgType");

        auto condMatch = ItemCondition::fieldIn(ref, {1, 3, 5, 7});
        REQUIRE(condMatch.evaluate(ctx) == true);

        auto condNoMatch = ItemCondition::fieldIn(ref, {1, 2, 3, 4});
        REQUIRE(condNoMatch.evaluate(ctx) == false);

        auto condEmpty = ItemCondition::fieldIn(ref, {});
        REQUIRE(condEmpty.evaluate(ctx) == false);
    }

    SECTION("FieldRange matches within bounds") {
        auto ref = CodecFieldRef::field(di(20), "MsgType");

        // Value is 5
        auto condInRange = ItemCondition::fieldRange(ref, 3, 7);
        REQUIRE(condInRange.evaluate(ctx) == true);

        auto condAtMin = ItemCondition::fieldRange(ref, 5, 10);
        REQUIRE(condAtMin.evaluate(ctx) == true);

        auto condAtMax = ItemCondition::fieldRange(ref, 1, 5);
        REQUIRE(condAtMax.evaluate(ctx) == true);

        auto condBelowRange = ItemCondition::fieldRange(ref, 6, 10);
        REQUIRE(condBelowRange.evaluate(ctx) == false);

        auto condAboveRange = ItemCondition::fieldRange(ref, 1, 4);
        REQUIRE(condAboveRange.evaluate(ctx) == false);
    }

    SECTION("FieldBitSet matches when bits set") {
        // Add an item with a bitmask value
        ParsedDataItem flagsItem;
        flagsItem.number = di(30);
        flagsItem.name = "Flags";
        flagsItem.fields[fieldId("Flags")] = FieldValue(static_cast<uint64_t>(0b10110100));
        ctx.addParsedItem(di(30), flagsItem);

        auto ref = CodecFieldRef::field(di(30), "Flags");

        auto condBit2 = ItemCondition::fieldBitSet(ref, 0b00000100);  // bit 2 is set
        REQUIRE(condBit2.evaluate(ctx) == true);

        auto condBit0 = ItemCondition::fieldBitSet(ref, 0b00000001);  // bit 0 is not set
        REQUIRE(condBit0.evaluate(ctx) == false);

        auto condMultiple = ItemCondition::fieldBitSet(ref, 0b10100000);  // bits 5 and 7
        REQUIRE(condMultiple.evaluate(ctx) == true);
    }

    SECTION("And requires all true") {
        auto ref = CodecFieldRef::field(di(20), "MsgType");

        auto cond1 = ItemCondition::fieldRange(ref, 1, 10);
        auto cond2 = ItemCondition::fieldEquals(ref, 5);

        auto condAnd = ItemCondition::andCondition({cond1, cond2});
        REQUIRE(condAnd.evaluate(ctx) == true);

        auto cond3 = ItemCondition::fieldEquals(ref, 3);
        auto condAndFail = ItemCondition::andCondition({cond1, cond3});
        REQUIRE(condAndFail.evaluate(ctx) == false);

        auto condEmpty = ItemCondition::andCondition({});
        REQUIRE(condEmpty.evaluate(ctx) == true);  // Empty And is vacuously true
    }

    SECTION("Or requires any true") {
        auto ref = CodecFieldRef::field(di(20), "MsgType");

        auto cond1 = ItemCondition::fieldEquals(ref, 3);
        auto cond2 = ItemCondition::fieldEquals(ref, 5);

        auto condOr = ItemCondition::orCondition({cond1, cond2});
        REQUIRE(condOr.evaluate(ctx) == true);

        auto cond3 = ItemCondition::fieldEquals(ref, 7);
        auto condOrFail = ItemCondition::orCondition({cond1, cond3});
        REQUIRE(condOrFail.evaluate(ctx) == false);

        auto condEmpty = ItemCondition::orCondition({});
        REQUIRE(condEmpty.evaluate(ctx) == false);  // Empty Or is false
    }

    SECTION("Not inverts result") {
        auto ref = CodecFieldRef::field(di(20), "MsgType");

        auto condTrue = ItemCondition::fieldEquals(ref, 5);
        auto condNotTrue = ItemCondition::notCondition(condTrue);
        REQUIRE(condNotTrue.evaluate(ctx) == false);

        auto condFalse = ItemCondition::fieldEquals(ref, 3);
        auto condNotFalse = ItemCondition::notCondition(condFalse);
        REQUIRE(condNotFalse.evaluate(ctx) == true);
    }
}

// ============================================================================
// CodecFieldRef tests
// ============================================================================

TEST_CASE("CodecFieldRef", "[codec][condition]") {
    SECTION("field creates simple reference") {
        auto ref = CodecFieldRef::field(di(20), "MsgType");
        REQUIRE(ref.item == di(20));
        REQUIRE(ref.path.size() == 1);
        REQUIRE(ref.path[0] == "MsgType");
        REQUIRE(ref.isValid() == true);
    }

    SECTION("nested creates multi-part reference") {
        auto ref = CodecFieldRef::nested(di(100), {"IAS", "IM"});
        REQUIRE(ref.item == di(100));
        REQUIRE(ref.path.size() == 2);
        REQUIRE(ref.path[0] == "IAS");
        REQUIRE(ref.path[1] == "IM");
        REQUIRE(ref.isValid() == true);
    }

    SECTION("default constructed is invalid") {
        CodecFieldRef ref;
        REQUIRE(ref.isValid() == false);
    }
}

// ============================================================================
// ConditionalItemBuilder API tests
// ============================================================================

TEST_CASE("ConditionalItemBuilder API", "[codec][builder]") {
    SECTION("builds conditional Fixed item") {
        auto result = CodecBuilder::create(cat(253), {1, 0})
            .withName("Test Conditional Category")
            .addFixedItem(di(20), frn(1), "Message Type", 1, MsgTypeFields)
            .addConditionalFixedItem(di(100), frn(5), "Conditional Data")
                .defaultVariation(2, StatusFields)
                .whenFieldEquals(di(20), "MsgType", 1, 4, ExtStatusFields)
                .endConditional()
            .build();

        REQUIRE(result.has_value());
        auto& codec = *result;

        auto defs = codec->dataItemDefs();
        REQUIRE(defs.size() == 2);

        // Find the conditional item
        const DataItemDef* condDef = nullptr;
        for (const auto& def : defs) {
            if (def.number == di(100)) {
                condDef = &def;
                break;
            }
        }

        REQUIRE(condDef != nullptr);
        REQUIRE(condDef->type == DataItemType::Fixed);
        REQUIRE(condDef->fixed_size == 2);  // Default size
        REQUIRE(condDef->fields.size() == 1);  // Default fields
        REQUIRE(condDef->conditional_fields.size() == 1);  // One conditional variation
    }

    SECTION("multiple conditions checked in order") {
        auto result = CodecBuilder::create(cat(253), {1, 0})
            .withName("Test Multiple Conditions")
            .addFixedItem(di(20), frn(1), "Message Type", 1, MsgTypeFields)
            .addConditionalFixedItem(di(100), frn(5), "Conditional Data")
                .defaultVariation(2, StatusFields)
                .whenFieldEquals(di(20), "MsgType", 1, 4, ExtStatusFields)
                .whenFieldEquals(di(20), "MsgType", 2, 1, CompactFields)
                .whenFieldIn(di(20), "MsgType", {3, 4, 5}, 2, StatusFields)
                .endConditional()
            .build();

        REQUIRE(result.has_value());

        auto* condDef = (*result)->getItemDefByNumber(di(100));
        REQUIRE(condDef != nullptr);
        REQUIRE(condDef->conditional_fields.size() == 3);
    }

    SECTION("whenFieldRange convenience method") {
        auto result = CodecBuilder::create(cat(253), {1, 0})
            .withName("Test Range Condition")
            .addFixedItem(di(20), frn(1), "Message Type", 1, MsgTypeFields)
            .addConditionalFixedItem(di(100), frn(5), "Conditional Data")
                .defaultVariation(2, StatusFields)
                .whenFieldRange(di(20), "MsgType", 10, 20, 4, ExtStatusFields)
                .endConditional()
            .build();

        REQUIRE(result.has_value());

        auto* condDef = (*result)->getItemDefByNumber(di(100));
        REQUIRE(condDef != nullptr);
        REQUIRE(condDef->conditional_fields.size() == 1);
    }

    SECTION("extended conditional item") {
        static constexpr std::array<FieldDef, 3> ExtendedFields {{
            { "A", 0, 3, FieldType::Unsigned },
            { "B", 3, 3, FieldType::Unsigned },
            { "C", 6, 1, FieldType::Boolean }
        }};

        auto result = CodecBuilder::create(cat(253), {1, 0})
            .withName("Test Extended Conditional")
            .addFixedItem(di(20), frn(1), "Message Type", 1, MsgTypeFields)
            .addConditionalExtendedItem(di(100), frn(5), "Conditional Extended")
                .defaultVariation(0, ExtendedFields)  // Size 0 for extended items
                .endConditional()
            .build();

        REQUIRE(result.has_value());

        auto* condDef = (*result)->getItemDefByNumber(di(100));
        REQUIRE(condDef != nullptr);
        REQUIRE(condDef->type == DataItemType::Extended);
    }
}

// ============================================================================
// Conditional parsing tests
// ============================================================================

TEST_CASE("Conditional parsing", "[codec][parse]") {
    SECTION("selects fields based on prior item - matching condition") {
        auto codec_result = CodecBuilder::create(cat(253), {1, 0})
            .withName("Test Conditional Parsing")
            .addFixedItem(di(20), frn(1), "Message Type", 1, MsgTypeFields)
            .addConditionalFixedItem(di(100), frn(5), "Conditional Data")
                .defaultVariation(2, StatusFields)
                .whenFieldEquals(di(20), "MsgType", 1, 4, ExtStatusFields)
                .endConditional()
            .build();

        REQUIRE(codec_result.has_value());
        auto& codec = *codec_result;

        // Create test data: MsgType=1, then 4 bytes of data
        // FSPEC: items 1 and 5 present = 0b10001000 + FX=0 = 0x88
        std::vector<uint8_t> data = {
            0x88,           // FSPEC: FRN 1 and 5 present
            0x01,           // MsgType = 1 (triggers extended variation)
            0x12, 0x34,     // STATUS = 0x1234
            0x56, 0x78      // EXT_DATA = 0x5678
        };

        auto result = codec->decode(data);
        REQUIRE(result.has_value());

        auto& msg = *result;
        REQUIRE(msg.hasItem(di(20)));
        REQUIRE(msg.hasItem(di(100)));

        // Check that MsgType was parsed correctly
        auto msgType = msg.getField<uint64_t>(di(20), "MsgType");
        REQUIRE(msgType.has_value());
        REQUIRE(*msgType == 1);

        // Check that the extended fields were parsed
        auto status = msg.getField<uint64_t>(di(100), "STATUS");
        REQUIRE(status.has_value());
        REQUIRE(*status == 0x1234);

        auto extData = msg.getField<uint64_t>(di(100), "EXT_DATA");
        REQUIRE(extData.has_value());
        REQUIRE(*extData == 0x5678);
    }

    SECTION("uses default when condition not met") {
        auto codec_result = CodecBuilder::create(cat(253), {1, 0})
            .withName("Test Default Fields")
            .addFixedItem(di(20), frn(1), "Message Type", 1, MsgTypeFields)
            .addConditionalFixedItem(di(100), frn(5), "Conditional Data")
                .defaultVariation(2, StatusFields)
                .whenFieldEquals(di(20), "MsgType", 1, 4, ExtStatusFields)
                .endConditional()
            .build();

        REQUIRE(codec_result.has_value());
        auto& codec = *codec_result;

        // Create test data: MsgType=5 (doesn't match condition), then 2 bytes
        std::vector<uint8_t> data = {
            0x88,           // FSPEC: FRN 1 and 5 present
            0x05,           // MsgType = 5 (uses default variation)
            0xAB, 0xCD      // STATUS = 0xABCD (only 2 bytes, default)
        };

        auto result = codec->decode(data);
        REQUIRE(result.has_value());

        auto& msg = *result;

        auto msgType = msg.getField<uint64_t>(di(20), "MsgType");
        REQUIRE(msgType.has_value());
        REQUIRE(*msgType == 5);

        auto status = msg.getField<uint64_t>(di(100), "STATUS");
        REQUIRE(status.has_value());
        REQUIRE(*status == 0xABCD);

        // EXT_DATA should not be present
        auto extData = msg.getField<uint64_t>(di(100), "EXT_DATA");
        REQUIRE_FALSE(extData.has_value());
    }

    SECTION("first matching condition wins") {
        auto codec_result = CodecBuilder::create(cat(253), {1, 0})
            .withName("Test First Match")
            .addFixedItem(di(20), frn(1), "Message Type", 1, MsgTypeFields)
            .addConditionalFixedItem(di(100), frn(5), "Conditional Data")
                .defaultVariation(2, StatusFields)
                .whenFieldEquals(di(20), "MsgType", 1, 4, ExtStatusFields)  // First
                .whenFieldIn(di(20), "MsgType", {1, 2, 3}, 1, CompactFields)  // Second (also matches 1)
                .endConditional()
            .build();

        REQUIRE(codec_result.has_value());
        auto& codec = *codec_result;

        // MsgType=1 matches both conditions, but first one should win
        std::vector<uint8_t> data = {
            0x88,           // FSPEC
            0x01,           // MsgType = 1
            0x12, 0x34,     // STATUS
            0x56, 0x78      // EXT_DATA (4 bytes total, from first condition)
        };

        auto result = codec->decode(data);
        REQUIRE(result.has_value());

        auto& msg = *result;

        // Should have parsed with ExtStatusFields (4 bytes)
        auto extData = msg.getField<uint64_t>(di(100), "EXT_DATA");
        REQUIRE(extData.has_value());
    }
}

// ============================================================================
// Conditional encoding tests
// ============================================================================

TEST_CASE("Conditional encoding", "[codec][encode]") {
    SECTION("round-trip with conditional item") {
        auto codec_result = CodecBuilder::create(cat(253), {1, 0})
            .withName("Test Round Trip")
            .addFixedItem(di(20), frn(1), "Message Type", 1, MsgTypeFields)
            .addConditionalFixedItem(di(100), frn(5), "Conditional Data")
                .defaultVariation(2, StatusFields)
                .whenFieldEquals(di(20), "MsgType", 1, 4, ExtStatusFields)
                .endConditional()
            .build();

        REQUIRE(codec_result.has_value());
        auto& codec = *codec_result;

        // Create original message with extended variation
        std::vector<uint8_t> original = {
            0x88,           // FSPEC
            0x01,           // MsgType = 1
            0x12, 0x34,     // STATUS
            0x56, 0x78      // EXT_DATA
        };

        // Decode
        auto decodeResult = codec->decode(original);
        REQUIRE(decodeResult.has_value());

        // Encode back
        auto encodeResult = codec->encode(*decodeResult);
        REQUIRE(encodeResult.has_value());

        // Verify round-trip
        REQUIRE(*encodeResult == original);
    }

    SECTION("round-trip with default variation") {
        auto codec_result = CodecBuilder::create(cat(253), {1, 0})
            .withName("Test Round Trip Default")
            .addFixedItem(di(20), frn(1), "Message Type", 1, MsgTypeFields)
            .addConditionalFixedItem(di(100), frn(5), "Conditional Data")
                .defaultVariation(2, StatusFields)
                .whenFieldEquals(di(20), "MsgType", 1, 4, ExtStatusFields)
                .endConditional()
            .build();

        REQUIRE(codec_result.has_value());
        auto& codec = *codec_result;

        // Create original message with default variation
        std::vector<uint8_t> original = {
            0x88,           // FSPEC
            0x05,           // MsgType = 5 (uses default)
            0xAB, 0xCD      // STATUS (2 bytes)
        };

        // Decode
        auto decodeResult = codec->decode(original);
        REQUIRE(decodeResult.has_value());

        // Encode back
        auto encodeResult = codec->encode(*decodeResult);
        REQUIRE(encodeResult.has_value());

        // Verify round-trip
        REQUIRE(*encodeResult == original);
    }
}

// ============================================================================
// Backward compatibility tests
// ============================================================================

TEST_CASE("Backward compatibility", "[codec][condition]") {
    SECTION("existing codecs without conditions still work") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Legacy Codec")
            .addFixedItem(di(10), frn(1), "Data Source ID", 2, StatusFields)
            .build();

        REQUIRE(result.has_value());

        auto defs = (*result)->dataItemDefs();
        REQUIRE(defs.size() == 1);

        // conditional_fields should be empty
        REQUIRE(defs[0].conditional_fields.empty());
    }

    SECTION("DataItemDef with no conditional fields parses normally") {
        auto codec_result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Simple Codec")
            .addFixedItem(di(10), frn(1), "Status", 2, StatusFields)
            .build();

        REQUIRE(codec_result.has_value());
        auto& codec = *codec_result;

        std::vector<uint8_t> data = {
            0x80,           // FSPEC: FRN 1 present
            0x12, 0x34      // STATUS = 0x1234
        };

        auto result = codec->decode(data);
        REQUIRE(result.has_value());

        auto status = result->getField<uint64_t>(di(10), "STATUS");
        REQUIRE(status.has_value());
        REQUIRE(*status == 0x1234);
    }
}

// ============================================================================
// MessageBuilder integration tests with conditional items
// ============================================================================

TEST_CASE("MessageBuilder with conditional codec", "[codec][condition][integration]") {
    // Build a codec with conditional items
    auto codec_result = CodecBuilder::create(cat(253), {1, 0})
        .withName("Test MessageBuilder Integration")
        .addFixedItem(di(10), frn(1), "Data Source ID", 2, StatusFields)
        .addFixedItem(di(20), frn(2), "Message Type", 1, MsgTypeFields)
        .addConditionalFixedItem(di(100), frn(5), "Conditional Data")
            .defaultVariation(2, StatusFields)
            .whenFieldEquals(di(20), "MsgType", 1, 4, ExtStatusFields)
            .endConditional()
        .build();

    REQUIRE(codec_result.has_value());
    auto& codec = *codec_result;

    SECTION("MessageBuilder encode with conditional variation - extended") {
        // Build a message using MessageBuilder that triggers extended variation
        MessageBuilder builder(cat(253));
        builder.setField(di(10), "STATUS", static_cast<uint64_t>(0xABCD));
        builder.setField(di(20), "MsgType", static_cast<uint64_t>(1));  // Triggers extended variation
        builder.setField(di(100), "STATUS", static_cast<uint64_t>(0x1234));
        builder.setField(di(100), "EXT_DATA", static_cast<uint64_t>(0x5678));

        auto build_result = builder.build();
        REQUIRE(build_result.has_value());

        // Encode with our conditional codec
        auto encode_result = codec->encode(*build_result);
        REQUIRE(encode_result.has_value());

        // Verify encoded size: FSPEC(1) + I010(2) + I020(1) + I100(4) = 8 bytes
        REQUIRE(encode_result->size() == 8);

        // Decode back
        auto decode_result = codec->decode(*encode_result);
        REQUIRE(decode_result.has_value());

        // Verify all fields
        auto status1 = decode_result->getField<uint64_t>(di(10), "STATUS");
        REQUIRE(status1.has_value());
        REQUIRE(*status1 == 0xABCD);

        auto msgtype = decode_result->getField<uint64_t>(di(20), "MsgType");
        REQUIRE(msgtype.has_value());
        REQUIRE(*msgtype == 1);

        auto status2 = decode_result->getField<uint64_t>(di(100), "STATUS");
        REQUIRE(status2.has_value());
        REQUIRE(*status2 == 0x1234);

        auto extdata = decode_result->getField<uint64_t>(di(100), "EXT_DATA");
        REQUIRE(extdata.has_value());
        REQUIRE(*extdata == 0x5678);
    }

    SECTION("MessageBuilder encode with conditional variation - default") {
        // Build a message using MessageBuilder that uses default variation
        MessageBuilder builder(cat(253));
        builder.setField(di(10), "STATUS", static_cast<uint64_t>(0xDEAD));
        builder.setField(di(20), "MsgType", static_cast<uint64_t>(5));  // Uses default variation
        builder.setField(di(100), "STATUS", static_cast<uint64_t>(0xBEEF));

        auto build_result = builder.build();
        REQUIRE(build_result.has_value());

        // Encode with our conditional codec
        auto encode_result = codec->encode(*build_result);
        REQUIRE(encode_result.has_value());

        // Verify encoded size: FSPEC(1) + I010(2) + I020(1) + I100(2) = 6 bytes
        REQUIRE(encode_result->size() == 6);

        // Decode back
        auto decode_result = codec->decode(*encode_result);
        REQUIRE(decode_result.has_value());

        // Verify fields
        auto status1 = decode_result->getField<uint64_t>(di(10), "STATUS");
        REQUIRE(status1.has_value());
        REQUIRE(*status1 == 0xDEAD);

        auto status2 = decode_result->getField<uint64_t>(di(100), "STATUS");
        REQUIRE(status2.has_value());
        REQUIRE(*status2 == 0xBEEF);

        // EXT_DATA should not exist in default variation
        auto extdata = decode_result->getField<uint64_t>(di(100), "EXT_DATA");
        REQUIRE_FALSE(extdata.has_value());
    }

    SECTION("full roundtrip - encode, decode, re-encode matches") {
        // Build a message
        MessageBuilder builder(cat(253));
        builder.setField(di(10), "STATUS", static_cast<uint64_t>(0x1111));
        builder.setField(di(20), "MsgType", static_cast<uint64_t>(1));
        builder.setField(di(100), "STATUS", static_cast<uint64_t>(0x2222));
        builder.setField(di(100), "EXT_DATA", static_cast<uint64_t>(0x3333));

        auto build_result = builder.build();
        REQUIRE(build_result.has_value());

        // Encode
        auto encode1 = codec->encode(*build_result);
        REQUIRE(encode1.has_value());

        // Decode
        auto decode1 = codec->decode(*encode1);
        REQUIRE(decode1.has_value());

        // Re-encode
        auto encode2 = codec->encode(*decode1);
        REQUIRE(encode2.has_value());

        // Bytes should match
        REQUIRE(*encode1 == *encode2);
    }
}
