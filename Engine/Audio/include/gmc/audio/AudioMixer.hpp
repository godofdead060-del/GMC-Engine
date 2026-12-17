#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace gmc::audio {

struct AudioClip {
    std::uint32_t sampleRate{48000};
    std::uint32_t channels{2};
    std::vector<float> samples;

    [[nodiscard]] std::size_t FrameCount() const noexcept {
        return channels ? samples.size()/channels : 0;
    }
    [[nodiscard]] bool IsValid() const noexcept {
        return sampleRate>0 && (channels==1||channels==2) && !samples.empty() &&
               samples.size()%channels==0;
    }
};

struct VoiceHandle { std::uint32_t index{}; std::uint32_t generation{}; };

class AudioMixer final {
public:
    explicit AudioMixer(std::uint32_t outputRate=48000) noexcept
        : outputRate_(std::max(1u,outputRate)) {}

    [[nodiscard]] VoiceHandle Play(std::shared_ptr<const AudioClip> clip,
                                   float volume=1.0f,float pan=0.0f,bool loop=false) {
        if(!clip||!clip->IsValid())return {};
        for(std::uint32_t i=0;i<voices_.size();++i)if(!voices_[i].active){
            auto& v=voices_[i];v.clip=std::move(clip);v.cursor=0.0;v.volume=Clamp(volume,0,1);
            v.pan=Clamp(pan,-1,1);v.pitch=1.0f;v.loop=loop;v.paused=false;v.active=true;return {i,v.generation};
        }
        Voice voice;voice.clip=std::move(clip);voice.volume=Clamp(volume,0,1);
        voice.pan=Clamp(pan,-1,1);voice.pitch=1.0f;voice.loop=loop;voice.active=true;
        voices_.push_back(std::move(voice));
        return {static_cast<std::uint32_t>(voices_.size()-1),voices_.back().generation};
    }

    bool Stop(VoiceHandle handle) noexcept {
        auto* v=Find(handle);if(!v)return false;
        v->active=false;v->clip.reset();++v->generation;return true;
    }
    bool SetVolume(VoiceHandle handle,float volume) noexcept {
        auto* v=Find(handle);if(!v||!std::isfinite(volume))return false;
        v->volume=Clamp(volume,0,1);return true;
    }
    bool SetPan(VoiceHandle handle,float pan) noexcept {
        auto* v=Find(handle);if(!v||!std::isfinite(pan))return false;
        v->pan=Clamp(pan,-1,1);return true;
    }
    bool SetPitch(VoiceHandle handle,float pitch) noexcept {
        auto* v=Find(handle);if(!v||!std::isfinite(pitch)||pitch<0.25f||pitch>4.0f)return false;
        v->pitch=pitch;return true;
    }
    bool SetLooping(VoiceHandle handle,bool loop) noexcept {
        auto* v=Find(handle);if(!v)return false;
        v->loop=loop;return true;
    }
    bool Pause(VoiceHandle handle) noexcept {
        auto* v=Find(handle);if(!v)return false;
        v->paused=true;return true;
    }
    bool Resume(VoiceHandle handle) noexcept {
        auto* v=Find(handle);if(!v)return false;
        v->paused=false;return true;
    }
    [[nodiscard]] bool IsPaused(VoiceHandle handle) const noexcept {
        const auto* v=Find(handle);return v&&v->paused;
    }
    bool IsPlaying(VoiceHandle handle) const noexcept {
        const auto* v=Find(handle);return v&&v->active;
    }

    // Mixes interleaved stereo floating-point frames into the caller's output buffer.
    void Mix(float* output,std::size_t frames) noexcept {
        if(!output)return;
        std::fill(output,output+frames*2,0.0f);
        for(auto& voice:voices_){
            if(!voice.active||voice.paused||!voice.clip||!voice.clip->IsValid())continue;
            const auto& clip=*voice.clip;
            const std::size_t count=clip.FrameCount();
            const double step=static_cast<double>(clip.sampleRate)/outputRate_*voice.pitch;
            const float leftGain=voice.volume*(voice.pan>0?1.0f-voice.pan:1.0f);
            const float rightGain=voice.volume*(voice.pan<0?1.0f+voice.pan:1.0f);
            for(std::size_t frame=0;frame<frames;++frame){
                if(voice.cursor>=static_cast<double>(count)){
                    if(voice.loop)voice.cursor=std::fmod(voice.cursor,static_cast<double>(count));
                    else{voice.active=false;voice.clip.reset();++voice.generation;break;}
                }
                const auto i0=static_cast<std::size_t>(voice.cursor);
                const auto i1=std::min(i0+1,count-1);
                const float t=static_cast<float>(voice.cursor-static_cast<double>(i0));
                const auto sample=[&](std::size_t index,std::uint32_t channel){
                    const auto c=clip.channels==1?0u:channel;
                    const float a=clip.samples[index*clip.channels+c];
                    const float b=clip.samples[i1*clip.channels+c];
                    return a+(b-a)*t;
                };
                output[frame*2]+=sample(i0,0)*leftGain;
                output[frame*2+1]+=sample(i0,1)*rightGain;
                voice.cursor+=step;
            }
            if(voice.active&&!voice.loop&&voice.cursor>=static_cast<double>(count)){
                voice.active=false;voice.clip.reset();++voice.generation;
            }
        }
        for(std::size_t i=0;i<frames*2;++i)output[i]=Clamp(output[i],-1.0f,1.0f);
    }

    void SetOutputRate(std::uint32_t rate) noexcept { outputRate_=std::max(1u,rate); }
    [[nodiscard]] std::uint32_t OutputRate() const noexcept { return outputRate_; }

private:
    struct Voice {
        std::shared_ptr<const AudioClip> clip;
        double cursor{};
        float volume{1.0f},pan{},pitch{1.0f};
        bool loop{},active{},paused{};
        std::uint32_t generation{1};
    };
    std::vector<Voice> voices_;
    std::uint32_t outputRate_;

    static float Clamp(float v,float lo,float hi) noexcept {
        return std::isfinite(v)?std::clamp(v,lo,hi):lo;
    }
    Voice* Find(VoiceHandle h) noexcept {
        if(h.index>=voices_.size())return nullptr;
        auto& v=voices_[h.index];return v.generation==h.generation&&v.active?&v:nullptr;
    }
    const Voice* Find(VoiceHandle h) const noexcept {
        if(h.index>=voices_.size())return nullptr;
        const auto& v=voices_[h.index];return v.generation==h.generation&&v.active?&v:nullptr;
    }
};

} // namespace gmc::audio
