#!/bin/bash
# Build script for macOS TTS SDK - Universal Binary
# This script builds separate architectures and combines them into a universal binary

set -e  # Exit on error

echo "=========================================="
echo "Building DirectAI TTS SDK for macOS (Universal Binary)"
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

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

# Build directories
BUILD_X86_64="build-macos-x86_64"
BUILD_ARM64="build-macos-arm64"
BUILD_UNIVERSAL="build-macos-universal"

# Clean previous builds
echo -e "${YELLOW}Cleaning previous builds...${NC}"
rm -rf "$BUILD_X86_64" "$BUILD_ARM64" "$BUILD_UNIVERSAL"

# Function to build for a specific architecture
build_arch() {
    local arch=$1
    local build_dir=$2
    local lib_name=$3
    
    echo -e "${GREEN}Building for $arch...${NC}"
    mkdir -p "$build_dir"
    cd "$build_dir"
    
    cmake .. \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_OSX_ARCHITECTURES="$arch" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15
    
    cmake --build . --config Release -j$(sysctl -n hw.ncpu)
    
    # Find the built library
    if [ -f "libDirectAItts.dylib" ]; then
        cp "libDirectAItts.dylib" "../$lib_name"
    elif [ -f "Release/libDirectAItts.dylib" ]; then
        cp "Release/libDirectAItts.dylib" "../$lib_name"
    else
        echo -e "${RED}Error: Could not find built library for $arch${NC}"
        exit 1
    fi
    
    cd ..
    echo -e "${GREEN}Built $arch successfully${NC}"
}

# Build x86_64 (Intel Mac)
build_arch "x86_64" "$BUILD_X86_64" "libDirectAItts.x86_64.dylib"

# Build arm64 (Apple Silicon)
build_arch "arm64" "$BUILD_ARM64" "libDirectAItts.arm64.dylib"

# Create universal binary
echo -e "${GREEN}Creating universal binary...${NC}"
mkdir -p "$BUILD_UNIVERSAL"
cd "$BUILD_UNIVERSAL"

lipo -create \
    "../libDirectAItts.x86_64.dylib" \
    "../libDirectAItts.arm64.dylib" \
    -output "libDirectAItts.dylib"

# Verify architectures
echo -e "${GREEN}Verifying universal binary...${NC}"
lipo -info "libDirectAItts.dylib"

# Show library dependencies
echo -e "${GREEN}Library dependencies:${NC}"
otool -L "libDirectAItts.dylib"

echo -e "${GREEN}=========================================="
echo "Universal binary created successfully!"
echo "Library location: $SCRIPT_DIR/$BUILD_UNIVERSAL/libDirectAItts.dylib"
echo "==========================================${NC}"

