#pragma once

#include "gmc/graphics/Mesh.hpp"
#include "gmc/graphics/Texture.hpp"
#include "gmc/math/Math.hpp"
#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>

namespace gmc::assets {

// Imports triangle primitives from glTF 2.0 JSON (.gltf) and binary GLB (.glb).
// External and embedded glTF buffers are resolved by cgltf.
class GltfImporter final {
public:
    struct Result {
        bool success{false};
        std::string error;
        std::size_t meshes{};
        std::size_t vertices{};
        std::size_t triangles{};
        bool hasMaterial{false};
        math::Vec3 baseColor{1.0f,1.0f,1.0f};
        float roughness{1.0f};
        float metallic{1.0f};
        std::string albedoTexturePath;
        std::shared_ptr<graphics::TextureData> albedoTexture;
    };

    [[nodiscard]] static Result Load(const std::filesystem::path& path,
                                     graphics::MeshData& output);
};

} // namespace gmc::assets
