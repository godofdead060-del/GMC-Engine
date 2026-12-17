#pragma once
#include "gmc/scene/World.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace gmc::animation {

struct TransformKeyframe {
    float time{};
    math::Vec3 position{};
    math::Quaternion rotation{};
    math::Vec3 scale{1,1,1};
};

struct TransformTrack {
    ecs::Entity target{};
    std::vector<TransformKeyframe> keys;
};

struct AnimationClip {
    std::string name{"Animation"};
    float duration{};
    std::vector<TransformTrack> tracks;

    [[nodiscard]] bool IsValid() const noexcept {
        if(!std::isfinite(duration)||duration<=math::epsilon||tracks.empty())return false;
        for(std::size_t i=0;i<tracks.size();++i){
            const auto& track=tracks[i];
            if(track.keys.empty())return false;
            for(std::size_t j=0;j<i;++j)if(tracks[j].target==track.target)return false;
            float previous=-1.0f;
            for(const auto& key:track.keys){
                if(!std::isfinite(key.time)||key.time<0.0f||key.time>duration||key.time<=previous||
                   !Finite(key.position)||!Finite(key.scale)||!Finite(key.rotation))return false;
                const float qLength=key.rotation.x*key.rotation.x+key.rotation.y*key.rotation.y+
                    key.rotation.z*key.rotation.z+key.rotation.w*key.rotation.w;
                if(qLength<=math::epsilon)return false;
                previous=key.time;
            }
        }
        return true;
    }
private:
    static bool Finite(math::Vec3 v) noexcept {
        return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);
    }
    static bool Finite(math::Quaternion q) noexcept {
        return std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z)&&std::isfinite(q.w);
    }
};

class AnimationPlayer final {
public:
    // The clip is copied so callers may safely release or edit their source object.
    [[nodiscard]] bool Play(const AnimationClip& clip,bool loop=true) {
        if(!clip.IsValid())return false;
        clip_=clip;hasClip_=true;time_=0.0f;loop_=loop;speed_=1.0f;playing_=true;
        return true;
    }

    void Stop() noexcept { playing_=false;time_=0.0f; }
    void Pause() noexcept { playing_=false; }
    void Resume() noexcept { if(hasClip_)playing_=true; }
    void SetLooping(bool loop) noexcept { loop_=loop; }
    [[nodiscard]] bool SetSpeed(float speed) noexcept {
        if(!std::isfinite(speed)||speed<=0.0f||speed>8.0f)return false;
        speed_=speed;return true;
    }
    [[nodiscard]] bool IsPlaying() const noexcept { return playing_; }
    [[nodiscard]] float Time() const noexcept { return time_; }
    [[nodiscard]] float Speed() const noexcept { return speed_; }

    bool Update(scene::World& world,float deltaSeconds) noexcept {
        if(!playing_||!hasClip_||!std::isfinite(deltaSeconds)||deltaSeconds<0.0f)return false;
        time_+=deltaSeconds*speed_;
        if(loop_)time_=std::fmod(time_,clip_.duration);
        else if(time_>=clip_.duration){time_=clip_.duration;playing_=false;}

        bool updated=false;
        for(const auto& track:clip_.tracks){
            auto* transform=world.Entities().Get<scene::TransformComponent>(track.target);
            if(!transform||track.keys.empty())continue;
            const auto sample=Sample(track.keys,time_);
            transform->value.position=sample.position;
            transform->value.rotation=sample.rotation;
            transform->value.scale=sample.scale;
            updated=true;
        }
        return updated;
    }

private:
    AnimationClip clip_{};
    float time_{};
    float speed_{1.0f};
    bool hasClip_{false},loop_{true},playing_{false};

    static math::Quaternion Slerp(math::Quaternion a,math::Quaternion b,float t) noexcept {
        a=a.normalized();b=b.normalized();
        float dot=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;
        if(dot<0.0f){b={-b.x,-b.y,-b.z,-b.w};dot=-dot;}
        if(dot>0.9995f)return math::Quaternion{
            a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,a.w+(b.w-a.w)*t}.normalized();
        const float theta=std::acos(math::clamp(dot,-1.0f,1.0f));
        const float sine=std::sin(theta);
        if(std::abs(sine)<=math::epsilon)return a;
        const float wa=std::sin((1.0f-t)*theta)/sine,wb=std::sin(t*theta)/sine;
        return {a.x*wa+b.x*wb,a.y*wa+b.y*wb,a.z*wa+b.z*wb,a.w*wa+b.w*wb};
    }

    static TransformKeyframe Sample(const std::vector<TransformKeyframe>& keys,float time) noexcept {
        if(keys.size()==1||time<=keys.front().time)return keys.front();
        if(time>=keys.back().time)return keys.back();
        const auto upper=std::upper_bound(keys.begin(),keys.end(),time,
            [](float t,const TransformKeyframe& key){return t<key.time;});
        const auto& b=*upper;const auto& a=*(upper-1);
        const float span=b.time-a.time;
        const float t=span>math::epsilon?math::clamp((time-a.time)/span,0.0f,1.0f):0.0f;
        TransformKeyframe out;out.time=time;
        out.position=a.position*(1.0f-t)+b.position*t;
        out.scale=a.scale*(1.0f-t)+b.scale*t;
        out.rotation=Slerp(a.rotation,b.rotation,t);
        return out;
    }
};

} // namespace gmc::animation
