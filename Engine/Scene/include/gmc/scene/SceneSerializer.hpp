#pragma once
#include "gmc/scene/World.hpp"
#include <fstream>
#include <iomanip>
#include <string>

namespace gmc::scene {
class SceneSerializer {
public:
    static bool Save(const World& world,const std::string& path){
        std::ofstream out(path,std::ios::trunc);if(!out)return false;
        out<<"GMC_SCENE 1\n"<<std::quoted(world.GetName())<<'\n';
        const auto& reg=world.Entities();out<<reg.Size()<<'\n';
        // Registry intentionally exposes no raw entity iterator; serialize through stable index range.
        for(std::uint32_t i=0;i<reg.Capacity();++i){ecs::Entity e{i,reg.GenerationAt(i)};if(!reg.Valid(e))continue;
            const auto* n=reg.Get<Name>(e);const auto* t=reg.Get<TransformComponent>(e);if(!n||!t)continue;
            out<<e.index<<' '<<e.generation<<' '<<std::quoted(n->value)<<' '
               <<t->value.position.x<<' '<<t->value.position.y<<' '<<t->value.position.z<<' '
               <<t->value.rotation.x<<' '<<t->value.rotation.y<<' '<<t->value.rotation.z<<' '<<t->value.rotation.w<<' '
               <<t->value.scale.x<<' '<<t->value.scale.y<<' '<<t->value.scale.z<<'\n';
        }
        return static_cast<bool>(out);
    }
    static bool Load(World& world,const std::string& path){
        std::ifstream in(path);if(!in)return false;std::string magic,name;int version{};in>>magic>>version;
        if(magic!="GMC_SCENE"||version!=1||!(in>>std::quoted(name)))return false;
        std::size_t count{};if(!(in>>count)||count>1000000)return false;
        World fresh(name);
        for(std::size_t i=0;i<count;++i){std::uint32_t index{},generation{};std::string entityName;math::Transform tr;
            if(!(in>>index>>generation>>std::quoted(entityName)>>tr.position.x>>tr.position.y>>tr.position.z
                 >>tr.rotation.x>>tr.rotation.y>>tr.rotation.z>>tr.rotation.w>>tr.scale.x>>tr.scale.y>>tr.scale.z))return false;
            auto e=fresh.CreateEntity(entityName);fresh.Entities().Get<TransformComponent>(e)->value=tr;
        }
        world=std::move(fresh);return true;
    }
};
}
