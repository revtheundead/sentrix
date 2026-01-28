// SPDX-License-Identifier: MIT
// SENTRIX - Peer Identification Implementation

#include <sentrix/core/peer_id.hpp>
#include <format>

namespace sentrix {

// Initialize the global counter
std::atomic<uint64_t> PeerId::next_id_{1};

PeerId PeerId::generate(std::string_view endpoint) {
    uint64_t id = next_id_.fetch_add(1, std::memory_order_relaxed);

    std::string name;
    std::string endpoint_str;

    if (endpoint.empty()) {
        name = std::format("peer-{}", id);
        endpoint_str = "unknown";
    } else {
        name = std::format("accepted-{}", endpoint);
        endpoint_str = std::string(endpoint);
    }

    return PeerId(id, std::move(name), std::move(endpoint_str));
}

PeerId PeerId::fromConfig(std::string_view name, std::string_view host, uint16_t port) {
    uint64_t id = next_id_.fetch_add(1, std::memory_order_relaxed);

    std::string endpoint = std::format("{}:{}", host, port);

    return PeerId(id, std::string(name), std::move(endpoint));
}

} // namespace sentrix
