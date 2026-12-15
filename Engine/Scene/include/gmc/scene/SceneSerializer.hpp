#pragma once
#include "gmc/scene/World.hpp"
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace gmc::scene {
class SceneSerializer {
public:
    // Version 2 persists the scene graph as well as entity transforms.
    // Version 1 remains readable for projects created by GMC Engine 1.0.
    static bool Save(const World& world, const std::string& path) {
        if (path.empty()) return false;
        std::ofstream out(path, std::ios::trunc);
        if (!out) return false;

        const auto& registry = world.Entities();
        std::size_t serializableCount = 0;
        for (std::uint32_t i = 0; i < registry.Capacity(); ++i) {
            const ecs::Entity entity{i, registry.GenerationAt(i)};
            if (registry.Valid(entity) && registry.Get<Name>(entity) &&
                registry.Get<TransformComponent>(entity)) {
                ++serializableCount;
            }
        }

        out << "GMC_SCENE 2\n" << std::quoted(world.GetName()) << '\n'
            << serializableCount << '\n';

        for (std::uint32_t i = 0; i < registry.Capacity(); ++i) {
            const ecs::Entity entity{i, registry.GenerationAt(i)};
            if (!registry.Valid(entity)) continue;
            const auto* name = registry.Get<Name>(entity);
            const auto* transform = registry.Get<TransformComponent>(entity);
            if (!name || !transform) continue;
            if (!IsFinite(transform->value)) return false;

            (void)sourceGeneration; // Source generations are retained in the file for diagnostics; IDs are remapped on load.
            std::int64_t parentIndex = -1;
            if (const auto* parent = registry.Get<Parent>(entity)) {
                if (registry.Valid(parent->entity)) parentIndex = parent->entity.index;
            }

            const auto& t = transform->value;
            out << entity.index << ' ' << entity.generation << ' '
                << std::quoted(name->value) << ' '
                << t.position.x << ' ' << t.position.y << ' ' << t.position.z << ' '
                << t.rotation.x << ' ' << t.rotation.y << ' '
                << t.rotation.z << ' ' << t.rotation.w << ' '
                << t.scale.x << ' ' << t.scale.y << ' ' << t.scale.z << ' '
                << parentIndex << '\n';
        }
        out.flush();
        return static_cast<bool>(out);
    }

    static bool Load(World& world, const std::string& path) {
        if (path.empty()) return false;
        std::ifstream in(path);
        if (!in) return false;

        std::string magic;
        int version = 0;
        std::string worldName;
        std::size_t count = 0;
        if (!(in >> magic >> version) || magic != "GMC_SCENE" ||
            (version != 1 && version != 2) ||
            !(in >> std::quoted(worldName) >> count) || count > MaxEntities) {
            return false;
        }

        struct PendingParent {
            ecs::Entity child;
            std::int64_t parentIndex;
        };

        World fresh(worldName);
        std::unordered_map<std::uint32_t, ecs::Entity> remapped;
        remapped.reserve(count);
        std::vector<PendingParent> parents;
        parents.reserve(count);

        for (std::size_t i = 0; i < count; ++i) {
            std::uint32_t sourceIndex = 0;
            std::uint32_t sourceGeneration = 0;
            std::string entityName;
            math::Transform transform{};
            std::int64_t parentIndex = -1;

            if (!(in >> sourceIndex >> sourceGeneration >> std::quoted(entityName)
                     >> transform.position.x >> transform.position.y >> transform.position.z
                     >> transform.rotation.x >> transform.rotation.y
                     >> transform.rotation.z >> transform.rotation.w
                     >> transform.scale.x >> transform.scale.y >> transform.scale.z)) {
                return false;
            }
            if (version >= 2 && !(in >> parentIndex)) return false;
            if (!IsFinite(transform) || remapped.contains(sourceIndex)) return false;

            const ecs::Entity entity = fresh.CreateEntity(std::move(entityName));
            fresh.Entities().Get<TransformComponent>(entity)->value = transform;
            remapped.emplace(sourceIndex, entity);
            parents.push_back({entity, parentIndex});
        }

        // Reject trailing non-whitespace data rather than silently accepting a
        // partially corrupted or concatenated scene file.
        in >> std::ws;
        if (!in.eof()) return false;

        for (const auto& relation : parents) {
            if (relation.parentIndex < 0) continue;
            if (static_cast<std::uint64_t>(relation.parentIndex) >
                std::numeric_limits<std::uint32_t>::max()) return false;
            const auto found = remapped.find(static_cast<std::uint32_t>(relation.parentIndex));
            if (found == remapped.end() ||
                !fresh.SetParent(relation.child, found->second)) {
                return false;
            }
        }

        world = std::move(fresh);
        return true;
    }

private:
    static constexpr std::size_t MaxEntities = 1'000'000;

    static bool IsFinite(const math::Transform& t) noexcept {
        return std::isfinite(t.position.x) && std::isfinite(t.position.y) &&
               std::isfinite(t.position.z) && std::isfinite(t.rotation.x) &&
               std::isfinite(t.rotation.y) && std::isfinite(t.rotation.z) &&
               std::isfinite(t.rotation.w) && std::isfinite(t.scale.x) &&
               std::isfinite(t.scale.y) && std::isfinite(t.scale.z);
    }
};
} // namespace gmc::scene
