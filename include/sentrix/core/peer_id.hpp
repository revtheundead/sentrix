// SPDX-License-Identifier: MIT
// SENTRIX - Peer Identification

#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace sentrix {

// ============================================================================
// PeerId: Unique identifier for a peer connection
//
// Each connection gets a unique PeerId, even if connecting to the same
// endpoint multiple times. Named peers from config get consistent IDs.
// ============================================================================

class PeerId {
public:
    // Default constructor (creates invalid/empty peer id)
    PeerId() = default;

    // Generate a unique PeerId for accepted connections
    [[nodiscard]] static PeerId generate(std::string_view endpoint = "");

    // Create PeerId from configuration (name, host, port)
    [[nodiscard]] static PeerId fromConfig(std::string_view name,
                                            std::string_view host,
                                            uint16_t port);

    // Get the unique numeric value
    [[nodiscard]] uint64_t value() const noexcept { return value_; }

    // Get the peer name (from config or auto-generated)
    [[nodiscard]] const std::string& name() const noexcept { return name_; }

    // Get the endpoint string ("host:port")
    [[nodiscard]] const std::string& endpoint() const noexcept { return endpoint_; }

    // Check if this is a valid peer id
    [[nodiscard]] bool isValid() const noexcept { return value_ != 0; }

    // Comparison operators
    bool operator==(const PeerId& other) const noexcept {
        return value_ == other.value_;
    }

    bool operator!=(const PeerId& other) const noexcept {
        return value_ != other.value_;
    }

    bool operator<(const PeerId& other) const noexcept {
        return value_ < other.value_;
    }

    // Hash value for use in unordered containers
    [[nodiscard]] size_t hash() const noexcept {
        return std::hash<uint64_t>{}(value_);
    }

private:
    PeerId(uint64_t value, std::string name, std::string endpoint)
        : value_(value), name_(std::move(name)), endpoint_(std::move(endpoint)) {}

    uint64_t value_ = 0;
    std::string name_;
    std::string endpoint_;

    // Global counter for generating unique IDs
    static std::atomic<uint64_t> next_id_;
};

// ============================================================================
// PeerIdHash: Hash function object for use with unordered containers
// ============================================================================

struct PeerIdHash {
    size_t operator()(const PeerId& id) const noexcept {
        return id.hash();
    }
};

} // namespace sentrix
