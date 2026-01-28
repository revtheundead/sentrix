#!/bin/bash
# SPDX-License-Identifier: MIT
# SENTRIX - Linux Build Script

set -e

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

echo -e "${GREEN}SENTRIX Build Script${NC}"
echo "===================="

# Get script directory and project root
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

# Default options
BUILD_TYPE="${BUILD_TYPE:-Release}"
BUILD_DIR="${BUILD_DIR:-$PROJECT_ROOT/build}"
BUILD_TESTS="${BUILD_TESTS:-ON}"
BUILD_EXAMPLES="${BUILD_EXAMPLES:-ON}"
BUILD_SHARED="${BUILD_SHARED:-OFF}"
ENABLE_SANITIZERS="${ENABLE_SANITIZERS:-OFF}"
JOBS="${JOBS:-$(nproc)}"

# Parse arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        --debug)
            BUILD_TYPE="Debug"
            shift
            ;;
        --release)
            BUILD_TYPE="Release"
            shift
            ;;
        --no-tests)
            BUILD_TESTS="OFF"
            shift
            ;;
        --no-examples)
            BUILD_EXAMPLES="OFF"
            shift
            ;;
        --shared)
            BUILD_SHARED="ON"
            shift
            ;;
        --sanitizers)
            ENABLE_SANITIZERS="ON"
            BUILD_TYPE="Debug"
            shift
            ;;
        --clean)
            echo -e "${YELLOW}Cleaning build directory...${NC}"
            rm -rf "$BUILD_DIR"
            shift
            ;;
        --jobs|-j)
            JOBS="$2"
            shift 2
            ;;
        --help|-h)
            echo "Usage: $0 [options]"
            echo ""
            echo "Options:"
            echo "  --debug         Build in Debug mode"
            echo "  --release       Build in Release mode (default)"
            echo "  --no-tests      Disable building tests"
            echo "  --no-examples   Disable building examples"
            echo "  --shared        Build shared library instead of static"
            echo "  --sanitizers    Enable AddressSanitizer and UBSan (implies --debug)"
            echo "  --clean         Clean build directory before building"
            echo "  --jobs|-j N     Use N parallel jobs (default: $(nproc))"
            echo "  --help|-h       Show this help message"
            echo ""
            echo "Environment variables:"
            echo "  CXX             C++ compiler to use"
            echo "  BUILD_TYPE      Build type (Debug/Release)"
            echo "  BUILD_DIR       Build directory"
            exit 0
            ;;
        *)
            echo -e "${RED}Unknown option: $1${NC}"
            exit 1
            ;;
    esac
done

# Check for required tools
check_command() {
    if ! command -v "$1" &> /dev/null; then
        echo -e "${RED}Error: $1 is required but not installed.${NC}"
        exit 1
    fi
}

check_command cmake
check_command make

# Check compiler
if [ -z "$CXX" ]; then
    # Try to find a suitable compiler
    if command -v g++-13 &> /dev/null; then
        export CXX=g++-13
    elif command -v g++-14 &> /dev/null; then
        export CXX=g++-14
    elif command -v clang++-14 &> /dev/null; then
        export CXX=clang++-14
    elif command -v clang++-15 &> /dev/null; then
        export CXX=clang++-15
    elif command -v g++ &> /dev/null; then
        export CXX=g++
    else
        echo -e "${RED}Error: No C++ compiler found.${NC}"
        exit 1
    fi
fi

# Check compiler version
echo -e "${YELLOW}Checking compiler...${NC}"
COMPILER_VERSION=$($CXX --version | head -n1)
echo "Using: $COMPILER_VERSION"

# Check for GCC version (need 13+ for std::format)
if [[ "$CXX" == *"g++"* ]]; then
    GCC_VERSION=$($CXX -dumpversion | cut -d. -f1)
    if [ "$GCC_VERSION" -lt 13 ]; then
        echo -e "${RED}Error: GCC 13 or later is required for std::format support.${NC}"
        echo "Current version: $GCC_VERSION"
        echo ""
        echo "To install GCC 13 on Ubuntu/Debian:"
        echo "  sudo add-apt-repository ppa:ubuntu-toolchain-r/test"
        echo "  sudo apt update"
        echo "  sudo apt install g++-13"
        echo "  export CXX=g++-13"
        exit 1
    fi
fi

# Create build directory
echo -e "${YELLOW}Creating build directory...${NC}"
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

# Configure
echo -e "${YELLOW}Configuring project...${NC}"
echo "  Build type:     $BUILD_TYPE"
echo "  Build tests:    $BUILD_TESTS"
echo "  Build examples: $BUILD_EXAMPLES"
echo "  Shared lib:     $BUILD_SHARED"
echo "  Sanitizers:     $ENABLE_SANITIZERS"
echo ""

cmake "$PROJECT_ROOT" \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DCMAKE_CXX_COMPILER="$CXX" \
    -DSENTRIX_BUILD_TESTS="$BUILD_TESTS" \
    -DSENTRIX_BUILD_EXAMPLES="$BUILD_EXAMPLES" \
    -DSENTRIX_BUILD_SHARED="$BUILD_SHARED" \
    -DSENTRIX_ENABLE_SANITIZERS="$ENABLE_SANITIZERS"

# Build
echo ""
echo -e "${YELLOW}Building with $JOBS parallel jobs...${NC}"
make -j"$JOBS"

# Done
echo ""
echo -e "${GREEN}Build completed successfully!${NC}"
echo ""
echo "Library: $BUILD_DIR/libsentrix.a"
if [ "$BUILD_TESTS" = "ON" ]; then
    echo "Tests:   $BUILD_DIR/tests/"
fi
if [ "$BUILD_EXAMPLES" = "ON" ]; then
    echo "Example: $BUILD_DIR/simple_receiver"
fi
echo ""
echo "To run tests: cd $BUILD_DIR && ctest --output-on-failure"
