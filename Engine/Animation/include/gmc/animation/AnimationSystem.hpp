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
};

class AnimationPlayer final {
public:
    void Play(const AnimationClip& clip, bool loop = true) noexcept {
        clip_ = &clip;
        time_ = 0.0f;
        loop_ = loop;
        playing_ = true;
    }

    void Stop() noexcept { playing_ = false; time_ = 0.0f; }
    void Pause() noexcept { playing_ = false; }
    void Resume() noexcept { if (clip_) playing_ = true; }
    [[nodiscard]] bool IsPlaying() const noexcept { return playing_; }
    [[nodiscard]] float Time() const noexcept { return time_; }

    bool Update(scene::World& world, float deltaSeconds) noexcept {
        if (!playing_ || !clip_ || !std::isfinite(deltaSeconds) || deltaSeconds < 0.0f)
            return false;
        if (clip_->duration <= math::epsilon) {
            time_ = 0.0f;
            playing_ = false;
        } else {
            time_ += deltaSeconds;
            if (loop_) time_ = std::fmod(time_, clip_->duration);
            else if (time_ >= clip_->duration) {
                time_ = clip_->duration;
                playing_ = false;
            }
        }

        bool updated = false;
        for (const auto& track : clip_->tracks) {
            auto* transform = world.Entities().Get<scene::TransformComponent>(track.target);
            if (!transform || track.keys.empty()) continue;
            const auto sample = Sample(track.keys, time_);
            transform->value.position = sample.position;
            transform->value.rotation = sample.rotation;
            transform->value.scale = sample.scale;
            updated = true;
        }
        return updated;
    }

private:
    const AnimationClip* clip_{};
    float time_{};
    bool loop_{true};
    bool playing_{false};

    static math::Quaternion Slerp(math::Quaternion a, math::Quaternion b, float t) noexcept {
        a = a.normalized();
        b = b.normalized();
        float dot = a.x*b.x + a.y*b.y + a.z*b.z + a.w*b.w;
        if (dot < 0.0f) {
            b = {-b.x,-b.y,-b.z,-b.w};
            dot = -dot;
        }
        if (dot > 0.9995f) {
            return math::Quaternion{
                a.x + (b.x-a.x)*t, a.y + (b.y-a.y)*t,
                a.z + (b.z-a.z)*t, a.w + (b.w-a.w)*t
            }.normalized();
        }
        const float theta = std::acos(math::clamp(dot,-1.0f,1.0f));
        const float sinTheta = std::sin(theta);
        const float wa = std::sin((1.0f-t)*theta)/sinTheta;
        const float wb = std::sin(t*theta)/sinTheta;
        return {a.x*wa+b.x*wb,a.y*wa+b.y*wb,a.z*wa+b.z*wb,a.w*wa+b.w*wb};
    }

    static TransformKeyframe Sample(const std::vector<TransformKeyframe>& keys, float time) noexcept {
        if (keys.size() == 1 || time <= keys.front().time) return keys.front();
        if (time >= keys.back().time) return keys.back();
        const auto upper = std::upper_bound(keys.begin(),keys.end(),time,
            [](float t,const TransformKeyframe& key){return t<key.time;});
        const auto& b = *upper;
        const auto& a = *(upper-1);
        const float span = b.time-a.time;
        const float t = span > math::epsilon ? math::clamp((time-a.time)/span,0.0f,1.0f) : 0.0f;
        TransformKeyframe out;
        out.time = time;
        out.position = a.position*(1.0f-t)+b.position*t;
        out.scale = a.scale*(1.0f-t)+b.scale*t;
        out.rotation = Slerp(a.rotation,b.rotation,t);
        return out;
    }
};

} // namespace gmc::animation
