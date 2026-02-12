#!/bin/bash
# Build script for macOS TTS SDK
# This script builds a universal binary (x86_64 + arm64) for macOS

set -e  # Exit on error

echo "=========================================="
echo "Building DirectAI TTS SDK for macOS"
echo "=========================================="

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# Check if we're on macOS
if [[ "$OSTYPE" != "darwin"* ]]; then
    echo -e "${RED}Error: This script must be run on macOS${NC}"
    exit 1
fi

# Check for CMake
if ! command -v cmake &> /dev/null; then
    echo -e "${RED}Error: CMake is not installed. Install it with: brew install cmake${NC}"
    exit 1
fi

# Build directory
BUILD_DIR="build-macos"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

cd "$SCRIPT_DIR"

# Clean previous build
if [ -d "$BUILD_DIR" ]; then
    echo -e "${YELLOW}Cleaning previous build...${NC}"
    rm -rf "$BUILD_DIR"
fi

# Create build directory
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

# Configure CMake for universal binary
echo -e "${GREEN}Configuring CMake for macOS (universal binary)...${NC}"
cmake .. \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="x86_64;arm64" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15

# Build
echo -e "${GREEN}Building...${NC}"
cmake --build . --config Release -j$(sysctl -n hw.ncpu)

# Check if build succeeded
if [ $? -eq 0 ]; then
    echo -e "${GREEN}=========================================="
    echo "Build successful!"
    echo "==========================================${NC}"
    
    # Find the built library
    if [ -f "libDirectAItts.dylib" ]; then
        LIB_PATH="libDirectAItts.dylib"
    elif [ -f "Release/libDirectAItts.dylib" ]; then
        LIB_PATH="Release/libDirectAItts.dylib"
    else
        echo -e "${YELLOW}Warning: Could not find built library${NC}"
        exit 1
    fi
    
    # Verify architectures
    echo -e "${GREEN}Verifying architectures...${NC}"
    lipo -info "$LIB_PATH"
    
    # Show library dependencies
    echo -e "${GREEN}Library dependencies:${NC}"
    otool -L "$LIB_PATH"
    
    echo -e "${GREEN}=========================================="
    echo "Library location: $SCRIPT_DIR/$BUILD_DIR/$LIB_PATH"
    echo "==========================================${NC}"
else
    echo -e "${RED}=========================================="
    echo "Build failed!"
    echo "==========================================${NC}"
    exit 1
fi

