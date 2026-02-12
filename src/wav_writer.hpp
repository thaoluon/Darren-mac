#pragma once
#include <vector>
#include <string>
bool write_wav_16mono(const std::string& path, int sampleRate, const std::vector<float>& pcm);

