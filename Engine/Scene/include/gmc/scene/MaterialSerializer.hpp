#pragma once
#include "gmc/scene/World.hpp"
#include <cmath>
#include <fstream>
#include <iomanip>
#include <string>

namespace gmc::scene {

// Versioned, standalone material assets. Texture paths are stored relative to
// the project and are rehydrated by the asset importer when available.
class MaterialSerializer final {
public:
    static bool Save(const MeshRendererComponent& material,const std::string& path) {
        if(path.empty() || !Valid(material)) return false;
        std::ofstream out(path,std::ios::trunc);
        if(!out) return false;
        out << "GMC_MATERIAL 1\n"
            << material.color.x << ' ' << material.color.y << ' ' << material.color.z << '\n'
            << material.roughness << ' ' << material.metallic << '\n'
            << std::quoted(material.texturePath) << '\n';
        out.flush();
        return static_cast<bool>(out);
    }

    static bool Load(MeshRendererComponent& destination,const std::string& path) {
        if(path.empty()) return false;
        std::ifstream in(path);
        if(!in) return false;
        std::string magic;
        int version=0;
        MeshRendererComponent candidate=destination;
        if(!(in >> magic >> version) || magic!="GMC_MATERIAL" || version!=1 ||
           !(in >> candidate.color.x >> candidate.color.y >> candidate.color.z >>
                 candidate.roughness >> candidate.metallic >> std::quoted(candidate.texturePath)))
            return false;
        in >> std::ws;
        if(!in.eof() || !Valid(candidate)) return false;
        // Preserve the currently loaded GPU texture; the stored path is metadata
        // and can be resolved by the project asset pipeline independently.
        destination.color=candidate.color;
        destination.roughness=candidate.roughness;
        destination.metallic=candidate.metallic;
        destination.texturePath=std::move(candidate.texturePath);
        return true;
    }

private:
    static bool Valid(const MeshRendererComponent& m) noexcept {
        return std::isfinite(m.color.x) && std::isfinite(m.color.y) &&
               std::isfinite(m.color.z) && std::isfinite(m.roughness) &&
               std::isfinite(m.metallic) && m.roughness>=0.045f &&
               m.roughness<=1.0f && m.metallic>=0.0f && m.metallic<=1.0f &&
               m.texturePath.size()<=4096;
    }
};

} // namespace gmc::scene
