// tts.cpp
#include <string>
#include <vector>
#include <fstream>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cassert>
#include <cstring>
#include <chrono>
#include <iostream>
#include <algorithm>
#include <sys/stat.h> 
#include "wav_writer.hpp"
#include "../include/tts.h"

#include <onnxruntime_cxx_api.h>

// Platform-specific logging
#ifdef PLATFORM_MACOS
#define LOGD(...) printf("[DEBUG] " __VA_ARGS__), printf("\n")
#define LOGI(...) printf("[INFO] "  __VA_ARGS__), printf("\n")
#define LOGE(...) printf("[ERROR] " __VA_ARGS__), printf("\n")
#elif defined(PLATFORM_IOS)
// Keep it C++: don't include Foundation; use printf
#define LOGD(...) printf("[DEBUG] " __VA_ARGS__), printf("\n")
#define LOGI(...) printf("[INFO] "  __VA_ARGS__), printf("\n")
#define LOGE(...) printf("[ERROR] " __VA_ARGS__), printf("\n")
#elif defined(PLATFORM_ANDROID)
#include <android/log.h>
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, "DirectAItts", __VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "DirectAItts", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "DirectAItts", __VA_ARGS__)
#else
#define LOGD(...) printf("[DEBUG] " __VA_ARGS__), printf("\n")
#define LOGI(...) printf("[INFO] "  __VA_ARGS__), printf("\n")
#define LOGE(...) printf("[ERROR] " __VA_ARGS__), printf("\n")
#endif

// Global variables
static std::string g_modelDir;
static std::string g_voicePath;
static float g_speed = 1.0f;
static int   g_sr    = 24000;

static std::unique_ptr<Ort::Env>            g_env;
static std::unique_ptr<Ort::SessionOptions> g_opts;
static std::unique_ptr<Ort::Session>        g_sess;

// Probed names / types
static std::string g_nameText;
static std::string g_nameEmbed;
static std::string g_nameSpeed;
static std::string g_nameAudio;

static std::vector<float> g_embed;

static std::string join_path(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    if (a.back() == '/' || b.front() == '/') return a + b;
    return a + "/" + b;
}

static bool file_exists(const std::string& p) {
    struct stat st;
    return ::stat(p.c_str(), &st) == 0;
}

// ----------------- helpers -----------------
static void write_log(const std::string& path, const std::string& msg) {
    std::ofstream f(path, std::ios::app);
    f << msg << "\n";
}

static bool load_embedding_bin(const std::string& path, std::vector<float>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    size_t bytes = (size_t)f.tellg();
    f.seekg(0, std::ios::beg);
    if (bytes % 4 != 0) return false; // float32 LE
    out.resize(bytes / 4);
    f.read(reinterpret_cast<char*>(out.data()), bytes);
    return (bool)f;
}

static void probe_and_cache_io(const std::string& ioLogPath) {
    Ort::AllocatorWithDefaultOptions alloc;
    const size_t ni = g_sess->GetInputCount();
    const size_t no = g_sess->GetOutputCount();

    { std::ofstream clr(ioLogPath, std::ios::trunc); }

    auto log = [&](const std::string& s){ write_log(ioLogPath, s); };

    auto prefer = [](const std::string& name, const char* key) {
        auto p = name.find(key);
        return p != std::string::npos;
    };

    g_nameText.clear(); g_nameEmbed.clear(); g_nameSpeed.clear(); g_nameAudio.clear();

    log("[DirectAI] === Model IO ===");
    log("[DirectAI] Inputs: " + std::to_string(ni));
    for (size_t i = 0; i < ni; ++i) {
        auto nmA = g_sess->GetInputNameAllocated(i, alloc);
        std::string nm = nmA.get();

        auto ti  = g_sess->GetInputTypeInfo(i).GetTensorTypeAndShapeInfo();
        auto et  = ti.GetElementType();
        auto shp = ti.GetShape();

        // input_ids
        if (g_nameText.empty() && et == ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64 && shp.size() == 2)
            g_nameText = nm;

        // speed
        if (et == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT && shp.size() == 1 && (shp[0] == 1 || shp[0] == -1))
            if (g_nameSpeed.empty() || prefer(nm, "speed")) g_nameSpeed = nm;

        // style/embed
        if (et == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT && shp.size() == 2) {
            const int64_t last = shp.back();
            bool looks256 = (last == 256 || last == -1 || last > 8);
            if (looks256) {
                bool betterName = prefer(nm, "style") || prefer(nm, "embed");
                if (g_nameEmbed.empty() || betterName) g_nameEmbed = nm;
            }
        }
    }

    log("[DirectAI] Outputs: " + std::to_string(no));
    for (size_t i = 0; i < no; ++i) {
        auto nmA = g_sess->GetOutputNameAllocated(i, alloc);
        std::string nm = nmA.get();

        auto ti  = g_sess->GetOutputTypeInfo(i).GetTensorTypeAndShapeInfo();
        auto et  = ti.GetElementType();

        if (et == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT)
            if (g_nameAudio.empty() || nm.find("wave")!=std::string::npos || nm.find("audio")!=std::string::npos)
                g_nameAudio = nm;
    }

    if (!g_nameEmbed.empty() && !g_nameSpeed.empty() && g_nameEmbed == g_nameSpeed)
        g_nameEmbed.clear();

    log("[DirectAI] Chosen: text=" + (g_nameText.empty()  ? "<none>" : g_nameText) +
                        ", embed=" + (g_nameEmbed.empty()? "<none>" : g_nameEmbed) +
                        ", speed=" + (g_nameSpeed.empty()? "<none>" : g_nameSpeed) +
                        ", audio=" + (g_nameAudio.empty()? "<none>" : g_nameAudio));
}

extern "C" TTS_API int tts_init(const char* model_dir, const char* voice_id, int sample_rate_hz) {
    try {
        LOGI("========== DirectAI TTS Initialization (macOS) ==========");
        LOGI("Model dir: %s", model_dir ? model_dir : "NULL");
        LOGI("Voice ID: %s", voice_id ? voice_id : "NULL");
        LOGI("Sample rate: %d Hz", sample_rate_hz);
        
        g_modelDir = model_dir ? model_dir : "";
        g_sr       = sample_rate_hz > 0 ? sample_rate_hz : 24000;

        const std::string onnxPath  = join_path(g_modelDir, "model_q8f16.onnx");
        const std::string voicesDir = join_path(g_modelDir, "voices");
        g_voicePath                 = join_path(voicesDir, "bf_isabella.bin");

        LOGI("ONNX model path: %s", onnxPath.c_str());  
        LOGI("Voice embedding path: %s", g_voicePath.c_str());
        
        if (!file_exists(onnxPath))  {
            LOGE("ONNX model not found: %s", onnxPath.c_str());
            return -2;
        }
        if (!file_exists(g_voicePath)) {
            LOGE("Voice embedding not found: %s", g_voicePath.c_str());
            return -4;
        }

        // Load style embedding
        LOGI("Loading voice embedding...");
        if (!load_embedding_bin(g_voicePath, g_embed)) {
            LOGE("Failed to load voice embedding");
            return -5;
        }
        LOGI("Voice embedding loaded: %zu floats", g_embed.size());

        // Mean-pool frames×256 -> 256 if needed
        if (g_embed.size() > 256 && (g_embed.size() % 256) == 0) {
            const size_t T = g_embed.size() / 256;
            LOGI("Pooling embedding from %zu frames to 1 frame", T);
            std::vector<float> pooled(256, 0.0f);
            for (size_t t = 0; t < T; ++t) {
                const float* row = &g_embed[t*256];
                for (int d=0; d<256; ++d) pooled[d] += row[d];
            }
            const float invT = 1.0f / float(T);
            for (int d=0; d<256; ++d) pooled[d] *= invT;
            g_embed.swap(pooled);
        }

        // Initialize ONNX Runtime
        LOGI("Initializing ONNX Runtime...");
        g_env  = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_VERBOSE, "DirectAI");
        g_opts = std::make_unique<Ort::SessionOptions>();

        // ✅ CRITICAL: Match Unity Editor's optimization level
        g_opts->SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
        LOGI("ONNX Runtime: Using ORT_ENABLE_EXTENDED optimization (matching Unity Editor)");

        // ✅ CRITICAL: Match Unity Editor's thread count
        g_opts->SetIntraOpNumThreads(3);
        g_opts->SetInterOpNumThreads(1);

        LOGI("ONNX Runtime settings: intraOpThreads=3, interOpThreads=1 (matching Unity Editor)");

        // Create session
        LOGI("Loading ONNX model...");
        // session creation: keep C string
        g_sess = std::make_unique<Ort::Session>(*g_env, onnxPath.c_str(), *g_opts);
        LOGI("ONNX model loaded successfully");

        // Probe IO once
        // probe_and_cache_io((std::filesystem::path(g_modelDir) / "DirectAI_io.txt").string()
        probe_and_cache_io(join_path(g_modelDir, "DirectAI_io.txt"));

        if (g_nameText.empty() || g_nameEmbed.empty() || g_nameAudio.empty()) {
            LOGE("Failed to identify model inputs/outputs");
            return -6;
        }
        
        LOGI("========== Initialization Complete (macOS) ==========");
        return 0;
    } catch (const Ort::Exception& e) {
        LOGE("ONNX Runtime exception: %s", e.what());
        return -99;
    } catch (const std::exception& e) {
        LOGE("Standard exception: %s", e.what());
        return -99;
    } catch (...) {
        LOGE("Unknown exception during initialization");
        return -99;
    }
}

extern "C" TTS_API void tts_shutdown() {
    g_sess.reset(); g_opts.reset(); g_env.reset();
    g_embed.clear();
    g_nameText.clear(); g_nameEmbed.clear(); g_nameSpeed.clear(); g_nameAudio.clear();
}

extern "C" TTS_API void tts_set_speed(float s) {
    if (s < 0.5f) s = 0.5f;
    if (s > 1.5f) s = 1.5f;
    g_speed = s;
}

extern "C" TTS_API int tts_synthesize_ids_to_wav(const int64_t* ids, int32_t ids_len, const char* wav_path) {
    const std::string runLog = join_path(g_modelDir, "DirectAI_run.txt");
    try {
        LOGI("========== Starting Synthesis (macOS - int64) ==========");
        LOGI("Token count: %d", ids_len);
        LOGI("Output path: %s", wav_path);
        
        if (!g_sess) {
            LOGE("Session not initialized");
            write_log(runLog, "[ERR] g_sess null");
            return -10;
        }
        if (!ids || ids_len <= 0) {
            LOGE("Invalid input tokens");
            write_log(runLog, "[ERR] ids empty");
            return -11;
        }

        // Log first 10 tokens (now int64_t)
        if (ids_len >= 10) {
            LOGI("First 10 tokens: [%lld, %lld, %lld, %lld, %lld, %lld, %lld, %lld, %lld, %lld]",
                 ids[0], ids[1], ids[2], ids[3], ids[4], ids[5], ids[6], ids[7], ids[8], ids[9]);
        }

        Ort::AllocatorWithDefaultOptions alloc;
        std::vector<const char*> inNames;
        std::vector<Ort::Value>  inputs;

        // input_ids - DIRECT int64_t* without conversion
        LOGI("Preparing input_ids tensor (direct int64_t*)...");
        {
            std::vector<int64_t> shape = {1, ids_len};
            Ort::Value in = Ort::Value::CreateTensor<int64_t>(alloc, shape.data(), shape.size());
            
            // Direct copy - no conversion needed!
            std::memcpy(in.GetTensorMutableData<int64_t>(), ids, (size_t)ids_len * sizeof(int64_t));
            
            inputs.push_back(std::move(in));
            inNames.push_back(g_nameText.c_str());
            LOGI("Input tensor created: shape=[1, %d] (direct int64)", ids_len);
        }

        // style
        LOGI("Preparing style embedding tensor...");
        {
            std::vector<int64_t> shape = {1, (int64_t)g_embed.size()};
            Ort::Value in = Ort::Value::CreateTensor<float>(alloc, shape.data(), shape.size());
            std::memcpy(in.GetTensorMutableData<float>(), g_embed.data(), g_embed.size() * sizeof(float));
            inputs.push_back(std::move(in));
            inNames.push_back(g_nameEmbed.c_str());
            LOGI("Style tensor created: shape=[1, %zu]", g_embed.size());
        }

        // speed (optional)
        if (!g_nameSpeed.empty()) {
            LOGI("Preparing speed tensor: %.2f", g_speed);
            std::vector<int64_t> shape = {1};
            Ort::Value sp = Ort::Value::CreateTensor<float>(alloc, shape.data(), shape.size());
            *sp.GetTensorMutableData<float>() = g_speed;
            inputs.push_back(std::move(sp));
            inNames.push_back(g_nameSpeed.c_str());
        }

        // Run inference
        LOGI("Running ONNX inference...");
        auto start_time = std::chrono::high_resolution_clock::now();
        
        const char* outNames[] = { g_nameAudio.c_str() };
        auto outs = g_sess->Run(Ort::RunOptions{nullptr}, inNames.data(), inputs.data(), inputs.size(), outNames, 1);
        
        auto end_time = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);
        LOGI("Inference completed in %lld ms", duration.count());
        
        if (outs.empty()) {
            LOGE("No outputs from ONNX inference");
            write_log(runLog, "[ERR] No outputs");
            return -22;
        }

        // Get output
        float* y = outs[0].GetTensorMutableData<float>();
        auto info = outs[0].GetTensorTypeAndShapeInfo();
        auto shp = info.GetShape();
        const int64_t samples = (shp.size() == 1) ? shp[0] : shp.back();

        LOGI("Output tensor shape: [%lld, %lld, %lld]", shp[0], shp[1], shp[2]);
        LOGI("Output samples: %lld", samples);

        if (samples <= 0) {
            LOGE("Invalid output length: %lld", samples);
            write_log(runLog, "[ERR] Output length <= 0");
            return -23;
        }

        // Analyze output quality BEFORE normalization
        float min_val = y[0];
        float max_val = y[0];
        float sum = 0.0f;
        float maxAbs = 0.0f;

        for (int64_t i = 0; i < samples; i++) {
            float val = y[i];
            if (val < min_val) min_val = val;
            if (val > max_val) max_val = val;
            sum += std::abs(val);
            float abs = std::abs(val);
            if (abs > maxAbs) maxAbs = abs;
        }
        float avg = sum / samples;

        LOGI("ONNX Output Analysis (BEFORE normalization):");
        LOGI("  Min: %.4f, Max: %.4f, MaxAbs: %.4f, AvgAbs: %.4f", min_val, max_val, maxAbs, avg);
        LOGI("  Total samples: %lld", samples);

        // ========== macOS NORMALIZATION (if needed) ==========
        // Test first without normalization, then add if macOS produces different levels
        // #ifdef PLATFORM_MACOS
        // macOS may produce different audio levels than Windows/Android
        // Add normalization here if needed after testing
        // #endif

        std::vector<float> pcm((size_t)samples);
        std::memcpy(pcm.data(), y, (size_t)samples * sizeof(float));

        // Write WAV
        LOGI("Writing WAV file...");
        if (!write_wav_16mono(wav_path, g_sr, pcm)) {
            LOGE("Failed to write WAV file");
            write_log(runLog, "[ERR] write_wav_16mono failed");
            return -7;
        }
        
        LOGI("WAV file written successfully: %s", wav_path);
        write_log(runLog, "[OK] Wrote WAV, samples=" + std::to_string(samples));
        
        LOGI("========== Synthesis Complete (macOS) ==========");
        return 0;
    } catch (const Ort::Exception& e) {
        LOGE("ONNX Runtime exception: %s", e.what());
        write_log(runLog, std::string("[ERR] ORT Exception: ") + e.what());
        return -90;
    } catch (const std::exception& e) {
        LOGE("Standard exception: %s", e.what());
        write_log(runLog, std::string("[ERR] std::exception: ") + e.what());
        return -91;
    } catch (...) {
        LOGE("Unknown exception during synthesis");
        write_log(runLog, "[ERR] unknown exception");
        return -99;
    }
}

