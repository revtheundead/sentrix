// SPDX-License-Identifier: MIT
// SENTRIX - Thread-Safe Bounded Queue

#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <optional>
#include <vector>

namespace sentrix::queue {

// ============================================================================
// Drop Policy for when queue is full
// ============================================================================

enum class DropPolicy {
    DropOldest,   // Remove oldest element to make room
    DropNewest,   // Reject new element
    Block         // Block until space available
};

// ============================================================================
// Queue Statistics
// ============================================================================

struct QueueStats {
    std::atomic<uint64_t> enqueued{0};
    std::atomic<uint64_t> dequeued{0};
    std::atomic<uint64_t> dropped{0};
    std::atomic<size_t> peak_size{0};
    std::atomic<size_t> current_size{0};

    void reset() {
        enqueued.store(0);
        dequeued.store(0);
        dropped.store(0);
        peak_size.store(0);
        current_size.store(0);
    }
};

// Snapshot of queue stats (non-atomic, copyable)
struct QueueStatsSnapshot {
    uint64_t enqueued = 0;
    uint64_t dequeued = 0;
    uint64_t dropped = 0;
    size_t peak_size = 0;
    size_t current_size = 0;

    // Create from QueueStats
    static QueueStatsSnapshot from(const QueueStats& stats) {
        QueueStatsSnapshot snap;
        snap.enqueued = stats.enqueued.load(std::memory_order_relaxed);
        snap.dequeued = stats.dequeued.load(std::memory_order_relaxed);
        snap.dropped = stats.dropped.load(std::memory_order_relaxed);
        snap.peak_size = stats.peak_size.load(std::memory_order_relaxed);
        snap.current_size = stats.current_size.load(std::memory_order_relaxed);
        return snap;
    }

    // Combine with another snapshot
    QueueStatsSnapshot& operator+=(const QueueStatsSnapshot& other) {
        enqueued += other.enqueued;
        dequeued += other.dequeued;
        dropped += other.dropped;
        peak_size = std::max(peak_size, other.peak_size);
        current_size += other.current_size;
        return *this;
    }
};

// ============================================================================
// BoundedQueue: Thread-safe bounded MPMC queue
//
// Design choices:
// - Ring buffer for cache efficiency
// - Mutex + condition variable for simplicity and correctness
// - Configurable drop policy for backpressure
// - Move-only operations to avoid copies
// ============================================================================

template<typename T>
class BoundedQueue {
public:
    explicit BoundedQueue(size_t capacity, DropPolicy policy = DropPolicy::DropOldest)
        : capacity_(capacity > 0 ? capacity : 1)  // Ensure minimum capacity of 1 to avoid modulo-by-zero
        , drop_policy_(policy)
        , buffer_(capacity_)  // Use capacity_ (corrected) rather than capacity
        , head_(0)
        , tail_(0)
        , size_(0)
        , closed_(false) {}

    // Non-copyable, non-movable
    // Move operations are deleted because:
    // 1. mutex and condition_variable are not movable
    // 2. Moving while the queue is in use causes undefined behavior
    // 3. Internal indices (head_, tail_, size_) could be inconsistent during move
    BoundedQueue(const BoundedQueue&) = delete;
    BoundedQueue& operator=(const BoundedQueue&) = delete;
    BoundedQueue(BoundedQueue&&) = delete;
    BoundedQueue& operator=(BoundedQueue&&) = delete;

    // ========================================================================
    // Producer operations
    // ========================================================================

    // Try to enqueue without blocking
    // Return value depends on drop policy:
    // - DropOldest: always returns true (removes oldest to make room)
    // - DropNewest: returns false if queue is full (item is dropped)
    // - Block: returns false if queue is full (use push() to block instead)
    // Returns false if queue is closed regardless of policy.
    bool tryPush(T item) {
        std::unique_lock lock(mutex_);

        if (closed_) {
            return false;
        }

        if (size_ >= capacity_) {
            switch (drop_policy_) {
                case DropPolicy::DropOldest:
                    // Remove oldest
                    head_ = (head_ + 1) % capacity_;
                    --size_;
                    stats_.dropped.fetch_add(1, std::memory_order_relaxed);
                    break;

                case DropPolicy::DropNewest:
                    stats_.dropped.fetch_add(1, std::memory_order_relaxed);
                    return false;

                case DropPolicy::Block:
                    return false;
            }
        }

        buffer_[tail_] = std::move(item);
        tail_ = (tail_ + 1) % capacity_;
        ++size_;

        stats_.enqueued.fetch_add(1, std::memory_order_relaxed);
        updatePeakSize();

        lock.unlock();
        not_empty_.notify_one();
        return true;
    }

    // Push with blocking (respects closed state)
    bool push(T item) {
        std::unique_lock lock(mutex_);

        if (drop_policy_ == DropPolicy::Block) {
            not_full_.wait(lock, [this] {
                return size_ < capacity_ || closed_;
            });
        }

        if (closed_) {
            return false;
        }

        // Handle full queue based on policy
        if (size_ >= capacity_) {
            if (drop_policy_ == DropPolicy::DropOldest) {
                head_ = (head_ + 1) % capacity_;
                --size_;
                stats_.dropped.fetch_add(1, std::memory_order_relaxed);
            } else if (drop_policy_ == DropPolicy::DropNewest) {
                stats_.dropped.fetch_add(1, std::memory_order_relaxed);
                return false;
            }
        }

        buffer_[tail_] = std::move(item);
        tail_ = (tail_ + 1) % capacity_;
        ++size_;

        stats_.enqueued.fetch_add(1, std::memory_order_relaxed);
        updatePeakSize();

        lock.unlock();
        not_empty_.notify_one();
        return true;
    }

    // Push with timeout
    template<typename Rep, typename Period>
    bool pushFor(T item, std::chrono::duration<Rep, Period> timeout) {
        std::unique_lock lock(mutex_);

        if (drop_policy_ == DropPolicy::Block && size_ >= capacity_) {
            if (!not_full_.wait_for(lock, timeout, [this] {
                return size_ < capacity_ || closed_;
            })) {
                return false;  // Timeout
            }
        }

        if (closed_) {
            return false;
        }

        if (size_ >= capacity_) {
            if (drop_policy_ == DropPolicy::DropOldest) {
                head_ = (head_ + 1) % capacity_;
                --size_;
                stats_.dropped.fetch_add(1, std::memory_order_relaxed);
            } else {
                stats_.dropped.fetch_add(1, std::memory_order_relaxed);
                return false;
            }
        }

        buffer_[tail_] = std::move(item);
        tail_ = (tail_ + 1) % capacity_;
        ++size_;

        stats_.enqueued.fetch_add(1, std::memory_order_relaxed);
        updatePeakSize();

        lock.unlock();
        not_empty_.notify_one();
        return true;
    }

    // ========================================================================
    // Consumer operations
    // ========================================================================

    // Try to dequeue without blocking
    std::optional<T> tryPop() {
        std::unique_lock lock(mutex_);

        if (size_ == 0) {
            return std::nullopt;
        }

        T item = std::move(buffer_[head_]);
        head_ = (head_ + 1) % capacity_;
        --size_;

        stats_.dequeued.fetch_add(1, std::memory_order_relaxed);
        stats_.current_size.store(size_, std::memory_order_relaxed);

        lock.unlock();
        not_full_.notify_one();
        return item;
    }

    // Pop with blocking (respects closed state)
    std::optional<T> pop() {
        std::unique_lock lock(mutex_);

        not_empty_.wait(lock, [this] {
            return size_ > 0 || closed_;
        });

        if (size_ == 0) {
            return std::nullopt;  // Queue closed and empty
        }

        T item = std::move(buffer_[head_]);
        head_ = (head_ + 1) % capacity_;
        --size_;

        stats_.dequeued.fetch_add(1, std::memory_order_relaxed);
        stats_.current_size.store(size_, std::memory_order_relaxed);

        lock.unlock();
        not_full_.notify_one();
        return item;
    }

    // Pop with timeout
    template<typename Rep, typename Period>
    std::optional<T> popFor(std::chrono::duration<Rep, Period> timeout) {
        std::unique_lock lock(mutex_);

        if (!not_empty_.wait_for(lock, timeout, [this] {
            return size_ > 0 || closed_;
        })) {
            return std::nullopt;  // Timeout
        }

        if (size_ == 0) {
            return std::nullopt;
        }

        T item = std::move(buffer_[head_]);
        head_ = (head_ + 1) % capacity_;
        --size_;

        stats_.dequeued.fetch_add(1, std::memory_order_relaxed);
        stats_.current_size.store(size_, std::memory_order_relaxed);

        lock.unlock();
        not_full_.notify_one();
        return item;
    }

    // Pop multiple items at once (for batch processing)
    std::vector<T> popBatch(size_t max_count) {
        std::unique_lock lock(mutex_);

        std::vector<T> result;
        size_t count = std::min(max_count, size_);
        result.reserve(count);

        for (size_t i = 0; i < count; ++i) {
            result.push_back(std::move(buffer_[head_]));
            head_ = (head_ + 1) % capacity_;
        }
        size_ -= count;

        stats_.dequeued.fetch_add(count, std::memory_order_relaxed);
        stats_.current_size.store(size_, std::memory_order_relaxed);

        lock.unlock();
        if (count > 0) {
            not_full_.notify_all();
        }
        return result;
    }

    // Pop batch with timeout
    template<typename Rep, typename Period>
    std::vector<T> popBatchFor(size_t max_count,
                               std::chrono::duration<Rep, Period> timeout) {
        std::unique_lock lock(mutex_);

        if (!not_empty_.wait_for(lock, timeout, [this] {
            return size_ > 0 || closed_;
        })) {
            return {};  // Timeout
        }

        std::vector<T> result;
        size_t count = std::min(max_count, size_);
        result.reserve(count);

        for (size_t i = 0; i < count; ++i) {
            result.push_back(std::move(buffer_[head_]));
            head_ = (head_ + 1) % capacity_;
        }
        size_ -= count;

        stats_.dequeued.fetch_add(count, std::memory_order_relaxed);
        stats_.current_size.store(size_, std::memory_order_relaxed);

        lock.unlock();
        if (count > 0) {
            not_full_.notify_all();
        }
        return result;
    }

    // ========================================================================
    // Queue management
    // ========================================================================

    // Close the queue (no more items can be pushed)
    void close() {
        {
            std::lock_guard lock(mutex_);
            closed_ = true;
        }
        not_empty_.notify_all();
        not_full_.notify_all();
    }

    // Check if closed
    [[nodiscard]] bool isClosed() const {
        std::lock_guard lock(mutex_);
        return closed_;
    }

    // Clear all items
    void clear() {
        {
            std::lock_guard lock(mutex_);
            while (size_ > 0) {
                buffer_[head_] = T{};  // Destroy item
                head_ = (head_ + 1) % capacity_;
                --size_;
            }
            stats_.current_size.store(0, std::memory_order_relaxed);
        }
        // Wake up any blocked producers waiting for space
        not_full_.notify_all();
    }

    // ========================================================================
    // Queries
    // ========================================================================

    [[nodiscard]] size_t size() const {
        std::lock_guard lock(mutex_);
        return size_;
    }

    [[nodiscard]] size_t capacity() const noexcept {
        return capacity_;
    }

    [[nodiscard]] bool empty() const {
        std::lock_guard lock(mutex_);
        return size_ == 0;
    }

    [[nodiscard]] bool full() const {
        std::lock_guard lock(mutex_);
        return size_ >= capacity_;
    }

    [[nodiscard]] float fillRatio() const {
        std::lock_guard lock(mutex_);
        return static_cast<float>(size_) / static_cast<float>(capacity_);
    }

    [[nodiscard]] const QueueStats& stats() const noexcept {
        return stats_;
    }

    void resetStats() {
        stats_.reset();
    }

    // ========================================================================
    // Configuration
    // ========================================================================

    void setDropPolicy(DropPolicy policy) {
        std::lock_guard lock(mutex_);
        drop_policy_ = policy;
    }

    [[nodiscard]] DropPolicy dropPolicy() const {
        std::lock_guard lock(mutex_);
        return drop_policy_;
    }

private:
    // Called only while mutex is held
    void updatePeakSize() {
        // Use release ordering for current_size so readers see consistent state
        stats_.current_size.store(size_, std::memory_order_release);
        // Use acq_rel for CAS to ensure proper synchronization with readers
        size_t current_peak = stats_.peak_size.load(std::memory_order_acquire);
        while (size_ > current_peak &&
               !stats_.peak_size.compare_exchange_weak(current_peak, size_,
                   std::memory_order_acq_rel, std::memory_order_acquire)) {
            // Retry with updated current_peak
        }
    }

    size_t capacity_;
    DropPolicy drop_policy_;

    std::vector<T> buffer_;
    size_t head_;
    size_t tail_;
    size_t size_;
    bool closed_;

    mutable std::mutex mutex_;
    std::condition_variable not_empty_;
    std::condition_variable not_full_;

    QueueStats stats_;
};

} // namespace sentrix::queue
