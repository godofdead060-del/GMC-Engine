#pragma once
#include "gmc/ecs/Registry.hpp"
#include "gmc/math/Math.hpp"
#include "gmc/graphics/Mesh.hpp"
#include "gmc/graphics/Texture.hpp"
#include "gmc/graphics/Sprite2D.hpp"
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <algorithm>

namespace gmc::scene {
struct Name { std::string value; };
struct TransformComponent { math::Transform value{}; };
struct CameraComponent { float verticalFov{math::radians(60.0f)}; float nearPlane{0.1f}; float farPlane{1000.0f}; bool primary{false}; };
struct MeshRendererComponent {
    math::Vec3 color{0.12f,0.55f,0.92f};
    bool visible{true};
    std::string assetPath;
    std::shared_ptr<graphics::MeshData> meshData{};
    std::shared_ptr<std::vector<math::Mat4>> jointMatrices{};
    std::shared_ptr<graphics::TextureData> albedoTexture{};
    std::string texturePath;
    float roughness{0.55f};
    float metallic{0.0f};
};
struct SpotLightComponent {
    math::Vec3 direction{0.0f,-0.1f,-1.0f};
    math::Vec3 color{1.0f,0.92f,0.78f};
    float intensity{18.0f};
    float range{22.0f};
    float innerAngleDegrees{20.0f};
    float outerAngleDegrees{32.0f};
    bool enabled{true};
};
// Audio source settings are serialized as asset references; decoded clips are runtime-only.
struct AudioSourceComponent {
    std::string assetPath;
    float volume{1.0f};
    float pitch{1.0f};
    bool loop{false};
    bool playOnStart{false};
    bool spatial{true};
    float minDistance{1.0f};
    float maxDistance{30.0f};
    bool enabled{true};
};
// Runtime rigid-body settings. The collider is a local-space axis-aligned box.
struct PhysicsBodyComponent {
    float mass{1.0f};
    float restitution{0.0f};
    float friction{0.5f};
    float linearDamping{0.0f};
    math::Vec3 halfExtents{0.5f,0.5f,0.5f};
    bool useGravity{true};
    bool isStatic{false};
    bool enabled{true};
};
struct SpriteRendererComponent {
    graphics::Sprite2D sprite{};
    std::shared_ptr<graphics::TextureData> texture{};
    std::string texturePath;
};
struct Parent { ecs::Entity entity{}; };
struct Children { std::vector<ecs::Entity> entities; };
class World {
public:
    explicit World(std::string name="Untitled World"):name_(std::move(name)){}
    [[nodiscard]] ecs::Entity CreateEntity(std::string name="Entity") {
        auto e=registry_.Create();registry_.Add<Name>(e,Name{std::move(name)});registry_.Add<TransformComponent>(e);return e;
    }
    bool DestroyEntity(ecs::Entity e){
        if(!registry_.Valid(e))return false;
        if(auto* p=registry_.Get<Parent>(e)) if(auto* siblings=registry_.Get<Children>(p->entity))
            std::erase(siblings->entities,e);
        if(auto* children=registry_.Get<Children>(e)) for(auto child:children->entities) registry_.Remove<Parent>(child);
        return registry_.Destroy(e);
    }
    bool SetParent(ecs::Entity child,ecs::Entity parent){
        if(!registry_.Valid(child)||!registry_.Valid(parent)||child==parent)return false;
        for(auto cursor=parent;registry_.Valid(cursor);){if(cursor==child)return false;auto* p=registry_.Get<Parent>(cursor);if(!p)break;cursor=p->entity;}
        if(auto* old=registry_.Get<Parent>(child)) if(auto* list=registry_.Get<Children>(old->entity)) std::erase(list->entities,child);
        if(!registry_.Has<Children>(parent))registry_.Add<Children>(parent);
        auto& list=registry_.Get<Children>(parent)->entities;
        if(std::find(list.begin(),list.end(),child)==list.end())list.push_back(child);
        if(registry_.Has<Parent>(child))registry_.Get<Parent>(child)->entity=parent;else registry_.Add<Parent>(child,Parent{parent});
        return true;
    }
    bool ClearParent(ecs::Entity child){
        auto* p=registry_.Get<Parent>(child);if(!p)return false;
        if(auto* list=registry_.Get<Children>(p->entity))std::erase(list->entities,child);
        registry_.Remove<Parent>(child);return true;
    }
    [[nodiscard]] math::Mat4 WorldMatrix(ecs::Entity e) const {
        auto* t=registry_.Get<TransformComponent>(e);if(!t)return math::Mat4::identity();
        auto result=t->value.matrix();auto* p=registry_.Get<Parent>(e);
        if(p)return WorldMatrix(p->entity)*result;return result;
    }
    [[nodiscard]] ecs::Registry& Entities() noexcept{return registry_;}
    [[nodiscard]] const ecs::Registry& Entities() const noexcept{return registry_;}
    [[nodiscard]] const std::string& GetName() const noexcept{return name_;}
    void SetName(std::string name){name_=std::move(name);}
private:
    std::string name_;ecs::Registry registry_;
};
}
