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
    // Version 7 persists audio source settings. Versions 1 through 6 remain readable.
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

        out << "GMC_SCENE 8\n" << std::quoted(world.GetName()) << '\n'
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
            const auto* light=registry.Get<SpotLightComponent>(entity);
            if(light&&(!std::isfinite(light->direction.x)||!std::isfinite(light->direction.y)||!std::isfinite(light->direction.z)||
                        !std::isfinite(light->color.x)||!std::isfinite(light->color.y)||!std::isfinite(light->color.z)||
                        !std::isfinite(light->intensity)||!std::isfinite(light->range)||
                        !std::isfinite(light->innerAngleDegrees)||!std::isfinite(light->outerAngleDegrees)||
                        light->intensity<0.0f||light->intensity>100.0f||light->range<=0.0f||light->range>150.0f||
                        light->innerAngleDegrees<0.0f||light->outerAngleDegrees<light->innerAngleDegrees||light->outerAngleDegrees>89.0f))return false;
            out << ' ' << (light?1:0);
            if(light)out << ' ' << (light->enabled?1:0) << ' ' << light->direction.x << ' ' << light->direction.y << ' ' << light->direction.z
                << ' ' << light->color.x << ' ' << light->color.y << ' ' << light->color.z
                << ' ' << light->intensity << ' ' << light->range << ' ' << light->innerAngleDegrees << ' ' << light->outerAngleDegrees;
            const auto* audio=registry.Get<AudioSourceComponent>(entity);
            if(audio && (audio->assetPath.size()>MaxAssetPath || !std::isfinite(audio->volume) ||
                         !std::isfinite(audio->pitch) || !std::isfinite(audio->minDistance) ||
                         !std::isfinite(audio->maxDistance) || audio->volume<0.0f || audio->volume>1.0f ||
                         audio->pitch<0.25f || audio->pitch>4.0f || audio->minDistance<0.0f ||
                         audio->maxDistance<=audio->minDistance || audio->maxDistance>10000.0f)) return false;
            out << ' ' << (audio?1:0);
            if(audio) out << ' ' << std::quoted(audio->assetPath) << ' ' << audio->volume << ' ' << audio->pitch
                          << ' ' << (audio->loop?1:0) << ' ' << (audio->playOnStart?1:0)
                          << ' ' << (audio->spatial?1:0) << ' ' << audio->minDistance << ' '
                          << audio->maxDistance << ' ' << (audio->enabled?1:0);
            const auto* physics=registry.Get<PhysicsBodyComponent>(entity);
            if(physics && (!std::isfinite(physics->mass)||!std::isfinite(physics->restitution)||
                !std::isfinite(physics->friction)||!std::isfinite(physics->linearDamping)||
                !std::isfinite(physics->halfExtents.x)||!std::isfinite(physics->halfExtents.y)||
                !std::isfinite(physics->halfExtents.z)||physics->mass<=0.0f||physics->mass>100000.0f||
                physics->restitution<0.0f||physics->restitution>1.0f||physics->friction<0.0f||
                physics->friction>1.0f||physics->linearDamping<0.0f||physics->linearDamping>100.0f||
                physics->halfExtents.x<=0.0f||physics->halfExtents.y<=0.0f||physics->halfExtents.z<=0.0f||
                physics->halfExtents.x>10000.0f||physics->halfExtents.y>10000.0f||physics->halfExtents.z>10000.0f)) return false;
            out << ' ' << (physics?1:0);
            if(physics) out << ' ' << (physics->enabled?1:0) << ' ' << (physics->isStatic?1:0)
                << ' ' << (physics->useGravity?1:0) << ' ' << physics->mass << ' '
                << physics->restitution << ' ' << physics->friction << ' ' << physics->linearDamping
                << ' ' << physics->halfExtents.x << ' ' << physics->halfExtents.y << ' ' << physics->halfExtents.z;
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
            (version < 1 || version > 8) ||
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
            int hasLight=0,lightEnabled=1;
            SpotLightComponent lightData;
            int hasAudio=0,audioLoop=0,audioPlayOnStart=0,audioSpatial=1,audioEnabled=1;
            AudioSourceComponent audioData;
            int hasPhysics=0,physicsEnabled=1,physicsStatic=0,physicsGravity=1;
            PhysicsBodyComponent physicsData;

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
            if(version>=6){
                if(!(in>>hasLight)||(hasLight!=0&&hasLight!=1))return false;
                if(hasLight){
                    if(!(in>>lightEnabled>>lightData.direction.x>>lightData.direction.y>>lightData.direction.z
                         >>lightData.color.x>>lightData.color.y>>lightData.color.z
                         >>lightData.intensity>>lightData.range>>lightData.innerAngleDegrees>>lightData.outerAngleDegrees))return false;
                    if((lightEnabled!=0&&lightEnabled!=1)||
                       !std::isfinite(lightData.direction.x)||!std::isfinite(lightData.direction.y)||!std::isfinite(lightData.direction.z)||
                       !std::isfinite(lightData.color.x)||!std::isfinite(lightData.color.y)||!std::isfinite(lightData.color.z)||
                       !std::isfinite(lightData.intensity)||!std::isfinite(lightData.range)||
                       !std::isfinite(lightData.innerAngleDegrees)||!std::isfinite(lightData.outerAngleDegrees)||
                       lightData.intensity<0.0f||lightData.intensity>100.0f||lightData.range<=0.0f||lightData.range>150.0f||
                       lightData.innerAngleDegrees<0.0f||lightData.outerAngleDegrees<lightData.innerAngleDegrees||lightData.outerAngleDegrees>89.0f)return false;
                    lightData.enabled=lightEnabled!=0;
                }
            }
            if(version>=7){
                if(!(in>>hasAudio)||(hasAudio!=0&&hasAudio!=1)) return false;
                if(hasAudio){
                    if(!(in>>std::quoted(audioData.assetPath)>>audioData.volume>>audioData.pitch
                         >>audioLoop>>audioPlayOnStart>>audioSpatial>>audioData.minDistance
                         >>audioData.maxDistance>>audioEnabled)) return false;
                    if(audioData.assetPath.size()>MaxAssetPath || !std::isfinite(audioData.volume) ||
                       !std::isfinite(audioData.pitch) || !std::isfinite(audioData.minDistance) ||
                       !std::isfinite(audioData.maxDistance) || audioData.volume<0.0f || audioData.volume>1.0f ||
                       audioData.pitch<0.25f || audioData.pitch>4.0f || audioData.minDistance<0.0f ||
                       audioData.maxDistance<=audioData.minDistance || audioData.maxDistance>10000.0f ||
                       (audioLoop!=0&&audioLoop!=1)||(audioPlayOnStart!=0&&audioPlayOnStart!=1)||
                       (audioSpatial!=0&&audioSpatial!=1)||(audioEnabled!=0&&audioEnabled!=1)) return false;
                    audioData.loop=audioLoop!=0; audioData.playOnStart=audioPlayOnStart!=0;
                    audioData.spatial=audioSpatial!=0; audioData.enabled=audioEnabled!=0;
                }
            }
            if(version>=8){
                if(!(in>>hasPhysics)||(hasPhysics!=0&&hasPhysics!=1)) return false;
                if(hasPhysics){
                    if(!(in>>physicsEnabled>>physicsStatic>>physicsGravity>>physicsData.mass
                         >>physicsData.restitution>>physicsData.friction>>physicsData.linearDamping
                         >>physicsData.halfExtents.x>>physicsData.halfExtents.y>>physicsData.halfExtents.z)) return false;
                    if((physicsEnabled!=0&&physicsEnabled!=1)||(physicsStatic!=0&&physicsStatic!=1)||
                       (physicsGravity!=0&&physicsGravity!=1)||!std::isfinite(physicsData.mass)||
                       !std::isfinite(physicsData.restitution)||!std::isfinite(physicsData.friction)||
                       !std::isfinite(physicsData.linearDamping)||!std::isfinite(physicsData.halfExtents.x)||
                       !std::isfinite(physicsData.halfExtents.y)||!std::isfinite(physicsData.halfExtents.z)||
                       physicsData.mass<=0.0f||physicsData.mass>100000.0f||
                       physicsData.restitution<0.0f||physicsData.restitution>1.0f||
                       physicsData.friction<0.0f||physicsData.friction>1.0f||
                       physicsData.linearDamping<0.0f||physicsData.linearDamping>100.0f||
                       physicsData.halfExtents.x<=0.0f||physicsData.halfExtents.y<=0.0f||physicsData.halfExtents.z<=0.0f||
                       physicsData.halfExtents.x>10000.0f||physicsData.halfExtents.y>10000.0f||physicsData.halfExtents.z>10000.0f) return false;
                    physicsData.enabled=physicsEnabled!=0;physicsData.isStatic=physicsStatic!=0;
                    physicsData.useGravity=physicsGravity!=0;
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
            if(hasLight)fresh.Entities().Add<SpotLightComponent>(entity,lightData);
            if(hasAudio)fresh.Entities().Add<AudioSourceComponent>(entity,std::move(audioData));
            if(hasPhysics)fresh.Entities().Add<PhysicsBodyComponent>(entity,physicsData);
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
