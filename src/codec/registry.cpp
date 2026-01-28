// SPDX-License-Identifier: MIT
// SENTRIX - Category Registry Implementation

#include <sentrix/codec/registry.hpp>
#include <sentrix/logging/logger.hpp>

namespace sentrix::codec {

namespace {
    logging::CategoryLogger log("codec");
}

// ============================================================================
// CategoryRegistry Singleton
// ============================================================================

CategoryRegistry& CategoryRegistry::instance() {
    static CategoryRegistry instance;
    return instance;
}

// ============================================================================
// Registration
// ============================================================================

void CategoryRegistry::registerCodec(std::unique_ptr<ICategoryCodec> codec) {
    if (!codec) {
        log.warn("Attempted to register null codec");
        return;
    }

    Category cat = codec->category();
    std::unique_lock lock(mutex_);

    auto [it, inserted] = codecs_.try_emplace(cat, std::move(codec));

    if (inserted) {
        log.infof("Registered codec for CAT{:03d} v{} - {}",
                  value(cat),
                  it->second->edition().toString(),
                  it->second->name());
    } else {
        // Replace existing codec
        it->second = std::move(codec);
        log.warnf("Replaced existing codec for CAT{:03d}", value(cat));
    }

    // Notify cache invalidation (while still holding lock)
    notifyInvalidation();
}

bool CategoryRegistry::unregisterCodec(Category cat) {
    std::unique_lock lock(mutex_);
    auto it = codecs_.find(cat);
    if (it != codecs_.end()) {
        log.infof("Unregistered codec for CAT{:03d}", value(cat));
        codecs_.erase(it);
        // Notify cache invalidation (while still holding lock)
        notifyInvalidation();
        return true;
    }
    return false;
}

// ============================================================================
// Lookup
// ============================================================================

ICategoryCodec* CategoryRegistry::getCodec(Category cat) {
    std::shared_lock lock(mutex_);
    auto it = codecs_.find(cat);
    return it != codecs_.end() ? it->second.get() : nullptr;
}

const ICategoryCodec* CategoryRegistry::getCodec(Category cat) const {
    std::shared_lock lock(mutex_);
    auto it = codecs_.find(cat);
    return it != codecs_.end() ? it->second.get() : nullptr;
}

bool CategoryRegistry::hasCodec(Category cat) const {
    std::shared_lock lock(mutex_);
    return codecs_.contains(cat);
}

std::vector<Category> CategoryRegistry::registeredCategories() const {
    std::shared_lock lock(mutex_);
    std::vector<Category> cats;
    cats.reserve(codecs_.size());
    for (const auto& [cat, codec] : codecs_) {
        cats.push_back(cat);
    }
    return cats;
}

size_t CategoryRegistry::codecCount() const {
    std::shared_lock lock(mutex_);
    return codecs_.size();
}

// ============================================================================
// Convenience Decoding
// ============================================================================

Result<Message> CategoryRegistry::decode(std::span<const uint8_t> frame_data) const {
    if (frame_data.size() < 3) {
        return std::unexpected(Error(ErrorCode::FrameTooShort,
            "Frame data too short for header"));
    }

    // Extract category from first byte
    Category cat = static_cast<Category>(frame_data[0]);

    const ICategoryCodec* codec = getCodec(cat);
    if (!codec) {
        return std::unexpected(Error(ErrorCode::CodecNotRegistered,
            std::format("No codec registered for CAT{:03d}", value(cat))));
    }

    // Parse as data block first
    auto block = framing::DataBlock::fromBytes(frame_data);
    if (!block) {
        return std::unexpected(Error(ErrorCode::InvalidFrameLength,
            "Failed to parse frame as data block"));
    }

    // Decode records (assuming single record for this API)
    auto records_data = block->records();
    if (records_data.empty()) {
        return std::unexpected(Error(ErrorCode::RecordTooShort,
            "No records in data block"));
    }

    return codec->decode(records_data);
}

Result<std::vector<Message>> CategoryRegistry::decodeBlock(const framing::DataBlock& block) const {
    const ICategoryCodec* codec = getCodec(block.category());
    if (!codec) {
        return std::unexpected(Error(ErrorCode::CodecNotRegistered,
            std::format("No codec registered for CAT{:03d}", value(block.category()))));
    }

    return codec->decodeBlock(block);
}

// ============================================================================
// MultiCategoryDecoder
// ============================================================================

MultiCategoryDecoder::MultiCategoryDecoder(const CategoryRegistry& registry)
    : registry_(registry) {}

Result<std::vector<Message>> MultiCategoryDecoder::decodeBlock(const framing::DataBlock& block) const {
    auto result = registry_.decodeBlock(block);

    // Update statistics
    stats_.blocks_processed++;

    if (result) {
        stats_.messages_decoded += result->size();

        for (const auto& msg : *result) {
            stats_.messages_per_category[msg.category()]++;
        }
    } else {
        stats_.decode_errors++;
    }

    return result;
}

std::vector<Result<std::vector<Message>>>
MultiCategoryDecoder::decodeBlocks(std::span<const framing::DataBlock> blocks) const {
    std::vector<Result<std::vector<Message>>> results;
    results.reserve(blocks.size());

    for (const auto& block : blocks) {
        results.push_back(decodeBlock(block));
    }

    return results;
}

} // namespace sentrix::codec
