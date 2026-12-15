#include "raylib.h"
#include "gmc/core/Log.hpp"
#include "gmc/scene/World.hpp"
#include "gmc/scene/SceneSerializer.hpp"
#include "gmc/assets/AssetCatalog.hpp"
#include "gmc/assets/AssetScanner.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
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
void DrawViewport(World& world, Rectangle area, Entity selected) {
    DrawRectangleRec(area, Color{17, 21, 29, 255});
    BeginScissorMode(static_cast<int>(area.x), static_cast<int>(area.y),
                     static_cast<int>(area.width), static_cast<int>(area.height));
    Camera3D camera{};
    camera.position = {7.0f, 6.0f, 9.0f};
    camera.target = {0.0f, 0.0f, 0.0f};
    camera.up = {0.0f, 1.0f, 0.0f};
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;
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
        DrawCubeV(position, size, color);
        DrawCubeWiresV(position, size, entity == selected ? RAYWHITE : Color{12, 15, 20, 255});
    }
    EndMode3D();
    EndScissorMode();
    DrawRectangleLinesEx(area, 1.0f, Border);
    Label("SCENE VIEW", static_cast<int>(area.x + 12), static_cast<int>(area.y + 10), 12, Muted);
}
}

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(InitialWidth, InitialHeight, "GMC Engine | Game Creator");
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);

    World world("My GMC Project");
    gmc::assets::AssetCatalog assets;
    std::filesystem::create_directories("Project/Scenes");
    std::filesystem::create_directories("Assets");
    AddCube(world, "Cube");
    AddCube(world, "Second Cube", {-2.0f, 0.0f, 0.0f});
    Entity selected = FindEntity(world, 0);
    std::vector<std::string> console{"GMC Engine editor initialized.", "Ready."};
    bool playing = false;
    bool showConsole = true;
    bool showAssets = true;
    const std::string scenePath = "Project/Scenes/Main.gmcscene";

    while (!WindowShouldClose()) {
        const int width = GetScreenWidth();
        const int height = GetScreenHeight();
        const float leftWidth = 220.0f;
        const float rightWidth = 285.0f;
        const float topHeight = 48.0f;
        const float bottomHeight = showConsole ? 150.0f : 34.0f;
        const Rectangle left{0, topHeight, leftWidth, height - topHeight};
        const Rectangle right{width - rightWidth, topHeight, rightWidth, height - topHeight};
        const Rectangle viewport{leftWidth, topHeight, width - leftWidth - rightWidth,
                                  height - topHeight - bottomHeight};
        const Rectangle bottom{leftWidth, height - bottomHeight,
                               width - leftWidth - rightWidth, bottomHeight};
        const bool validSelection = world.Entities().Valid(selected);
        auto* selectedTransform = validSelection ?
            world.Entities().Get<gmc::scene::TransformComponent>(selected) : nullptr;
        auto* selectedMesh = validSelection ?
            world.Entities().Get<gmc::scene::MeshRendererComponent>(selected) : nullptr;

        if (IsKeyPressed(KEY_DELETE) && validSelection && !playing) {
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
        DrawRectangle(0, 0, width, static_cast<int>(topHeight), Panel);
        DrawLine(0, static_cast<int>(topHeight), width, static_cast<int>(topHeight), Border);
        Label("GMC", 16, 14, 20, Accent);
        Label("ENGINE", 66, 17, 15, Text);
        Label("File", 170, 17, 14, Muted);
        Label("Edit", 210, 17, 14, Muted);
        Label("Window", 250, 17, 14, Muted);
        if (Button("+ Cube", {330, 8, 82, 32}) && !playing) {
            AddCube(world, TextFormat("Cube %i", static_cast<int>(world.Entities().Size() + 1)));
            selected = FindEntity(world, static_cast<std::uint32_t>(world.Entities().Capacity() - 1));
            console.emplace_back("Created cube.");
        }
        if (Button("Save", {420, 8, 66, 32})) {
            console.emplace_back(gmc::scene::SceneSerializer::Save(world, scenePath) ?
                "Scene saved to Project/Scenes/Main.gmcscene." : "ERROR: scene save failed.");
        }
        if (Button("Load", {492, 8, 66, 32})) {
            console.emplace_back(gmc::scene::SceneSerializer::Load(world, scenePath) ?
                "Scene loaded." : "ERROR: could not load scene.");
            selected = FindEntity(world, 0);
        }
        if (Button(playing ? "Stop" : "Play", {width - 170.0f, 8, 72, 32}, playing)) {
            playing = !playing;
            console.emplace_back(playing ? "Play mode started (editing locked)." : "Play mode stopped.");
        }
        Label(playing ? "PLAYING" : "EDIT MODE", width - 88, 18, 11,
              playing ? Color{90, 220, 140, 255} : Muted);

        // Hierarchy panel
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
        Label("Assets/", 18, height - 148, 13, Text);
        Label("Project/Scenes/", 18, height - 124, 13, Text);

        // Scene viewport
        DrawViewport(world, viewport, selected);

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
            if (Button("Delete Entity", {right.x + 14.0f, static_cast<float>(height - 76), rightWidth - 28.0f, 32.0f}) && !playing) {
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
        if (Button(showConsole ? "Hide Console" : "Show Console",
                   {bottom.x + 12, bottom.y + 5, 112, 25})) showConsole = !showConsole;
        if (Button(showAssets ? "Hide Assets" : "Show Assets",
                   {bottom.x + 132, bottom.y + 5, 104, 25})) showAssets = !showAssets;
        if (showAssets && showConsole) {
            Label("CONTENT", static_cast<int>(bottom.x + 12), static_cast<int>(bottom.y + 38), 11, Accent);
            Label("Assets/   (drop your models, textures and audio here)", static_cast<int>(bottom.x + 12),
                  static_cast<int>(bottom.y + 58), 12, Muted);
            Label(TextFormat("%i indexed assets", static_cast<int>(assets.Size())),
                  static_cast<int>(bottom.x + 12), static_cast<int>(bottom.y + 82), 12, Text);
            Label("CONSOLE", static_cast<int>(bottom.x + 270), static_cast<int>(bottom.y + 38), 11, Accent);
            int logY = static_cast<int>(bottom.y + 58);
            const int first = std::max(0, static_cast<int>(console.size()) - 4);
            for (int i = first; i < static_cast<int>(console.size()); ++i, logY += 18)
                DrawText(console[static_cast<std::size_t>(i)].c_str(),
                         static_cast<int>(bottom.x + 270), logY, 12, Muted);
        } else if (showAssets) {
            Label("CONTENT", static_cast<int>(bottom.x + 12), static_cast<int>(bottom.y + 39), 11, Accent);
            Label("Assets/   (drop your models, textures and audio here)", static_cast<int>(bottom.x + 12),
                  static_cast<int>(bottom.y + 62), 12, Muted);
        } else if (showConsole) {
            Label("CONSOLE", static_cast<int>(bottom.x + 12), static_cast<int>(bottom.y + 39), 11, Accent);
            int logY = static_cast<int>(bottom.y + 60);
            const int first = std::max(0, static_cast<int>(console.size()) - 4);
            for (int i = first; i < static_cast<int>(console.size()); ++i, logY += 18)
                DrawText(console[static_cast<std::size_t>(i)].c_str(),
                         static_cast<int>(bottom.x + 12), logY, 12, Muted);
        }
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
