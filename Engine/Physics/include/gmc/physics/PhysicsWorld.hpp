#pragma once
#include "gmc/physics/Collision.hpp"
#include <algorithm>
#include <vector>
namespace gmc::physics {
struct Body { math::Vec3 velocity{}; math::Vec3 acceleration{}; float inverseMass{1.0f}; float restitution{0.0f}; bool useGravity{true}; bool isStatic{false}; };
struct Collider { Aabb localBounds{{-0.5f,-0.5f,-0.5f},{0.5f,0.5f,0.5f}}; };
struct BodyState { math::Vec3 position{}; Body body{}; Collider collider{}; };
class PhysicsWorld {
public:
    math::Vec3 gravity{0.0f,-9.81f,0.0f};
    void AddBody(BodyState body){bodies_.push_back(body);}
    void Clear(){bodies_.clear();}
    [[nodiscard]] std::size_t BodyCount()const noexcept{return bodies_.size();}
    [[nodiscard]] const std::vector<BodyState>& Bodies()const noexcept{return bodies_;}
    void Step(float dt){
        if(!(dt>0.0f)||dt>0.25f)return;
        for(auto& b:bodies_){if(b.body.isStatic||b.body.inverseMass<=0.0f)continue;
            b.body.acceleration+=b.body.useGravity?gravity:math::Vec3{};
            b.body.velocity+=b.body.acceleration*dt;b.position+=b.body.velocity*dt;b.body.acceleration={};
            const float floor=b.collider.localBounds.Extents().y-b.collider.localBounds.Center().y;
            if(b.position.y<floor){b.position.y=floor;if(b.body.velocity.y<0)b.body.velocity.y=-b.body.velocity.y*b.body.restitution;}
        }
    }
    [[nodiscard]] std::vector<std::pair<std::size_t,std::size_t>> BroadphasePairs()const{
        std::vector<std::pair<std::size_t,std::size_t>> pairs;
        for(std::size_t i=0;i<bodies_.size();++i)for(std::size_t j=i+1;j<bodies_.size();++j){
            const auto& a=bodies_[i];const auto& b=bodies_[j];
            Aabb aa{a.collider.localBounds.min+a.position,a.collider.localBounds.max+a.position};
            Aabb bb{b.collider.localBounds.min+b.position,b.collider.localBounds.max+b.position};
            if(aa.Intersects(bb))pairs.emplace_back(i,j);
        }return pairs;
    }
private:std::vector<BodyState>bodies_;
};
}
