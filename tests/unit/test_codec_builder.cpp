// SPDX-License-Identifier: MIT
// SENTRIX - CodecBuilder Unit Tests

#include <catch2/catch_test_macros.hpp>
#include <sentrix/codec/codec_builder.hpp>

using namespace sentrix;
using namespace sentrix::codec;

// ============================================================================
// Test field definitions
// ============================================================================

inline constexpr std::array<FieldDef, 2> TestI010Fields {{
    { "SAC", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "System Area Code" },
    { "SIC", 8, 8, FieldType::Unsigned, 1.0, 0.0, "", "System ID Code" }
}};

inline constexpr std::array<FieldDef, 1> TestI020Fields {{
    { "TYP", 0, 8, FieldType::Unsigned, 1.0, 0.0, "", "Target Type" }
}};

inline constexpr std::array<FieldDef, 3> TestI140Fields {{
    { "ToD", 0, 24, FieldType::Unsigned, 1.0/128.0, 0.0, "s", "Time of Day" }
}};

// ============================================================================
// Create mode tests
// ============================================================================

TEST_CASE("CodecBuilder create mode", "[codec_builder]") {
    SECTION("basic creation") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test Category 199")
            .withDescription("A test category")
            .build();

        REQUIRE(result.has_value());
        auto& codec = *result;
        REQUIRE(codec->category() == cat(199));
        REQUIRE(codec->edition().major == 1);
        REQUIRE(codec->edition().minor == 0);
        REQUIRE(codec->name() == "Test Category 199");
        REQUIRE(codec->description() == "A test category");
    }

    SECTION("create with fixed items") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test Category")
            .addFixedItem(di(10), frn(1), "Data Source ID", 2, TestI010Fields)
            .addFixedItem(di(20), frn(2), "Target Descriptor", 1, TestI020Fields)
            .build();

        REQUIRE(result.has_value());
        auto& codec = *result;

        auto defs = codec->dataItemDefs();
        REQUIRE(defs.size() == 2);

        // Should be sorted by FRN
        REQUIRE(defs[0].number == di(10));
        REQUIRE(defs[0].frn == frn(1));
        REQUIRE(defs[0].fixed_size == 2);

        REQUIRE(defs[1].number == di(20));
        REQUIRE(defs[1].frn == frn(2));
        REQUIRE(defs[1].fixed_size == 1);
    }

    SECTION("create with default name when not specified") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .build();

        REQUIRE(result.has_value());
        REQUIRE((*result)->name() == "Category 199");
    }

    SECTION("Category 0 is valid") {
        // Category 0 is reserved in standard ASTERIX but may be used
        // in proprietary systems. The builder accepts it.
        auto result = CodecBuilder::create(cat(0), {1, 0})
            .withName("Category Zero")
            .build();

        REQUIRE(result.has_value());
        REQUIRE((*result)->category() == cat(0));
    }
}

// ============================================================================
// Item type tests
// ============================================================================

TEST_CASE("CodecBuilder item types", "[codec_builder]") {
    SECTION("fixed item") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test")
            .addFixedItem(di(10), frn(1), "Fixed", 2, TestI010Fields)
            .build();

        REQUIRE(result.has_value());
        auto defs = (*result)->dataItemDefs();
        REQUIRE(defs.size() == 1);
        REQUIRE(defs[0].type == DataItemType::Fixed);
        REQUIRE(defs[0].fixed_size == 2);
    }

    SECTION("extended item") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test")
            .addExtendedItem(di(20), frn(2), "Extended", TestI020Fields)
            .build();

        REQUIRE(result.has_value());
        auto defs = (*result)->dataItemDefs();
        REQUIRE(defs.size() == 1);
        REQUIRE(defs[0].type == DataItemType::Extended);
    }

    SECTION("variable item") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test")
            .addVariableItem(di(30), frn(3), "Variable", TestI020Fields)
            .build();

        REQUIRE(result.has_value());
        auto defs = (*result)->dataItemDefs();
        REQUIRE(defs.size() == 1);
        REQUIRE(defs[0].type == DataItemType::Variable);
    }

    SECTION("repetitive item") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test")
            .addRepetitiveItem(di(40), frn(4), "Repetitive", 4, TestI020Fields)
            .build();

        REQUIRE(result.has_value());
        auto defs = (*result)->dataItemDefs();
        REQUIRE(defs.size() == 1);
        REQUIRE(defs[0].type == DataItemType::Repetitive);
        REQUIRE(defs[0].repetitive_item_size == 4);
    }

    SECTION("explicit item") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test")
            .addExplicitItem(di(50), frn(5), "Explicit", TestI020Fields)
            .build();

        REQUIRE(result.has_value());
        auto defs = (*result)->dataItemDefs();
        REQUIRE(defs.size() == 1);
        REQUIRE(defs[0].type == DataItemType::Explicit);
    }

    SECTION("custom item with parser") {
        ItemParser customParser = [](utils::BitReader& reader,
                                     const DataItemDef& def,
                                     ParseContext& ctx) -> Result<ParsedDataItem> {
            ParsedDataItem item;
            item.number = def.number;
            item.name = def.name;
            return item;
        };

        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test")
            .addCustomItem(di(100), frn(10), "Custom", customParser)
            .build();

        REQUIRE(result.has_value());
        auto defs = (*result)->dataItemDefs();
        REQUIRE(defs.size() == 1);
        REQUIRE(defs[0].custom_parser != nullptr);
    }
}

// ============================================================================
// Extend mode tests
// ============================================================================

TEST_CASE("CodecBuilder extend mode", "[codec_builder]") {
    // First create a base codec
    auto base_result = CodecBuilder::create(cat(48), {1, 0})
        .withName("Base CAT048")
        .withDescription("Original")
        .addFixedItem(di(10), frn(1), "Data Source ID", 2, TestI010Fields)
        .addFixedItem(di(140), frn(2), "Time of Day", 3, TestI140Fields)
        .build();

    REQUIRE(base_result.has_value());
    auto& base = *base_result;

    SECTION("extend copies all items") {
        auto result = CodecBuilder::extend(*base)
            .build();

        REQUIRE(result.has_value());
        REQUIRE((*result)->category() == cat(48));
        REQUIRE((*result)->edition().major == 1);
        REQUIRE((*result)->name() == "Base CAT048");

        auto defs = (*result)->dataItemDefs();
        REQUIRE(defs.size() == 2);
    }

    SECTION("extend with name override") {
        auto result = CodecBuilder::extend(*base)
            .withName("Extended CAT048")
            .withDescription("Extended version")
            .build();

        REQUIRE(result.has_value());
        REQUIRE((*result)->name() == "Extended CAT048");
        REQUIRE((*result)->description() == "Extended version");
    }

    SECTION("extend and add new item") {
        auto result = CodecBuilder::extend(*base)
            .addFixedItem(di(500), frn(29), "Custom Extension", 4, TestI020Fields)
            .build();

        REQUIRE(result.has_value());
        auto defs = (*result)->dataItemDefs();
        REQUIRE(defs.size() == 3);

        // Find the new item
        bool found = false;
        for (const auto& def : defs) {
            if (def.number == di(500)) {
                found = true;
                REQUIRE(def.frn == frn(29));
            }
        }
        REQUIRE(found);
    }

    SECTION("extend and remove item") {
        auto result = CodecBuilder::extend(*base)
            .removeItem(di(140))
            .build();

        REQUIRE(result.has_value());
        auto defs = (*result)->dataItemDefs();
        REQUIRE(defs.size() == 1);
        REQUIRE(defs[0].number == di(10));
    }

    SECTION("extend and modify item") {
        auto result = CodecBuilder::extend(*base)
            .modifyItem(di(10), [](DataItemDef& def) {
                def.mandatory = true;
            })
            .build();

        REQUIRE(result.has_value());
        auto defs = (*result)->dataItemDefs();
        bool found = false;
        for (const auto& def : defs) {
            if (def.number == di(10)) {
                found = true;
                REQUIRE(def.mandatory);
            }
        }
        REQUIRE(found);
    }

    SECTION("extend and replace item") {
        DataItemDef newDef{};
        newDef.number = di(10);
        newDef.frn = frn(1);
        newDef.name = "Replaced Item";
        newDef.type = DataItemType::Fixed;
        newDef.fixed_size = 4;

        auto result = CodecBuilder::extend(*base)
            .replaceItem(di(10), newDef)
            .build();

        REQUIRE(result.has_value());
        auto defs = (*result)->dataItemDefs();
        bool found = false;
        for (const auto& def : defs) {
            if (def.number == di(10)) {
                found = true;
                REQUIRE(def.name == "Replaced Item");
                REQUIRE(def.fixed_size == 4);
            }
        }
        REQUIRE(found);
    }

    SECTION("setMandatory helper") {
        auto result = CodecBuilder::extend(*base)
            .setMandatory(di(10), true)
            .setMandatory(di(140), false)
            .build();

        REQUIRE(result.has_value());
        auto defs = (*result)->dataItemDefs();
        for (const auto& def : defs) {
            if (def.number == di(10)) {
                REQUIRE(def.mandatory);
            } else if (def.number == di(140)) {
                REQUIRE_FALSE(def.mandatory);
            }
        }
    }
}

// ============================================================================
// Custom hooks tests
// ============================================================================

TEST_CASE("CodecBuilder custom hooks", "[codec_builder]") {
    SECTION("post-decode hook") {
        bool hookCalled = false;

        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test")
            .addFixedItem(di(10), frn(1), "Data Source ID", 2, TestI010Fields)
            .onPostDecode([&hookCalled](Message& msg, ParseContext& ctx) -> Result<void> {
                hookCalled = true;
                return {};
            })
            .build();

        REQUIRE(result.has_value());
        // Note: Actually calling decode would require valid data,
        // so we just verify the codec was created successfully
    }

    SECTION("pre-encode hook") {
        bool hookCalled = false;

        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test")
            .addFixedItem(di(10), frn(1), "Data Source ID", 2, TestI010Fields)
            .onPreEncode([&hookCalled](const Message& msg, Fspec& fspec) -> Result<void> {
                hookCalled = true;
                return {};
            })
            .build();

        REQUIRE(result.has_value());
    }

    SECTION("both hooks") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test")
            .onPostDecode([](Message& msg, ParseContext& ctx) -> Result<void> {
                return {};
            })
            .onPreEncode([](const Message& msg, Fspec& fspec) -> Result<void> {
                return {};
            })
            .build();

        REQUIRE(result.has_value());
    }
}

// ============================================================================
// FRN ordering tests
// ============================================================================

TEST_CASE("CodecBuilder FRN ordering", "[codec_builder]") {
    SECTION("items are sorted by FRN") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test")
            .addFixedItem(di(30), frn(5), "Item 5", 1, TestI020Fields)
            .addFixedItem(di(10), frn(1), "Item 1", 2, TestI010Fields)
            .addFixedItem(di(20), frn(3), "Item 3", 3, TestI140Fields)
            .build();

        REQUIRE(result.has_value());
        auto defs = (*result)->dataItemDefs();
        REQUIRE(defs.size() == 3);
        REQUIRE(defs[0].frn == frn(1));
        REQUIRE(defs[1].frn == frn(3));
        REQUIRE(defs[2].frn == frn(5));
    }
}

// ============================================================================
// FRN validation tests
// ============================================================================

TEST_CASE("CodecBuilder FRN validation", "[codec_builder]") {
    SECTION("duplicate FRN is rejected") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test")
            .addFixedItem(di(10), frn(1), "Item 1", 2, TestI010Fields)
            .addFixedItem(di(20), frn(1), "Item 2 - same FRN", 1, TestI020Fields)
            .build();

        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error().code() == ErrorCode::InvalidArgument);
    }

    SECTION("duplicate FRN rejected even with different item numbers") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test")
            .addFixedItem(di(10), frn(5), "First", 2, TestI010Fields)
            .addFixedItem(di(20), frn(3), "Second", 1, TestI020Fields)
            .addFixedItem(di(30), frn(5), "Third - duplicate FRN 5", 3, TestI140Fields)
            .build();

        REQUIRE_FALSE(result.has_value());
    }

    SECTION("FRN 0 items are allowed (multiple)") {
        // FRN 0 means "not in FSPEC" - multiple items can have FRN 0
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test")
            .addFixedItem(di(10), frn(1), "In FSPEC", 2, TestI010Fields)
            .addFixedItem(di(250), frn(0), "Not in FSPEC 1", 1, TestI020Fields)
            .addFixedItem(di(251), frn(0), "Not in FSPEC 2", 1, TestI020Fields)
            .build();

        REQUIRE(result.has_value());
        REQUIRE((*result)->dataItemDefs().size() == 3);
    }

    SECTION("build() returns error on duplicate FRN") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Test")
            .addFixedItem(di(10), frn(1), "Item 1", 2, TestI010Fields)
            .addFixedItem(di(20), frn(1), "Duplicate FRN", 1, TestI020Fields)
            .build();

        REQUIRE_FALSE(result.has_value());
    }
}

// ============================================================================
// ICategoryCodec interface tests
// ============================================================================

TEST_CASE("BuiltCodec implements ICategoryCodec", "[codec_builder]") {
    auto result = CodecBuilder::create(cat(199), {1, 0})
        .withName("Test Category")
        .withDescription("Test description")
        .addFixedItem(di(10), frn(1), "Data Source ID", 2, TestI010Fields)
        .addFixedItem(di(20), frn(2), "Target Descriptor", 1, TestI020Fields)
        .build();

    REQUIRE(result.has_value());
    auto& codec = *result;

    SECTION("metadata accessors") {
        REQUIRE(codec->category() == cat(199));
        REQUIRE(codec->edition().major == 1);
        REQUIRE(codec->edition().minor == 0);
        REQUIRE(codec->name() == "Test Category");
        REQUIRE(codec->description() == "Test description");
    }

    SECTION("dataItemDefs accessor") {
        auto defs = codec->dataItemDefs();
        REQUIRE(defs.size() == 2);
    }

    SECTION("getItemDefByFrn") {
        auto* def = codec->getItemDefByFrn(frn(1));
        REQUIRE(def != nullptr);
        REQUIRE(def->number == di(10));

        auto* notFound = codec->getItemDefByFrn(frn(99));
        REQUIRE(notFound == nullptr);
    }

    SECTION("getItemDefByNumber") {
        auto* def = codec->getItemDefByNumber(di(20));
        REQUIRE(def != nullptr);
        REQUIRE(def->frn == frn(2));

        auto* notFound = codec->getItemDefByNumber(di(999));
        REQUIRE(notFound == nullptr);
    }
}

// ============================================================================
// Chaining tests
// ============================================================================

TEST_CASE("CodecBuilder method chaining", "[codec_builder]") {
    SECTION("all methods are chainable") {
        auto result = CodecBuilder::create(cat(199), {1, 0})
            .withName("Chained")
            .withDescription("Testing chaining")
            .addFixedItem(di(10), frn(1), "Item 1", 2, TestI010Fields)
            .addExtendedItem(di(20), frn(2), "Item 2", TestI020Fields)
            .addVariableItem(di(30), frn(3), "Item 3", TestI020Fields)
            .addRepetitiveItem(di(40), frn(4), "Item 4", 4, TestI020Fields)
            .addExplicitItem(di(50), frn(5), "Item 5", TestI020Fields)
            .setMandatory(di(10))
            .onPostDecode([](Message&, ParseContext&) { return Result<void>{}; })
            .onPreEncode([](const Message&, Fspec&) { return Result<void>{}; })
            .build();

        REQUIRE(result.has_value());
        REQUIRE((*result)->dataItemDefs().size() == 5);
    }
}

// ============================================================================
// Message validity tests
// ============================================================================

TEST_CASE("Message validity", "[message]") {
    SECTION("default constructed message is invalid") {
        Message msg;
        REQUIRE_FALSE(msg.isValid());
        REQUIRE_FALSE(msg.hasCategory());
    }

    SECTION("message with explicit category is valid") {
        Message msg(cat(48));
        REQUIRE(msg.isValid());
        REQUIRE(msg.hasCategory());
        REQUIRE(msg.category() == cat(48));
    }

    SECTION("message with Category 0 is valid if explicitly set") {
        Message msg(cat(0));
        REQUIRE(msg.isValid());
        REQUIRE(msg.hasCategory());
        REQUIRE(msg.category() == cat(0));
    }

    SECTION("setCategory makes message valid") {
        Message msg;
        REQUIRE_FALSE(msg.isValid());

        msg.setCategory(cat(21));
        REQUIRE(msg.isValid());
        REQUIRE(msg.category() == cat(21));
    }

    SECTION("setCategory with Category 0 makes message valid") {
        Message msg;
        REQUIRE_FALSE(msg.isValid());

        msg.setCategory(cat(0));
        REQUIRE(msg.isValid());
        REQUIRE(msg.category() == cat(0));
    }

    SECTION("category() returns 0 for unset message") {
        Message msg;
        REQUIRE(msg.category() == cat(0));
        REQUIRE_FALSE(msg.hasCategory());
    }
}
