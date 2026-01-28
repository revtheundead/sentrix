// SPDX-License-Identifier: MIT
// SENTRIX - Core Types

#pragma once

#include <chrono>
#include <compare>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

namespace sentrix {

// ============================================================================
// Strong Types for type safety
// ============================================================================

// ASTERIX Category number (0-255)
enum class Category : uint8_t {};

// Data Item Number as used in specs (e.g., 010, 140, 253)
// Stored as raw number (10, 140, 253)
enum class DataItemNumber : uint16_t {};

// Field Reference Number in FSPEC (1-based, per category specification)
enum class FieldRefNumber : uint8_t {};

// Convenience constructors
constexpr Category cat(uint8_t n) noexcept { return static_cast<Category>(n); }
constexpr DataItemNumber di(uint16_t n) noexcept { return static_cast<DataItemNumber>(n); }
constexpr FieldRefNumber frn(uint8_t n) noexcept { return static_cast<FieldRefNumber>(n); }

// Underlying value access
constexpr uint8_t value(Category c) noexcept { return static_cast<uint8_t>(c); }
constexpr uint16_t value(DataItemNumber d) noexcept { return static_cast<uint16_t>(d); }
constexpr uint8_t value(FieldRefNumber f) noexcept { return static_cast<uint8_t>(f); }

// ============================================================================
// Version information
// ============================================================================

struct Version {
    uint8_t major = 0;
    uint8_t minor = 0;

    constexpr auto operator<=>(const Version&) const = default;

    [[nodiscard]] std::string toString() const {
        return std::to_string(major) + "." + std::to_string(minor);
    }
};

// ============================================================================
// Data Source Identifier (SAC/SIC)
// ============================================================================

struct DataSourceId {
    uint8_t sac = 0;  // System Area Code
    uint8_t sic = 0;  // System Identification Code

    constexpr auto operator<=>(const DataSourceId&) const = default;

    [[nodiscard]] uint16_t combined() const noexcept {
        return static_cast<uint16_t>((sac << 8) | sic);
    }

    static constexpr DataSourceId fromCombined(uint16_t val) noexcept {
        return {
            .sac = static_cast<uint8_t>(val >> 8),
            .sic = static_cast<uint8_t>(val & 0xFF)
        };
    }

    [[nodiscard]] std::string toString() const {
        return std::to_string(sac) + "/" + std::to_string(sic);
    }
};

// Hash support for DataSourceId
struct DataSourceIdHash {
    std::size_t operator()(const DataSourceId& id) const noexcept {
        return std::hash<uint16_t>{}(id.combined());
    }
};

// ============================================================================
// Time types
// ============================================================================

using Timestamp = std::chrono::system_clock::time_point;
using Duration = std::chrono::milliseconds;
using SteadyTimestamp = std::chrono::steady_clock::time_point;

// ASTERIX time of day (midnight-relative, 1/128 second resolution)
struct TimeOfDay {
    uint32_t value = 0;  // In 1/128 second units from midnight

    static constexpr double LSB = 1.0 / 128.0;  // seconds

    [[nodiscard]] double toSeconds() const noexcept {
        return value * LSB;
    }

    static TimeOfDay fromSeconds(double seconds) noexcept {
        return {static_cast<uint32_t>(seconds / LSB)};
    }

    // Convert to/from system time (using today's date)
    [[nodiscard]] Timestamp toTimestamp() const;
    static TimeOfDay fromTimestamp(Timestamp ts);
};

// ============================================================================
// Field Value Types (variant-based)
// ============================================================================

// Forward declarations
struct FieldValue;

// Field ID type (uses compile-time FNV-1a hash for zero-allocation lookups)
using FieldId = uint32_t;

// Array of field values (for repetitive items)
using FieldArray = std::vector<FieldValue>;

// Map of field values keyed by FieldId (zero-allocation lookups)
using FieldMap = std::unordered_map<FieldId, FieldValue>;

// Variant holding all possible field value types
struct FieldValue {
    using Variant = std::variant<
        std::monostate,           // Null/not present
        bool,                     // Boolean flag
        int64_t,                  // Signed integer (any size)
        uint64_t,                 // Unsigned integer (any size)
        double,                   // Floating point (scaled values)
        std::string,              // Text (IA5, ASCII, etc.)
        std::vector<uint8_t>,     // Raw bytes
        FieldArray,               // Array of values (repetitive)
        FieldMap                  // Named sub-fields (compound)
    >;

    Variant data;

    FieldValue() : data(std::monostate{}) {}

    // Copy and move constructors
    FieldValue(const FieldValue&) = default;
    FieldValue(FieldValue&&) = default;
    FieldValue& operator=(const FieldValue&) = default;
    FieldValue& operator=(FieldValue&&) = default;

    // Template constructor for value types (exclude FieldValue itself)
    template<typename T, typename = std::enable_if_t<
        !std::is_same_v<std::decay_t<T>, FieldValue>>>
    FieldValue(T&& value) : data(std::forward<T>(value)) {}

    // Type checks
    [[nodiscard]] bool isNull() const noexcept {
        return std::holds_alternative<std::monostate>(data);
    }

    template<typename T>
    [[nodiscard]] bool holds() const noexcept {
        return std::holds_alternative<T>(data);
    }

    // Value access (returns nullptr if wrong type)
    template<typename T>
    [[nodiscard]] const T* get() const noexcept {
        return std::get_if<T>(&data);
    }

    template<typename T>
    [[nodiscard]] T* get() noexcept {
        return std::get_if<T>(&data);
    }

    // Value access with default
    template<typename T>
    [[nodiscard]] T getOr(T default_value) const noexcept {
        if (auto* p = std::get_if<T>(&data)) {
            return *p;
        }
        return default_value;
    }

    // Numeric conversions (with appropriate casting)
    [[nodiscard]] std::optional<int64_t> asInt() const noexcept;
    [[nodiscard]] std::optional<uint64_t> asUint() const noexcept;
    [[nodiscard]] std::optional<double> asDouble() const noexcept;
    [[nodiscard]] std::optional<bool> asBool() const noexcept;
};

// ============================================================================
// Data Item Types (as defined in ASTERIX specs)
// ============================================================================

enum class DataItemType {
    Fixed,       // Fixed length (N octets)
    Extended,    // Variable length with FX bit continuation
    Variable,    // Length prefix (1 byte) + data
    Repetitive,  // Count prefix (1 byte) + count × fixed items
    Compound,    // Sub-FSPEC + conditional sub-items
    Explicit,    // Length prefix (1-2 bytes) + arbitrary data
    Dynamic      // Context-dependent (e.g., CAT253 DI100)
};

// ============================================================================
// Field Definition Types
// ============================================================================

enum class FieldType {
    Unsigned,    // Unsigned integer
    Signed,      // Signed integer (two's complement)
    Float,       // Unsigned scaled to floating point (raw is unsigned)
    SignedFloat, // Signed scaled to floating point (raw is signed, two's complement)
    Boolean,     // Single bit flag
    Spare,       // Reserved/spare bits (ignored)
    Enum,        // Enumerated value
    String,      // Text string (IA5 or ASCII)
    Raw,         // Raw bytes
    Custom       // Custom parsing required
};

// NOTE: FieldDef is defined in asterix/codec/data_item.hpp with full
// parsing/encoding methods. This is intentional - the codec namespace
// contains the complete implementation while types.hpp has basic enums.

// ============================================================================
// Common ASTERIX structures
// ============================================================================

// Track number (used in many categories)
struct TrackNumber {
    uint16_t value = 0;

    constexpr auto operator<=>(const TrackNumber&) const = default;
};

// Mode 3/A code
struct Mode3ACode {
    uint16_t code = 0;  // 12-bit octal code
    bool valid = false;
    bool garbled = false;
    bool changed = false;

    [[nodiscard]] std::string toOctalString() const;
};

// Mode C altitude
struct ModeCHeight {
    int16_t flightLevel = 0;  // In 25ft increments
    bool valid = false;
    bool garbled = false;

    [[nodiscard]] double toFeet() const noexcept {
        return flightLevel * 25.0;
    }

    [[nodiscard]] double toMeters() const noexcept {
        return toFeet() * 0.3048;
    }
};

// Aircraft identification (callsign)
struct AircraftIdentification {
    std::string callsign;  // Up to 8 characters

    [[nodiscard]] bool isEmpty() const noexcept {
        return callsign.empty();
    }
};

// Position in WGS-84 coordinates
struct WGS84Position {
    double latitude = 0.0;   // Degrees, positive = North
    double longitude = 0.0;  // Degrees, positive = East
    bool valid = false;
};

// Cartesian position
struct CartesianPosition {
    double x = 0.0;  // Meters or NM depending on category
    double y = 0.0;
    bool valid = false;
};

// Polar position
struct PolarPosition {
    double rho = 0.0;    // Range (NM or meters)
    double theta = 0.0;  // Azimuth (degrees from North, clockwise)
    bool valid = false;
};

// ============================================================================
// Hash support for Category and DataItemNumber
// ============================================================================

struct CategoryHash {
    std::size_t operator()(Category cat) const noexcept {
        return std::hash<uint8_t>{}(value(cat));
    }
};

struct DataItemNumberHash {
    std::size_t operator()(DataItemNumber di) const noexcept {
        return std::hash<uint16_t>{}(value(di));
    }
};

} // namespace sentrix

// Standard library hash specializations
template<>
struct std::hash<sentrix::Category> {
    std::size_t operator()(sentrix::Category cat) const noexcept {
        return std::hash<uint8_t>{}(sentrix::value(cat));
    }
};

template<>
struct std::hash<sentrix::DataItemNumber> {
    std::size_t operator()(sentrix::DataItemNumber di) const noexcept {
        return std::hash<uint16_t>{}(sentrix::value(di));
    }
};

template<>
struct std::hash<sentrix::DataSourceId> {
    std::size_t operator()(const sentrix::DataSourceId& id) const noexcept {
        return std::hash<uint16_t>{}(id.combined());
    }
};
