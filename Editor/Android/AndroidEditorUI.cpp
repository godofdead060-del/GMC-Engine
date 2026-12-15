#include "AndroidEditorUI.hpp"
#include "gmc/scene/SceneSerializer.hpp"
#include <imgui.h>
#include <algorithm>
#include <cstdio>

namespace gmc::editor::android {
namespace {
void SetEditorStyle() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 7.0f;
    s.ChildRounding = 6.0f;
    s.FrameRounding = 5.0f;
    s.PopupRounding = 5.0f;
    s.ScrollbarRounding = 8.0f;
    s.GrabRounding = 5.0f;
    s.WindowBorderSize = 1.0f;
    s.FrameBorderSize = 0.0f;
    s.WindowPadding = ImVec2(12.0f, 10.0f);
    s.FramePadding = ImVec2(10.0f, 7.0f);
    s.ItemSpacing = ImVec2(8.0f, 8.0f);
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.075f, 0.090f, 0.120f, 0.96f);
    c[ImGuiCol_ChildBg] = ImVec4(0.055f, 0.067f, 0.090f, 0.94f);
    c[ImGuiCol_Border] = ImVec4(0.18f, 0.22f, 0.29f, 1.0f);
    c[ImGuiCol_FrameBg] = ImVec4(0.13f, 0.16f, 0.21f, 1.0f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.19f, 0.27f, 0.38f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.13f, 0.31f, 0.52f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.18f, 0.42f, 0.68f, 1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.10f, 0.25f, 0.43f, 1.0f);
    c[ImGuiCol_Header] = ImVec4(0.13f, 0.29f, 0.46f, 1.0f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.17f, 0.37f, 0.57f, 1.0f);
    c[ImGuiCol_CheckMark] = ImVec4(0.30f, 0.68f, 1.0f, 1.0f);
}
void DrawToolbar(gmc::scene::gmc::scene::World& world, EditorState& state, const std::string& scenePath) {
    const float width = ImGui::GetIO().DisplaySize.x;
    ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(width, 58), ImGuiCond_Always);
    ImGui::Begin("GMC Toolbar", nullptr, ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextColored(ImVec4(0.30f, 0.68f, 1.0f, 1.0f), "GMC");
    ImGui::SameLine();
    ImGui::TextDisabled("ENGINE  |  ANDROID EDITOR");
    ImGui::SameLine();
    if (ImGui::Button("+  Cube")) {
        const auto e = world.CreateEntity("Cube");
        world.Entities().Add<scene::MeshRendererComponent>(e);
        state.selected = e;
        state.status = "Cube created";
    }
    ImGui::SameLine();
    if (ImGui::Button(state.playing ? "Stop" : "Play")) {
        state.playing = !state.playing;
        state.status = state.playing ? "Play mode (preview)" : "Edit mode";
    }
    ImGui::SameLine();
    if (ImGui::Button("Save")) {
        if (scene::SceneSerializer::Save(world, scenePath))
            state.status = "Scene saved to app storage";
        else
            state.status = "Save failed";
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", state.status.c_str());
    ImGui::End();
}
void DrawHierarchy(gmc::scene::gmc::scene::World& world, EditorState& state, float screenHeight) {
    ImGui::SetNextWindowPos(ImVec2(0, 58), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(245, screenHeight - 164), ImGuiCond_Always);
    ImGui::Begin("Hierarchy", nullptr, ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);
    ImGui::TextDisabled("SCENE OBJECTS");
    ImGui::Separator();
    for (const auto entity : world.Entities().Entities()) {
        const auto* name = world.Entities().Get<scene::Name>(entity);
        if (!name) continue;
        char label[160]{};
        std::snprintf(label, sizeof(label), "%s  [%u]", name->value.c_str(), entity.index);
        if (ImGui::Selectable(label, state.selected == entity, 0, ImVec2(0, 34)))
            state.selected = entity;
    }
    if (world.Entities().Entities().empty())
        ImGui::TextDisabled("No objects in scene");
    ImGui::End();
}
void DrawInspector(gmc::scene::gmc::scene::World& world, EditorState& state, float screenWidth, float screenHeight) {
    const float panelWidth = std::clamp(screenWidth * 0.25f, 250.0f, 330.0f);
    ImGui::SetNextWindowPos(ImVec2(screenWidth - panelWidth, 58), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(panelWidth, screenHeight - 164), ImGuiCond_Always);
    ImGui::Begin("Inspector", nullptr, ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);
    ImGui::TextDisabled("SELECTED OBJECT");
    ImGui::Separator();
    if (!world.Entities().Valid(state.selected)) {
        ImGui::TextDisabled("Select an object in the Hierarchy.");
        ImGui::End();
        return;
    }
    auto* name = world.Entities().Get<scene::Name>(state.selected);
    auto* transform = world.Entities().Get<scene::TransformComponent>(state.selected);
    if (name) {
        char buffer[128]{};
        std::snprintf(buffer, sizeof(buffer), "%s", name->value.c_str());
        if (ImGui::InputText("Name", buffer, sizeof(buffer))) name->value = buffer;
    }
    if (transform) {
        ImGui::Spacing();
        ImGui::Text("Transform");
        ImGui::DragFloat3("Position", &transform->value.position.x, 0.05f);
        ImGui::DragFloat3("Scale", &transform->value.scale.x, 0.05f, 0.01f, 100.0f);
        ImGui::TextDisabled("Rotation is stored as a quaternion.");
    }
    auto* mesh = world.Entities().Get<scene::MeshRendererComponent>(state.selected);
    if (mesh) {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Mesh Renderer");
        ImGui::Checkbox("Visible", &mesh->visible);
        ImGui::ColorEdit3("Tint", &mesh->color.x);
        ImGui::TextDisabled("Current Android renderer uses a cube mesh.");
    } else {
        ImGui::TextDisabled("No Mesh Renderer component");
    }
    if (ImGui::Button("Delete Object", ImVec2(-1, 38))) {
        world.DestroyEntity(state.selected);
        state.selected = {};
        state.status = "Object deleted";
    }
    ImGui::End();
}
void DrawBottomPanel(float screenWidth, float screenHeight) {
    ImGui::SetNextWindowPos(ImVec2(245, screenHeight - 106), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(std::max(220.0f, screenWidth - 245.0f -
        std::clamp(screenWidth * 0.25f, 250.0f, 330.0f)), 106), ImGuiCond_Always);
    ImGui::Begin("Content Browser", nullptr, ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);
    ImGui::TextDisabled("CONTENT BROWSER");
    ImGui::SameLine();
    ImGui::TextDisabled("  |  Project assets");
    ImGui::Separator();
    ImGui::TextDisabled("Assets folder is ready for the Android import workflow.");
    ImGui::End();
}
}
void DrawEditor(gmc::scene::gmc::scene::gmc::scene::World& world, EditorState& state, const std::string& scenePath) {
    static bool styled = false;
    if (!styled) { SetEditorStyle(); styled = true; }
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float w = display.x;
    const float h = display.y;
    DrawToolbar(world, state, scenePath);
    DrawHierarchy(world, state, h);
    DrawInspector(world, state, w, h);
    DrawBottomPanel(w, h);
    ImGui::SetNextWindowPos(ImVec2(258, 70), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(std::max(120.0f, w - 258.0f -
        std::clamp(w * 0.25f, 250.0f, 330.0f)), h - 190), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.18f);
    ImGui::Begin("Scene View", nullptr, ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);
    ImGui::TextDisabled("SCENE VIEWPORT");
    ImGui::SameLine();
    ImGui::TextDisabled("  •  3D preview behind panels");
    ImGui::End();
}
}
