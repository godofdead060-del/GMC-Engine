#pragma once
#include "gmc/audio/AudioMixer.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <string_view>
#include <vector>

namespace gmc::audio {

struct WaveDecodeResult {
    std::shared_ptr<AudioClip> clip;
    std::string_view error;
    [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(clip); }
};

class WaveDecoder final {
public:
    // Decodes RIFF/WAVE PCM (8/16/24/32-bit) and IEEE float32 into normalized float PCM.
    [[nodiscard]] static WaveDecodeResult Decode(const std::uint8_t* data,std::size_t size) {
        if(!data||size<12)return {{},"truncated RIFF header"};
        if(!Tag(data,"RIFF")||!Tag(data+8,"WAVE"))return {{},"not a RIFF/WAVE file"};
        const std::uint64_t riffEnd=static_cast<std::uint64_t>(Read32(data+4))+8u;
        if(riffEnd>size||riffEnd<12)return {{},"invalid RIFF size"};
        std::uint16_t format=0,channels=0,bits=0,blockAlign=0;
        std::uint32_t sampleRate=0,byteRate=0;const std::uint8_t* pcm=nullptr;std::size_t pcmSize=0;
        bool haveFormat=false;
        for(std::size_t offset=12;offset+8<=riffEnd;){
            const auto chunkSize=Read32(data+offset+4);
            const std::uint64_t end=static_cast<std::uint64_t>(offset)+8u+chunkSize;
            if(end>riffEnd)return {{},"truncated WAVE chunk"};
            const auto* chunk=data+offset+8;
            if(Tag(data+offset,"fmt ")){
                if(chunkSize<16)return {{},"invalid fmt chunk"};
                format=Read16(chunk);channels=Read16(chunk+2);sampleRate=Read32(chunk+4);
                byteRate=Read32(chunk+8);blockAlign=Read16(chunk+12);bits=Read16(chunk+14);haveFormat=true;
            }else if(Tag(data+offset,"data")){pcm=chunk;pcmSize=chunkSize;}
            const std::uint64_t paddedEnd=end+(chunkSize&1u);
            if(paddedEnd>riffEnd)return {{},"truncated WAVE chunk padding"};
            offset=static_cast<std::size_t>(paddedEnd);
        }
        if(!haveFormat||!pcm)return {{},"missing fmt or data chunk"};
        if(pcmSize==0)return {{},"WAVE data chunk is empty"};
        if((format!=1&&format!=3)||channels<1||channels>2||sampleRate==0)
            return {{},"unsupported WAVE format"};
        if((format==1&&(bits!=8&&bits!=16&&bits!=24&&bits!=32))||
           (format==3&&bits!=32))return {{},"unsupported sample encoding"};
        const std::size_t bytesPerSample=bits/8;
        if(blockAlign!=channels*bytesPerSample||blockAlign==0||
           static_cast<std::uint64_t>(sampleRate)*blockAlign!=byteRate||pcmSize%blockAlign!=0)
            return {{},"invalid sample alignment"};
        const std::size_t count=pcmSize/bytesPerSample;
        if(count>std::numeric_limits<std::size_t>::max()/sizeof(float))
            return {{},"WAVE data too large"};
        auto clip=std::make_shared<AudioClip>();clip->sampleRate=sampleRate;clip->channels=channels;
        clip->samples.resize(count);
        for(std::size_t i=0;i<count;++i){
            const auto* p=pcm+i*bytesPerSample;float value=0.0f;
            if(format==3){std::memcpy(&value,p,sizeof(float));if(!std::isfinite(value))value=0.0f;}
            else if(bits==8)value=(static_cast<int>(p[0])-128)/128.0f;
            else if(bits==16){const auto raw=static_cast<std::int16_t>(Read16(p));value=raw/32768.0f;}
            else if(bits==24){std::int32_t raw=static_cast<std::int32_t>(p[0])|
                (static_cast<std::int32_t>(p[1])<<8)|(static_cast<std::int32_t>(p[2])<<16);
                if(raw&0x800000)raw|=static_cast<std::int32_t>(0xff000000);value=raw/8388608.0f;}
            else {const auto raw=static_cast<std::int32_t>(Read32(p));value=static_cast<float>(raw/2147483648.0);}
            clip->samples[i]=std::clamp(value,-1.0f,1.0f);
        }
        return {std::move(clip),{}};
    }
    [[nodiscard]] static WaveDecodeResult Decode(const std::vector<std::uint8_t>& bytes) {
        return Decode(bytes.data(),bytes.size());
    }
private:
    static bool Tag(const std::uint8_t* p,const char* tag) noexcept {
        return p[0]==tag[0]&&p[1]==tag[1]&&p[2]==tag[2]&&p[3]==tag[3];
    }
    static std::uint16_t Read16(const std::uint8_t* p) noexcept {
        return static_cast<std::uint16_t>(p[0]|(static_cast<std::uint16_t>(p[1])<<8));
    }
    static std::uint32_t Read32(const std::uint8_t* p) noexcept {
        return static_cast<std::uint32_t>(p[0])|(static_cast<std::uint32_t>(p[1])<<8)|
            (static_cast<std::uint32_t>(p[2])<<16)|(static_cast<std::uint32_t>(p[3])<<24);
    }
};

} // namespace gmc::audio
