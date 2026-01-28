// SPDX-License-Identifier: MIT
// SENTRIX - Lock-Free Atomic Statistics

#pragma once

#include <sentrix/core/types.hpp>
#include <array>
#include <atomic>
#include <chrono>
#include <unordered_map>

namespace sentrix {

// ============================================================================
// AtomicCategoryStats: Lock-free per-category message counters
//
// Eliminates mutex contention by using atomic counters indexed by category.
// Categories are 8-bit values (0-255), so we use a fixed array.
// ============================================================================

class AtomicCategoryStats {
public:
    AtomicCategoryStats() {
        for (auto& c : counters_) {
            c.store(0, std::memory_order_relaxed);
        }
    }

    // Increment counter for category (lock-free)
    void increment(Category cat) noexcept {
        counters_[value(cat)].fetch_add(1, std::memory_order_relaxed);
    }

    // Get count for category (lock-free)
    [[nodiscard]] uint64_t get(Category cat) const noexcept {
        return counters_[value(cat)].load(std::memory_order_relaxed);
    }

    // Get snapshot of all non-zero category counts
    [[nodiscard]] std::unordered_map<Category, uint64_t> snapshot() const {
        std::unordered_map<Category, uint64_t> result;
        for (size_t i = 0; i < 256; ++i) {
            uint64_t count = counters_[i].load(std::memory_order_relaxed);
            if (count > 0) {
                result[cat(static_cast<uint8_t>(i))] = count;
            }
        }
        return result;
    }

    // Reset all counters
    void reset() noexcept {
        for (auto& c : counters_) {
            c.store(0, std::memory_order_relaxed);
        }
    }

    // Get total count across all categories
    [[nodiscard]] uint64_t total() const noexcept {
        uint64_t sum = 0;
        for (const auto& c : counters_) {
            sum += c.load(std::memory_order_relaxed);
        }
        return sum;
    }

private:
    // Fixed array for all possible categories (0-255)
    // Padding to cache line size could improve performance under heavy contention
    std::array<std::atomic<uint64_t>, 256> counters_{};
};

// ============================================================================
// AtomicTimestamp: Lock-free timestamp tracking
//
// Uses nanoseconds since steady_clock epoch stored as atomic int64.
// ============================================================================

class AtomicTimestamp {
public:
    AtomicTimestamp() : value_ns_(0) {}

    // Update to current time (lock-free)
    void touch() noexcept {
        auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        value_ns_.store(now, std::memory_order_relaxed);
    }

    // Get as steady_clock::time_point
    [[nodiscard]] std::chrono::steady_clock::time_point get() const noexcept {
        auto ns = value_ns_.load(std::memory_order_relaxed);
        return std::chrono::steady_clock::time_point(
            std::chrono::steady_clock::duration(ns));
    }

    // Check if ever set
    [[nodiscard]] bool isSet() const noexcept {
        return value_ns_.load(std::memory_order_relaxed) != 0;
    }

    // Reset to unset state
    void reset() noexcept {
        value_ns_.store(0, std::memory_order_relaxed);
    }

private:
    std::atomic<int64_t> value_ns_;
};

} // namespace sentrix
