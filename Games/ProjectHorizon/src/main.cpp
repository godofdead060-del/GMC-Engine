#include "raylib.h"
#include "gmc/scene/World.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace {
using gmc::ecs::Entity;
using gmc::scene::World;

struct GameState {
    World world{"Project Horizon - Coastal District"};
    Entity player{};
    Entity vehicle{};
    Vector3 playerPosition{0.0f, 1.0f, 4.0f};
    Vector3 vehiclePosition{4.0f, 0.75f, 4.0f};
    Vector3 objective{0.0f, 0.0f, -24.0f};
    float playerYaw{0.0f};
    float cameraYaw{0.0f};
    float cameraPitch{0.32f};
    float vehicleSpeed{0.0f};
    bool driving{false};
    bool objectiveComplete{false};
};

Color ToRayColor(gmc::math::Vec3 c) {
    return Color{
        static_cast<unsigned char>(std::clamp(c.x * 255.0f, 0.0f, 255.0f)),
        static_cast<unsigned char>(std::clamp(c.y * 255.0f, 0.0f, 255.0f)),
        static_cast<unsigned char>(std::clamp(c.z * 255.0f, 0.0f, 255.0f)), 255};
}

Entity AddBlock(World& world, const char* name, Vector3 position,
                Vector3 scale, gmc::math::Vec3 color) {
    const Entity e = world.CreateEntity(name);
    auto* transform = world.Entities().Get<gmc::scene::TransformComponent>(e);
    auto* mesh = world.Entities().Add<gmc::scene::MeshRendererComponent>(e);
    transform->value.position = {position.x, position.y, position.z};
    transform->value.scale = {scale.x, scale.y, scale.z};
    mesh->color = color;
    mesh->roughness = 0.78f;
    return e;
}

void BuildDistrict(GameState& game) {
    AddBlock(game.world, "Coastal ground", {0.0f, -0.35f, -12.0f},
             {100.0f, 0.5f, 100.0f}, {0.24f, 0.34f, 0.27f});
    AddBlock(game.world, "Main boulevard", {0.0f, -0.06f, -12.0f},
             {12.0f, 0.12f, 100.0f}, {0.12f, 0.13f, 0.15f});
    AddBlock(game.world, "Cross street", {0.0f, -0.04f, -18.0f},
             {72.0f, 0.14f, 8.0f}, {0.13f, 0.14f, 0.16f});

    const gmc::math::Vec3 buildingColors[] = {
        {0.48f, 0.55f, 0.62f}, {0.66f, 0.58f, 0.47f},
        {0.38f, 0.48f, 0.52f}, {0.58f, 0.61f, 0.64f}};
    for (int i = 0; i < 12; ++i) {
        const float side = (i % 2 == 0) ? -1.0f : 1.0f;
        const float z = -4.0f - static_cast<float>(i / 2) * 10.0f;
        const float x = side * (13.0f + static_cast<float>(i % 3) * 5.0f);
        const float height = 7.0f + static_cast<float>((i * 7) % 13);
        AddBlock(game.world, "City building", {x, height * 0.5f, z},
                 {7.0f, height, 7.0f}, buildingColors[i % 4]);
    }

    for (int i = 0; i < 18; ++i) {
        const float x = (i % 2 == 0) ? -8.0f : 8.0f;
        const float z = 5.0f - static_cast<float>(i) * 5.0f;
        AddBlock(game.world, "Street tree trunk", {x, 1.1f, z},
                 {0.55f, 2.2f, 0.55f}, {0.30f, 0.19f, 0.10f});
        AddBlock(game.world, "Street tree canopy", {x, 3.1f, z},
                 {2.8f, 2.8f, 2.8f}, {0.13f, 0.35f, 0.19f});
    }

    AddBlock(game.world, "Harbour terminal", {29.0f, 4.0f, -34.0f},
             {16.0f, 8.0f, 18.0f}, {0.42f, 0.53f, 0.58f});
    AddBlock(game.world, "Waterfront", {0.0f, -0.18f, -64.0f},
             {100.0f, 0.2f, 24.0f}, {0.06f, 0.27f, 0.38f});

    game.player = game.world.CreateEntity("Player");
    game.world.Entities().Get<gmc::scene::TransformComponent>(game.player)->value.position =
        {game.playerPosition.x, game.playerPosition.y, game.playerPosition.z};
    game.world.Entities().Add<gmc::scene::CameraComponent>(game.player)->primary = true;

    game.vehicle = game.world.CreateEntity("Prototype vehicle");
    game.world.Entities().Get<gmc::scene::TransformComponent>(game.vehicle)->value.position =
        {game.vehiclePosition.x, game.vehiclePosition.y, game.vehiclePosition.z};
    game.world.Entities().Add<gmc::scene::MeshRendererComponent>(game.vehicle)->color =
        {0.72f, 0.16f, 0.10f};
}

void DrawWorld(const GameState& game) {
    const auto& registry = game.world.Entities();
    for (const Entity e : registry.Entities()) {
        if (e == game.player || e == game.vehicle) continue;
        const auto* transform = registry.Get<gmc::scene::TransformComponent>(e);
        const auto* mesh = registry.Get<gmc::scene::MeshRendererComponent>(e);
        if (!transform || !mesh || !mesh->visible) continue;
        const auto& p = transform->value.position;
        const auto& s = transform->value.scale;
        const Vector3 position{p.x, p.y, p.z};
        const Vector3 size{s.x, s.y, s.z};
        DrawCubeV(position, size, ToRayColor(mesh->color));
        if (size.y > 4.0f && size.x > 4.0f) {
            const int floors = std::max(2, static_cast<int>(size.y / 2.8f));
            for (int floor = 0; floor < floors; ++floor) {
                const float y = p.y - s.y * 0.5f + 1.2f + floor * 2.8f;
                for (int column = -1; column <= 1; ++column) {
                    DrawCube({p.x + column * s.x * 0.27f, y, p.z + s.z * 0.5f + 0.02f},
                             s.x * 0.12f, 0.85f, 0.06f, Color{115, 174, 197, 255});
                    DrawCube({p.x + column * s.x * 0.27f, y, p.z - s.z * 0.5f - 0.02f},
                             s.x * 0.12f, 0.85f, 0.06f, Color{115, 174, 197, 255});
                }
            }
        }
    }
}

void DrawPlayer(Vector3 p, float yaw) {
    DrawCylinder({p.x, p.y - 0.48f, p.z}, 0.34f, 0.30f, 1.0f, 10,
                 Color{40, 88, 145, 255});
    DrawSphere({p.x, p.y + 0.22f, p.z}, 0.27f, Color{205, 165, 128, 255});
    const Vector3 forward{std::sin(yaw), 0.0f, -std::cos(yaw)};
    DrawCylinderEx({p.x, p.y - 0.05f, p.z},
                   {p.x + forward.x * 0.8f, p.y - 0.05f, p.z + forward.z * 0.8f},
                   0.07f, 0.07f, 6, Color{235, 210, 170, 255});
}

void DrawVehicle(Vector3 p, float yaw) {
    const Vector3 forward{std::sin(yaw), 0.0f, -std::cos(yaw)};
    DrawCube({p.x, p.y, p.z}, 2.2f, 0.9f, 4.0f, Color{177, 43, 31, 255});
    DrawCube({p.x, p.y + 0.62f, p.z - 0.12f}, 1.65f, 0.55f, 1.9f,
             Color{55, 86, 104, 255});
    for (float side : {-1.0f, 1.0f}) {
        for (float end : {-1.25f, 1.25f}) {
            DrawCylinder({p.x + side * 1.08f, p.y - 0.38f, p.z + end},
                         0.34f, 0.34f, 0.22f, 12, Color{24, 25, 28, 255});
        }
    }
    DrawSphere({p.x + forward.x * 1.05f, p.y + 0.02f, p.z + forward.z * 1.05f},
               0.08f, Color{255, 239, 185, 255});
}

void DrawHud(const GameState& game) {
    DrawRectangle(18, 18, 360, 106, Color{12, 18, 26, 210});
    DrawText("PROJECT HORIZON  |  PLAYABLE GREYBOX", 32, 30, 16, RAYWHITE);
    DrawText(game.driving ? "WASD: drive   E: exit   RMB: camera" :
                            "WASD: move   SHIFT: run   E: drive   RMB: camera",
             32, 57, 13, Color{190, 205, 220, 255});
    DrawText(game.objectiveComplete ? "OBJECTIVE COMPLETE: Waterfront reached" :
                                     "OBJECTIVE: Explore the waterfront marker",
             32, 82, 13, Color{120, 220, 165, 255});
    DrawFPS(GetScreenWidth() - 90, 18);
}
} // namespace

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    InitWindow(1440, 900, "Project Horizon - GMC Engine Prototype");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(120);
    DisableCursor();

    GameState game;
    BuildDistrict(game);
    float vehicleYaw = 0.0f;
    Camera3D camera{};
    camera.up = {0.0f, 1.0f, 0.0f};
    camera.fovy = 58.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    while (!WindowShouldClose()) {
        const float dt = std::min(GetFrameTime(), 0.05f);
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
            const Vector2 delta = GetMouseDelta();
            game.cameraYaw -= delta.x * 0.0035f;
            game.cameraPitch = std::clamp(game.cameraPitch + delta.y * 0.0025f, -0.05f, 0.85f);
        }
        if (IsKeyPressed(KEY_E)) {
            if (game.driving) {
                game.driving = false;
                game.playerPosition = {game.vehiclePosition.x + 2.0f, 1.0f, game.vehiclePosition.z};
            } else if (Vector3Distance(game.playerPosition, game.vehiclePosition) < 4.0f) {
                game.driving = true;
                game.vehicleSpeed = 0.0f;
            }
        }

        if (game.driving) {
            const float throttle = (IsKeyDown(KEY_W) ? 1.0f : 0.0f) -
                                   (IsKeyDown(KEY_S) ? 1.0f : 0.0f);
            const float steering = (IsKeyDown(KEY_D) ? 1.0f : 0.0f) -
                                   (IsKeyDown(KEY_A) ? 1.0f : 0.0f);
            game.vehicleSpeed = std::clamp(game.vehicleSpeed + throttle * 14.0f * dt,
                                           -8.0f, 24.0f);
            if (throttle == 0.0f) game.vehicleSpeed *= std::pow(0.88f, dt * 60.0f);
            vehicleYaw += steering * std::clamp(std::abs(game.vehicleSpeed) / 12.0f, 0.15f, 1.0f)
                          * 1.6f * dt;
            game.vehiclePosition.x += std::sin(vehicleYaw) * game.vehicleSpeed * dt;
            game.vehiclePosition.z -= std::cos(vehicleYaw) * game.vehicleSpeed * dt;
            game.vehiclePosition.x = std::clamp(game.vehiclePosition.x, -42.0f, 42.0f);
            game.vehiclePosition.z = std::clamp(game.vehiclePosition.z, -58.0f, 30.0f);
            game.playerPosition = game.vehiclePosition;
            game.playerPosition.y += 0.0f;
        } else {
            const float forward = (IsKeyDown(KEY_W) ? 1.0f : 0.0f) -
                                  (IsKeyDown(KEY_S) ? 1.0f : 0.0f);
            const float strafe = (IsKeyDown(KEY_D) ? 1.0f : 0.0f) -
                                 (IsKeyDown(KEY_A) ? 1.0f : 0.0f);
            const float speed = IsKeyDown(KEY_LEFT_SHIFT) ? 8.0f : 4.5f;
            Vector3 move{std::sin(game.cameraYaw) * forward + std::cos(game.cameraYaw) * strafe,
                         0.0f,
                         -std::cos(game.cameraYaw) * forward + std::sin(game.cameraYaw) * strafe};
            const float length = std::sqrt(move.x * move.x + move.z * move.z);
            if (length > 0.001f) {
                move.x /= length; move.z /= length;
                game.playerPosition.x += move.x * speed * dt;
                game.playerPosition.z += move.z * speed * dt;
                game.playerYaw = std::atan2(move.x, -move.z);
            }
            game.playerPosition.x = std::clamp(game.playerPosition.x, -45.0f, 45.0f);
            game.playerPosition.z = std::clamp(game.playerPosition.z, -60.0f, 32.0f);
        }

        if (Vector3Distance(game.playerPosition, game.objective) < 5.0f)
            game.objectiveComplete = true;

        auto* playerTransform = game.world.Entities().Get<gmc::scene::TransformComponent>(game.player);
        playerTransform->value.position = {game.playerPosition.x, game.playerPosition.y,
                                           game.playerPosition.z};
        auto* vehicleTransform = game.world.Entities().Get<gmc::scene::TransformComponent>(game.vehicle);
        vehicleTransform->value.position = {game.vehiclePosition.x, game.vehiclePosition.y,
                                            game.vehiclePosition.z};
        vehicleTransform->value.rotation = gmc::math::Quaternion::axisAngle(
            {0.0f, 1.0f, 0.0f}, vehicleYaw);

        const float cameraDistance = game.driving ? 11.0f : 7.0f;
        const Vector3 focus = game.driving ? game.vehiclePosition : game.playerPosition;
        const Vector3 offset{std::sin(game.cameraYaw) * cameraDistance * std::cos(game.cameraPitch),
                             2.0f + cameraDistance * std::sin(game.cameraPitch),
                             std::cos(game.cameraYaw) * cameraDistance * std::cos(game.cameraPitch)};
        camera.position = {focus.x + offset.x, focus.y + offset.y, focus.z + offset.z};
        camera.target = {focus.x, focus.y + 0.8f, focus.z};

        BeginDrawing();
        ClearBackground(Color{120, 166, 195, 255});
        BeginMode3D(camera);
        DrawPlane({0.0f, -0.62f, -12.0f}, {120.0f, 120.0f}, Color{57, 83, 62, 255});
        DrawGrid(60, 2.0f);
        DrawWorld(game);
        DrawSphere(game.objective, 0.8f, game.objectiveComplete ?
                   Color{60, 210, 120, 255} : Color{255, 190, 55, 255});
        DrawSphereWires(game.objective, 1.2f, 10, 10, RAYWHITE);
        if (!game.driving) DrawPlayer(game.playerPosition, game.playerYaw);
        DrawVehicle(game.vehiclePosition, vehicleYaw);
        EndMode3D();
        DrawHud(game);
        EndDrawing();
    }

    EnableCursor();
    CloseWindow();
    return 0;
}
