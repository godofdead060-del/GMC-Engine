#pragma once
#include "gmc/physics/Collision.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>
#include <vector>

namespace gmc::physics {

struct Body {
    math::Vec3 velocity{};
    math::Vec3 acceleration{};
    float inverseMass{1.0f};
    float restitution{0.0f};
    float friction{0.5f};
    float linearDamping{0.0f};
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

    // Fixed-size substeps reduce tunnelling and stabilize contact resolution.
    void Step(float dt) {
        if (!std::isfinite(dt) || !(dt > 0.0f) || dt > 0.25f) return;
        constexpr float targetStep = 1.0f / 60.0f;
        const int substeps = std::clamp(static_cast<int>(std::ceil(dt / targetStep)), 1, 16);
        const float subDt = dt / static_cast<float>(substeps);

        for (int step = 0; step < substeps; ++step) {
            for (auto& state : bodies_) {
                if (state.body.isStatic || !(state.body.inverseMass > 0.0f)) continue;
                const math::Vec3 gravityAcceleration = state.body.useGravity ? gravity : math::Vec3{};
                state.body.velocity += (state.body.acceleration + gravityAcceleration) * subDt;
                const float damping = std::isfinite(state.body.linearDamping)
                    ? std::clamp(state.body.linearDamping, 0.0f, 100.0f) : 0.0f;
                if (damping > 0.0f) state.body.velocity = state.body.velocity * std::exp(-damping * subDt);
                state.position += state.body.velocity * subDt;

                const float groundHeight = state.collider.localBounds.Extents().y -
                                           state.collider.localBounds.Center().y;
                if (state.position.y < groundHeight) {
                    state.position.y = groundHeight;
                    if (state.body.velocity.y < 0.0f)
                        state.body.velocity.y = -state.body.velocity.y *
                            ClampRestitution(state.body.restitution);
                    const float groundFriction = ClampFriction(state.body.friction);
                    const float frictionFactor = std::max(0.0f, 1.0f - groundFriction * 8.0f * subDt);
                    state.body.velocity.x *= frictionFactor;
                    state.body.velocity.z *= frictionFactor;
                }
            }

            constexpr int solverIterations = 6;
            for (int iteration = 0; iteration < solverIterations; ++iteration) {
                const auto pairs = BroadphasePairs();
                for (const auto& [a, b] : pairs) ResolvePair(bodies_[a], bodies_[b]);
            }
        }
        for (auto& state : bodies_) state.body.acceleration = {};
    }

    // Sweep-and-prune broadphase: sort on world-space X bounds and stop
    // checking candidates once their minimum X passes the active maximum.
    [[nodiscard]] std::vector<std::pair<std::size_t,std::size_t>> BroadphasePairs() const {
        std::vector<std::size_t> order(bodies_.size());
        std::iota(order.begin(),order.end(),std::size_t{0});
        std::stable_sort(order.begin(),order.end(),[&](std::size_t a,std::size_t b){
            return WorldBounds(bodies_[a]).min.x<WorldBounds(bodies_[b]).min.x;
        });
        std::vector<std::pair<std::size_t,std::size_t>> pairs;
        for(std::size_t i=0;i<order.size();++i){
            const auto a=order[i];const auto boundsA=WorldBounds(bodies_[a]);
            for(std::size_t j=i+1;j<order.size();++j){
                const auto b=order[j];const auto boundsB=WorldBounds(bodies_[b]);
                if(boundsB.min.x>boundsA.max.x)break;
                if(boundsA.Intersects(boundsB))
                    pairs.emplace_back(std::min(a,b),std::max(a,b));
            }
        }
        std::sort(pairs.begin(),pairs.end());
        return pairs;
    }

private:
    std::vector<BodyState> bodies_;

    static float ClampRestitution(float value) noexcept {
        return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.0f;
    }

    static float ClampFriction(float value) noexcept {
        return std::isfinite(value) ? std::clamp(value, 0.0f, 2.0f) : 0.0f;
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

        // Coulomb friction impulse acts along the contact tangent and is
        // clamped by the normal impulse to avoid reversing tangential motion.
        const math::Vec3 postNormalVelocity = b.body.velocity - a.body.velocity;
        const math::Vec3 tangentVelocity = postNormalVelocity -
            normal * math::Vec3::dot(postNormalVelocity, normal);
        const float tangentLengthSquared = tangentVelocity.lengthSquared();
        if (tangentLengthSquared > 1.0e-10f) {
            const math::Vec3 tangent = tangentVelocity / std::sqrt(tangentLengthSquared);
            float tangentImpulse = -math::Vec3::dot(postNormalVelocity, tangent) / invTotal;
            const float friction = std::sqrt(ClampFriction(a.body.friction) *
                                             ClampFriction(b.body.friction));
            const float maximumFriction = impulseMagnitude * friction;
            tangentImpulse = std::clamp(tangentImpulse, -maximumFriction, maximumFriction);
            const math::Vec3 frictionImpulse = tangent * tangentImpulse;
            a.body.velocity += (-frictionImpulse) * invA;
            b.body.velocity += frictionImpulse * invB;
        }
    }
};

} // namespace gmc::physics
