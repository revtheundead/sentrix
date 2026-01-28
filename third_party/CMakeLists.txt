# SPDX-License-Identifier: MIT
# SENTRIX - Third Party Dependencies (Standalone Build)
#
# This allows pre-building dependencies separately from the main project.
#
# Usage:
#   cd third_party
#   cmake -B build -DCMAKE_INSTALL_PREFIX=install
#   cmake --build build --config Release
#   cmake --install build --config Release
#
# Then build the main project with:
#   cd ..
#   cmake -B build -DSENTRIX_THIRD_PARTY_PREFIX=third_party/install
#   cmake --build build

cmake_minimum_required(VERSION 3.20)
project(sentrix_third_party LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Default install prefix to ./install if not specified
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "${CMAKE_CURRENT_SOURCE_DIR}/install" CACHE PATH "Install prefix" FORCE)
endif()

message(STATUS "Third-party dependencies will be installed to: ${CMAKE_INSTALL_PREFIX}")

# ============================================================================
# nlohmann/json
# ============================================================================

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/json/CMakeLists.txt")
    message(STATUS "Building nlohmann/json")
    set(JSON_Install ON CACHE BOOL "" FORCE)
    set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
    add_subdirectory(json)
else()
    message(WARNING "json/ directory not found - run the vendor script first")
endif()

# ============================================================================
# pugixml
# ============================================================================

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/pugixml/CMakeLists.txt")
    message(STATUS "Building pugixml")
    set(PUGIXML_INSTALL ON CACHE BOOL "" FORCE)
    set(PUGIXML_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    add_subdirectory(pugixml)
else()
    message(WARNING "pugixml/ directory not found - run the vendor script first")
endif()

# ============================================================================
# Catch2
# ============================================================================
# Note: Catch2 is NOT pre-built here because its CMake install rules don't work
# reliably as a subdirectory. Instead, Catch2 is built from vendored source
# directly by the main project's tests/CMakeLists.txt.
#
# The Catch2 sources should still be placed in third_party/Catch2/ for offline
# builds - they just won't be pre-compiled here.

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Catch2/CMakeLists.txt")
    message(STATUS "Note: Catch2/ directory not found - tests will use FetchContent")
    message(STATUS "      Run the vendor script to enable offline builds")
endif()
