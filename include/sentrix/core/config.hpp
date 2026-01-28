// SPDX-License-Identifier: MIT
// SENTRIX - Configuration

#pragma once

#include <sentrix/core/types.hpp>
#include <sentrix/queue/bounded_queue.hpp>
#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace sentrix {

// ============================================================================
// Library Version Information
// ============================================================================

struct LibraryVersion {
    static constexpr int MAJOR = 1;
    static constexpr int MINOR = 0;
    static constexpr int PATCH = 0;
    static constexpr const char* STRING = "1.0.0";
    static constexpr const char* NAME = "sentrix";
};

// ============================================================================
// Default Configuration Values
// ============================================================================

namespace defaults {

// Network
constexpr uint16_t kDefaultPort = 8600;
constexpr auto kConnectTimeout = std::chrono::milliseconds{5000};
constexpr auto kReadTimeout = std::chrono::milliseconds{1000};
constexpr auto kWriteTimeout = std::chrono::milliseconds{1000};

// Reconnection
constexpr auto kReconnectInitialDelay = std::chrono::milliseconds{1000};
constexpr auto kReconnectMaxDelay = std::chrono::milliseconds{60000};
constexpr double kReconnectBackoffMultiplier = 2.0;
constexpr double kReconnectJitter = 0.1;

// Queues
constexpr size_t kReceiveQueueCapacity = 4096;
constexpr size_t kTransmitQueueCapacity = 1024;
constexpr auto kDefaultDropPolicy = queue::DropPolicy::DropOldest;

// Buffers
constexpr size_t kReceiveBufferSize = 8192;
constexpr size_t kSendBufferSize = 8192;
constexpr size_t kFrameAssemblerCapacity = 16384;

// Limits
constexpr size_t kMaxFrameSize = 65535;
constexpr size_t kMinFrameSize = 3;
constexpr size_t kMaxFspecOctets = 8;

} // namespace defaults

} // namespace sentrix
