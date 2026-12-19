#pragma once

#include "gmc/graphics/Mesh.hpp"
#include <cstddef>
#include <filesystem>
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
    };

    [[nodiscard]] static Result Load(const std::filesystem::path& path,
                                     graphics::MeshData& output);
};

} // namespace gmc::assets
