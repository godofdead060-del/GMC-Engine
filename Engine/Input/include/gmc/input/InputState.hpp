#pragma once
#include "gmc/input/Input.hpp"
#include "gmc/math/Math.hpp"
#include <unordered_set>
namespace gmc::input {
class InputState {
public:
    void BeginFrame(){pressed_.clear();released_.clear();}
    void Process(const Event& e){
        if(e.type==EventType::KeyDown){if(keys_.insert(e.code).second)pressed_.insert(e.code);}
        else if(e.type==EventType::KeyUp){keys_.erase(e.code);released_.insert(e.code);}
        else if(e.type==EventType::TouchDown||e.type==EventType::TouchMove||e.type==EventType::TouchUp){touchX_=e.x;touchY_=e.y;touching_=e.type!=EventType::TouchUp;}
    }
    [[nodiscard]] bool IsKeyDown(std::int32_t key)const{return keys_.contains(key);}
    [[nodiscard]] bool WasKeyPressed(std::int32_t key)const{return pressed_.contains(key);}
    [[nodiscard]] bool WasKeyReleased(std::int32_t key)const{return released_.contains(key);}
    [[nodiscard]] bool IsTouching()const noexcept{return touching_;}
    [[nodiscard]] math::Vec2 TouchPosition()const noexcept{return {touchX_,touchY_};}
private:
    std::unordered_set<std::int32_t>keys_,pressed_,released_;float touchX_{},touchY_{};bool touching_{};
};
}
