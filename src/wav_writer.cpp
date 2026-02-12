#include "wav_writer.hpp"
#include <fstream>
#include <algorithm>

static void le(std::ofstream& f, uint32_t v, int bytes){ for(int i=0;i<bytes;++i) f.put((char)((v>>(8*i))&0xFF)); }

bool write_wav_16mono(const std::string& path, int sampleRate, const std::vector<float>& pcm){
    std::ofstream f(path, std::ios::binary); if(!f) return false;
    const int16_t ch=1, bps=16; const uint32_t byteRate=sampleRate*ch*bps/8; const uint16_t align=ch*bps/8;
    std::vector<int16_t> s16(pcm.size());
    for(size_t i=0;i<pcm.size();++i){ float v=std::max(-1.f,std::min(1.f,pcm[i])); s16[i]=(int16_t)(v*32767.f); }
    const uint32_t dataSz=(uint32_t)(s16.size()*sizeof(int16_t)); const uint32_t chunk=36+dataSz;
    f.write("RIFF",4); le(f,chunk,4); f.write("WAVE",4);
    f.write("fmt ",4); le(f,16,4); le(f,1,2); le(f,ch,2); le(f,sampleRate,4);
    le(f,byteRate,4); le(f,align,2); le(f,bps,2);
    f.write("data",4); le(f,dataSz,4); f.write((char*)s16.data(),dataSz); return true;
}

