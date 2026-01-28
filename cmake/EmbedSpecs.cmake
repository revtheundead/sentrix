# SPDX-License-Identifier: MIT
# SENTRIX - CMake Script for Embedding ASTERIX Specifications
#
# This module provides functions for embedding JSON/XML spec files as C++ string
# literals at compile time, enabling offline operation without external files.
#
# Usage:
#   include(cmake/EmbedSpecs.cmake)
#   embed_asterix_specs(sentrix "${CMAKE_SOURCE_DIR}/specs/asterix")
#

# Convert a file to a C++ raw string literal
# Creates a .inl file with the content as a constexpr string_view
function(file_to_string_literal INPUT_FILE OUTPUT_FILE VAR_NAME)
    # Read the file content
    file(READ "${INPUT_FILE}" FILE_CONTENT)

    # Escape backslashes and quotes for C++ string
    # Using raw string literal R"delim(...)delim" to avoid most escaping
    string(REGEX REPLACE ")sentrix_spec\"" ")sentrix_spec_\")sentrix_spec\"" FILE_CONTENT "${FILE_CONTENT}")

    # Write the C++ header with the string literal
    file(WRITE "${OUTPUT_FILE}"
        "// Auto-generated from ${INPUT_FILE}\n"
        "// Do not edit manually\n"
        "\n"
        "namespace sentrix::spec::bundled {\n"
        "\n"
        "inline constexpr std::string_view ${VAR_NAME}_json = R\"sentrix_spec(\n"
        "${FILE_CONTENT}\n"
        ")sentrix_spec\";\n"
        "\n"
        "} // namespace sentrix::spec::bundled\n"
    )
endfunction()

# Parse category and version from filename like "cat021_2.6.json"
function(parse_spec_filename FILENAME OUT_CATEGORY OUT_MAJOR OUT_MINOR)
    # Extract category number (e.g., "021" from "cat021_2.6.json")
    string(REGEX MATCH "cat([0-9]+)" _CAT_MATCH "${FILENAME}")
    if(_CAT_MATCH)
        string(REGEX REPLACE "cat([0-9]+)" "\\1" _CAT_NUM "${_CAT_MATCH}")
        # Remove leading zeros
        math(EXPR _CAT_NUM "${_CAT_NUM}")
        set(${OUT_CATEGORY} ${_CAT_NUM} PARENT_SCOPE)
    else()
        set(${OUT_CATEGORY} "0" PARENT_SCOPE)
    endif()

    # Extract version (e.g., "2.6" from "cat021_2.6.json")
    string(REGEX MATCH "_([0-9]+)\\.([0-9]+)" _VER_MATCH "${FILENAME}")
    if(_VER_MATCH)
        string(REGEX REPLACE "_([0-9]+)\\.([0-9]+)" "\\1" _MAJOR "${_VER_MATCH}")
        string(REGEX REPLACE "_([0-9]+)\\.([0-9]+)" "\\2" _MINOR "${_VER_MATCH}")
        set(${OUT_MAJOR} ${_MAJOR} PARENT_SCOPE)
        set(${OUT_MINOR} ${_MINOR} PARENT_SCOPE)
    else()
        set(${OUT_MAJOR} "0" PARENT_SCOPE)
        set(${OUT_MINOR} "0" PARENT_SCOPE)
    endif()
endfunction()

# Main function to embed all specs from a directory
function(embed_asterix_specs TARGET SPEC_DIR)
    if(NOT EXISTS "${SPEC_DIR}")
        message(STATUS "Spec directory ${SPEC_DIR} does not exist, skipping embedding")
        return()
    endif()

    set(OUTPUT_DIR "${CMAKE_BINARY_DIR}/generated/bundled")
    file(MAKE_DIRECTORY "${OUTPUT_DIR}")

    # Find all JSON and XML spec files
    file(GLOB SPEC_FILES
        "${SPEC_DIR}/*.json"
        "${SPEC_DIR}/*.xml"
    )

    if(NOT SPEC_FILES)
        message(STATUS "No spec files found in ${SPEC_DIR}")
        return()
    endif()

    set(GENERATED_FILES)
    set(SPEC_ENTRIES)

    foreach(SPEC_FILE ${SPEC_FILES})
        get_filename_component(SPEC_NAME "${SPEC_FILE}" NAME_WE)
        get_filename_component(SPEC_EXT "${SPEC_FILE}" EXT)

        # Convert to lowercase and sanitize for C++ identifier
        string(TOLOWER "${SPEC_NAME}" SAFE_NAME)
        string(REGEX REPLACE "[^a-z0-9_]" "_" SAFE_NAME "${SAFE_NAME}")

        set(OUTPUT_FILE "${OUTPUT_DIR}/${SAFE_NAME}.inl")

        # Generate the .inl file at configure time (for simplicity)
        # For large projects, use add_custom_command for incremental builds
        file_to_string_literal("${SPEC_FILE}" "${OUTPUT_FILE}" "${SAFE_NAME}")

        list(APPEND GENERATED_FILES "${OUTPUT_FILE}")

        # Parse category and version from filename
        parse_spec_filename("${SPEC_NAME}" CAT_NUM VER_MAJOR VER_MINOR)

        # Determine format
        if("${SPEC_EXT}" STREQUAL ".xml")
            set(FORMAT "SpecFormat::AsterixXml")
        else()
            set(FORMAT "SpecFormat::AsterixJson")
        endif()

        # Add entry to the registry
        string(APPEND SPEC_ENTRIES
            "    { cat(${CAT_NUM}), {${VER_MAJOR}, ${VER_MINOR}}, bundled::${SAFE_NAME}_json, ${FORMAT} },\n"
        )

        message(STATUS "Embedding spec: ${SPEC_NAME} (CAT${CAT_NUM} v${VER_MAJOR}.${VER_MINOR})")
    endforeach()

    # Generate the bundled spec index
    set(INDEX_FILE "${OUTPUT_DIR}/bundled_index.hpp")
    file(WRITE "${INDEX_FILE}"
        "// Auto-generated bundled spec index\n"
        "// Do not edit manually\n"
        "\n"
        "#pragma once\n"
        "\n"
        "#include <sentrix/spec/bundled_specs.hpp>\n"
        "#include <array>\n"
        "\n"
    )

    # Include all generated .inl files
    foreach(GENERATED_FILE ${GENERATED_FILES})
        get_filename_component(INL_NAME "${GENERATED_FILE}" NAME)
        file(APPEND "${INDEX_FILE}" "#include \"${INL_NAME}\"\n")
    endforeach()

    # Count specs
    list(LENGTH GENERATED_FILES SPEC_COUNT)

    file(APPEND "${INDEX_FILE}"
        "\n"
        "namespace sentrix::spec {\n"
        "\n"
        "inline constexpr std::array<BundledSpecEntry, ${SPEC_COUNT}> kGeneratedBundledSpecs = {{\n"
        "${SPEC_ENTRIES}"
        "}};\n"
        "\n"
        "} // namespace sentrix::spec\n"
    )

    list(APPEND GENERATED_FILES "${INDEX_FILE}")

    # Add generated files to target
    target_sources(${TARGET} PRIVATE ${GENERATED_FILES})
    target_include_directories(${TARGET} PRIVATE "${OUTPUT_DIR}")
endfunction()

# Convenience function to download a spec from asterix-specs
function(download_asterix_spec CATEGORY VERSION OUTPUT_DIR)
    set(URL "https://zoranbosnjak.github.io/asterix-specs/specs/cat${CATEGORY}/cats/cat${VERSION}/definition.json")
    string(REPLACE "." "_" VERSION_UNDERSCORE "${VERSION}")
    set(OUTPUT_FILE "${OUTPUT_DIR}/cat${CATEGORY}_${VERSION_UNDERSCORE}.json")

    if(NOT EXISTS "${OUTPUT_FILE}")
        message(STATUS "Downloading CAT${CATEGORY} v${VERSION}...")
        file(DOWNLOAD "${URL}" "${OUTPUT_FILE}"
            STATUS DOWNLOAD_STATUS
            TIMEOUT 30
        )
        list(GET DOWNLOAD_STATUS 0 STATUS_CODE)
        if(NOT STATUS_CODE EQUAL 0)
            message(WARNING "Failed to download ${URL}")
            file(REMOVE "${OUTPUT_FILE}")
        endif()
    endif()
endfunction()
