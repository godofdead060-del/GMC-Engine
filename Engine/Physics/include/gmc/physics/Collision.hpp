#pragma once
#include "gmc/math/Math.hpp"
namespace gmc::physics {
struct Aabb {
    math::Vec3 min{}, max{};
    [[nodiscard]] bool IsValid() const noexcept {
        return min.x<=max.x && min.y<=max.y && min.z<=max.z;
    }
    [[nodiscard]] bool Intersects(const Aabb& b) const noexcept {
        return IsValid()&&b.IsValid()&&min.x<=b.max.x&&max.x>=b.min.x&&
               min.y<=b.max.y&&max.y>=b.min.y&&min.z<=b.max.z&&max.z>=b.min.z;
    }
    [[nodiscard]] math::Vec3 Center() const noexcept{return (min+max)*0.5f;}
    [[nodiscard]] math::Vec3 Extents() const noexcept{return (max-min)*0.5f;}
};
} // namespace gmc::physics
