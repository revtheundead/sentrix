# SPDX-License-Identifier: MIT
# SENTRIX - Test Configuration

include(FetchContent)

# ============================================================================
# Catch2 Test Framework
# ============================================================================
# Note: Catch2 is always built from source (vendored or FetchContent) because
# its CMake install rules don't work reliably as a subdirectory. This is fine
# since Catch2 builds in parallel with the main library.

set(SENTRIX_THIRD_PARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../third_party")

# Mode 1: Vendored Catch2 (preferred for offline builds)
if(EXISTS "${SENTRIX_THIRD_PARTY_DIR}/Catch2/CMakeLists.txt")
    message(STATUS "Using vendored Catch2 from third_party/Catch2")
    add_subdirectory("${SENTRIX_THIRD_PARTY_DIR}/Catch2" "${CMAKE_BINARY_DIR}/third_party/Catch2")
    set(catch2_SOURCE_DIR "${SENTRIX_THIRD_PARTY_DIR}/Catch2")
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
# Mode 3: FetchContent
else()
    FetchContent_Declare(
        Catch2
        URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.5.0.tar.gz
        URL_HASH SHA256=f6d4f8d78a9b59ec72a81e52a5a0bbd6083db8d7a32e073d4c954703f7564a15
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
endif()
include(CTest)
include(Catch)

# ============================================================================
# Unit Tests
# ============================================================================

add_executable(sentrix_unit_tests
    unit/test_bit_reader.cpp
    unit/test_fspec.cpp
    unit/test_framing.cpp
    unit/test_bounded_queue.cpp
    unit/test_field_id.cpp
    unit/test_atomic_stats.cpp
    unit/test_codec_cache.cpp
    unit/test_codec_profile.cpp
    unit/test_custom_registry.cpp
    unit/test_peer_codec_manager.cpp
    unit/test_codec_builder.cpp
    unit/test_conditional_codec.cpp
    unit/test_data_items.cpp
    unit/test_category_codecs.cpp
    unit/test_spec_loader.cpp
    unit/test_generic_codec.cpp
    unit/test_parser_common.cpp
    unit/test_codec_defs.cpp
    unit/test_conditional_variations.cpp
    unit/test_field_encoding.cpp
    unit/test_spec_validation.cpp
    unit/test_decode_warnings.cpp
    unit/test_nested_compound.cpp
    unit/test_compound_size.cpp
    unit/test_category_handlers.cpp
    unit/test_message_filtering.cpp
    unit/test_transceiver_threading.cpp
    unit/test_error_paths.cpp
    unit/test_performance.cpp
    unit/test_bundled_specs.cpp
    unit/test_multi_peer_transceiver.cpp
)

target_link_libraries(sentrix_unit_tests
    PRIVATE
        sentrix::sentrix
        Catch2::Catch2WithMain
)

target_compile_features(sentrix_unit_tests PRIVATE cxx_std_20)

catch_discover_tests(sentrix_unit_tests)

# ============================================================================
# Integration Tests
# ============================================================================

add_executable(sentrix_integration_tests
    integration/test_roundtrip.cpp
    integration/test_use_cases.cpp
    integration/test_spec_roundtrip.cpp
    integration/test_extensive_xml.cpp
    integration/test_json_parser.cpp
    integration/test_field_roundtrip.cpp
    integration/test_tcp_communication.cpp
    integration/test_message_builder_comprehensive.cpp
    integration/test_tcp_server.cpp
)

target_link_libraries(sentrix_integration_tests
    PRIVATE
        sentrix::sentrix
        Catch2::Catch2WithMain
)

target_compile_features(sentrix_integration_tests PRIVATE cxx_std_20)

catch_discover_tests(sentrix_integration_tests)

# ============================================================================
# Test Data Directory
# ============================================================================

# Copy test data files to build directory
file(GLOB TEST_DATA_FILES "${CMAKE_CURRENT_SOURCE_DIR}/data/*")
file(COPY ${TEST_DATA_FILES} DESTINATION ${CMAKE_CURRENT_BINARY_DIR}/data)

# Make test data path available to tests
target_compile_definitions(sentrix_unit_tests PRIVATE
    TEST_DATA_DIR="${CMAKE_CURRENT_BINARY_DIR}/data"
)

target_compile_definitions(sentrix_integration_tests PRIVATE
    TEST_DATA_DIR="${CMAKE_CURRENT_BINARY_DIR}/data"
)

# ============================================================================
# Fuzzing (optional, requires libFuzzer)
# ============================================================================

option(SENTRIX_BUILD_FUZZ_TESTS "Build fuzz tests (requires clang)" OFF)

if(SENTRIX_BUILD_FUZZ_TESTS AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    add_executable(fuzz_frame_parser
        fuzz/fuzz_frame_parser.cpp
    )

    target_link_libraries(fuzz_frame_parser
        PRIVATE
            sentrix::sentrix
    )

    target_compile_options(fuzz_frame_parser PRIVATE
        -fsanitize=fuzzer,address,undefined
        -fno-omit-frame-pointer
    )

    target_link_options(fuzz_frame_parser PRIVATE
        -fsanitize=fuzzer,address,undefined
    )
endif()
