#pragma once
#ifdef _WIN32
  #define TTS_API __declspec(dllexport)
#else
  #define TTS_API
#endif
#ifdef __cplusplus
extern "C" {
#endif

// model_dir = StreamingAssets/MODELS (absolute path from Unity)
// voice_id is currently unused (we always load voices/bf_isabella.bin)
TTS_API int  tts_init(const char* model_dir, const char* voice_id, int sample_rate_hz);
TTS_API void tts_shutdown();
// Optional: 0.5–1.5 recommended (1.0 = normal speed)
TTS_API void tts_set_speed(float s);
// The only synthesis entry point (IDs must come from DirectAI tokenizer)
TTS_API int  tts_synthesize_ids_to_wav(const int64_t* ids, int32_t ids_len, const char* wav_path);

#ifdef __cplusplus
}
#endif

