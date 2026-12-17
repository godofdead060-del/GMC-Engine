#pragma once
#include "gmc/math/Math.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace gmc::graphics {

struct Color32 { std::uint8_t r{255},g{255},b{255},a{255}; };

struct Rect2D {
    float x{},y{},width{},height{};
    [[nodiscard]] bool IsValid() const noexcept {
        return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(width)&&
               std::isfinite(height)&&width>0.0f&&height>0.0f;
    }
};

struct Sprite2D {
    std::string texturePath;
    Rect2D source{};             // Empty source means the full texture.
    math::Vec2 size{1.0f,1.0f};
    math::Vec2 origin{0.5f,0.5f};
    Color32 tint{};
    float rotationRadians{};
    float depth{};
    std::int32_t sortingLayer{};
    bool visible{true};
    bool flipX{},flipY{};
    [[nodiscard]] bool IsValid() const noexcept {
        return std::isfinite(size.x)&&std::isfinite(size.y)&&size.x>0.0f&&size.y>0.0f&&
               std::isfinite(origin.x)&&std::isfinite(origin.y)&&std::isfinite(rotationRadians)&&
               std::isfinite(depth)&&(source.width==0.0f&&source.height==0.0f||source.IsValid());
    }
};

struct SpriteDrawItem {
    std::uint32_t entityIndex{};
    const Sprite2D* sprite{};
    math::Vec2 position{};
};

class SpriteBatch2D final {
public:
    void Clear() noexcept { items_.clear(); }
    bool Submit(std::uint32_t entityIndex,const Sprite2D& sprite,math::Vec2 position) {
        if(!sprite.visible||!sprite.IsValid()||!std::isfinite(position.x)||!std::isfinite(position.y))return false;
        items_.push_back({entityIndex,&sprite,position});return true;
    }
    void Sort() {
        std::stable_sort(items_.begin(),items_.end(),[](const auto& a,const auto& b){
            if(a.sprite->sortingLayer!=b.sprite->sortingLayer)
                return a.sprite->sortingLayer<b.sprite->sortingLayer;
            if(a.sprite->depth!=b.sprite->depth)return a.sprite->depth<b.sprite->depth;
            return a.entityIndex<b.entityIndex;
        });
    }
    [[nodiscard]] const std::vector<SpriteDrawItem>& Items() const noexcept{return items_;}
    [[nodiscard]] std::size_t Size() const noexcept{return items_.size();}
private:
    std::vector<SpriteDrawItem> items_;
};

struct Camera2D {
    math::Vec2 position{};
    math::Vec2 viewportSize{1280.0f,720.0f};
    math::Vec2 zoom{1.0f,1.0f};
    float rotationRadians{};
    [[nodiscard]] bool IsValid() const noexcept {
        return std::isfinite(position.x)&&std::isfinite(position.y)&&
               std::isfinite(viewportSize.x)&&std::isfinite(viewportSize.y)&&
               std::isfinite(zoom.x)&&std::isfinite(zoom.y)&&
               viewportSize.x>0.0f&&viewportSize.y>0.0f&&zoom.x>0.0f&&zoom.y>0.0f&&
               std::isfinite(rotationRadians);
    }
    [[nodiscard]] math::Vec2 WorldToScreen(math::Vec2 world) const noexcept {
        if(!IsValid())return {};
        const float c=std::cos(-rotationRadians),s=std::sin(-rotationRadians);
        const auto d=world-position;
        return {viewportSize.x*0.5f+(d.x*c-d.y*s)*zoom.x,
                viewportSize.y*0.5f+(d.x*s+d.y*c)*zoom.y};
    }
    [[nodiscard]] math::Vec2 ScreenToWorld(math::Vec2 screen) const noexcept {
        if(!IsValid())return {};
        const float c=std::cos(rotationRadians),s=std::sin(rotationRadians);
        const math::Vec2 d{(screen.x-viewportSize.x*0.5f)/zoom.x,
                           (screen.y-viewportSize.y*0.5f)/zoom.y};
        return position+math::Vec2{d.x*c-d.y*s,d.x*s+d.y*c};
    }
};

struct SpriteFrame { Rect2D source{}; float duration{0.1f}; };

class SpriteAnimator2D final {
public:
    bool SetFrames(std::vector<SpriteFrame> frames,bool loop=true) {
        if(frames.empty())return false;
        for(const auto& frame:frames)
            if(!frame.source.IsValid()||!std::isfinite(frame.duration)||frame.duration<=0.0f)return false;
        frames_=std::move(frames);loop_=loop;time_=0.0f;index_=0;playing_=false;return true;
    }
    bool Play() noexcept {if(frames_.empty())return false;time_=0.0f;index_=0;playing_=true;return true;}
    void Pause() noexcept {playing_=false;}
    void Stop() noexcept {playing_=false;time_=0.0f;index_=0;}
    bool Update(float deltaSeconds) noexcept {
        if(!playing_||frames_.empty()||!std::isfinite(deltaSeconds)||deltaSeconds<0.0f)return false;
        time_+=deltaSeconds;
        float total=0.0f;for(const auto& f:frames_)total+=f.duration;
        if(loop_)time_=std::fmod(time_,total);
        else if(time_>=total){time_=total;playing_=false;index_=frames_.size()-1;return true;}
        float cursor=time_;std::size_t next=0;
        while(next+1<frames_.size()&&cursor>=frames_[next].duration){cursor-=frames_[next].duration;++next;}
        index_=next;return true;
    }
    [[nodiscard]] const SpriteFrame* CurrentFrame() const noexcept {
        return index_<frames_.size()?&frames_[index_]:nullptr;
    }
    [[nodiscard]] std::size_t FrameIndex() const noexcept{return index_;}
    [[nodiscard]] bool IsPlaying() const noexcept{return playing_;}
private:
    std::vector<SpriteFrame> frames_;
    float time_{};
    std::size_t index_{};
    bool loop_{true},playing_{};
};

} // namespace gmc::graphics
