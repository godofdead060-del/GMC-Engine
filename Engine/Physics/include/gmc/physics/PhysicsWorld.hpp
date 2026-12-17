#pragma once
#include "gmc/physics/Collision.hpp"
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace gmc::physics {

struct Body {
    math::Vec3 velocity{};
    math::Vec3 acceleration{};
    float inverseMass{1.0f};
    float restitution{0.0f};
    bool useGravity{true};
    bool isStatic{false};
};

struct Collider {
    Aabb localBounds{{-0.5f,-0.5f,-0.5f},{0.5f,0.5f,0.5f}};
};

struct BodyState {
    math::Vec3 position{};
    Body body{};
    Collider collider{};
};

class PhysicsWorld {
public:
    math::Vec3 gravity{0.0f,-9.81f,0.0f};

    void AddBody(BodyState body) { bodies_.push_back(body); }
    void Clear() { bodies_.clear(); }
    [[nodiscard]] std::size_t BodyCount() const noexcept { return bodies_.size(); }
    [[nodiscard]] const std::vector<BodyState>& Bodies() const noexcept { return bodies_; }

    // Semi-implicit Euler integration followed by iterative AABB contact resolution.
    // The solver intentionally remains small and deterministic for mobile projects.
    void Step(float dt) {
        if (!std::isfinite(dt) || !(dt > 0.0f) || dt > 0.25f) return;

        for (auto& state : bodies_) {
            if (state.body.isStatic || state.body.inverseMass <= 0.0f) {
                state.body.acceleration = {};
                continue;
            }
            state.body.acceleration += state.body.useGravity ? gravity : math::Vec3{};
            state.body.velocity += state.body.acceleration * dt;
            state.position += state.body.velocity * dt;
            state.body.acceleration = {};

            // A simple infinite ground plane at y=0.
            const float groundHeight = state.collider.localBounds.Extents().y -
                                       state.collider.localBounds.Center().y;
            if (state.position.y < groundHeight) {
                state.position.y = groundHeight;
                if (state.body.velocity.y < 0.0f)
                    state.body.velocity.y = -state.body.velocity.y *
                        ClampRestitution(state.body.restitution);
            }
        }

        constexpr int solverIterations = 4;
        for (int iteration = 0; iteration < solverIterations; ++iteration) {
            for (std::size_t i = 0; i < bodies_.size(); ++i) {
                for (std::size_t j = i + 1; j < bodies_.size(); ++j)
                    ResolvePair(bodies_[i], bodies_[j]);
            }
        }
    }

    [[nodiscard]] std::vector<std::pair<std::size_t,std::size_t>> BroadphasePairs() const {
        std::vector<std::pair<std::size_t,std::size_t>> pairs;
        for (std::size_t i = 0; i < bodies_.size(); ++i) {
            for (std::size_t j = i + 1; j < bodies_.size(); ++j) {
                if (WorldBounds(bodies_[i]).Intersects(WorldBounds(bodies_[j])))
                    pairs.emplace_back(i,j);
            }
        }
        return pairs;
    }

private:
    std::vector<BodyState> bodies_;

    static float ClampRestitution(float value) noexcept {
        return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.0f;
    }

    static Aabb WorldBounds(const BodyState& body) noexcept {
        return {body.collider.localBounds.min + body.position,
                body.collider.localBounds.max + body.position};
    }

    static void ResolvePair(BodyState& a, BodyState& b) noexcept {
        const float invA = (a.body.isStatic || !(a.body.inverseMass > 0.0f))
            ? 0.0f : a.body.inverseMass;
        const float invB = (b.body.isStatic || !(b.body.inverseMass > 0.0f))
            ? 0.0f : b.body.inverseMass;
        const float invTotal = invA + invB;
        if (!(invTotal > 0.0f)) return;

        const Aabb aa = WorldBounds(a);
        const Aabb bb = WorldBounds(b);
        if (!aa.Intersects(bb)) return;

        const float overlapX = std::min(aa.max.x,bb.max.x)-std::max(aa.min.x,bb.min.x);
        const float overlapY = std::min(aa.max.y,bb.max.y)-std::max(aa.min.y,bb.min.y);
        const float overlapZ = std::min(aa.max.z,bb.max.z)-std::max(aa.min.z,bb.min.z);
        math::Vec3 normal{};
        float penetration = overlapX;
        normal.x = a.position.x < b.position.x ? 1.0f : -1.0f;
        if (overlapY < penetration) {
            penetration = overlapY;
            normal = {0.0f,a.position.y < b.position.y ? 1.0f : -1.0f,0.0f};
        }
        if (overlapZ < penetration) {
            penetration = overlapZ;
            normal = {0.0f,0.0f,a.position.z < b.position.z ? 1.0f : -1.0f};
        }

        // Positional correction prevents persistent overlap and distributes movement by mass.
        constexpr float slop = 0.001f;
        constexpr float correctionPercent = 0.8f;
        const float correction = std::max(penetration-slop,0.0f) *
                                 correctionPercent / invTotal;
        a.position += (-normal) * (correction * invA);
        b.position += normal * (correction * invB);

        const math::Vec3 relativeVelocity = b.body.velocity - a.body.velocity;
        const float velocityAlongNormal = math::Vec3::dot(relativeVelocity,normal);
        if (velocityAlongNormal > 0.0f) return;
        const float restitution = std::min(ClampRestitution(a.body.restitution),
                                           ClampRestitution(b.body.restitution));
        const float impulseMagnitude = -(1.0f+restitution) *
                                       velocityAlongNormal / invTotal;
        const math::Vec3 impulse = normal * impulseMagnitude;
        a.body.velocity += (-impulse) * invA;
        b.body.velocity += impulse * invB;
    }
};

} // namespace gmc::physics
