// SPDX-License-Identifier: MIT
// SENTRIX - Category Codec Base Class

#pragma once

#include <sentrix/codec/data_item.hpp>
#include <sentrix/codec/fspec.hpp>
#include <sentrix/core/error.hpp>
#include <sentrix/core/types.hpp>
#include <sentrix/framing/frame.hpp>
#include <memory>
#include <mutex>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace sentrix::codec {

// Forward declaration
class Message;

// ============================================================================
// Message: Decoded ASTERIX record
// ============================================================================

class Message {
public:
    Message() = default;
    explicit Message(Category cat) : category_(cat) {}

    // ========================================================================
    // Core properties
    // ========================================================================

    // Returns the category. If not set, returns Category{} (0).
    [[nodiscard]] Category category() const noexcept {
        return category_.value_or(Category{});
    }

    // Check if category has been explicitly set
    [[nodiscard]] bool hasCategory() const noexcept { return category_.has_value(); }

    void setCategory(Category cat) noexcept { category_ = cat; }

    [[nodiscard]] Timestamp timestamp() const noexcept { return timestamp_; }
    void setTimestamp(Timestamp ts) noexcept { timestamp_ = ts; }

    [[nodiscard]] std::optional<DataSourceId> dataSourceId() const noexcept {
        return data_source_id_;
    }
    void setDataSourceId(DataSourceId id) noexcept { data_source_id_ = id; }

    // Sequence number for ordering (assigned by transceiver on receipt)
    // Monotonically increasing, unique per transceiver instance
    [[nodiscard]] uint64_t sequence() const noexcept { return sequence_; }
    void setSequence(uint64_t seq) noexcept { sequence_ = seq; }

    // Receive timestamp (when the message was received by the transceiver)
    [[nodiscard]] std::chrono::steady_clock::time_point receiveTime() const noexcept {
        return receive_time_;
    }
    void setReceiveTime(std::chrono::steady_clock::time_point t) noexcept {
        receive_time_ = t;
    }

    // ========================================================================
    // Data item access
    // ========================================================================

    [[nodiscard]] bool hasItem(DataItemNumber num) const {
        return items_.contains(num);
    }

    [[nodiscard]] const ParsedDataItem* getItem(DataItemNumber num) const {
        auto it = items_.find(num);
        return it != items_.end() ? &it->second : nullptr;
    }

    [[nodiscard]] ParsedDataItem* getItem(DataItemNumber num) {
        auto it = items_.find(num);
        return it != items_.end() ? &it->second : nullptr;
    }

    void addItem(ParsedDataItem item) {
        auto num = item.number;
        items_.emplace(num, std::move(item));
    }

    [[nodiscard]] const std::unordered_map<DataItemNumber, ParsedDataItem>&
    items() const noexcept {
        return items_;
    }

    // ========================================================================
    // Convenience field access
    // ========================================================================

    template<typename T>
    [[nodiscard]] std::optional<T> getField(DataItemNumber item,
                                            std::string_view field) const {
        if (auto* di = getItem(item)) {
            return di->get<T>(field);
        }
        return std::nullopt;
    }

    // ========================================================================
    // FSPEC
    // ========================================================================

    [[nodiscard]] const Fspec& fspec() const noexcept { return fspec_; }
    void setFspec(Fspec fs) noexcept { fspec_ = std::move(fs); }

    // ========================================================================
    // Raw data
    // ========================================================================

    [[nodiscard]] std::span<const uint8_t> rawData() const noexcept {
        return raw_data_;
    }
    void setRawData(std::vector<uint8_t> data) { raw_data_ = std::move(data); }

    // ========================================================================
    // Validation
    // ========================================================================

    // A message is valid if it has an explicitly set category.
    // Note: Category 0 is valid if explicitly set (e.g., Message(cat(0))).
    [[nodiscard]] bool isValid() const noexcept {
        return category_.has_value();
    }

private:
    std::optional<Category> category_;
    Timestamp timestamp_;
    std::optional<DataSourceId> data_source_id_;
    Fspec fspec_;
    std::unordered_map<DataItemNumber, ParsedDataItem> items_;
    std::vector<uint8_t> raw_data_;
    uint64_t sequence_ = 0;
    std::chrono::steady_clock::time_point receive_time_;
};

// ============================================================================
// ICategoryCodec: Interface for category-specific codecs
// ============================================================================

class ICategoryCodec {
public:
    virtual ~ICategoryCodec() = default;

    // ========================================================================
    // Metadata
    // ========================================================================

    [[nodiscard]] virtual Category category() const noexcept = 0;
    [[nodiscard]] virtual Version edition() const noexcept = 0;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    [[nodiscard]] virtual std::string_view description() const noexcept = 0;

    // ========================================================================
    // Data item definitions
    // ========================================================================

    [[nodiscard]] virtual std::span<const DataItemDef> dataItemDefs() const = 0;

    // Get specific item definition by FRN
    [[nodiscard]] virtual const DataItemDef* getItemDefByFrn(FieldRefNumber frn) const;

    // Get specific item definition by number
    [[nodiscard]] virtual const DataItemDef* getItemDefByNumber(DataItemNumber num) const;

    // ========================================================================
    // Decoding
    // ========================================================================

    // Decode a single record (FSPEC + data items)
    [[nodiscard]] virtual Result<Message> decode(std::span<const uint8_t> record_data) const;

    // Decode multiple records from a data block
    [[nodiscard]] virtual Result<std::vector<Message>>
        decodeBlock(const framing::DataBlock& block) const;

    // ========================================================================
    // Encoding
    // ========================================================================

    // Encode a message to record bytes
    [[nodiscard]] virtual Result<std::vector<uint8_t>> encode(const Message& message) const;

    // Encode multiple messages to a data block
    [[nodiscard]] virtual Result<framing::DataBlock>
        encodeBlock(std::span<const Message> messages) const;

protected:
    // Helper for subclasses to implement custom decoding logic
    [[nodiscard]] virtual Result<void> postDecode(Message& message,
                                                  ParseContext& ctx) const;

    // Helper for subclasses to implement custom encoding logic
    [[nodiscard]] virtual Result<void> preEncode(const Message& message,
                                                 Fspec& fspec) const;

    // Build FRN lookup map (thread-safe lazy initialization)
    void buildLookupMaps() const;

    mutable std::unordered_map<FieldRefNumber, const DataItemDef*> frn_map_;
    mutable std::unordered_map<DataItemNumber, const DataItemDef*> number_map_;
    mutable std::once_flag maps_init_flag_;  // For thread-safe lazy initialization
};

// ============================================================================
// CategoryCodecBase: Convenient base class with common functionality
// ============================================================================

template<uint8_t Cat, uint8_t MajorVer, uint8_t MinorVer>
class CategoryCodecBase : public ICategoryCodec {
public:
    [[nodiscard]] Category category() const noexcept override {
        return cat(Cat);
    }

    [[nodiscard]] Version edition() const noexcept override {
        return {MajorVer, MinorVer};
    }
};

} // namespace sentrix::codec
