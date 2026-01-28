// SPDX-License-Identifier: MIT
// SENTRIX - Base Category Codec Implementation

#include <sentrix/codec/codec_base.hpp>
#include <sentrix/framing/frame_assembler.hpp>
#include <sentrix/logging/logger.hpp>

namespace sentrix::codec {

namespace {
    logging::CategoryLogger log("codec");
}

// ============================================================================
// ICategoryCodec Implementation
// ============================================================================

const DataItemDef* ICategoryCodec::getItemDefByFrn(FieldRefNumber frn) const {
    buildLookupMaps();
    auto it = frn_map_.find(frn);
    return it != frn_map_.end() ? it->second : nullptr;
}

const DataItemDef* ICategoryCodec::getItemDefByNumber(DataItemNumber num) const {
    buildLookupMaps();
    auto it = number_map_.find(num);
    return it != number_map_.end() ? it->second : nullptr;
}

void ICategoryCodec::buildLookupMaps() const {
    std::call_once(maps_init_flag_, [this]() {
        for (const auto& item : dataItemDefs()) {
            frn_map_[item.frn] = &item;
            number_map_[item.number] = &item;
        }
    });
}

// ============================================================================
// Decoding
// ============================================================================

Result<Message> ICategoryCodec::decode(std::span<const uint8_t> record_data) const {
    if (record_data.empty()) {
        return std::unexpected(Error(ErrorCode::RecordTooShort,
            "Empty record data"));
    }

    Message message(category());
    message.setTimestamp(std::chrono::system_clock::now());

    utils::BitReader reader(record_data);
    size_t start_position = reader.bytePosition();

    // Parse FSPEC
    auto fspec_result = Fspec::parse(reader);
    if (!fspec_result) {
        return std::unexpected(Error(ErrorCode::MalformedFspec,
            std::format("Failed to parse FSPEC for CAT{:03d}: {}",
                        value(category()), fspec_result.error().message())));
    }

    message.setFspec(*fspec_result);

    log.tracef("Decoding CAT{:03d} record, FSPEC has {} items",
               value(category()), fspec_result->presentCount());

    // Create parse context
    ParseContext ctx(category());

    // Parse each present data item in FRN order
    for (auto frn : *fspec_result) {
        const DataItemDef* item_def = getItemDefByFrn(frn);

        if (!item_def) {
            log.warnf("Unknown FRN {} in CAT{:03d}", value(frn), value(category()));
            // We can't skip unknown items since we don't know their size
            // This is a protocol violation
            return std::unexpected(Error(ErrorCode::UnknownDataItem,
                std::format("Unknown FRN {} in CAT{:03d} - cannot determine item size",
                            value(frn), value(category()))));
        }

        log.tracef("Parsing item {} (FRN {}): {}", value(item_def->number),
                   value(frn), item_def->name);

        auto item_result = item_def->parse(reader, ctx);
        if (!item_result) {
            log.warnf("Failed to parse item {} in CAT{:03d}: {}",
                      item_def->name, value(category()),
                      item_result.error().message());

            // For mandatory items, this is an error
            if (item_def->mandatory) {
                return std::unexpected(item_result.error());
            }
            // For optional items, continue parsing
            continue;
        }

        // Store parsed item in context for context-dependent parsing
        ctx.addParsedItem(item_def->number, *item_result);

        // Add to message
        message.addItem(std::move(*item_result));
    }

    // Calculate actual bytes consumed and store as raw_data
    // This is critical for decodeBlock to know where the next record starts
    size_t consumed_bytes = reader.bytePosition() - start_position;
    message.setRawData(std::vector<uint8_t>(
        record_data.begin(),
        record_data.begin() + static_cast<std::ptrdiff_t>(consumed_bytes)));

    // Extract common fields (Data Source Identifier)
    if (auto* di010 = message.getItem(di(10))) {
        if (auto sac = di010->get<uint64_t>("SAC")) {
            if (auto sic = di010->get<uint64_t>("SIC")) {
                message.setDataSourceId(DataSourceId{
                    .sac = static_cast<uint8_t>(*sac),
                    .sic = static_cast<uint8_t>(*sic)
                });
            }
        }
    }

    // Call post-decode hook for category-specific processing
    auto post_result = postDecode(message, ctx);
    if (!post_result) {
        return std::unexpected(post_result.error());
    }

    return message;
}

Result<std::vector<Message>> ICategoryCodec::decodeBlock(const framing::DataBlock& block) const {
    if (value(block.category()) != value(category())) {
        return std::unexpected(Error(ErrorCode::InvalidCategory,
            std::format("Block category {} does not match codec category {}",
                        value(block.category()), value(category()))));
    }

    std::vector<Message> messages;
    auto records_data = block.records();

    if (records_data.empty()) {
        return messages;  // Empty block is valid
    }

    utils::BitReader reader(records_data);

    while (!reader.atEnd()) {
        size_t start_pos = reader.bytePosition();

        // Parse one record
        auto msg_result = decode(reader.remainingData());
        if (!msg_result) {
            log.warnf("Failed to decode record in CAT{:03d} block at offset {}: {}",
                      value(category()), start_pos, msg_result.error().message());
            // Can't continue since we don't know record boundaries
            break;
        }

        messages.push_back(std::move(*msg_result));

        // Advance reader past this record
        // The message's raw data tells us how much was consumed
        reader.skipBytes(messages.back().rawData().size());
    }

    return messages;
}

// ============================================================================
// Encoding
// ============================================================================

Result<std::vector<uint8_t>> ICategoryCodec::encode(const Message& message) const {
    if (value(message.category()) != value(category())) {
        return std::unexpected(Error(ErrorCode::InvalidCategory,
            std::format("Message category {} does not match codec category {}",
                        value(message.category()), value(category()))));
    }

    utils::BitWriter writer;

    // Build FSPEC from present items
    Fspec fspec;
    auto pre_result = preEncode(message, fspec);
    if (!pre_result) {
        return std::unexpected(pre_result.error());
    }

    // Determine which items are present and set FSPEC bits
    for (const auto& [num, item] : message.items()) {
        const DataItemDef* def = getItemDefByNumber(num);
        if (def) {
            fspec.setPresent(def->frn);
        }
    }

    // Write FSPEC
    fspec.encode(writer);

    // Build parse context from message items for conditional encoding
    ParseContext ctx(category());
    for (const auto& [num, item] : message.items()) {
        ctx.addParsedItem(num, item);
    }

    // Write data items in FRN order
    for (auto frn : fspec) {
        const DataItemDef* def = getItemDefByFrn(frn);
        if (!def) continue;

        const ParsedDataItem* item = message.getItem(def->number);
        if (!item) {
            return std::unexpected(Error(ErrorCode::MissingRequiredField,
                std::format("Item {} expected but not found in message", def->name)));
        }

        auto encode_result = def->encode(writer, *item, ctx);
        if (!encode_result) {
            return std::unexpected(encode_result.error());
        }
    }

    return writer.finalize();
}

Result<framing::DataBlock> ICategoryCodec::encodeBlock(std::span<const Message> messages) const {
    if (messages.empty()) {
        // Return empty block - always succeeds for empty data
        auto block = framing::DataBlock::create(category(), {});
        // Empty blocks always succeed, but check for consistency
        if (!block) {
            return std::unexpected(Error(ErrorCode::InternalError,
                "Failed to create empty DataBlock"));
        }
        return std::move(*block);
    }

    // First pass: encode all messages and calculate total size
    std::vector<std::vector<uint8_t>> encoded_records;
    encoded_records.reserve(messages.size());
    size_t total_size = 0;

    for (const auto& msg : messages) {
        auto record = encode(msg);
        if (!record) {
            return std::unexpected(record.error());
        }
        total_size += record->size();
        encoded_records.push_back(std::move(*record));
    }

    // Check if total size would exceed max frame size
    constexpr size_t kMaxRecordsSize = framing::kMaxFrameSize - framing::kRecordsOffset;
    if (total_size > kMaxRecordsSize) {
        return std::unexpected(Error(ErrorCode::FrameTooLong,
            std::format("Encoded records size {} exceeds maximum {} for single frame",
                        total_size, kMaxRecordsSize)));
    }

    // Second pass: concatenate with pre-allocated buffer
    std::vector<uint8_t> all_records;
    all_records.reserve(total_size);

    for (auto& record : encoded_records) {
        all_records.insert(all_records.end(), record.begin(), record.end());
    }

    // Create DataBlock - size already validated above, so this will succeed
    auto block = framing::DataBlock::create(category(), std::move(all_records));
    if (!block) {
        // This should never happen since we validated size above
        return std::unexpected(Error(ErrorCode::InternalError,
            "Failed to create DataBlock after size validation"));
    }
    return std::move(*block);
}

// ============================================================================
// Hooks (default implementations)
// ============================================================================

Result<void> ICategoryCodec::postDecode(Message& /*message*/, ParseContext& /*ctx*/) const {
    // Default: no additional processing
    return {};
}

Result<void> ICategoryCodec::preEncode(const Message& /*message*/, Fspec& /*fspec*/) const {
    // Default: no additional processing
    return {};
}

} // namespace sentrix::codec
