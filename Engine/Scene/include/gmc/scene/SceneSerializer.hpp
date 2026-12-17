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
    // Version 5 persists 2D sprite components and texture paths.
    // Versions 1 through 4 remain readable for existing GMC projects.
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

        out << "GMC_SCENE 5\n" << std::quoted(world.GetName()) << '\n'
            << serializableCount << '\n';

        for (std::uint32_t i = 0; i < registry.Capacity(); ++i) {
            const ecs::Entity entity{i, registry.GenerationAt(i)};
            if (!registry.Valid(entity)) continue;
            const auto* name = registry.Get<Name>(entity);
            const auto* transform = registry.Get<TransformComponent>(entity);
            if (!name || !transform) continue;
            if (!IsFinite(transform->value)) return false;

            std::int64_t parentIndex = -1;
            if (const auto* parent = registry.Get<Parent>(entity)) {
                if (registry.Valid(parent->entity)) parentIndex = parent->entity.index;
            }

            const auto& t = transform->value;
            const auto* mesh = registry.Get<MeshRendererComponent>(entity);
            if (mesh && (!std::isfinite(mesh->color.x) || !std::isfinite(mesh->color.y) ||
                         !std::isfinite(mesh->color.z) || mesh->assetPath.size() > MaxAssetPath || mesh->texturePath.size() > MaxAssetPath ||
                         !std::isfinite(mesh->roughness) || !std::isfinite(mesh->metallic) ||
                         mesh->roughness < 0.0f || mesh->roughness > 1.0f || mesh->metallic < 0.0f || mesh->metallic > 1.0f))
                return false;
            const auto* sprite = registry.Get<SpriteRendererComponent>(entity);
            if (sprite && (sprite->texturePath.size() > MaxAssetPath || !sprite->sprite.IsValid()))
                return false;
            out << entity.index << ' ' << entity.generation << ' '
                << std::quoted(name->value) << ' '
                << t.position.x << ' ' << t.position.y << ' ' << t.position.z << ' '
                << t.rotation.x << ' ' << t.rotation.y << ' '
                << t.rotation.z << ' ' << t.rotation.w << ' '
                << t.scale.x << ' ' << t.scale.y << ' ' << t.scale.z << ' '
                << parentIndex << ' ' << (mesh ? 1 : 0);
            if (mesh) {
                out << ' ' << mesh->color.x << ' ' << mesh->color.y << ' '
                    << mesh->color.z << ' ' << (mesh->visible ? 1 : 0) << ' '
                    << std::quoted(mesh->assetPath) << ' ' << mesh->roughness << ' ' << mesh->metallic << ' '
                    << std::quoted(mesh->texturePath);
            }
            out << ' ' << (sprite ? 1 : 0);
            if (sprite) {
                const auto& s = sprite->sprite;
                out << ' ' << (s.visible ? 1 : 0) << ' ' << s.size.x << ' ' << s.size.y
                    << ' ' << s.origin.x << ' ' << s.origin.y
                    << ' ' << static_cast<unsigned int>(s.tint.r) << ' ' << static_cast<unsigned int>(s.tint.g)
                    << ' ' << static_cast<unsigned int>(s.tint.b) << ' ' << static_cast<unsigned int>(s.tint.a)
                    << ' ' << s.rotationRadians << ' ' << s.depth << ' ' << s.sortingLayer
                    << ' ' << (s.flipX ? 1 : 0) << ' ' << (s.flipY ? 1 : 0)
                    << ' ' << s.source.x << ' ' << s.source.y << ' ' << s.source.width << ' ' << s.source.height
                    << ' ' << std::quoted(sprite->texturePath);
            }
            out << '\n';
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
            (version != 1 && version != 2 && version != 3 && version != 4 && version != 5) ||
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
            int hasMesh = 0;
            int meshVisible = 1;
            math::Vec3 meshColor{0.12f, 0.55f, 0.92f};
            std::string assetPath;
            std::string texturePath;
            float roughness=0.55f,metallic=0.0f;
            int hasSprite=0,spriteVisible=1,spriteR=255,spriteG=255,spriteB=255,spriteA=255,spriteFlipX=0,spriteFlipY=0;
            graphics::Sprite2D spriteData;
            std::string spriteTexturePath;

            if (!(in >> sourceIndex >> sourceGeneration >> std::quoted(entityName)
                     >> transform.position.x >> transform.position.y >> transform.position.z
                     >> transform.rotation.x >> transform.rotation.y
                     >> transform.rotation.z >> transform.rotation.w
                     >> transform.scale.x >> transform.scale.y >> transform.scale.z)) {
                return false;
            }
            if (version >= 2 && !(in >> parentIndex)) return false;
            if (version >= 3) {
                if (!(in >> hasMesh) || (hasMesh != 0 && hasMesh != 1)) return false;
                if (hasMesh) {
                    if (!(in >> meshColor.x >> meshColor.y >> meshColor.z
                              >> meshVisible >> std::quoted(assetPath))) return false;
                    if (version >= 4 && !(in >> roughness >> metallic >> std::quoted(texturePath))) return false;
                }
                if (meshVisible != 0 && meshVisible != 1) return false;
                if (assetPath.size() > MaxAssetPath || texturePath.size() > MaxAssetPath ||
                    !std::isfinite(roughness) || !std::isfinite(metallic) || roughness < 0.0f || roughness > 1.0f || metallic < 0.0f || metallic > 1.0f ||
                    !std::isfinite(meshColor.x) || !std::isfinite(meshColor.y) ||
                    !std::isfinite(meshColor.z)) return false;
            }
            if(version>=5){
                if(!(in>>hasSprite)||(hasSprite!=0&&hasSprite!=1))return false;
                if(hasSprite){
                    if(!(in>>spriteVisible>>spriteData.size.x>>spriteData.size.y
                         >>spriteData.origin.x>>spriteData.origin.y
                         >>spriteR>>spriteG>>spriteB>>spriteA
                         >>spriteData.rotationRadians>>spriteData.depth>>spriteData.sortingLayer
                         >>spriteFlipX>>spriteFlipY
                         >>spriteData.source.x>>spriteData.source.y
                         >>spriteData.source.width>>spriteData.source.height
                         >>std::quoted(spriteTexturePath)))return false;
                    if((spriteVisible!=0&&spriteVisible!=1)||(spriteFlipX!=0&&spriteFlipX!=1)||
                       (spriteFlipY!=0&&spriteFlipY!=1)||spriteR<0||spriteR>255||spriteG<0||spriteG>255||
                       spriteB<0||spriteB>255||spriteA<0||spriteA>255||
                       spriteTexturePath.size()>MaxAssetPath)return false;
                    spriteData.visible=spriteVisible!=0;spriteData.flipX=spriteFlipX!=0;spriteData.flipY=spriteFlipY!=0;
                    spriteData.tint={static_cast<std::uint8_t>(spriteR),static_cast<std::uint8_t>(spriteG),
                                     static_cast<std::uint8_t>(spriteB),static_cast<std::uint8_t>(spriteA)};
                    if(!spriteData.IsValid())return false;
                }
            }
            if (!IsFinite(transform) || remapped.contains(sourceIndex)) return false;

            const ecs::Entity entity = fresh.CreateEntity(std::move(entityName));
            fresh.Entities().Get<TransformComponent>(entity)->value = transform;
            if (hasMesh) {
                fresh.Entities().Add<MeshRendererComponent>(
                    entity, MeshRendererComponent{meshColor, meshVisible != 0, std::move(assetPath)});
                auto* material=fresh.Entities().Get<MeshRendererComponent>(entity);
                material->roughness=roughness;material->metallic=metallic;material->texturePath=std::move(texturePath);
            }
            if(hasSprite){
                SpriteRendererComponent component;
                component.sprite=spriteData;
                component.texturePath=std::move(spriteTexturePath);
                fresh.Entities().Add<SpriteRendererComponent>(entity,std::move(component));
            }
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
    static constexpr std::size_t MaxAssetPath = 4096;

    static bool IsFinite(const math::Transform& t) noexcept {
        return std::isfinite(t.position.x) && std::isfinite(t.position.y) &&
               std::isfinite(t.position.z) && std::isfinite(t.rotation.x) &&
               std::isfinite(t.rotation.y) && std::isfinite(t.rotation.z) &&
               std::isfinite(t.rotation.w) && std::isfinite(t.scale.x) &&
               std::isfinite(t.scale.y) && std::isfinite(t.scale.z);
    }
};
} // namespace gmc::scene
