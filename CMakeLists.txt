cmake_minimum_required(VERSION 3.20)
project(DirectAItts LANGUAGES CXX)

include_directories(${CMAKE_SOURCE_DIR}/third_party/onnxruntime/include/headers)
set(CMAKE_CXX_STANDARD 17)

# Determine library type based on platform
if(APPLE AND NOT IOS)
    # macOS - build shared library (.dylib)
    add_library(DirectAItts SHARED src/tts.cpp src/wav_writer.cpp)
    
    # macOS-specific settings
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15")
    # Build universal binary (x86_64 + arm64) by default
    # Can be overridden with: -DCMAKE_OSX_ARCHITECTURES="x86_64" or "arm64"
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "macOS architectures")
    endif()
    
    # Set install name for the dylib
    set_target_properties(DirectAItts PROPERTIES
        INSTALL_NAME_DIR "@rpath"
        BUILD_WITH_INSTALL_RPATH ON
    )
    
elseif(IOS)
    add_library(DirectAItts STATIC src/tts.cpp src/wav_writer.cpp)
else()
    add_library(DirectAItts SHARED src/tts.cpp src/wav_writer.cpp)
endif()

target_include_directories(DirectAItts PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

# ---- ONNX Runtime selection: macOS vs iOS vs Android vs Windows ----
set(ONNXR_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime")

if(ANDROID)
    message(STATUS "Building for ANDROID, ABI=${ANDROID_ABI}")
    
    # 1) Use the NDK's libc++ (shared)
    set(CMAKE_ANDROID_STL_TYPE c++_shared)
    
    # 2) Headers for ORT
    target_include_directories(DirectAItts PRIVATE ${ONNXR_ROOT}/include/headers)
    
    # 3) Prebuilt ORT lib for this ABI
    add_library(onnxruntime SHARED IMPORTED GLOBAL)
    set_target_properties(onnxruntime PROPERTIES
        IMPORTED_LOCATION "${ONNXR_ROOT}/android/${ANDROID_ABI}/libonnxruntime.so"
        INTERFACE_INCLUDE_DIRECTORIES "${ONNXR_ROOT}/include"
    )
    
    # 4) Find system libs (log/android) and libc++_shared
    find_library(LOG_LIB log)
    find_library(ANDROID_LIB android)
    find_library(CPP_SHARED c++_shared)
    
    # 5) Link
    target_link_libraries(DirectAItts PRIVATE onnxruntime ${LOG_LIB} ${ANDROID_LIB} ${CPP_SHARED})
    
    # 6) Add debug definitions for Android
    target_compile_definitions(DirectAItts PRIVATE 
        PLATFORM_ANDROID
        DEBUG_TTS
        ANDROID_LOG_TAG="DirectAItts"
    )
    
    # 7) Add debug compile options
    target_compile_options(DirectAItts PRIVATE 
        -g -O2 -fno-omit-frame-pointer -Wall -Wextra
    )
    
    # 8) Add debug linker flags
    target_link_options(DirectAItts PRIVATE 
        -Wl,--no-undefined -Wl,--build-id
    )
    
    # 9) Remove any stray -static-libstdc++ flags
    foreach(var CMAKE_CXX_FLAGS CMAKE_SHARED_LINKER_FLAGS CMAKE_MODULE_LINKER_FLAGS CMAKE_EXE_LINKER_FLAGS)
        if(DEFINED ${var})
            string(REPLACE "-static-libstdc++" "" ${var} "${${var}}")
            set(${var} "${${var}}" CACHE STRING "" FORCE)
        endif()
    endforeach()

elseif(IOS)
    message(STATUS "Building for iOS")
    
    # iOS-specific settings
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0")
    set(CMAKE_OSX_ARCHITECTURES "arm64;arm64e")
    
    # Headers for ORT
    target_include_directories(DirectAItts PRIVATE ${ONNXR_ROOT}/include/headers)
    
    # ONNX Runtime for iOS (you'll need to add iOS libraries)
    add_library(onnxruntime STATIC IMPORTED GLOBAL)
    set_target_properties(onnxruntime PROPERTIES
        IMPORTED_LOCATION "${ONNXR_ROOT}/ios/arm64/libonnxruntime.a"
        INTERFACE_INCLUDE_DIRECTORIES "${ONNXR_ROOT}/include"
    )
    
    # Link iOS frameworks
    target_link_libraries(DirectAItts PRIVATE 
        onnxruntime
        "-framework Foundation"
        "-framework Accelerate"
    )
    
    # iOS-specific compile definitions
    target_compile_definitions(DirectAItts PRIVATE 
        PLATFORM_IOS
        DEBUG_TTS
    )
    
    # iOS-specific compile options
    target_compile_options(DirectAItts PRIVATE 
        -g -O2 -fno-omit-frame-pointer -Wall -Wextra
        -fembed-bitcode
    )

elseif(APPLE AND NOT IOS)
    message(STATUS "Building for macOS")
    message(STATUS "Architectures: ${CMAKE_OSX_ARCHITECTURES}")
    message(STATUS "Deployment target: ${CMAKE_OSX_DEPLOYMENT_TARGET}")
    
    # macOS-specific settings
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "macOS deployment target")
    
    # Headers for ORT
    target_include_directories(DirectAItts PRIVATE ${ONNXR_ROOT}/include/headers)
    
    # ONNX Runtime for macOS
    # Check for universal binary or specific architecture
    if(CMAKE_OSX_ARCHITECTURES MATCHES "x86_64")
        # Intel Mac
        set(ONNX_LIB_PATH "${ONNXR_ROOT}/macos/x86_64/libonnxruntime.dylib")
    elseif(CMAKE_OSX_ARCHITECTURES MATCHES "arm64")
        # Apple Silicon
        set(ONNX_LIB_PATH "${ONNXR_ROOT}/macos/arm64/libonnxruntime.dylib")
    else
        # Universal binary - try to find a universal library or use arm64 as default
        set(ONNX_LIB_PATH "${ONNXR_ROOT}/macos/arm64/libonnxruntime.dylib")
        message(WARNING "Universal binary ONNX Runtime not found, using arm64. You may need to build separate architectures and combine.")
    endif()
    
    # Check if library exists, if not try alternative paths
    if(NOT EXISTS "${ONNX_LIB_PATH}")
        # Try alternative path structure
        if(EXISTS "${ONNXR_ROOT}/macos/libonnxruntime.dylib")
            set(ONNX_LIB_PATH "${ONNXR_ROOT}/macos/libonnxruntime.dylib")
        elseif(EXISTS "${ONNXR_ROOT}/libonnxruntime.dylib")
            set(ONNX_LIB_PATH "${ONNXR_ROOT}/libonnxruntime.dylib")
        else
            message(WARNING "ONNX Runtime library not found at ${ONNX_LIB_PATH}. Please ensure ONNX Runtime is available.")
        endif()
    endif()
    
    add_library(onnxruntime SHARED IMPORTED GLOBAL)
    set_target_properties(onnxruntime PROPERTIES
        IMPORTED_LOCATION "${ONNX_LIB_PATH}"
        INTERFACE_INCLUDE_DIRECTORIES "${ONNXR_ROOT}/include"
    )
    
    # Link macOS frameworks
    target_link_libraries(DirectAItts PRIVATE 
        onnxruntime
        "-framework Foundation"
        "-framework Accelerate"
    )
    
    # macOS-specific compile definitions
    target_compile_definitions(DirectAItts PRIVATE 
        PLATFORM_MACOS
        DEBUG_TTS
    )
    
    # macOS-specific compile options
    target_compile_options(DirectAItts PRIVATE 
        -g -O2 -fno-omit-frame-pointer -Wall -Wextra
    )
    
    # Set rpath for dylib dependencies
    set_target_properties(DirectAItts PROPERTIES
        INSTALL_RPATH "@loader_path"
        BUILD_WITH_INSTALL_RPATH ON
    )

else()
    # ----- Windows (MSVC) -----
    target_include_directories(DirectAItts PRIVATE C:/libs/onnxruntime-1.18.0/include)
    target_link_libraries(DirectAItts PRIVATE C:/libs/onnxruntime-1.18.0/lib/onnxruntime.lib)
    target_compile_definitions(DirectAItts PRIVATE NOMINMAX)
endif()

