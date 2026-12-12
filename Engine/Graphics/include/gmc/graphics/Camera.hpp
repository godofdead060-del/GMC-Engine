#pragma once
#include "gmc/math/Math.hpp"
namespace gmc::graphics {
struct Camera {
    math::Vec3 position{0,0,5}; math::Vec3 target{0,0,0}; math::Vec3 up{0,1,0};
    float verticalFov{math::radians(60.0f)},nearPlane{0.1f},farPlane{1000.0f};
    [[nodiscard]] math::Mat4 View()const noexcept{return math::Mat4::lookAt(position,target,up);}
    [[nodiscard]] math::Mat4 Projection(float aspect)const{return math::Mat4::perspective(verticalFov,aspect,nearPlane,farPlane);}
    [[nodiscard]] math::Mat4 ViewProjection(float aspect)const{return Projection(aspect)*View();}
};
}
