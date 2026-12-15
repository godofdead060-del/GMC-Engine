#pragma once
#include "gmc/graphics/Mesh.hpp"
#include <algorithm>
#include <cmath>

namespace gmc::graphics {

class TerrainTools final {
public:
    // Raises or lowers terrain vertices using a smooth radial brush in local XZ space.
    static bool Sculpt(MeshData& mesh, math::Vec2 center, float radius, float strength) noexcept {
        if (!mesh.IsValid() || !(radius > 0.0f) || !std::isfinite(radius) ||
            !std::isfinite(strength) || !std::isfinite(center.x) || !std::isfinite(center.y))
            return false;
        const float radiusSquared = radius * radius;
        bool changed = false;
        for (auto& vertex : mesh.vertices) {
            const float dx = vertex.position.x - center.x;
            const float dz = vertex.position.z - center.y;
            const float distanceSquared = dx * dx + dz * dz;
            if (distanceSquared >= radiusSquared) continue;
            const float t = 1.0f - std::sqrt(distanceSquared) / radius;
            const float falloff = t * t * (3.0f - 2.0f * t);
            vertex.position.y += strength * falloff;
            changed = true;
        }
        if (changed) RecalculateNormals(mesh);
        return changed;
    }

    // Blends a vertex-color brush into the mesh; rendering backends can consume Vertex::color.
    static bool Paint(MeshData& mesh, math::Vec2 center, float radius,
                      math::Vec3 color, float opacity) noexcept {
        if (!mesh.IsValid() || !(radius > 0.0f) || !std::isfinite(radius) ||
            !std::isfinite(opacity) || !Finite(color) ||
            !std::isfinite(center.x) || !std::isfinite(center.y))
            return false;
        opacity = math::clamp(opacity, 0.0f, 1.0f);
        const float radiusSquared = radius * radius;
        bool changed = false;
        for (auto& vertex : mesh.vertices) {
            const float dx = vertex.position.x - center.x;
            const float dz = vertex.position.z - center.y;
            const float distanceSquared = dx * dx + dz * dz;
            if (distanceSquared >= radiusSquared) continue;
            const float t = 1.0f - std::sqrt(distanceSquared) / radius;
            const float weight = opacity * t * t * (3.0f - 2.0f * t);
            vertex.color = vertex.color * (1.0f - weight) + color * weight;
            changed = true;
        }
        return changed;
    }

private:
    static bool Finite(math::Vec3 value) noexcept {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    }

    static void RecalculateNormals(MeshData& mesh) noexcept {
        for (auto& vertex : mesh.vertices) vertex.normal = {};
        for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const auto a = mesh.indices[i];
            const auto b = mesh.indices[i + 1];
            const auto c = mesh.indices[i + 2];
            const auto normal = math::Vec3::cross(
                mesh.vertices[b].position - mesh.vertices[a].position,
                mesh.vertices[c].position - mesh.vertices[a].position);
            mesh.vertices[a].normal += normal;
            mesh.vertices[b].normal += normal;
            mesh.vertices[c].normal += normal;
        }
        for (auto& vertex : mesh.vertices) {
            const auto normal = vertex.normal.normalized();
            vertex.normal = normal.lengthSquared() > math::epsilon ? normal : math::Vec3{0, 1, 0};
        }
    }
};

} // namespace gmc::graphics
