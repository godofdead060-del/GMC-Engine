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

    bool Seek(scene::World& world,float timeSeconds) noexcept {
        if(!hasClip_||!std::isfinite(timeSeconds))return false;
        time_=math::clamp(timeSeconds,0.0f,clip_.duration);
        bool updated=false;
        for(const auto& track:clip_.tracks) {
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


class SkeletalAnimationPlayer final {
public:
    [[nodiscard]] bool Play(const graphics::MeshData& mesh,std::size_t clipIndex,bool loop=true) {
        if (!mesh.skeleton.IsValid() || clipIndex>=mesh.animations.size()) return false;
        skeleton_=mesh.skeleton;clip_=mesh.animations[clipIndex];
        if (!IsValid()) return false;
        palette_.assign(skeleton_.joints.size(),math::Mat4::identity());
        time_=0.0f;speed_=1.0f;loop_=loop;playing_=true;Evaluate();return true;
    }
    void Stop() noexcept { playing_=false;time_=0.0f;Evaluate(); }
    void Pause() noexcept { playing_=false; }
    void Resume() noexcept { if(IsValid())playing_=true; }
    void SetLooping(bool loop) noexcept { loop_=loop; }
    [[nodiscard]] bool SetSpeed(float speed) noexcept {
        if(!std::isfinite(speed)||speed<=0.0f||speed>8.0f)return false;
        speed_=speed;return true;
    }
    [[nodiscard]] bool IsPlaying() const noexcept { return playing_; }
    [[nodiscard]] float Time() const noexcept { return time_; }
    [[nodiscard]] float Duration() const noexcept { return clip_.duration; }
    [[nodiscard]] float Speed() const noexcept { return speed_; }
    [[nodiscard]] const std::vector<math::Mat4>& JointMatrices() const noexcept { return palette_; }
    bool Seek(float timeSeconds) noexcept {
        if(!IsValid()||!std::isfinite(timeSeconds))return false;
        time_=math::clamp(timeSeconds,0.0f,clip_.duration);Evaluate();return true;
    }
    bool Update(float deltaSeconds) noexcept {
        if(!playing_||!std::isfinite(deltaSeconds)||deltaSeconds<0.0f)return false;
        time_+=deltaSeconds*speed_;
        if(loop_)time_=std::fmod(time_,clip_.duration);
        else if(time_>=clip_.duration){time_=clip_.duration;playing_=false;}
        Evaluate();return true;
    }
private:
    graphics::Skeleton skeleton_{};
    graphics::SkeletalAnimationClip clip_{};
    std::vector<math::Mat4> palette_;
    float time_{};
    float speed_{1.0f};
    bool loop_{true},playing_{false};
    [[nodiscard]] bool IsValid() const noexcept {
        if(!skeleton_.IsValid()||!std::isfinite(clip_.duration)||
           clip_.duration<=math::epsilon||clip_.tracks.empty())return false;
        for(const auto& track:clip_.tracks) {
            if(track.jointIndex>=skeleton_.joints.size()||
               (track.translations.empty()&&track.scales.empty()&&track.rotations.empty()))return false;
            auto validVec3=[&](const std::vector<graphics::Vec3AnimationKey>& keys) {
                float previous=-1.0f;
                for(const auto& key:keys) {
                    if(!std::isfinite(key.time)||key.time<0.0f||key.time>clip_.duration||
                       key.time<=previous||!Finite(key.value)||!Finite(key.inTangent)||
                       !Finite(key.outTangent))return false;
                    previous=key.time;
                }
                return true;
            };
            auto validRotation=[&](const std::vector<graphics::QuaternionAnimationKey>& keys) {
                float previous=-1.0f;
                for(const auto& key:keys) {
                    const float length=key.value.x*key.value.x+key.value.y*key.value.y+
                        key.value.z*key.value.z+key.value.w*key.value.w;
                    if(!std::isfinite(key.time)||key.time<0.0f||key.time>clip_.duration||
                       key.time<=previous||!Finite(key.value)||!Finite(key.inTangent)||
                       !Finite(key.outTangent)||!std::isfinite(length)||length<=math::epsilon)return false;
                    previous=key.time;
                }
                return true;
            };
            if(!validVec3(track.translations)||!validVec3(track.scales)||
               !validRotation(track.rotations))return false;
        }
        return true;
    }
    static bool Finite(math::Vec3 value) noexcept {
        return std::isfinite(value.x)&&std::isfinite(value.y)&&std::isfinite(value.z);
    }
    static bool Finite(math::Quaternion value) noexcept {
        return std::isfinite(value.x)&&std::isfinite(value.y)&&
               std::isfinite(value.z)&&std::isfinite(value.w);
    }
    template<class Key>
    static std::size_t Segment(const std::vector<Key>& keys,float time) noexcept {
        if(keys.size()<2||time<=keys.front().time)return 0;
        auto it=std::upper_bound(keys.begin(),keys.end(),time,
            [](float t,const Key& key){return t<key.time;});
        return static_cast<std::size_t>(std::distance(keys.begin(),it)-1);
    }
    static math::Vec3 SampleVec3(const std::vector<graphics::Vec3AnimationKey>& keys,
                                 graphics::AnimationInterpolation mode,float time,math::Vec3 fallback) noexcept {
        if(keys.empty())return fallback;
        const auto i=Segment(keys,time);const auto& a=keys[i];
        if(i+1>=keys.size()||mode==graphics::AnimationInterpolation::Step||time<=a.time)return a.value;
        const auto& b=keys[i+1];const float dt=b.time-a.time;
        if(dt<=math::epsilon)return b.value;
        const float t=math::clamp((time-a.time)/dt,0.0f,1.0f);
        if(mode==graphics::AnimationInterpolation::CubicSpline){
            const float t2=t*t,t3=t2*t;
            const float h00=2*t3-3*t2+1,h10=t3-2*t2+t,h01=-2*t3+3*t2,h11=t3-t2;
            return a.value*h00+a.outTangent*(h10*dt)+b.value*h01+b.inTangent*(h11*dt);
        }
        return a.value*(1.0f-t)+b.value*t;
    }
    static math::Quaternion SampleRotation(const std::vector<graphics::QuaternionAnimationKey>& keys,
                                           graphics::AnimationInterpolation mode,float time,
                                           math::Quaternion fallback) noexcept {
        if(keys.empty())return fallback;
        const auto i=Segment(keys,time);const auto& a=keys[i];
        if(i+1>=keys.size()||mode==graphics::AnimationInterpolation::Step||time<=a.time)return a.value.normalized();
        const auto& b=keys[i+1];const float dt=b.time-a.time;
        if(dt<=math::epsilon)return b.value.normalized();
        const float t=math::clamp((time-a.time)/dt,0.0f,1.0f);
        if(mode==graphics::AnimationInterpolation::CubicSpline){
            const float t2=t*t,t3=t2*t;
            const float h00=2*t3-3*t2+1,h10=t3-2*t2+t,h01=-2*t3+3*t2,h11=t3-t2;
            math::Quaternion q{
                a.value.x*h00+a.outTangent.x*h10*dt+b.value.x*h01+b.inTangent.x*h11*dt,
                a.value.y*h00+a.outTangent.y*h10*dt+b.value.y*h01+b.inTangent.y*h11*dt,
                a.value.z*h00+a.outTangent.z*h10*dt+b.value.z*h01+b.inTangent.z*h11*dt,
                a.value.w*h00+a.outTangent.w*h10*dt+b.value.w*h01+b.inTangent.w*h11*dt};
            return q.normalized();
        }
        auto q0=a.value.normalized(),q1=b.value.normalized();
        float dot=q0.x*q1.x+q0.y*q1.y+q0.z*q1.z+q0.w*q1.w;
        if(dot<0.0f){q1={-q1.x,-q1.y,-q1.z,-q1.w};dot=-dot;}
        if(dot>0.9995f)return math::Quaternion{q0.x+(q1.x-q0.x)*t,q0.y+(q1.y-q0.y)*t,
            q0.z+(q1.z-q0.z)*t,q0.w+(q1.w-q0.w)*t}.normalized();
        const float angle=std::acos(math::clamp(dot,-1.0f,1.0f)),sine=std::sin(angle);
        if(std::abs(sine)<=math::epsilon)return q0;
        const float x=std::sin((1.0f-t)*angle)/sine,y=std::sin(t*angle)/sine;
        return {q0.x*x+q1.x*y,q0.y*x+q1.y*y,q0.z*x+q1.z*y,q0.w*x+q1.w*y};
    }
    void Evaluate() noexcept {
        if(!IsValid())return;
        std::vector<math::Transform> local;local.reserve(skeleton_.joints.size());
        for(const auto& joint:skeleton_.joints)local.push_back(joint.bindLocal);
        for(const auto& track:clip_.tracks){
            if(track.jointIndex>=local.size())continue;
            auto& transform=local[track.jointIndex];
            transform.position=SampleVec3(track.translations,track.translationInterpolation,time_,transform.position);
            transform.scale=SampleVec3(track.scales,track.scaleInterpolation,time_,transform.scale);
            transform.rotation=SampleRotation(track.rotations,track.rotationInterpolation,time_,transform.rotation);
        }
        std::vector<math::Mat4> global(local.size(),math::Mat4::identity());
        std::vector<std::uint8_t> state(local.size(),0);
        auto resolve=[&](auto&& self,std::size_t i)->math::Mat4 {
            if(state[i]==2)return global[i];
            if(state[i]==1)return local[i].matrix();
            state[i]=1;
            const auto parent=skeleton_.joints[i].parent;
            global[i]=(parent>=0&&static_cast<std::size_t>(parent)<local.size())
                ?self(self,static_cast<std::size_t>(parent))*local[i].matrix():local[i].matrix();
            state[i]=2;return global[i];
        };
        for(std::size_t i=0;i<local.size();++i)
            palette_[i]=resolve(resolve,i)*skeleton_.joints[i].inverseBindMatrix;
    }
};
} // namespace gmc::animation
