#pragma once
#include "gmc/scene/SceneSerializer.hpp"
#include <string>
#include <vector>

namespace gmc::scene {

class PrefabSerializer final {
public:
    static bool Save(const World& source,ecs::Entity entity,const std::string& path) {
        if(!source.Entities().Valid(entity)||path.empty())return false;
        const auto* name=source.Entities().Get<Name>(entity);
        const auto* transform=source.Entities().Get<TransformComponent>(entity);
        if(!name||!transform)return false;
        World prefab(name->value);
        const auto root=prefab.CreateEntity(name->value);
        prefab.Entities().Get<TransformComponent>(root)->value=transform->value;
        if(const auto* mesh=source.Entities().Get<MeshRendererComponent>(entity)){
            auto copy=*mesh;
            copy.meshData.reset();
            copy.albedoTexture.reset();
            prefab.Entities().Add<MeshRendererComponent>(root,std::move(copy));
        }
        return SceneSerializer::Save(prefab,path);
    }

    static bool Instantiate(World& destination,const std::string& path,ecs::Entity& created) {
        if(path.empty())return false;
        World prefab;
        if(!SceneSerializer::Load(prefab,path))return false;
        const auto entities=prefab.Entities().Entities();
        if(entities.size()!=1)return false;
        const auto source=entities.front();
        const auto* name=prefab.Entities().Get<Name>(source);
        const auto* transform=prefab.Entities().Get<TransformComponent>(source);
        if(!name||!transform)return false;
        const auto instance=destination.CreateEntity(name->value);
        destination.Entities().Get<TransformComponent>(instance)->value=transform->value;
        if(const auto* mesh=prefab.Entities().Get<MeshRendererComponent>(source))
            destination.Entities().Add<MeshRendererComponent>(instance,*mesh);
        created=instance;
        return true;
    }
};

} // namespace gmc::scene
