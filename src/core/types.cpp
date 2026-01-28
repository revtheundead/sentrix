// SPDX-License-Identifier: MIT
// SENTRIX - Core Types Implementation

#include <sentrix/core/types.hpp>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace sentrix {

// ============================================================================
// TimeOfDay Implementation
// ============================================================================

Timestamp TimeOfDay::toTimestamp() const {
    // Get current time to extract today's date
    auto now = std::chrono::system_clock::now();
    std::time_t now_t = std::chrono::system_clock::to_time_t(now);

    std::tm tm_buf{};
#ifdef _WIN32
    localtime_s(&tm_buf, &now_t);
#else
    localtime_r(&now_t, &tm_buf);
#endif

    // Set time to midnight
    tm_buf.tm_hour = 0;
    tm_buf.tm_min = 0;
    tm_buf.tm_sec = 0;

    // Convert back to time_t (midnight today)
    std::time_t midnight = std::mktime(&tm_buf);

    // Add the time of day
    auto midnight_tp = std::chrono::system_clock::from_time_t(midnight);
    auto duration = std::chrono::duration<double>(toSeconds());

    return midnight_tp + std::chrono::duration_cast<std::chrono::system_clock::duration>(duration);
}

TimeOfDay TimeOfDay::fromTimestamp(Timestamp ts) {
    // Get time_t from timestamp
    std::time_t ts_t = std::chrono::system_clock::to_time_t(ts);

    std::tm tm_buf{};
#ifdef _WIN32
    localtime_s(&tm_buf, &ts_t);
#else
    localtime_r(&ts_t, &tm_buf);
#endif

    // Calculate seconds since midnight
    double seconds = tm_buf.tm_hour * 3600.0 +
                     tm_buf.tm_min * 60.0 +
                     tm_buf.tm_sec;

    // Add sub-second precision
    auto ts_duration = ts.time_since_epoch();
    auto ts_seconds = std::chrono::duration_cast<std::chrono::seconds>(ts_duration);
    auto sub_second = std::chrono::duration_cast<std::chrono::microseconds>(ts_duration - ts_seconds);
    seconds += static_cast<double>(sub_second.count()) / 1000000.0;

    return TimeOfDay::fromSeconds(seconds);
}

// ============================================================================
// Mode3ACode Implementation
// ============================================================================

std::string Mode3ACode::toOctalString() const {
    std::ostringstream oss;
    oss << std::oct << std::setfill('0') << std::setw(4) << code;
    return oss.str();
}

// ============================================================================
// FieldValue Implementation
// ============================================================================

std::optional<int64_t> FieldValue::asInt() const noexcept {
    if (auto* v = std::get_if<int64_t>(&data)) {
        return *v;
    }
    if (auto* v = std::get_if<uint64_t>(&data)) {
        // Safe conversion if in range
        if (*v <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) {
            return static_cast<int64_t>(*v);
        }
    }
    if (auto* v = std::get_if<double>(&data)) {
        return static_cast<int64_t>(*v);
    }
    if (auto* v = std::get_if<bool>(&data)) {
        return *v ? 1 : 0;
    }
    return std::nullopt;
}

std::optional<uint64_t> FieldValue::asUint() const noexcept {
    if (auto* v = std::get_if<uint64_t>(&data)) {
        return *v;
    }
    if (auto* v = std::get_if<int64_t>(&data)) {
        if (*v >= 0) {
            return static_cast<uint64_t>(*v);
        }
    }
    if (auto* v = std::get_if<double>(&data)) {
        if (*v >= 0) {
            return static_cast<uint64_t>(*v);
        }
    }
    if (auto* v = std::get_if<bool>(&data)) {
        return *v ? 1ULL : 0ULL;
    }
    return std::nullopt;
}

std::optional<double> FieldValue::asDouble() const noexcept {
    if (auto* v = std::get_if<double>(&data)) {
        return *v;
    }
    if (auto* v = std::get_if<int64_t>(&data)) {
        return static_cast<double>(*v);
    }
    if (auto* v = std::get_if<uint64_t>(&data)) {
        return static_cast<double>(*v);
    }
    if (auto* v = std::get_if<bool>(&data)) {
        return *v ? 1.0 : 0.0;
    }
    return std::nullopt;
}

std::optional<bool> FieldValue::asBool() const noexcept {
    if (auto* v = std::get_if<bool>(&data)) {
        return *v;
    }
    if (auto* v = std::get_if<int64_t>(&data)) {
        return *v != 0;
    }
    if (auto* v = std::get_if<uint64_t>(&data)) {
        return *v != 0;
    }
    if (auto* v = std::get_if<double>(&data)) {
        return *v != 0.0;
    }
    return std::nullopt;
}

} // namespace sentrix
