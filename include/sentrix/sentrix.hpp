// SPDX-License-Identifier: MIT
// SENTRIX - Main Include Header

#pragma once

// Core
#include <sentrix/core/types.hpp>
#include <sentrix/core/error.hpp>
#include <sentrix/core/config.hpp>
#include <sentrix/core/transceiver.hpp>

// Codec
#include <sentrix/codec/fspec.hpp>
#include <sentrix/codec/data_item.hpp>
#include <sentrix/codec/codec_base.hpp>
#include <sentrix/codec/registry.hpp>
#include <sentrix/codec/codec_profile.hpp>
#include <sentrix/codec/custom_registry.hpp>
#include <sentrix/codec/codec_builder.hpp>

// Categories
#include <sentrix/codec/categories/cat007.hpp>
#include <sentrix/codec/categories/cat021.hpp>
#include <sentrix/codec/categories/cat048.hpp>
#include <sentrix/codec/categories/cat253.hpp>

// Framing
#include <sentrix/framing/frame.hpp>
#include <sentrix/framing/frame_assembler.hpp>
#include <sentrix/framing/frame_builder.hpp>

// Network
#include <sentrix/net/socket.hpp>
#include <sentrix/net/tcp_client.hpp>

// Utilities
#include <sentrix/utils/endian.hpp>
#include <sentrix/utils/bit_reader.hpp>
#include <sentrix/utils/bit_writer.hpp>

// Spec (Declarative Specification Loading)
#include <sentrix/spec/spec_types.hpp>
#include <sentrix/spec/spec_document.hpp>
#include <sentrix/spec/spec_loader.hpp>
#include <sentrix/spec/generic_codec.hpp>
#include <sentrix/spec/bundled_specs.hpp>

// Queue
#include <sentrix/queue/bounded_queue.hpp>

// Logging
#include <sentrix/logging/logger.hpp>

namespace sentrix {

// Register all built-in category codecs
inline void registerBuiltinCodecs() {
    auto& registry = codec::CategoryRegistry::instance();

    // Only register if not already registered
    if (!registry.hasCodec(cat(7))) {
        registry.registerCodec(std::make_unique<codec::cat007::Cat007Codec>());
    }
    if (!registry.hasCodec(cat(21))) {
        registry.registerCodec(std::make_unique<codec::cat021::Cat021Codec>());
    }
    if (!registry.hasCodec(cat(48))) {
        registry.registerCodec(std::make_unique<codec::cat048::Cat048Codec>());
    }
    if (!registry.hasCodec(cat(253))) {
        registry.registerCodec(std::make_unique<codec::cat253::Cat253Codec>());
    }
}

// Library initialization (call once at startup)
inline void initialize() {
    // Initialize socket subsystem (required on Windows)
    net::SocketInitializer::instance();

    // Register built-in codecs
    registerBuiltinCodecs();

    // Initialize logging with default console sink
    logging::Logger::instance().addSink(
        std::make_shared<logging::ConsoleSink>(true, true)
    );
}

// Library version
[[nodiscard]] inline std::string version() {
    return LibraryVersion::STRING;
}

} // namespace sentrix
