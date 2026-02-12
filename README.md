# DirectAI TTS SDK for macOS

This directory contains the macOS native library for the DirectAI TTS SDK.

## Prerequisites

- **macOS** 10.15 (Catalina) or later
- **Xcode** with Command Line Tools
- **CMake** 3.20 or later (`brew install cmake`)
- **ONNX Runtime** for macOS (see below)

## Directory Structure

```
Darren-mac/
├── CMakeLists.txt          # CMake build configuration
├── build_macos.sh          # Quick build script (universal binary)
├── build_macos_universal.sh # Build script for separate archs + combine
├── README.md               # This file
├── include/
│   └── tts.h               # Public API header
└── src/
    ├── tts.cpp             # Main TTS implementation
    ├── wav_writer.cpp      # WAV file writer
    └── wav_writer.hpp      # WAV writer header
```

## Setting Up ONNX Runtime

You need to have ONNX Runtime libraries for macOS. Place them in:

```
third_party/onnxruntime/
├── include/
│   └── headers/            # ONNX Runtime headers
└── macos/
    ├── x86_64/
    │   └── libonnxruntime.dylib
    └── arm64/
        └── libonnxruntime.dylib
```

Or a universal binary at:
```
third_party/onnxruntime/macos/libonnxruntime.dylib
```

### Downloading ONNX Runtime

You can download pre-built ONNX Runtime for macOS from:
- https://github.com/microsoft/onnxruntime/releases

Or build from source:
```bash
git clone --recursive https://github.com/microsoft/onnxruntime.git
cd onnxruntime
./build.sh --config Release --build_shared_lib --parallel --skip_tests
```

## Building

### Option 1: Quick Build (Universal Binary)

```bash
cd Darren-mac
chmod +x build_macos.sh
./build_macos.sh
```

This will build a universal binary (x86_64 + arm64) in `build-macos/`.

### Option 2: Build Separate Architectures and Combine

```bash
cd Darren-mac
chmod +x build_macos_universal.sh
./build_macos_universal.sh
```

This builds separate libraries for each architecture and combines them using `lipo`.

### Option 3: Manual CMake Build

```bash
cd Darren-mac
mkdir build-macos
cd build-macos

# Configure for universal binary
cmake .. \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="x86_64;arm64" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15

# Build
cmake --build . --config Release -j$(sysctl -n hw.ncpu)
```

### Option 4: Build for Specific Architecture

```bash
# Intel Mac only
cmake .. -DCMAKE_OSX_ARCHITECTURES="x86_64"

# Apple Silicon only
cmake .. -DCMAKE_OSX_ARCHITECTURES="arm64"
```

## Output

The build will produce:
- `libDirectAItts.dylib` - Dynamic library for macOS

## Verifying the Build

```bash
# Check architectures
lipo -info libDirectAItts.dylib

# Check dependencies
otool -L libDirectAItts.dylib
```

## Integration with Unity

1. Copy `libDirectAItts.dylib` to `Assets/Plugins/macOS/` in your Unity project
2. Ensure ONNX Runtime libraries are also available
3. Configure Unity plugin settings:
   - Platform: macOS
   - CPU: Any CPU (for universal) or specific architecture
   - Load on Startup: Enabled

## Troubleshooting

### Library Not Found

If Unity can't find the library:
1. Ensure it's in `Assets/Plugins/macOS/`
2. Check Unity import settings (must be enabled for macOS Standalone)
3. Verify library name matches exactly (case-sensitive)

### Wrong Architecture

If you get architecture errors:
- Build a universal binary: `-DCMAKE_OSX_ARCHITECTURES="x86_64;arm64"`
- Or match Unity's build target architecture

### Missing ONNX Runtime

If ONNX Runtime is not found:
1. Check the path in `CMakeLists.txt`
2. Ensure the library exists at the expected location
3. Verify the library architecture matches your build target

### Code Signing (for Distribution)

If distributing outside Mac App Store:

```bash
codesign --force --verify --verbose --sign "Developer ID Application: Your Name" libDirectAItts.dylib
codesign -dv --verbose=4 libDirectAItts.dylib
```

## API

See `include/tts.h` for the public API:

- `tts_init()` - Initialize TTS engine
- `tts_shutdown()` - Cleanup
- `tts_set_speed()` - Set speech speed
- `tts_synthesize_ids_to_wav()` - Synthesize audio from token IDs

## Notes

- Minimum macOS version: 10.15 (Catalina)
- Universal binary recommended for maximum compatibility
- The library uses ONNX Runtime for inference
- Debug logging is enabled by default (can be disabled)

