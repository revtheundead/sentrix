# SPDX-License-Identifier: MIT
# SENTRIX - ASTERIX Protocol Library

cmake_minimum_required(VERSION 3.20)

project(sentrix
    VERSION 1.0.0
    LANGUAGES CXX
    DESCRIPTION "SENTRIX - ASTERIX Protocol Library"
)

# ============================================================================
# Project Options
# ============================================================================

option(SENTRIX_BUILD_TESTS "Build unit and integration tests" ON)
option(SENTRIX_BUILD_EXAMPLES "Build example applications" ON)
option(SENTRIX_BUILD_SHARED "Build shared library instead of static" OFF)
option(SENTRIX_ENABLE_SANITIZERS "Enable ASan/UBSan in debug builds" OFF)

# ============================================================================
# C++ Standard
# ============================================================================

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ============================================================================
# Compiler Version Checks
# ============================================================================

# Check for std::format support (requires GCC 13+, Clang 14+, or MSVC 19.29+)
include(CheckCXXSourceCompiles)

set(CMAKE_REQUIRED_FLAGS "${CMAKE_CXX_FLAGS}")
if(CMAKE_CXX_STANDARD)
    set(CMAKE_REQUIRED_FLAGS "${CMAKE_REQUIRED_FLAGS} -std=c++${CMAKE_CXX_STANDARD}")
endif()

check_cxx_source_compiles("
    #include <format>
    #include <string>
    int main() {
        std::string s = std::format(\"Hello {}\", 42);
        return s.empty() ? 1 : 0;
    }
" SENTRIX_HAS_STD_FORMAT)

if(NOT SENTRIX_HAS_STD_FORMAT)
    message(FATAL_ERROR
        "std::format is required but not available with your compiler.\n"
        "This library requires:\n"
        "  - GCC 13 or later\n"
        "  - Clang 14 or later (with libc++)\n"
        "  - MSVC 19.29 or later (VS 2019 16.10+)\n"
        "\n"
        "On Ubuntu/Debian, you can install GCC 13 with:\n"
        "  sudo add-apt-repository ppa:ubuntu-toolchain-r/test\n"
        "  sudo apt update\n"
        "  sudo apt install g++-13\n"
        "  export CXX=g++-13\n"
    )
endif()

# ============================================================================
# Dependencies
# ============================================================================

include(FetchContent)

# ============================================================================
# Third-Party Dependencies
# ============================================================================
#
# Three modes of operation:
#   1. Pre-built (fastest): Set SENTRIX_THIRD_PARTY_PREFIX to pre-built install dir
#   2. Vendored (offline): Place sources in third_party/{json,pugixml}/
#   3. FetchContent (default): Downloads from internet at configure time
#

set(SENTRIX_THIRD_PARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
set(SENTRIX_THIRD_PARTY_PREFIX "" CACHE PATH "Path to pre-built third-party dependencies")

# Auto-detect pre-built install directory if not explicitly set
if(NOT SENTRIX_THIRD_PARTY_PREFIX AND EXISTS "${SENTRIX_THIRD_PARTY_DIR}/install/lib")
    set(SENTRIX_THIRD_PARTY_PREFIX "${SENTRIX_THIRD_PARTY_DIR}/install" CACHE PATH
        "Path to pre-built third-party dependencies" FORCE)
    message(STATUS "Auto-detected pre-built dependencies at: ${SENTRIX_THIRD_PARTY_PREFIX}")
endif()

# Mode 1: Pre-built dependencies
if(SENTRIX_THIRD_PARTY_PREFIX AND EXISTS "${SENTRIX_THIRD_PARTY_PREFIX}")
    message(STATUS "Using pre-built dependencies from: ${SENTRIX_THIRD_PARTY_PREFIX}")
    list(PREPEND CMAKE_PREFIX_PATH "${SENTRIX_THIRD_PARTY_PREFIX}")

    find_package(nlohmann_json REQUIRED)
    find_package(pugixml REQUIRED)

    set(SENTRIX_DEPS_PREBUILT TRUE)
else()
    set(SENTRIX_DEPS_PREBUILT FALSE)

    # Disable install for dependencies (they're private implementation details)
    set(JSON_Install OFF CACHE INTERNAL "")
    set(PUGIXML_INSTALL OFF CACHE INTERNAL "")

    # Mode 2: Vendored dependencies (offline builds)
    if(EXISTS "${SENTRIX_THIRD_PARTY_DIR}/json/CMakeLists.txt")
        message(STATUS "Using vendored nlohmann/json from third_party/json")
        add_subdirectory("${SENTRIX_THIRD_PARTY_DIR}/json" "${CMAKE_BINARY_DIR}/third_party/json")
    else()
        # Mode 3: FetchContent (requires network)
        FetchContent_Declare(
            json
            URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
            URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
        FetchContent_MakeAvailable(json)
    endif()

    if(EXISTS "${SENTRIX_THIRD_PARTY_DIR}/pugixml/CMakeLists.txt")
        message(STATUS "Using vendored pugixml from third_party/pugixml")
        add_subdirectory("${SENTRIX_THIRD_PARTY_DIR}/pugixml" "${CMAKE_BINARY_DIR}/third_party/pugixml")
    else()
        FetchContent_Declare(
            pugixml
            URL https://github.com/zeux/pugixml/releases/download/v1.14/pugixml-1.14.tar.gz
            URL_HASH SHA256=2f10e276870c64b1db6809050a75e11a897a8d7456c4be5c6b2e35a11168a015
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
        FetchContent_MakeAvailable(pugixml)
    endif()
endif()

# ============================================================================
# Compiler Warnings
# ============================================================================

add_library(sentrix_warnings INTERFACE)

if(MSVC)
    target_compile_options(sentrix_warnings INTERFACE
        /W4
        /permissive-
        /Zc:__cplusplus
        /Zc:preprocessor
        /utf-8
        # Treat warnings as errors in CI
        $<$<BOOL:$ENV{CI}>:/WX>
    )
else()
    target_compile_options(sentrix_warnings INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Wconversion
        -Wshadow
        -Wnon-virtual-dtor
        -Wold-style-cast
        -Wcast-align
        -Wunused
        -Woverloaded-virtual
        -Wformat=2
        -Wnull-dereference
        -Wdouble-promotion
        # Treat warnings as errors in CI
        $<$<BOOL:$ENV{CI}>:-Werror>
    )

    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(sentrix_warnings INTERFACE
            -Wduplicated-cond
            -Wduplicated-branches
            -Wlogical-op
        )
    endif()
endif()

# ============================================================================
# Sanitizers (optional)
# ============================================================================

add_library(sentrix_sanitizers INTERFACE)

if(SENTRIX_ENABLE_SANITIZERS AND NOT MSVC)
    target_compile_options(sentrix_sanitizers INTERFACE
        $<$<CONFIG:Debug>:-fsanitize=address,undefined>
        $<$<CONFIG:Debug>:-fno-omit-frame-pointer>
    )
    target_link_options(sentrix_sanitizers INTERFACE
        $<$<CONFIG:Debug>:-fsanitize=address,undefined>
    )
endif()

# ============================================================================
# Source Files
# ============================================================================

set(SENTRIX_HEADERS
    include/sentrix/sentrix.hpp
    include/sentrix/core/types.hpp
    include/sentrix/core/error.hpp
    include/sentrix/core/config.hpp
    include/sentrix/core/transceiver.hpp
    include/sentrix/core/atomic_stats.hpp
    include/sentrix/core/peer_id.hpp
    include/sentrix/core/peer_connection.hpp
    include/sentrix/codec/fspec.hpp
    include/sentrix/codec/condition.hpp
    include/sentrix/codec/data_item.hpp
    include/sentrix/codec/codec_base.hpp
    include/sentrix/codec/registry.hpp
    include/sentrix/codec/codec_profile.hpp
    include/sentrix/codec/custom_registry.hpp
    include/sentrix/codec/codec_builder.hpp
    include/sentrix/codec/codec_cache.hpp
    include/sentrix/codec/field_id.hpp
    include/sentrix/codec/peer_codec_manager.hpp
    include/sentrix/codec/categories/cat007.hpp
    include/sentrix/codec/categories/cat021.hpp
    include/sentrix/codec/categories/cat048.hpp
    include/sentrix/codec/categories/cat253.hpp
    include/sentrix/framing/frame.hpp
    include/sentrix/framing/frame_assembler.hpp
    include/sentrix/framing/frame_builder.hpp
    include/sentrix/net/socket.hpp
    include/sentrix/net/tcp_client.hpp
    include/sentrix/net/tcp_server.hpp
    include/sentrix/queue/bounded_queue.hpp
    include/sentrix/logging/logger.hpp
    include/sentrix/utils/endian.hpp
    include/sentrix/utils/bit_reader.hpp
    include/sentrix/utils/bit_writer.hpp
    include/sentrix/spec/spec_types.hpp
    include/sentrix/spec/spec_document.hpp
    include/sentrix/spec/spec_loader.hpp
    include/sentrix/spec/generic_codec.hpp
    include/sentrix/spec/bundled_specs.hpp
    include/sentrix/spec/condition_evaluator.hpp
    include/sentrix/spec/spec_validator.hpp
)

set(SENTRIX_SOURCES
    src/core/types.cpp
    src/core/error.cpp
    src/core/transceiver.cpp
    src/core/peer_id.cpp
    src/core/peer_connection.cpp
    src/codec/fspec.cpp
    src/codec/condition.cpp
    src/codec/data_item.cpp
    src/codec/codec_base.cpp
    src/codec/registry.cpp
    src/codec/codec_profile.cpp
    src/codec/custom_registry.cpp
    src/codec/codec_builder.cpp
    src/codec/peer_codec_manager.cpp
    src/codec/categories/cat007.cpp
    src/codec/categories/cat021.cpp
    src/codec/categories/cat048.cpp
    src/codec/categories/cat253.cpp
    src/framing/frame_assembler.cpp
    src/framing/frame_builder.cpp
    src/net/socket.cpp
    src/net/tcp_client.cpp
    src/net/tcp_server.cpp
    src/logging/logger.cpp
    src/spec/spec_document.cpp
    src/spec/spec_loader.cpp
    src/spec/json_parser.cpp
    src/spec/xml_parser.cpp
    src/spec/generic_codec.cpp
    src/spec/bundled_specs.cpp
    src/spec/condition_evaluator.cpp
    src/spec/spec_validator.cpp
)

# ============================================================================
# Main Library Target
# ============================================================================

if(SENTRIX_BUILD_SHARED)
    add_library(sentrix SHARED ${SENTRIX_SOURCES} ${SENTRIX_HEADERS})
    set_target_properties(sentrix PROPERTIES
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
    )
else()
    add_library(sentrix STATIC ${SENTRIX_SOURCES} ${SENTRIX_HEADERS})
endif()

add_library(sentrix::sentrix ALIAS sentrix)

target_include_directories(sentrix
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(sentrix
    PRIVATE
        sentrix_warnings
        sentrix_sanitizers
)

# Link third-party dependencies (different handling for pre-built vs source-built)
if(SENTRIX_DEPS_PREBUILT)
    target_link_libraries(sentrix PRIVATE nlohmann_json::nlohmann_json pugixml::pugixml)
else()
    target_link_libraries(sentrix PRIVATE
        $<BUILD_INTERFACE:nlohmann_json::nlohmann_json>
        $<BUILD_INTERFACE:pugixml::pugixml>
    )
endif()

target_compile_features(sentrix PUBLIC cxx_std_23)

# Platform-specific dependencies
if(WIN32)
    target_link_libraries(sentrix PUBLIC ws2_32)
else()
    # Linux/Unix: pthread for threading
    find_package(Threads REQUIRED)
    target_link_libraries(sentrix PUBLIC Threads::Threads)
endif()

# ============================================================================
# Tests
# ============================================================================

if(SENTRIX_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ============================================================================
# Examples
# ============================================================================

if(SENTRIX_BUILD_EXAMPLES)
    add_executable(simple_receiver examples/simple_receiver.cpp)
    target_link_libraries(simple_receiver PRIVATE sentrix::sentrix)
    target_compile_features(simple_receiver PRIVATE cxx_std_23)

    add_executable(demo_transceiver examples/demo_transceiver.cpp)
    target_link_libraries(demo_transceiver PRIVATE sentrix::sentrix)
    target_compile_features(demo_transceiver PRIVATE cxx_std_23)

    add_executable(sentrix_simulator sim/sentrix_simulator.cpp)
    target_link_libraries(sentrix_simulator PRIVATE sentrix::sentrix)
    target_compile_features(sentrix_simulator PRIVATE cxx_std_23)
    if(WIN32)
        target_link_libraries(sentrix_simulator PRIVATE ws2_32)
    endif()
endif()

# ============================================================================
# Installation
# ============================================================================

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS sentrix sentrix_warnings sentrix_sanitizers
    EXPORT sentrix-targets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(DIRECTORY include/sentrix
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(EXPORT sentrix-targets
    FILE sentrix-targets.cmake
    NAMESPACE sentrix::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/sentrix
)

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/sentrix-config.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/sentrix-config.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/sentrix
)

write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/sentrix-config-version.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/sentrix-config.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/sentrix-config-version.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/sentrix
)

# ============================================================================
# Package Info
# ============================================================================

message(STATUS "")
message(STATUS "SENTRIX Configuration:")
message(STATUS "  Version:        ${PROJECT_VERSION}")
message(STATUS "  Build type:     ${CMAKE_BUILD_TYPE}")
message(STATUS "  Build tests:    ${SENTRIX_BUILD_TESTS}")
message(STATUS "  Build examples: ${SENTRIX_BUILD_EXAMPLES}")
message(STATUS "  Shared lib:     ${SENTRIX_BUILD_SHARED}")
message(STATUS "  Sanitizers:     ${SENTRIX_ENABLE_SANITIZERS}")
message(STATUS "")
