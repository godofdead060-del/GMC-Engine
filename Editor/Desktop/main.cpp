#include "raylib.h"
#include "raymath.h"
#include "gmc/core/Log.hpp"
#include "gmc/audio/AudioDevice.hpp"
#include "gmc/audio/WaveDecoder.hpp"
#include "gmc/scene/World.hpp"
#include "gmc/scene/SceneSerializer.hpp"
#include "gmc/assets/AssetCatalog.hpp"
#include "gmc/assets/AssetScanner.hpp"
#include "gmc/assets/ObjImporter.hpp"
#include "gmc/assets/StlImporter.hpp"
#include "gmc/assets/PlyImporter.hpp"
#include "gmc/assets/GltfImporter.hpp"
#include "gmc/animation/AnimationSystem.hpp"
#include <algorithm>
#include <cstdint>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <limits>
#include <vector>

namespace {
using gmc::ecs::Entity;
using gmc::scene::World;
constexpr int InitialWidth = 1440;
constexpr int InitialHeight = 900;
const Color Background{20, 23, 30, 255};
const Color Panel{29, 33, 42, 255};
const Color PanelAlt{36, 41, 52, 255};
const Color Border{55, 62, 76, 255};
const Color Accent{45, 133, 235, 255};
const Color Text{225, 231, 240, 255};
const Color Muted{145, 155, 171, 255};
const Color Selected{42, 75, 112, 255};

void Label(const char* value, int x, int y, int size = 14, Color color = Text) {
    DrawText(value, x, y, size, color);
}
bool Button(const char* title, Rectangle bounds, bool active = false) {
    const bool hovered = CheckCollisionPointRec(GetMousePosition(), bounds);
    DrawRectangleRec(bounds, active ? Accent : (hovered ? Color{58, 68, 84, 255} : PanelAlt));
    DrawRectangleLinesEx(bounds, 1.0f, Border);
    const int width = MeasureText(title, 14);
    Label(title, static_cast<int>(bounds.x + (bounds.width - width) * 0.5f),
          static_cast<int>(bounds.y + (bounds.height - 14) * 0.5f), 14);
    return hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}
bool Slider(const char* name, float& value, float minimum, float maximum,
            float x, float y, float width) {
    Label(name, static_cast<int>(x), static_cast<int>(y), 13, Muted);
    const Rectangle bar{x, y + 23, width, 8};
    DrawRectangleRec(bar, Color{15, 18, 24, 255});
    const float normalized = maximum > minimum ? (value - minimum) / (maximum - minimum) : 0.0f;
    DrawRectangleRec({bar.x, bar.y, bar.width * std::clamp(normalized, 0.0f, 1.0f), bar.height}, Accent);
    const float knobX = bar.x + bar.width * std::clamp(normalized, 0.0f, 1.0f);
    DrawCircleV({knobX, bar.y + bar.height * 0.5f}, 6, Text);
    bool changed = false;
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(),
        {bar.x - 5, bar.y - 9, bar.width + 10, bar.height + 18})) {
        const float t = std::clamp((GetMouseX() - bar.x) / bar.width, 0.0f, 1.0f);
        const float next = minimum + (maximum - minimum) * t;
        if (std::abs(next - value) > 0.0001f) { value = next; changed = true; }
    }
    DrawText(TextFormat("%.2f", value), static_cast<int>(x + width - 54), static_cast<int>(y), 13, Text);
    return changed;
}
std::string EntityName(const World& world, Entity entity) {
    const auto* name = world.Entities().Get<gmc::scene::Name>(entity);
    return name ? name->value : "Entity";
}
Entity FindEntity(World& world, std::uint32_t index) {
    if (index >= world.Entities().Capacity()) return {};
    return {index, world.Entities().GenerationAt(index)};
}
void AddCube(World& world, const char* name, gmc::math::Vec3 position = {}) {
    const auto entity = world.CreateEntity(name);
    world.Entities().Get<gmc::scene::TransformComponent>(entity)->value.position = position;
    world.Entities().Add<gmc::scene::MeshRendererComponent>(entity);
}
struct DesktopSkeletalPreview {
    gmc::graphics::MeshData source;
    gmc::animation::SkeletalAnimationPlayer player;
};

Model CreateModelFromMeshData(const gmc::graphics::MeshData& data) {
    if (!data.IsValid() || data.vertices.size() > std::numeric_limits<unsigned short>::max())
        return {};
    Mesh mesh{};
    mesh.vertexCount = static_cast<int>(data.vertices.size());
    mesh.triangleCount = static_cast<int>(data.indices.size() / 3);
    mesh.vertices = static_cast<float*>(MemAlloc(data.vertices.size() * 3 * sizeof(float)));
    mesh.normals = static_cast<float*>(MemAlloc(data.vertices.size() * 3 * sizeof(float)));
    mesh.texcoords = static_cast<float*>(MemAlloc(data.vertices.size() * 2 * sizeof(float)));
    mesh.indices = static_cast<unsigned short*>(MemAlloc(data.indices.size() * sizeof(unsigned short)));
    if (!mesh.vertices || !mesh.normals || !mesh.texcoords || !mesh.indices) {
        if (mesh.vertices) MemFree(mesh.vertices);
        if (mesh.normals) MemFree(mesh.normals);
        if (mesh.texcoords) MemFree(mesh.texcoords);
        if (mesh.indices) MemFree(mesh.indices);
        return {};
    }
    for (std::size_t i = 0; i < data.vertices.size(); ++i) {
        const auto& v = data.vertices[i];
        mesh.vertices[i * 3] = v.position.x;
        mesh.vertices[i * 3 + 1] = v.position.y;
        mesh.vertices[i * 3 + 2] = v.position.z;
        mesh.normals[i * 3] = v.normal.x;
        mesh.normals[i * 3 + 1] = v.normal.y;
        mesh.normals[i * 3 + 2] = v.normal.z;
        mesh.texcoords[i * 2] = v.uv.x;
        mesh.texcoords[i * 2 + 1] = v.uv.y;
    }
    for (std::size_t i = 0; i < data.indices.size(); ++i)
        mesh.indices[i] = static_cast<unsigned short>(data.indices[i]);
    return LoadModelFromMesh(mesh);
}

void ReleaseImportedModels(std::unordered_map<std::uint32_t, Model>& models,
                          std::unordered_map<std::uint32_t, DesktopSkeletalPreview>& previews) {
    for (auto& [entityIndex, model] : models) {
        (void)entityIndex;
        UnloadModel(model);
    }
    models.clear();
    previews.clear();
}

void RestoreImportedModels(World& world,
                           std::unordered_map<std::uint32_t, Model>& models,
                           std::unordered_map<std::uint32_t, DesktopSkeletalPreview>& previews,
                           std::vector<std::string>& console) {
    for (const auto entity : world.Entities().Entities()) {
        const auto* renderer = world.Entities().Get<gmc::scene::MeshRendererComponent>(entity);
        if (!renderer || renderer->assetPath.empty()) continue;
        gmc::graphics::MeshData data;
        std::string extension=std::filesystem::path(renderer->assetPath).extension().string();
        std::transform(extension.begin(),extension.end(),extension.begin(),
            [](unsigned char c){return static_cast<char>(std::tolower(c));});
        bool loaded=false;
        if(extension==".stl")loaded=gmc::assets::StlImporter::Load(renderer->assetPath,data).success;
        else if(extension==".ply")loaded=gmc::assets::PlyImporter::Load(renderer->assetPath,data).success;
        else if(extension==".gltf"||extension==".glb")loaded=gmc::assets::GltfImporter::Load(renderer->assetPath,data).success;
        else loaded=gmc::assets::ObjImporter::Load(renderer->assetPath,data).success;
        if (!loaded) {
            console.emplace_back("Could not restore model: " + renderer->assetPath);
            continue;
        }
        Model model = CreateModelFromMeshData(data);
        if (model.meshCount == 0) {
            console.emplace_back("Could not create GPU mesh: " + renderer->assetPath);
            continue;
        }
        models.emplace(entity.index, model);
        if(!data.skeleton.joints.empty()&&!data.animations.empty()){
            DesktopSkeletalPreview preview;
            preview.source=data;
            if(preview.player.Play(preview.source,0,true))previews.emplace(entity.index,std::move(preview));
        }
    }
}

void UpdateDesktopSkeletalPreviews(
    float deltaSeconds,
    std::unordered_map<std::uint32_t,Model>& models,
    std::unordered_map<std::uint32_t,DesktopSkeletalPreview>& previews) {
    for(auto& [entityIndex,preview]:previews) {
        const auto modelIt=models.find(entityIndex);
        if(modelIt==models.end()||modelIt->second.meshCount<1||!preview.player.Update(deltaSeconds))continue;
        Mesh& mesh=modelIt->second.meshes[0];
        if(!mesh.vertices||!mesh.normals||mesh.vertexCount!=static_cast<int>(preview.source.vertices.size()))continue;
        const auto& palette=preview.player.JointMatrices();
        for(std::size_t i=0;i<preview.source.vertices.size();++i) {
            const auto& source=preview.source.vertices[i];
            gmc::math::Vec3 position{},normal{};
            float total=0.0f;
            for(std::size_t influence=0;influence<8;++influence) {
                const float weight=source.weights[influence];
                const auto joint=source.joints[influence];
                if(weight<=0.0f||joint>=palette.size())continue;
                const auto& m=palette[joint].data;
                position.x+=(m[0]*source.position.x+m[4]*source.position.y+m[8]*source.position.z+m[12])*weight;
                position.y+=(m[1]*source.position.x+m[5]*source.position.y+m[9]*source.position.z+m[13])*weight;
                position.z+=(m[2]*source.position.x+m[6]*source.position.y+m[10]*source.position.z+m[14])*weight;
                normal.x+=(m[0]*source.normal.x+m[4]*source.normal.y+m[8]*source.normal.z)*weight;
                normal.y+=(m[1]*source.normal.x+m[5]*source.normal.y+m[9]*source.normal.z)*weight;
                normal.z+=(m[2]*source.normal.x+m[6]*source.normal.y+m[10]*source.normal.z)*weight;
                total+=weight;
            }
            if(total<=gmc::math::epsilon){position=source.position;normal=source.normal;}
            const float length=std::sqrt(normal.x*normal.x+normal.y*normal.y+normal.z*normal.z);
            if(length>gmc::math::epsilon){normal.x/=length;normal.y/=length;normal.z/=length;}
            else normal=source.normal;
            mesh.vertices[i*3]=position.x;mesh.vertices[i*3+1]=position.y;mesh.vertices[i*3+2]=position.z;
            mesh.normals[i*3]=normal.x;mesh.normals[i*3+1]=normal.y;mesh.normals[i*3+2]=normal.z;
        }
        UpdateMeshBuffer(mesh,0,mesh.vertices,mesh.vertexCount*3*static_cast<int>(sizeof(float)),0);
        UpdateMeshBuffer(mesh,2,mesh.normals,mesh.vertexCount*3*static_cast<int>(sizeof(float)),0);
    }
}

struct EditorCamera {
    Vector3 target{0.0f, 0.0f, 0.0f};
    float yaw{std::atan2(7.0f, 9.0f)};
    float pitch{std::asin(6.0f / std::sqrt(154.0f))};
    float distance{std::sqrt(154.0f)};
    Camera3D camera{};

    void Update(Rectangle viewport) {
        const bool hovering = CheckCollisionPointRec(GetMousePosition(), viewport);
        if (hovering && IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
            const Vector2 delta = GetMouseDelta();
            yaw -= delta.x * 0.008f;
            pitch = std::clamp(pitch + delta.y * 0.008f, -1.50f, 1.50f);
        }
        if (hovering) {
            distance = std::clamp(distance - GetMouseWheelMove() * std::max(0.5f, distance * 0.12f),
                                  1.5f, 150.0f);
        }
        camera.up = {0.0f, 1.0f, 0.0f};
        camera.position = {
            target.x + std::sin(yaw) * std::cos(pitch) * distance,
            target.y + std::sin(pitch) * distance,
            target.z + std::cos(yaw) * std::cos(pitch) * distance
        };
        camera.target = target;
        camera.fovy = 45.0f;
        camera.projection = CAMERA_PERSPECTIVE;

        if (hovering && IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {
            const Vector2 delta = GetMouseDelta();
            const Vector3 forward = Vector3Normalize(Vector3Subtract(target, camera.position));
            const Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, camera.up));
            const Vector3 up = Vector3CrossProduct(right, forward);
            const float panScale = distance * 0.0025f;
            target = Vector3Add(target, Vector3Add(
                Vector3Scale(right, -delta.x * panScale),
                Vector3Scale(up, delta.y * panScale)));
            camera.position = Vector3Add(camera.position, Vector3Subtract(target, camera.target));
            camera.target = target;
        }
    }
};

Entity PickEntity(World& world, Rectangle viewport, const Camera3D& camera) {
    if (!CheckCollisionPointRec(GetMousePosition(), viewport) ||
        !IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return {};
    const Vector2 mouse = GetMousePosition();
    const Vector2 rayPosition{
        (mouse.x - viewport.x) * static_cast<float>(GetScreenWidth()) / viewport.width,
        (mouse.y - viewport.y) * static_cast<float>(GetScreenHeight()) / viewport.height
    };
    const Ray ray = GetScreenToWorldRay(rayPosition, camera);
    float closest = std::numeric_limits<float>::max();
    Entity selected{};
    for (const auto entity : world.Entities().Entities()) {
        const auto* mesh = world.Entities().Get<gmc::scene::MeshRendererComponent>(entity);
        const auto* transform = world.Entities().Get<gmc::scene::TransformComponent>(entity);
        if (!mesh || !mesh->visible || !transform) continue;
        const auto& t = transform->value;
        const Vector3 half{std::max(0.05f, t.scale.x) * 0.5f,
                           std::max(0.05f, t.scale.y) * 0.5f,
                           std::max(0.05f, t.scale.z) * 0.5f};
        const Vector3 center{t.position.x, t.position.y, t.position.z};
        const BoundingBox bounds{Vector3Subtract(center, half), Vector3Add(center, half)};
        const auto hit = GetRayCollisionBox(ray, bounds);
        if (hit.hit && hit.distance < closest) {
            closest = hit.distance;
            selected = entity;
        }
    }
    return selected;
}

void DrawViewport(World& world, Rectangle area, Entity selected,
                  const Camera3D& camera,
                  const std::unordered_map<std::uint32_t, Model>& importedModels,
                  std::unordered_map<std::string, Texture2D>& spriteTextures) {
    DrawRectangleRec(area, Color{17, 21, 29, 255});
    BeginScissorMode(static_cast<int>(area.x), static_cast<int>(area.y),
                     static_cast<int>(area.width), static_cast<int>(area.height));
    BeginMode3D(camera);
    DrawGrid(20, 1.0f);
    for (const auto entity : world.Entities().Entities()) {
        const auto* mesh = world.Entities().Get<gmc::scene::MeshRendererComponent>(entity);
        const auto* transform = world.Entities().Get<gmc::scene::TransformComponent>(entity);
        if (!mesh || !mesh->visible || !transform) continue;
        const auto& t = transform->value;
        const Vector3 position{t.position.x, t.position.y, t.position.z};
        const Vector3 size{std::max(0.05f, t.scale.x), std::max(0.05f, t.scale.y),
                           std::max(0.05f, t.scale.z)};
        const Color color = entity == selected ? Color{255, 190, 65, 255} :
            Color{static_cast<unsigned char>(std::clamp(mesh->color.x, 0.0f, 1.0f) * 255),
                  static_cast<unsigned char>(std::clamp(mesh->color.y, 0.0f, 1.0f) * 255),
                  static_cast<unsigned char>(std::clamp(mesh->color.z, 0.0f, 1.0f) * 255), 255};
        const auto imported = importedModels.find(entity.index);
        if (imported != importedModels.end()) {
            const auto q = t.rotation.normalized();
            const float angle = 2.0f * std::acos(std::clamp(q.w, -1.0f, 1.0f));
            const float axisLength = std::sqrt(std::max(0.0f, 1.0f - q.w * q.w));
            const Vector3 axis = axisLength < 0.0001f ? Vector3{0.0f, 1.0f, 0.0f} :
                Vector3{q.x / axisLength, q.y / axisLength, q.z / axisLength};
            DrawModelEx(imported->second, position, axis, angle * RAD2DEG, size, color);
        } else {
            DrawCubeV(position, size, color);
            DrawCubeWiresV(position, size, entity == selected ? RAYWHITE : Color{12, 15, 20, 255});
        }
    }
    EndMode3D();
    // Draw sorted 2D sprites over the 3D viewport using the engine's camera transform.
    std::vector<Entity> sprites;
    for(const auto entity:world.Entities().Entities()){
        const auto* sprite=world.Entities().Get<gmc::scene::SpriteRendererComponent>(entity);
        if(sprite&&sprite->sprite.visible&&!sprite->texturePath.empty())sprites.push_back(entity);
    }
    std::stable_sort(sprites.begin(),sprites.end(),[&](Entity a,Entity b){
        const auto* sa=world.Entities().Get<gmc::scene::SpriteRendererComponent>(a);
        const auto* sb=world.Entities().Get<gmc::scene::SpriteRendererComponent>(b);
        if(sa->sprite.sortingLayer!=sb->sprite.sortingLayer)return sa->sprite.sortingLayer<sb->sprite.sortingLayer;
        return sa->sprite.depth<sb->sprite.depth;
    });
    gmc::graphics::Camera2D camera2D;
    camera2D.viewportSize={area.width,area.height};
    for(const auto entity:sprites){
        const auto* component=world.Entities().Get<gmc::scene::SpriteRendererComponent>(entity);
        const auto* transform=world.Entities().Get<gmc::scene::TransformComponent>(entity);
        if(!component||!transform)continue;
        auto found=spriteTextures.find(component->texturePath);
        if(found==spriteTextures.end()){
            const auto texture=LoadTexture(component->texturePath.c_str());
            found=spriteTextures.emplace(component->texturePath,texture).first;
        }
        const Texture2D texture=found->second;
        if(texture.id==0)continue;
        const auto matrix=world.WorldMatrix(entity);
        const float scaleX=std::sqrt(matrix.data[0]*matrix.data[0]+matrix.data[1]*matrix.data[1]);
        const float scaleY=std::sqrt(matrix.data[4]*matrix.data[4]+matrix.data[5]*matrix.data[5]);
        const float width=component->sprite.size.x*scaleX;
        const float height=component->sprite.size.y*scaleY;
        const auto screen=camera2D.WorldToScreen({matrix.data[12],matrix.data[13]});
        Rectangle source{0,0,static_cast<float>(texture.width),static_cast<float>(texture.height)};
        if(component->sprite.source.width>0.0f){
            source={component->sprite.source.x,component->sprite.source.y,
                    component->sprite.source.width,component->sprite.source.height};
        }
        if(component->sprite.flipX)source.width=-source.width;
        if(component->sprite.flipY)source.height=-source.height;
        const Rectangle destination{area.x+screen.x,area.y+screen.y,width,height};
        const Vector2 origin{component->sprite.origin.x*width,component->sprite.origin.y*height};
        const auto& tint=component->sprite.tint;
        const Color color{tint.r,tint.g,tint.b,tint.a};
        const float rotation=std::atan2(matrix.data[1],matrix.data[0])+component->sprite.rotationRadians;
        DrawTexturePro(texture,source,destination,origin,-rotation*RAD2DEG,color);
    }
    EndScissorMode();
    DrawRectangleLinesEx(area, 1.0f, Border);
    Label("SCENE VIEW", static_cast<int>(area.x + 12), static_cast<int>(area.y + 10), 12, Muted);
    Label("Right-drag: orbit  |  Wheel: zoom  |  Middle-drag: pan  |  Click: select",
          static_cast<int>(area.x + 12), static_cast<int>(area.y + 29), 10, Muted);
}
}

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(InitialWidth, InitialHeight, "GMC Engine | Game Creator");
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);
    gmc::audio::AudioDevice audioDevice;
    const bool audioReady=audioDevice.Start();

    World world("My GMC Project");
    gmc::assets::AssetCatalog assets;
    std::filesystem::create_directories("Project/Scenes");
    std::filesystem::create_directories("Assets");
    AddCube(world, "Cube");
    AddCube(world, "Second Cube", {-2.0f, 0.0f, 0.0f});
    Entity selected = FindEntity(world, 0);
    std::unordered_map<std::uint32_t, Model> importedModels;
    std::unordered_map<std::uint32_t, DesktopSkeletalPreview> skeletalPreviews;
    std::unordered_map<std::string, Texture2D> spriteTextures;
    EditorCamera editorCamera;
    std::vector<std::string> console{"GMC Engine editor initialized.", "Ready.",
        audioReady ? "Audio output device ready." : "Audio output device unavailable."};
    bool playing = false;
    bool showConsole = true;
    bool showAssets = true;
    const std::string scenePath = "Project/Scenes/Main.gmcscene";

    while (!WindowShouldClose()) {
        const int width = GetScreenWidth();
        const int height = GetScreenHeight();
        const float leftWidth = std::clamp(width * 0.19f, 190.0f, 270.0f);
        const float rightWidth = std::clamp(width * 0.23f, 250.0f, 330.0f);
        const float topHeight = 86.0f;
        const float bottomHeight = showAssets || showConsole ? 190.0f : 30.0f;
        const float workspaceTop = topHeight + 28.0f;
        const Rectangle left{0, topHeight, leftWidth, height - topHeight};
        const Rectangle right{width - rightWidth, topHeight, rightWidth, height - topHeight};
        const Rectangle viewport{leftWidth, workspaceTop, width - leftWidth - rightWidth,
                                  height - workspaceTop - bottomHeight};
        const Rectangle bottom{leftWidth, height - bottomHeight,
                               width - leftWidth - rightWidth, bottomHeight};
        editorCamera.Update(viewport);
        UpdateDesktopSkeletalPreviews(GetFrameTime(),importedModels,skeletalPreviews);
        if (!playing) {
            const Entity viewportHit = PickEntity(world, viewport, editorCamera.camera);
            if (world.Entities().Valid(viewportHit)) selected = viewportHit;
        }
        const bool validSelection = world.Entities().Valid(selected);
        auto* selectedTransform = validSelection ?
            world.Entities().Get<gmc::scene::TransformComponent>(selected) : nullptr;
        auto* selectedMesh = validSelection ?
            world.Entities().Get<gmc::scene::MeshRendererComponent>(selected) : nullptr;
        auto* selectedSprite = validSelection ?
            world.Entities().Get<gmc::scene::SpriteRendererComponent>(selected) : nullptr;

        if (IsFileDropped() && !playing) {
            const FilePathList dropped = LoadDroppedFiles();
            for (unsigned int i = 0; i < dropped.count; ++i) {
                const std::filesystem::path assetPath(dropped.paths[i]);
                std::string extension = assetPath.extension().string();
                std::transform(extension.begin(), extension.end(), extension.begin(),
                    [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (extension == ".wav") {
                    std::error_code audioError;
                    const auto byteCount = std::filesystem::file_size(assetPath, audioError);
                    if (audioError || byteCount == 0 || byteCount > 64u * 1024u * 1024u) {
                        console.emplace_back("WAV import failed: file is missing, empty or larger than 64 MiB.");
                        continue;
                    }
                    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(byteCount));
                    std::ifstream stream(assetPath, std::ios::binary);
                    if (!stream.read(reinterpret_cast<char*>(bytes.data()),
                                     static_cast<std::streamsize>(bytes.size()))) {
                        console.emplace_back("WAV import failed: could not read file.");
                        continue;
                    }
                    const auto decoded = gmc::audio::WaveDecoder::Decode(bytes);
                    if (!decoded) {
                        console.emplace_back("WAV import failed: " + std::string(decoded.error));
                        continue;
                    }
                    if (!audioDevice.IsRunning()) {
                        console.emplace_back("WAV decoded, but this platform has no active audio output.");
                        continue;
                    }
                    const auto voice = audioDevice.Play(decoded.clip, 1.0f, 0.0f, false);
                    console.emplace_back(voice.generation != 0
                        ? "Playing WAV: " + assetPath.filename().string()
                        : "WAV decoded, but playback could not start.");
                    continue;
                }
                if(extension==".png"||extension==".jpg"||extension==".jpeg"||extension==".bmp"||extension==".tga"){
                    Entity target=world.Entities().Valid(selected)?selected:world.CreateEntity("Sprite");
                    auto* sprite=world.Entities().Get<gmc::scene::SpriteRendererComponent>(target);
                    if(!sprite)sprite=&world.Entities().Add<gmc::scene::SpriteRendererComponent>(target);
                    sprite->texturePath=assetPath.string();
                    Image image=LoadImage(assetPath.string().c_str());
                    if(image.data){sprite->sprite.size={static_cast<float>(image.width),static_cast<float>(image.height)};UnloadImage(image);}
                    selected=target;
                    console.emplace_back("Imported sprite texture: "+assetPath.filename().string());
                    continue;
                }
                if (extension != ".obj" && extension != ".stl" && extension != ".ply" && extension != ".gltf" && extension != ".glb") {
                    console.emplace_back("Unsupported file: " + assetPath.filename().string());
                    continue;
                }
                gmc::graphics::MeshData meshData;
                bool imported=false;std::string importError;
                if(extension==".stl"){
                    const auto result=gmc::assets::StlImporter::Load(assetPath,meshData);
                    imported=result.success;importError=result.error;
                }else if(extension==".ply"){
                    const auto result=gmc::assets::PlyImporter::Load(assetPath,meshData);
                    imported=result.success;importError=result.error;
                }else if(extension==".gltf"||extension==".glb"){
                    const auto result=gmc::assets::GltfImporter::Load(assetPath,meshData);
                    imported=result.success;importError=result.error;
                }else{
                    const auto result=gmc::assets::ObjImporter::Load(assetPath,meshData);
                    imported=result.success;importError=result.error;
                }
                if (!imported) {
                    console.emplace_back("Model import failed: " + importError);
                    continue;
                }
                Model model = CreateModelFromMeshData(meshData);
                if (model.meshCount == 0) {
                    console.emplace_back("Model import failed: model is too large or GPU allocation failed.");
                    continue;
                }
                std::error_code fsError;
                std::filesystem::create_directories("Assets/Models", fsError);
                if (fsError) {
                    UnloadModel(model);
                    console.emplace_back("Could not create Assets/Models directory.");
                    continue;
                }
                std::filesystem::path storedPath = (extension==".gltf"||extension==".glb") ? assetPath :
                    (std::filesystem::path("Assets/Models") / assetPath.filename());
                for (unsigned int suffix = 1;
                     std::filesystem::exists(storedPath, fsError) &&
                     storedPath.lexically_normal() != assetPath.lexically_normal(); ++suffix) {
                    fsError.clear();
                    storedPath = std::filesystem::path("Assets/Models") /
                        (assetPath.stem().string() + "_" + std::to_string(suffix) + assetPath.extension().string());
                }
                if (storedPath.lexically_normal() != assetPath.lexically_normal()) {
                    fsError.clear();
                    std::filesystem::copy_file(assetPath, storedPath,
                        std::filesystem::copy_options::none, fsError);
                }
                if (fsError) {
                    UnloadModel(model);
                    console.emplace_back("Could not copy model into project Assets/Models.");
                    continue;
                }
                const auto entity = world.CreateEntity(assetPath.filename().string());
                auto& renderer = world.Entities().Add<gmc::scene::MeshRendererComponent>(entity);
                renderer.assetPath = storedPath.generic_string();
                importedModels.emplace(entity.index, model);
                if(!meshData.skeleton.joints.empty()&&!meshData.animations.empty()){
                    DesktopSkeletalPreview preview;
                    preview.source=meshData;
                    if(preview.player.Play(preview.source,0,true)){
                        skeletalPreviews.emplace(entity.index,std::move(preview));
                        console.emplace_back("Imported animated glTF: "+assetPath.filename().string());
                    }
                }
                (void)assets.Register(storedPath.generic_string(), "model");
                selected = entity;
                if(skeletalPreviews.find(entity.index)==skeletalPreviews.end())
                    console.emplace_back("Imported model: " + assetPath.filename().string());
            }
            UnloadDroppedFiles(dropped);
        }
        if (IsKeyPressed(KEY_DELETE) && validSelection && !playing) {
            const auto imported = importedModels.find(selected.index);
            if (imported != importedModels.end()) {
                UnloadModel(imported->second);
                importedModels.erase(imported);
            }
            skeletalPreviews.erase(selected.index);
            world.DestroyEntity(selected);
            selected = {};
            console.emplace_back("Deleted selected entity.");
        }
        if (IsKeyPressed(KEY_S) && IsKeyDown(KEY_LEFT_CONTROL)) {
            if (gmc::scene::SceneSerializer::Save(world, scenePath)) console.emplace_back("Scene saved.");
            else console.emplace_back("ERROR: scene save failed.");
        }

        BeginDrawing();
        ClearBackground(Background);
        DrawRectangle(0, 0, width, 48, Panel);
        DrawLine(0, 47, width, 47, Border);
        DrawCircle(25, 23, 15, Text);
        DrawCircle(25, 23, 10, Panel);
        Label("G", 17, 12, 22, Text);
        Label("GMC", 52, 8, 17, Text);
        Label("GAME ENGINE", 53, 27, 9, Muted);
        Label("File", 190, 17, 13, Muted);
        Label("Edit", 235, 17, 13, Muted);
        Label("Assets", 280, 17, 13, Muted);
        Label("GameObject", 340, 17, 13, Muted);
        Label("Window", 435, 17, 13, Muted);
        Label("Help", 505, 17, 13, Muted);
        DrawRectangle(0, 48, width, 38, PanelAlt);
        DrawLine(0, 85, width, 85, Border);
        if (Button("New", {10, 53, 54, 28}) && !playing) {
            AddCube(world, "GameObject");
            selected = FindEntity(world, static_cast<std::uint32_t>(world.Entities().Capacity() - 1));
        }
        if (Button("Save", {70, 53, 58, 28})) {
            console.emplace_back(gmc::scene::SceneSerializer::Save(world, scenePath) ?
                "Scene saved." : "ERROR: scene save failed.");
        }
        if (Button("+ Cube", {136, 53, 74, 28}) && !playing) {
            AddCube(world, TextFormat("Cube %i", static_cast<int>(world.Entities().Size() + 1)));
            selected = FindEntity(world, static_cast<std::uint32_t>(world.Entities().Capacity() - 1));
            console.emplace_back("Created cube.");
        }
        if (Button("Load", {216, 53, 58, 28})) {
            const bool loaded = gmc::scene::SceneSerializer::Load(world, scenePath);
            if (loaded) {
                ReleaseImportedModels(importedModels,skeletalPreviews);
                RestoreImportedModels(world, importedModels, skeletalPreviews, console);
            }
            console.emplace_back(loaded ? "Scene loaded." : "ERROR: could not load scene.");
            selected = FindEntity(world, 0);
        }
        if (Button(playing ? "Stop" : "Play", {width * 0.5f - 42, 53, 84, 28}, playing)) {
            playing = !playing;
            console.emplace_back(playing ? "Play mode started (editing locked)." : "Play mode stopped.");
        }
        if (Button("Pause", {width * 0.5f + 48, 53, 66, 28})) {
            console.emplace_back("Pause control selected.");
        }
        Label(playing ? "PLAYING" : "EDITOR", width - 90, 61, 11,
              playing ? Color{90, 220, 140, 255} : Muted);

        // Workspace tabs and hierarchy panel
        DrawRectangleRec({leftWidth, topHeight, width-leftWidth-rightWidth, 28}, Panel);
        Label("◈ Scene", static_cast<int>(leftWidth+14), 94, 12, Text);
        Label("▣ Game", static_cast<int>(leftWidth+94), 94, 12, Muted);
        DrawLine(static_cast<int>(leftWidth), 113, width-static_cast<int>(rightWidth), 113, Border);
        DrawRectangleRec(left, Panel);
        Label("HIERARCHY", 14, 64, 12, Muted);
        if (Button("+", {leftWidth - 38, 57, 26, 25}) && !playing) {
            AddCube(world, TextFormat("Cube %i", static_cast<int>(world.Entities().Size() + 1)));
            selected = FindEntity(world, static_cast<std::uint32_t>(world.Entities().Capacity() - 1));
        }
        int rowY = 94;
        for (const auto entity : world.Entities().Entities()) {
            const Rectangle row{8, static_cast<float>(rowY), leftWidth - 16, 29};
            if (entity == selected) DrawRectangleRec(row, Selected);
            if (CheckCollisionPointRec(GetMousePosition(), row) &&
                IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) selected = entity;
            Label("◇", 17, rowY + 7, 14, Accent);
            const auto name = EntityName(world, entity);
            DrawText(name.c_str(), 38, rowY + 7, 13, entity == selected ? Text : Muted);
            rowY += 31;
        }
        DrawLine(0, height - 190, static_cast<int>(leftWidth), height - 190, Border);
        Label("PROJECT", 14, height - 176, 12, Muted);
        Label("Assets", 18, height - 148, 13, Text);
        Label("Scenes", 18, height - 124, 13, Text);
        Label("Packages", 18, height - 100, 13, Text);

        // Scene viewport
        DrawViewport(world, viewport, selected, editorCamera.camera, importedModels, spriteTextures);

        // Inspector
        DrawRectangleRec(right, Panel);
        Label("INSPECTOR", static_cast<int>(right.x + 14), 64, 12, Muted);
        if (validSelection) {
            const auto name = EntityName(world, selected);
            DrawText(name.c_str(), static_cast<int>(right.x + 14), 91, 18, Text);
            DrawLine(static_cast<int>(right.x + 12), 120, width - 12, 120, Border);
            Label("TRANSFORM", static_cast<int>(right.x + 14), 134, 12, Accent);
            if (selectedTransform && !playing) {
                auto& t = selectedTransform->value;
                float x = t.position.x, y = t.position.y, z = t.position.z;
                if (Slider("Position X", x, -20, 20, right.x + 14, 160, rightWidth - 28)) t.position.x = x;
                if (Slider("Position Y", y, -20, 20, right.x + 14, 207, rightWidth - 28)) t.position.y = y;
                if (Slider("Position Z", z, -20, 20, right.x + 14, 254, rightWidth - 28)) t.position.z = z;
                if (Button("Rotate -15°", {right.x + 14, 305, 112, 29}))
                    t.rotation = (gmc::math::Quaternion::axisAngle({0,1,0}, gmc::math::radians(-15)) * t.rotation).normalized();
                if (Button("Rotate +15°", {right.x + 135, 305, 112, 29}))
                    t.rotation = (gmc::math::Quaternion::axisAngle({0,1,0}, gmc::math::radians(15)) * t.rotation).normalized();
                float sx = t.scale.x, sy = t.scale.y, sz = t.scale.z;
                if (Slider("Scale X", sx, 0.1f, 5, right.x + 14, 354, rightWidth - 28)) t.scale.x = sx;
                if (Slider("Scale Y", sy, 0.1f, 5, right.x + 14, 401, rightWidth - 28)) t.scale.y = sy;
                if (Slider("Scale Z", sz, 0.1f, 5, right.x + 14, 448, rightWidth - 28)) t.scale.z = sz;
            } else if (playing) Label("Stop play mode to edit.", static_cast<int>(right.x + 14), 164, 12, Muted);
            DrawLine(static_cast<int>(right.x + 12), 492, width - 12, 492, Border);
            Label("COMPONENTS", static_cast<int>(right.x + 14), 506, 12, Accent);
            Label("Transform", static_cast<int>(right.x + 18), 535, 13, Text);
            if (selectedMesh) {
                Label("Mesh Renderer", static_cast<int>(right.x + 18), 562, 13, Text);
                const char* visibility = selectedMesh->visible ? "Visible: ON" : "Visible: OFF";
                if (Button(visibility, {right.x + 14, 586, 120, 28}) && !playing)
                    selectedMesh->visible = !selectedMesh->visible;
                if (!playing) {
                    if (Button("Blue", {right.x + 142, 586, 58, 28})) selectedMesh->color = {0.12f,0.55f,0.92f};
                    if (Button("Orange", {right.x + 205, 586, 65, 28})) selectedMesh->color = {0.95f,0.42f,0.12f};
                }
            } else Label("No mesh renderer component", static_cast<int>(right.x + 18), 562, 12, Muted);
            if(selectedSprite){
                Label("Sprite Renderer",static_cast<int>(right.x+18),630,13,Text);
                if(Button(selectedSprite->sprite.visible?"Sprite: ON":"Sprite: OFF",{right.x+14,654,100,27})&&!playing)
                    selectedSprite->sprite.visible=!selectedSprite->sprite.visible;
                float spriteWidth=selectedSprite->sprite.size.x,spriteHeight=selectedSprite->sprite.size.y;
                if(!playing){
                    if(Slider("Sprite Width",spriteWidth,1,2048,right.x+14,690,rightWidth-28))selectedSprite->sprite.size.x=spriteWidth;
                    if(Slider("Sprite Height",spriteHeight,1,2048,right.x+14,735,rightWidth-28))selectedSprite->sprite.size.y=spriteHeight;
                    float rotation=gmc::math::degrees(selectedSprite->sprite.rotationRadians);
                    if(Slider("Sprite Rotation",rotation,-180,180,right.x+14,780,rightWidth-28))
                        selectedSprite->sprite.rotationRadians=gmc::math::radians(rotation);
                }
                Label(selectedSprite->texturePath.empty()?"No sprite texture":"Texture assigned",
                      static_cast<int>(right.x+18),835,11,Muted);
            }else if(Button("Add Sprite Renderer",{right.x+14,630,rightWidth-28,30})&&!playing){
                gmc::scene::SpriteRendererComponent component;component.sprite.size={128,128};
                selectedSprite=&world.Entities().Add<gmc::scene::SpriteRendererComponent>(selected,std::move(component));
            }
            if (Button("Delete Entity", {right.x + 14.0f, static_cast<float>(height - 76), rightWidth - 28.0f, 32.0f}) && !playing) {
                const auto imported = importedModels.find(selected.index);
                if (imported != importedModels.end()) {
                    UnloadModel(imported->second);
                    importedModels.erase(imported);
                }
                world.DestroyEntity(selected); selected = {};
                console.emplace_back("Deleted selected entity.");
            }
        } else {
            Label("Select an object in the", static_cast<int>(right.x + 14), 100, 13, Muted);
            Label("Hierarchy to edit it.", static_cast<int>(right.x + 14), 120, 13, Muted);
        }

        // Bottom content browser and console
        DrawRectangleRec(bottom, Panel);
        DrawLine(static_cast<int>(bottom.x), static_cast<int>(bottom.y),
                 width, static_cast<int>(bottom.y), Border);
        if (Button(showAssets ? "Project" : "Open Project",
                   {bottom.x + 8, bottom.y + 4, 82, 25}, showAssets)) showAssets = true;
        if (Button(showConsole ? "Console" : "Open Console",
                   {bottom.x + 94, bottom.y + 4, 88, 25}, showConsole)) showConsole = true;
        if (showAssets) {
            Label("Assets", static_cast<int>(bottom.x + 14), static_cast<int>(bottom.y + 39), 11, Accent);
            Label("Materials     Models     Prefabs     Scenes     Scripts     Textures",
                  static_cast<int>(bottom.x + 14), static_cast<int>(bottom.y + 61), 12, Muted);
            int assetY = static_cast<int>(bottom.y + 91);
            std::error_code scanError;
            const std::filesystem::path assetRoot("Assets");
            if (std::filesystem::exists(assetRoot, scanError)) {
                int shown = 0;
                for (const auto& entry : std::filesystem::directory_iterator(assetRoot,
                         std::filesystem::directory_options::skip_permission_denied, scanError)) {
                    if (shown >= 8 || scanError) break;
                    const std::string name = entry.path().filename().string();
                    const bool directory = entry.is_directory(scanError);
                    DrawRectangleRec({bottom.x + 14 + shown * 118.0f, static_cast<float>(assetY),
                                      108, 66}, PanelAlt);
                    Label(directory ? "[DIR]" : "[FILE]",
                          static_cast<int>(bottom.x + 22 + shown * 118.0f), assetY + 8, 10, Accent);
                    DrawText(name.c_str(), static_cast<int>(bottom.x + 22 + shown * 118.0f),
                             assetY + 31, 10, Text);
                    ++shown;
                }
                if (shown == 0) Label("No assets yet — drag files into the Scene view to import.",
                                      static_cast<int>(bottom.x + 14), assetY + 8, 11, Muted);
            } else Label("Assets folder will be created when you import files.",
                         static_cast<int>(bottom.x + 14), assetY + 8, 11, Muted);
        }
        if (showConsole) {
            const int consoleX = static_cast<int>(bottom.x + (showAssets ? bottom.width * 0.58f : 14.0f));
            const int consoleY = static_cast<int>(bottom.y + 39);
            if (showAssets) DrawLine(consoleX - 12, consoleY - 8, consoleX - 12,
                                     static_cast<int>(bottom.y + bottom.height - 10), Border);
            Label("CONSOLE", consoleX, consoleY, 11, Accent);
            const int first = std::max(0, static_cast<int>(console.size()) - 5);
            int logY = consoleY + 20;
            for (int i = first; i < static_cast<int>(console.size()); ++i, logY += 24)
                DrawText(console[static_cast<std::size_t>(i)].c_str(), consoleX, logY, 11, Muted);
        }
        EndDrawing();
    }

    ReleaseImportedModels(importedModels,skeletalPreviews);
    for(auto& [path,texture]:spriteTextures){(void)path;if(texture.id!=0)UnloadTexture(texture);}
    audioDevice.Stop();
    CloseWindow();
    return 0;
}
