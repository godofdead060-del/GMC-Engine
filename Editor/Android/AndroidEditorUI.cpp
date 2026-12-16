#include "AndroidEditorUI.hpp"
#include "gmc/scene/SceneSerializer.hpp"
#include "gmc/scene/MaterialSerializer.hpp"
#include "gmc/scene/ProjectSerializer.hpp"
#include "gmc/graphics/Mesh.hpp"
#include "gmc/graphics/TerrainTools.hpp"
#include "gmc/core/Profiler.hpp"
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <system_error>

namespace gmc::editor::android {
namespace {
void SetEditorStyle() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 5.0f;
    s.ChildRounding = 4.0f;
    s.FrameRounding = 3.0f;
    s.PopupRounding = 4.0f;
    s.ScrollbarRounding = 5.0f;
    s.GrabRounding = 3.0f;
    s.TabRounding = 3.0f;
    s.WindowBorderSize = 1.0f;
    s.ChildBorderSize = 1.0f;
    s.FrameBorderSize = 0.0f;
    s.PopupBorderSize = 1.0f;
    s.WindowPadding = ImVec2(10.0f, 8.0f);
    s.FramePadding = ImVec2(10.0f, 8.0f);
    s.ItemSpacing = ImVec2(8.0f, 7.0f);
    s.ItemInnerSpacing = ImVec2(7.0f, 5.0f);
    s.ScrollbarSize = 18.0f;
    s.GrabMinSize = 12.0f;
    // Scale controls for touch while keeping enough room for the viewport.
    s.ScaleAllSizes(1.22f);
    ImGui::GetIO().FontGlobalScale = 1.28f;

    // Unreal-inspired dark slate editor palette with restrained orange selection.
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                 = ImVec4(0.91f,0.92f,0.94f,1.00f);
    c[ImGuiCol_TextDisabled]         = ImVec4(0.48f,0.52f,0.58f,1.00f);
    c[ImGuiCol_WindowBg]             = ImVec4(0.075f,0.082f,0.095f,1.00f);
    c[ImGuiCol_ChildBg]              = ImVec4(0.055f,0.061f,0.072f,1.00f);
    c[ImGuiCol_PopupBg]              = ImVec4(0.095f,0.104f,0.119f,0.99f);
    c[ImGuiCol_Border]               = ImVec4(0.17f,0.19f,0.22f,1.00f);
    c[ImGuiCol_BorderShadow]         = ImVec4(0.00f,0.00f,0.00f,0.00f);
    c[ImGuiCol_FrameBg]              = ImVec4(0.12f,0.13f,0.15f,1.00f);
    c[ImGuiCol_FrameBgHovered]       = ImVec4(0.19f,0.20f,0.22f,1.00f);
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.22f,0.23f,0.25f,1.00f);
    c[ImGuiCol_TitleBg]              = ImVec4(0.055f,0.061f,0.071f,1.00f);
    c[ImGuiCol_TitleBgActive]        = ImVec4(0.105f,0.115f,0.130f,1.00f);
    c[ImGuiCol_TitleBgCollapsed]     = ImVec4(0.055f,0.061f,0.071f,1.00f);
    c[ImGuiCol_MenuBarBg]            = ImVec4(0.085f,0.092f,0.105f,1.00f);
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0.045f,0.050f,0.059f,0.70f);
    c[ImGuiCol_ScrollbarGrab]        = ImVec4(0.24f,0.26f,0.29f,1.00f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.33f,0.35f,0.38f,1.00f);
    c[ImGuiCol_ScrollbarGrabActive]  = ImVec4(0.42f,0.44f,0.47f,1.00f);
    c[ImGuiCol_CheckMark]            = ImVec4(1.00f,0.53f,0.18f,1.00f);
    c[ImGuiCol_SliderGrab]           = ImVec4(0.86f,0.42f,0.14f,1.00f);
    c[ImGuiCol_SliderGrabActive]     = ImVec4(1.00f,0.57f,0.22f,1.00f);
    c[ImGuiCol_Button]               = ImVec4(0.16f,0.17f,0.19f,1.00f);
    c[ImGuiCol_ButtonHovered]        = ImVec4(0.25f,0.26f,0.28f,1.00f);
    c[ImGuiCol_ButtonActive]         = ImVec4(0.36f,0.22f,0.13f,1.00f);
    c[ImGuiCol_Header]               = ImVec4(0.30f,0.17f,0.10f,1.00f);
    c[ImGuiCol_HeaderHovered]        = ImVec4(0.43f,0.24f,0.13f,1.00f);
    c[ImGuiCol_HeaderActive]         = ImVec4(0.55f,0.30f,0.15f,1.00f);
    c[ImGuiCol_Separator]            = ImVec4(0.18f,0.20f,0.23f,1.00f);
    c[ImGuiCol_SeparatorHovered]     = ImVec4(0.75f,0.38f,0.16f,1.00f);
    c[ImGuiCol_SeparatorActive]      = ImVec4(0.95f,0.48f,0.17f,1.00f);
    c[ImGuiCol_ResizeGrip]           = ImVec4(0.72f,0.36f,0.14f,0.35f);
    c[ImGuiCol_ResizeGripHovered]    = ImVec4(0.90f,0.43f,0.15f,0.75f);
    c[ImGuiCol_ResizeGripActive]     = ImVec4(1.00f,0.52f,0.18f,1.00f);
    c[ImGuiCol_Tab]                  = ImVec4(0.10f,0.11f,0.13f,1.00f);
    c[ImGuiCol_TabHovered]           = ImVec4(0.38f,0.22f,0.13f,1.00f);
    c[ImGuiCol_TabSelected]          = ImVec4(0.20f,0.14f,0.10f,1.00f);
    c[ImGuiCol_TabDimmed]            = ImVec4(0.08f,0.09f,0.10f,1.00f);
    c[ImGuiCol_TabDimmedSelected]    = ImVec4(0.15f,0.11f,0.09f,1.00f);
    c[ImGuiCol_DockingPreview]       = ImVec4(0.95f,0.46f,0.16f,0.55f);
    c[ImGuiCol_DockingEmptyBg]       = ImVec4(0.035f,0.039f,0.046f,1.00f);
}
bool IsSelected(const EditorState& state, ecs::Entity entity) {
    return std::find(state.selection.begin(), state.selection.end(), entity) != state.selection.end();
}
void SelectEntity(EditorState& state, ecs::Entity entity) {
    if (!state.multiSelect) state.selection.clear();
    if (state.multiSelect && IsSelected(state, entity)) {
        std::erase(state.selection, entity);
        if (state.selected == entity) state.selected = state.selection.empty() ? ecs::Entity{} : state.selection.back();
        return;
    }
    state.selection.push_back(entity);
    state.selected = entity;
}
TransformHistoryEntry CaptureTransforms(::gmc::scene::World& world, const EditorState& state) {
    TransformHistoryEntry entry;
    auto add = [&](ecs::Entity e) {
        if (auto* t = world.Entities().Get<scene::TransformComponent>(e))
            entry.values.emplace_back(e, t->value);
    };
    if (!state.selection.empty()) for (auto e : state.selection) add(e);
    else if (world.Entities().Valid(state.selected)) add(state.selected);
    return entry;
}
void RestoreTransforms(::gmc::scene::World& world, const TransformHistoryEntry& entry) {
    for (const auto& [entity, transform] : entry.values)
        if (auto* t = world.Entities().Get<scene::TransformComponent>(entity)) t->value = transform;
}
void RecordTransformChange(::gmc::scene::World& world, EditorState& state) {
    auto entry = CaptureTransforms(world, state);
    if (!entry.values.empty()) {
        state.undoStack.push_back(std::move(entry));
        if (state.undoStack.size() > 100) state.undoStack.erase(state.undoStack.begin());
        state.redoStack.clear();
    }
}
void ApplyMaterialPreset(scene::MeshRendererComponent& mesh,int preset){
    switch(preset){
    case 0: mesh.color={0.12f,0.55f,0.92f};mesh.roughness=0.55f;mesh.metallic=0.0f;break; // Default
    case 1: mesh.color={0.62f,0.66f,0.72f};mesh.roughness=0.88f;mesh.metallic=0.0f;break; // Matte
    case 2: mesh.color={0.16f,0.42f,0.82f};mesh.roughness=0.24f;mesh.metallic=0.0f;break; // Plastic
    case 3: mesh.color={0.72f,0.76f,0.82f};mesh.roughness=0.28f;mesh.metallic=1.0f;break; // Metal
    case 4: mesh.color={0.83f,0.57f,0.18f};mesh.roughness=0.22f;mesh.metallic=1.0f;break; // Gold
    default: break;
    }
}
void DrawMaterialEditor(scene::MeshRendererComponent& mesh,const std::string& scenePath,std::string* status=nullptr){
    ImGui::Separator();
    ImGui::Text("PBR MATERIAL");
    ImGui::ColorEdit3("Base color",&mesh.color.x);
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderFloat("Roughness",&mesh.roughness,0.045f,1.0f,"%.3f");
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderFloat("Metallic",&mesh.metallic,0.0f,1.0f,"%.3f");
    ImGui::TextDisabled("PRESETS");
    const float half=(ImGui::GetContentRegionAvail().x-8.0f)*0.5f;
    if(ImGui::Button("Default",{half,42}))ApplyMaterialPreset(mesh,0);
    ImGui::SameLine();
    if(ImGui::Button("Matte",{half,42}))ApplyMaterialPreset(mesh,1);
    if(ImGui::Button("Plastic",{half,42}))ApplyMaterialPreset(mesh,2);
    ImGui::SameLine();
    if(ImGui::Button("Metal",{half,42}))ApplyMaterialPreset(mesh,3);
    if(ImGui::Button("Gold",{half,42}))ApplyMaterialPreset(mesh,4);
    ImGui::Separator();
    ImGui::Text("MATERIAL ASSET");
    static char materialName[96]="NewMaterial";
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("Asset name",materialName,sizeof(materialName));
    auto safeName=[](const char* value){
        std::string result;
        for(const unsigned char ch:std::string(value)) {
            if(std::isalnum(ch)||ch=='_'||ch=='-') result.push_back(static_cast<char>(ch));
        }
        return result.empty()?std::string("Material"):result;
    };
    const auto materialDirectory=std::filesystem::path(scenePath).parent_path()/"Assets"/"Materials";
    const auto materialFile=materialDirectory/(safeName(materialName)+".gmcmtl");
    const float materialButton=(ImGui::GetContentRegionAvail().x-8.0f)*0.5f;
    if(ImGui::Button("Save Material",{materialButton,42})){
        std::error_code ec;
        std::filesystem::create_directories(materialDirectory,ec);
        const bool saved=!ec&&scene::MaterialSerializer::Save(mesh,materialFile.string());
        if(status)*status=saved?"Material saved: "+materialFile.filename().string():"Could not save material asset";
    }
    ImGui::SameLine();
    if(ImGui::Button("Load Material",{materialButton,42})){
        const bool loaded=scene::MaterialSerializer::Load(mesh,materialFile.string());
        if(status)*status=loaded?"Material loaded: "+materialFile.filename().string():"Could not load material asset";
    }
    ImGui::TextDisabled("%s",materialFile.generic_string().c_str());
    ImGui::Separator();
    ImGui::Text("ALBEDO TEXTURE");
    if(mesh.albedoTexture){
        ImGui::TextWrapped("%s",mesh.texturePath.empty()?"Imported texture assigned":mesh.texturePath.c_str());
        if(ImGui::Button("Clear Albedo Texture",{ -1.0f,40.0f})){
            mesh.albedoTexture.reset();
            mesh.texturePath.clear();
        }
    }else{
        ImGui::TextDisabled("No albedo texture assigned. Use Import Texture in the toolbar.");
    }
}
void DrawTerrainBrush(EditorState& state,scene::MeshRendererComponent* mesh){
    if(!mesh||!mesh->meshData)return;
    ImGui::Separator();
    ImGui::Text("Terrain Sculpt / Paint");
    ImGui::SetNextItemWidth(-1);
    ImGui::DragFloat2("Brush center XZ",&state.terrainBrushCenter.x,0.1f);
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderFloat("Brush radius",&state.terrainBrushRadius,0.1f,10.0f);
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderFloat("Sculpt strength",&state.terrainBrushStrength,-2.0f,2.0f);
    if(ImGui::Button("Raise Terrain",{ImGui::GetContentRegionAvail().x*0.48f,48})){
        const bool changed=graphics::TerrainTools::Sculpt(*mesh->meshData,state.terrainBrushCenter,state.terrainBrushRadius,std::abs(state.terrainBrushStrength));
        state.status=changed?"Terrain raised":"No terrain vertices in brush";
    }
    ImGui::SameLine();
    if(ImGui::Button("Lower Terrain",{ImGui::GetContentRegionAvail().x,48})){
        const bool changed=graphics::TerrainTools::Sculpt(*mesh->meshData,state.terrainBrushCenter,state.terrainBrushRadius,-std::abs(state.terrainBrushStrength));
        state.status=changed?"Terrain lowered":"No terrain vertices in brush";
    }
    ImGui::ColorEdit3("Paint color",&state.terrainPaintColor.x);
    if(ImGui::Button("Paint Terrain",{ -1,48})){
        const bool changed=graphics::TerrainTools::Paint(*mesh->meshData,state.terrainBrushCenter,state.terrainBrushRadius,state.terrainPaintColor,0.85f);
        state.status=changed?"Terrain painted":"No terrain vertices in brush";
    }
}
void DrawHistoryControls(::gmc::scene::World& world, EditorState& state) {
    const float half = (ImGui::GetContentRegionAvail().x - 10.0f) * 0.5f;
    ImGui::BeginDisabled(state.playing || state.undoStack.empty());
    if (ImGui::Button("UNDO", {half, 52})) {
        state.redoStack.push_back(CaptureTransforms(world, state));
        RestoreTransforms(world, state.undoStack.back());
        state.undoStack.pop_back();
        state.status = "Transform undone";
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(state.playing || state.redoStack.empty());
    if (ImGui::Button("REDO", {half, 52})) {
        state.undoStack.push_back(CaptureTransforms(world, state));
        RestoreTransforms(world, state.redoStack.back());
        state.redoStack.pop_back();
        state.status = "Transform redone";
    }
    ImGui::EndDisabled();
}
void DrawMainMenu(::gmc::scene::World& world,EditorState& state,const std::string& scenePath,const std::string& projectPath){
    const float width=ImGui::GetIO().DisplaySize.x;
    ImGui::SetNextWindowPos({0.0f,52.0f},ImGuiCond_Always);
    ImGui::SetNextWindowSize({width,34.0f},ImGuiCond_Always);
    ImGui::Begin("GMC Main Menu",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_MenuBar);
    if(ImGui::BeginMenuBar()){
        if(ImGui::BeginMenu("File")){
            if(ImGui::MenuItem("Save Project")){const bool a=scene::SceneSerializer::Save(world,scenePath);const bool b=a&&scene::ProjectSerializer::Save({world.GetName(),scenePath},projectPath);state.status=b?"Project saved":"Project save failed";}
            if(ImGui::MenuItem("Load Project",nullptr,false,!state.playing)){scene::ProjectData p;if(scene::ProjectSerializer::Load(p,projectPath)&&scene::SceneSerializer::Load(world,p.startupScene)){state.selected={};state.selection.clear();state.resetRenderResources=true;state.status="Project loaded";}else state.status="Project load failed";}
            ImGui::EndMenu();
        }
        if(ImGui::BeginMenu("Edit")){
            if(ImGui::MenuItem("Undo",nullptr,false,!state.playing&&!state.undoStack.empty())){state.redoStack.push_back(CaptureTransforms(world,state));RestoreTransforms(world,state.undoStack.back());state.undoStack.pop_back();}
            if(ImGui::MenuItem("Redo",nullptr,false,!state.playing&&!state.redoStack.empty())){state.undoStack.push_back(CaptureTransforms(world,state));RestoreTransforms(world,state.redoStack.back());state.redoStack.pop_back();}
            ImGui::EndMenu();
        }
        if(ImGui::BeginMenu("Actor")){
            if(ImGui::MenuItem("Add Cube",nullptr,false,!state.playing)){auto e=world.CreateEntity("Cube");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Cube());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);}
            if(ImGui::MenuItem("Add Sphere",nullptr,false,!state.playing)){auto e=world.CreateEntity("Sphere");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::UvSphere());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);}
            if(ImGui::MenuItem("Add Empty",nullptr,false,!state.playing))SelectEntity(state,world.CreateEntity("Empty Object"));
            ImGui::EndMenu();
        }
        if(ImGui::BeginMenu("Window")){
            ImGui::MenuItem("Place Actors",nullptr,&state.showPlaceActors);
            ImGui::MenuItem("Details",nullptr,&state.showDetails);
            ImGui::MenuItem("World Outliner",nullptr,&state.showWorldOutliner);
            ImGui::MenuItem("Content Browser",nullptr,&state.showContentBrowser);
            ImGui::EndMenu();
        }
        if(ImGui::BeginMenu("Help")){
            ImGui::TextDisabled("GMC Engine - Android Editor");
            ImGui::EndMenu();
        }
        ImGui::EndMenuBar();
    }
    ImGui::End();
}
void DrawToolbar(::gmc::scene::World& world, EditorState& state, const std::string& scenePath, const std::string& projectPath) {
    const float width=ImGui::GetIO().DisplaySize.x;
    ImGui::SetNextWindowPos({0,88},ImGuiCond_Always); // Status bar + dedicated menu row above toolbar.
    ImGui::SetNextWindowSize({width,86},ImGuiCond_Always);
    ImGui::Begin("GMC Toolbar",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar);
    ImGui::TextColored({1.00f,0.53f,0.18f,1.0f},"GMC  /  ENGINE EDITOR");
    ImGui::SameLine();
    const float actionsWidth=std::max(120.0f,width-ImGui::GetCursorPosX()-12.0f);
    ImGui::BeginChild("ToolbarActions",ImVec2(actionsWidth,44.0f),false,ImGuiWindowFlags_HorizontalScrollbar);
    if(ImGui::Button("+ Cube")&&!state.playing){auto e=world.CreateEntity("Cube");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Cube());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));state.selected=e;state.selection={e};state.status="Cube created";}
    ImGui::SameLine();
    if(ImGui::Button("+ Sphere")&&!state.playing){auto e=world.CreateEntity("Sphere");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::UvSphere());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));state.selected=e;state.selection={e};state.status="Sphere created";}
    ImGui::SameLine();
    if(ImGui::Button("+ Plane")&&!state.playing){auto e=world.CreateEntity("Plane");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Plane(4,4));world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));state.selected=e;state.selection={e};state.status="Plane created";}
    ImGui::SameLine();
    if(ImGui::Button("+ Terrain")&&!state.playing){auto e=world.CreateEntity("Terrain");scene::MeshRendererComponent m;m.color={0.24f,0.42f,0.20f};m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Terrain());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));state.selected=e;state.selection={e};state.status="Procedural terrain created";}
    ImGui::SameLine();
    if(ImGui::Button("+ Empty")&&!state.playing){state.selected=world.CreateEntity("Empty Object");state.status="Empty object created";}
    ImGui::SameLine();
    if(ImGui::Button("Import OBJ")&&!state.playing)state.requestModelImport=true;
    ImGui::SameLine();
    if(ImGui::Button("Import Texture")&&!state.playing)state.requestTextureImport=true;
    ImGui::SameLine();
    if(ImGui::Button(state.playing?"Stop":"Play")){
        if(!state.playing){
            state.snapshotSaved=scene::SceneSerializer::Save(world,scenePath+".play_snapshot");
            if(state.snapshotSaved){state.playing=true;state.status="Play mode";}
            else state.status="Could not create play snapshot";
        } else {
            if(state.snapshotSaved){if(scene::SceneSerializer::Load(world,scenePath+".play_snapshot")){const auto entities=world.Entities().Entities();state.selected=entities.empty()?ecs::Entity{}:entities.front();state.resetRenderResources=true;state.status="Edit mode - runtime changes reverted";}else state.status="Snapshot restore failed";}
            std::remove((scenePath+".play_snapshot").c_str());state.snapshotSaved=false;state.playing=false;
        }
    }
    ImGui::SameLine();
    if(ImGui::Button("Save Project")){
        const bool sceneSaved=scene::SceneSerializer::Save(world,scenePath);
        const bool projectSaved=sceneSaved&&scene::ProjectSerializer::Save({world.GetName(),scenePath},projectPath);
        state.status=projectSaved?"Project saved":"Project save failed";
    }
    ImGui::SameLine();
    if(ImGui::Button("Load Project")&&!state.playing){
        scene::ProjectData project;
        if(scene::ProjectSerializer::Load(project,projectPath)&&scene::SceneSerializer::Load(world,project.startupScene)){
            state.selected={};const auto entities=world.Entities().Entities();if(!entities.empty())state.selected=entities.front();state.resetRenderResources=true;state.status="Project loaded";
        }else state.status="Project load failed";
    }
    ImGui::EndChild();
    ImGui::TextDisabled("%s",state.status.c_str());
    ImGui::End();
}
void DrawHierarchy(::gmc::scene::World& world,EditorState& state,float h){
    ImGui::SetNextWindowPos({0,58},ImGuiCond_FirstUseEver);ImGui::SetNextWindowSize({245,h-164},ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints({180,180},{620,1200});
    ImGui::Begin("Hierarchy",nullptr,ImGuiWindowFlags_NoCollapse);
    ImGui::TextDisabled("SCENE OBJECTS");
    static char filter[96]{};
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##hierarchy_filter","Search objects...",filter,sizeof(filter));
    ImGui::Separator();
    std::size_t visibleCount=0;
    for(auto e:world.Entities().Entities()){
        auto* n=world.Entities().Get<scene::Name>(e);if(!n)continue;
        if(filter[0]&&n->value.find(filter)==std::string::npos)continue;
        ++visibleCount;
        char label[160]{};std::snprintf(label,sizeof(label),"%s [%u]",n->value.c_str(),e.index);
        if(ImGui::Selectable(label,IsSelected(state,e)||state.selected==e,0,{0,34}))SelectEntity(state,e);
    }
    if(visibleCount==0)ImGui::TextDisabled(filter[0]?"No matching objects":"No objects in scene");
    ImGui::End();
}
void DrawInspector(::gmc::scene::World& world,EditorState& state,float w,float h){
    const float pw=std::clamp(w*0.25f,250.0f,330.0f);
    ImGui::SetNextWindowPos({w-pw,58},ImGuiCond_FirstUseEver);ImGui::SetNextWindowSize({pw,h-164},ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints({200,180},{620,1200});
    ImGui::Begin("Inspector",nullptr,ImGuiWindowFlags_NoCollapse);
    ImGui::TextDisabled("SELECTED OBJECT");ImGui::Separator();
    if(!world.Entities().Valid(state.selected)){ImGui::TextDisabled("Select an object in Hierarchy.");ImGui::End();return;}
    auto* name=world.Entities().Get<scene::Name>(state.selected);auto* tr=world.Entities().Get<scene::TransformComponent>(state.selected);
    if(name){char b[128]{};std::snprintf(b,sizeof(b),"%s",name->value.c_str());if(ImGui::InputText("Name",b,sizeof(b))&&!state.playing)name->value=b;}
    if(tr){
        ImGui::Spacing();ImGui::Text("Transform");
        ImGui::BeginDisabled(state.playing);
        ImGui::DragFloat3("Position",&tr->value.position.x,0.04f);
        math::Quaternion q=tr->value.rotation.normalized();
        const float sinr=2.0f*(q.w*q.x+q.y*q.z),cosr=1.0f-2.0f*(q.x*q.x+q.y*q.y);
        const float roll=std::atan2(sinr,cosr);
        const float sinp=2.0f*(q.w*q.y-q.z*q.x);
        const float pitch=std::abs(sinp)>=1.0f?std::copysign(math::pi/2.0f,sinp):std::asin(sinp);
        const float siny=2.0f*(q.w*q.z+q.x*q.y),cosy=1.0f-2.0f*(q.y*q.y+q.z*q.z);
        float euler[3]={math::degrees(roll),math::degrees(pitch),math::degrees(std::atan2(siny,cosy))};
        if(ImGui::DragFloat3("Rotation (XYZ)",euler,0.7f)){
            const auto x=math::Quaternion::axisAngle({1,0,0},math::radians(euler[0]));
            const auto y=math::Quaternion::axisAngle({0,1,0},math::radians(euler[1]));
            const auto z=math::Quaternion::axisAngle({0,0,1},math::radians(euler[2]));
            tr->value.rotation=(z*y*x).normalized();
        }
        ImGui::DragFloat3("Scale",&tr->value.scale.x,0.04f,0.01f,100.0f);
        ImGui::EndDisabled();
    }
    auto* mesh=world.Entities().Get<scene::MeshRendererComponent>(state.selected);
    if(mesh){ImGui::Spacing();ImGui::Separator();ImGui::Text("Mesh Renderer");ImGui::BeginDisabled(state.playing);ImGui::Checkbox("Visible",&mesh->visible);ImGui::ColorEdit3("Albedo",&mesh->color.x);ImGui::SliderFloat("Roughness",&mesh->roughness,0.04f,1.0f);ImGui::SliderFloat("Metallic",&mesh->metallic,0.0f,1.0f);ImGui::EndDisabled();if(!mesh->assetPath.empty())ImGui::TextWrapped("Model: %s",mesh->assetPath.c_str());if(!mesh->texturePath.empty())ImGui::TextWrapped("Texture: %s",mesh->texturePath.c_str());ImGui::BeginDisabled(state.playing);DrawTerrainBrush(state,mesh);ImGui::EndDisabled();}
    else ImGui::TextDisabled("No Mesh Renderer component");
    ImGui::BeginDisabled(state.playing);
    if(ImGui::Button("Duplicate Object",{ -1,52})){
        const auto source=state.selected;
        const auto* sourceName=world.Entities().Get<scene::Name>(source);
        const auto* sourceTransform=world.Entities().Get<scene::TransformComponent>(source);
        const auto* sourceMesh=world.Entities().Get<scene::MeshRendererComponent>(source);
        const std::string duplicateName=(sourceName?sourceName->value:std::string("Object"))+" Copy";
        const auto copy=world.CreateEntity(duplicateName);
        if(sourceTransform)world.Entities().Get<scene::TransformComponent>(copy)->value=sourceTransform->value;
        if(auto* copyTransform=world.Entities().Get<scene::TransformComponent>(copy))copyTransform->value.position.x+=1.0f;
        if(sourceMesh)world.Entities().Add<scene::MeshRendererComponent>(copy,*sourceMesh);
        if(const auto* parent=world.Entities().Get<scene::Parent>(source))world.SetParent(copy,parent->entity);
        state.selected=copy;state.status="Object duplicated";
    }
    if(ImGui::Button("Delete Object",{ -1,52})){world.DestroyEntity(state.selected);state.selected={};state.status="Object deleted";}
    ImGui::EndDisabled();ImGui::End();
}
void DrawTransformGizmo(::gmc::scene::World& world,EditorState& state,float w,float h){
    if(state.playing||!world.Entities().Valid(state.selected))return;
    auto* selectedTransform=world.Entities().Get<scene::TransformComponent>(state.selected);
    if(!selectedTransform)return;

    const bool mobile=w<=h*1.25f;
    const float viewLeft=mobile?0.0f:(state.showPlaceActors?std::clamp(w*0.155f,180.0f,230.0f):0.0f);
    const float right=mobile?0.0f:((state.showDetails?std::clamp(w*0.185f,230.0f,285.0f):0.0f)+(state.showWorldOutliner?std::clamp(w*0.155f,185.0f,235.0f):0.0f));
    const float viewRight=std::max(viewLeft+120.0f,w-right);
    const float viewTop=174.0f;
    const float viewBottom=mobile?std::max(viewTop+100.0f,h-std::clamp(h*0.42f,280.0f,410.0f)):h-(state.showContentBrowser?std::clamp(h*0.27f,150.0f,210.0f):0.0f);
    if(viewBottom<=viewTop+80.0f)return;

    ImGui::SetNextWindowPos({viewLeft+8.0f,viewTop+8.0f},ImGuiCond_Always);
    ImGui::SetNextWindowSize({std::max(190.0f,viewRight-viewLeft-16.0f),48.0f},ImGuiCond_Always);
    ImGui::Begin("Transform Mode",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::TextDisabled("TRANSFORM");
    ImGui::SameLine();
    auto modeButton = [&](const char* label, GizmoMode mode) {
        const bool active = state.gizmoMode == mode;
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f,0.43f,0.68f,1.0f));
        if (ImGui::Button(label, ImVec2(78.0f, 34.0f))) state.gizmoMode = mode;
        if (active) ImGui::PopStyleColor();
    };
    modeButton("MOVE", GizmoMode::Move);
    ImGui::SameLine();
    modeButton("ROTATE", GizmoMode::Rotate);
    ImGui::SameLine();
    modeButton("SCALE", GizmoMode::Scale);
    ImGui::End();

    const math::Vec3 camera=state.cameraTarget+math::Vec3{
        state.orbitDistance*std::cos(state.orbitPitch)*std::sin(state.orbitYaw),
        state.orbitDistance*std::sin(state.orbitPitch),
        state.orbitDistance*std::cos(state.orbitPitch)*std::cos(state.orbitYaw)};
    // The Android renderer currently draws the 3D scene across the full surface;
    // project gizmo coordinates against that same full-surface viewport.
    const float aspect=std::max(0.1f,w/std::max(1.0f,h));
    const auto vp=math::Mat4::perspective(math::radians(55.0f),aspect,0.1f,100.0f)*
                  math::Mat4::lookAt(camera,state.cameraTarget,{0,1,0});
    const auto worldPos=world.WorldMatrix(state.selected).transformPoint({0,0,0});
    const auto ndc=vp.transformPoint(worldPos);
    if(ndc.z>1.0f||ndc.z< -1.0f)return;
    const ImVec2 center{(ndc.x*0.5f+0.5f)*w,
                        (1.0f-(ndc.y*0.5f+0.5f))*h};
    const math::Vec3 axes[3]={{1,0,0},{0,1,0},{0,0,1}};
    const ImU32 colors[3]={IM_COL32(245,75,75,255),IM_COL32(90,225,120,255),IM_COL32(80,155,255,255)};
    ImVec2 directions[3]{};
    for(int i=0;i<3;++i){
        const auto projected=vp.transformPoint(worldPos+axes[i]);
        ImVec2 delta{(projected.x-ndc.x)*(viewRight-viewLeft)*0.5f,
                     -(projected.y-ndc.y)*(viewBottom-viewTop)*0.5f};
        const float len=std::sqrt(delta.x*delta.x+delta.y*delta.y);
        if(len<0.001f)delta=ImVec2(i==0?1.0f:(i==1?0.0f:-0.7f),i==1?-1.0f:(i==2?-0.7f:0.0f));
        else delta=ImVec2(delta.x/len,delta.y/len);
        directions[i]=delta;
    }

    const ImVec2 windowPos{std::clamp(center.x-140.0f,0.0f,std::max(0.0f,w-280.0f)),
                           std::clamp(center.y-140.0f,0.0f,std::max(0.0f,h-280.0f))};
    ImGui::SetNextWindowPos(windowPos,ImGuiCond_Always);
    ImGui::SetNextWindowSize({280.0f,280.0f},ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0.0f,0.0f});
    ImGui::Begin("Viewport Transform Gizmo",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse|ImGuiWindowFlags_NoFocusOnAppearing);
    const ImVec2 localCenter{140.0f,140.0f};
    auto* draw=ImGui::GetWindowDrawList();
    for(int i=0;i<3;++i){
        const ImVec2 end{localCenter.x+directions[i].x*102.0f,localCenter.y+directions[i].y*102.0f};
        draw->AddLine({windowPos.x+localCenter.x,windowPos.y+localCenter.y},
                      {windowPos.x+end.x,windowPos.y+end.y},colors[i],7.0f);
        ImGui::SetCursorPos({end.x-27.0f,end.y-27.0f});
        ImGui::PushID(i);
        ImGui::InvisibleButton("axis_handle",{54.0f,54.0f});
        if(ImGui::IsItemHovered()||ImGui::IsItemActive())draw->AddCircle({windowPos.x+end.x,windowPos.y+end.y},29.0f,IM_COL32(255,255,255,230),24,3.0f);
        draw->AddCircleFilled({windowPos.x+end.x,windowPos.y+end.y},21.0f,colors[i],24);
        draw->AddText({windowPos.x+end.x-5.0f,windowPos.y+end.y-9.0f},IM_COL32(15,20,28,255),i==0?"X":(i==1?"Y":"Z"));
        if(ImGui::IsItemActivated())RecordTransformChange(world,state);
        if(ImGui::IsItemActive()){
            const ImVec2 mouseDelta=ImGui::GetIO().MouseDelta;
            float amount=(mouseDelta.x*directions[i].x+mouseDelta.y*directions[i].y)*0.0125f;
            if(state.gizmoMode==GizmoMode::Move&&state.translationSnapEnabled)
                amount=std::round(amount/std::max(0.001f,state.translationSnap))*std::max(0.001f,state.translationSnap);
            if(state.gizmoMode==GizmoMode::Rotate&&state.rotationSnapEnabled){
                const float step=math::radians(std::max(1.0f,state.rotationSnapDegrees));
                amount=std::round(amount/step)*step;
            }
            std::vector<ecs::Entity> targets=state.selection;
            if(targets.empty())targets.push_back(state.selected);
            for(const auto entity:targets){
                auto* transform=world.Entities().Get<scene::TransformComponent>(entity);
                if(!transform)continue;
                if(state.gizmoMode==GizmoMode::Move){
                    transform->value.position+=axes[i]*amount;
                    if(state.translationSnapEnabled){
                        const float step=std::max(0.001f,state.translationSnap);
                        float* component=i==0?&transform->value.position.x:(i==1?&transform->value.position.y:&transform->value.position.z);
                        *component=std::round(*component/step)*step;
                    }
                }else if(state.gizmoMode==GizmoMode::Rotate){
                    const auto delta=math::Quaternion::axisAngle(axes[i],amount);
                    transform->value.rotation=(delta*transform->value.rotation).normalized();
                }else{
                    const float factor=std::clamp(1.0f+amount,0.05f,20.0f);
                    if(i==0)transform->value.scale.x=std::clamp(transform->value.scale.x*factor,0.01f,100.0f);
                    if(i==1)transform->value.scale.y=std::clamp(transform->value.scale.y*factor,0.01f,100.0f);
                    if(i==2)transform->value.scale.z=std::clamp(transform->value.scale.z*factor,0.01f,100.0f);
                    if(state.scaleSnapEnabled){
                        const float step=std::max(0.001f,state.scaleSnap);
                        float* component=i==0?&transform->value.scale.x:(i==1?&transform->value.scale.y:&transform->value.scale.z);
                        *component=std::clamp(std::round(*component/step)*step,0.01f,100.0f);
                    }
                }
            }
            state.status=state.gizmoMode==GizmoMode::Move?"Moving selected objects":(state.gizmoMode==GizmoMode::Rotate?"Rotating selected objects":"Scaling selected objects");
        }
        ImGui::PopID();
    }
    ImGui::End();
    ImGui::PopStyleVar();
}
void ApplyCameraPreset(EditorState& state,int preset){
    switch(preset){
    case 0: state.orbitYaw=0.0f;state.orbitPitch=0.0f;break;       // Front
    case 1: state.orbitYaw=math::pi;state.orbitPitch=0.0f;break;  // Back
    case 2: state.orbitYaw=-math::pi*0.5f;state.orbitPitch=0.0f;break;
    case 3: state.orbitYaw=math::pi*0.5f;state.orbitPitch=0.0f;break;
    case 4: state.orbitYaw=0.0f;state.orbitPitch=1.48f;break;
    case 5: state.orbitYaw=0.0f;state.orbitPitch=-1.48f;break;
    default: state.orbitYaw=0.72f;state.orbitPitch=0.55f;break;
    }
}
void FocusSelectedObject(::gmc::scene::World& world,EditorState& state){
    std::vector<ecs::Entity> targets;
    if(!state.selection.empty())targets=state.selection;
    else if(world.Entities().Valid(state.selected))targets.push_back(state.selected);
    math::Vec3 minimum{1.0e30f,1.0e30f,1.0e30f},maximum{-1.0e30f,-1.0e30f,-1.0e30f};
    bool found=false;
    for(const auto entity:targets){
        if(!world.Entities().Valid(entity))continue;
        const auto matrix=world.WorldMatrix(entity);
        const auto* component=world.Entities().Get<scene::MeshRendererComponent>(entity);
        if(component&&component->meshData&&component->meshData->IsValid()){
            const auto bounds=component->meshData->CalculateBounds();
            for(int mask=0;mask<8;++mask){
                const math::Vec3 corner{(mask&1)?bounds.max.x:bounds.min.x,
                    (mask&2)?bounds.max.y:bounds.min.y,(mask&4)?bounds.max.z:bounds.min.z};
                const auto p=matrix.transformPoint(corner);
                minimum={std::min(minimum.x,p.x),std::min(minimum.y,p.y),std::min(minimum.z,p.z)};
                maximum={std::max(maximum.x,p.x),std::max(maximum.y,p.y),std::max(maximum.z,p.z)};
                found=true;
            }
        }else{
            const auto p=matrix.transformPoint({});
            minimum={std::min(minimum.x,p.x-0.5f),std::min(minimum.y,p.y-0.5f),std::min(minimum.z,p.z-0.5f)};
            maximum={std::max(maximum.x,p.x+0.5f),std::max(maximum.y,p.y+0.5f),std::max(maximum.z,p.z+0.5f)};
            found=true;
        }
    }
    if(!found){state.status="Select an object before focusing the camera";return;}
    state.cameraTarget=(minimum+maximum)*0.5f;
    const float radius=std::max(0.5f,(maximum-minimum).length()*0.5f);
    state.orbitDistance=math::clamp(radius*2.8f,1.5f,100.0f);
    state.status=targets.size()>1?"Camera focused on selection":"Camera focused on selected object";
}
void DrawCameraPresets(::gmc::scene::World& world,EditorState& state){
    const char* names[]={"Front","Back","Left","Right","Top","Bottom","Iso"};
    for(int i=0;i<7;++i){
        if(i)ImGui::SameLine();
        if(ImGui::Button(names[i],ImVec2(66.0f,38.0f)))ApplyCameraPreset(state,i);
    }
    if(ImGui::Button("Focus Selected",ImVec2(-1.0f,42.0f)))FocusSelectedObject(world,state);
}
void DrawViewportGrid(const EditorState& state,const ImVec2& display){
    if(!state.showGrid)return;
    const float w=display.x,h=display.y;
    const bool landscape=w>h*1.25f;
    const float left=landscape?(state.showPlaceActors?std::clamp(w*0.155f,180.0f,230.0f):0.0f):0.0f;
    const float right=landscape?((state.showDetails?std::clamp(w*0.185f,230.0f,285.0f):0.0f)+(state.showWorldOutliner?std::clamp(w*0.155f,185.0f,235.0f):0.0f)):0.0f;
    const float top=landscape?174.0f:64.0f;
    const float bottom=landscape?(state.showContentBrowser?std::clamp(h*0.27f,150.0f,210.0f):0.0f):std::clamp(h*0.42f,280.0f,410.0f);
    const float vw=w-left-right,vh=h-top-bottom;
    if(vw<80.0f||vh<80.0f)return;
    const math::Vec3 eye=state.cameraTarget+math::Vec3{
        std::sin(state.orbitYaw)*std::cos(state.orbitPitch)*state.orbitDistance,
        std::sin(state.orbitPitch)*state.orbitDistance,
        std::cos(state.orbitYaw)*std::cos(state.orbitPitch)*state.orbitDistance};
    const auto vp=math::Mat4::perspective(math::radians(55.0f),vw/vh,0.1f,250.0f)*
                  math::Mat4::lookAt(eye,state.cameraTarget,{0,1,0});
    auto project=[&](math::Vec3 p,ImVec2& out){
        const auto q=vp.transformPoint(p);
        if(q.z< -1.0f||q.z>1.0f)return false;
        out={left+(q.x*0.5f+0.5f)*vw,top+(1.0f-(q.y*0.5f+0.5f))*vh};
        return true;
    };
    ImDrawList* draw=ImGui::GetBackgroundDrawList();
    draw->PushClipRect({left,top},{left+vw,top+vh},true);
    const float spacing=std::clamp(state.gridSpacing,0.1f,100.0f);
    const int extent=20;
    for(int i=-extent;i<=extent;++i){
        const float p=static_cast<float>(i)*spacing;
        ImVec2 a,b;
        if(project({p,0.0f,-extent*spacing},a)&&project({p,0.0f,extent*spacing},b))
            draw->AddLine(a,b,i==0?IM_COL32(230,90,90,150):IM_COL32(145,160,180,48),i==0?2.0f:1.0f);
        if(project({-extent*spacing,0.0f,p},a)&&project({extent*spacing,0.0f,p},b))
            draw->AddLine(a,b,i==0?IM_COL32(90,150,245,160):IM_COL32(145,160,180,48),i==0?2.0f:1.0f);
    }
    draw->PopClipRect();
}
void DrawViewportControls(::gmc::scene::World& world,EditorState& state,float w,float h){
    const float left=258.0f,right=std::clamp(w*0.25f,250.0f,330.0f);
    ImGui::SetNextWindowPos({left,62},ImGuiCond_Once);
    ImGui::SetNextWindowSize({std::max(220.0f,std::min(310.0f,w-left-right)),48},ImGuiCond_Once);
    ImGui::SetNextWindowCollapsed(true,ImGuiCond_Once);
    ImGui::SetNextWindowBgAlpha(0.88f);
    // Keep the scene viewport clear by default. Camera and lighting controls are
    // available on demand instead of permanently covering the 3D view.
    ImGui::SetNextWindowSizeConstraints({220,120},{640,760});
    ImGui::Begin("Camera & Lighting",nullptr,ImGuiWindowFlags_None);
    ImGui::TextDisabled("3D VIEWPORT CONTROLS");
    ImGui::Separator();
    ImGui::SetNextItemWidth(-1);ImGui::SliderFloat("Orbit",&state.orbitYaw,-math::pi,math::pi);
    ImGui::SetNextItemWidth(-1);ImGui::SliderFloat("Elevation",&state.orbitPitch,-1.35f,1.35f);
    ImGui::SetNextItemWidth(-1);ImGui::SliderFloat("Distance",&state.orbitDistance,1.0f,100.0f);
    ImGui::SetNextItemWidth(-1);ImGui::DragFloat3("Focus target",&state.cameraTarget.x,0.05f);
    if(ImGui::Button("Reset Camera")){state.orbitYaw=0.72f;state.orbitPitch=0.42f;state.orbitDistance=6.0f;state.cameraTarget={0,0,0};}
    ImGui::Separator();ImGui::TextDisabled("VIEW PRESETS");DrawCameraPresets(world,state);
    ImGui::Separator();ImGui::TextDisabled("VIEWPORT GRID & SNAPPING");
    ImGui::Checkbox("Show grid",&state.showGrid);
    ImGui::SetNextItemWidth(-1);ImGui::SliderFloat("Grid spacing",&state.gridSpacing,0.1f,10.0f);
    ImGui::Checkbox("Translation snap",&state.translationSnapEnabled);
    ImGui::SetNextItemWidth(-1);ImGui::SliderFloat("Move increment",&state.translationSnap,0.05f,5.0f);
    ImGui::Checkbox("Rotation snap",&state.rotationSnapEnabled);
    ImGui::SetNextItemWidth(-1);ImGui::SliderFloat("Rotation increment",&state.rotationSnapDegrees,1.0f,90.0f);
    ImGui::Checkbox("Scale snap",&state.scaleSnapEnabled);
    ImGui::SetNextItemWidth(-1);ImGui::SliderFloat("Scale increment",&state.scaleSnap,0.01f,1.0f);
    ImGui::Separator();ImGui::TextDisabled("LIGHTING");
    ImGui::SliderFloat("Ambient",&state.ambientLight,0.0f,1.0f);
    ImGui::SliderFloat("Sun intensity",&state.directionalLight,0.0f,2.0f);
    ImGui::Separator();ImGui::TextDisabled("ENVIRONMENT LIGHT");
    ImGui::ColorEdit3("Sky / upper tint",&state.environmentColor.x);
    ImGui::ColorEdit3("Ground / lower tint",&state.environmentGroundColor.x);
    ImGui::SliderFloat("Environment intensity",&state.environmentIntensity,0.0f,4.0f);
    const float envHalf=(ImGui::GetContentRegionAvail().x-8.0f)*0.5f;
    if(ImGui::Button("Neutral",{envHalf,40})) {state.environmentColor={0.28f,0.34f,0.45f};state.environmentGroundColor={0.12f,0.11f,0.10f};state.environmentIntensity=0.35f;}
    ImGui::SameLine();
    if(ImGui::Button("Warm",{envHalf,40})) {state.environmentColor={0.85f,0.48f,0.22f};state.environmentGroundColor={0.30f,0.13f,0.06f};state.environmentIntensity=0.55f;}
    if(ImGui::Button("Cool",{envHalf,40})) {state.environmentColor={0.22f,0.42f,0.85f};state.environmentGroundColor={0.07f,0.11f,0.24f};state.environmentIntensity=0.5f;}
    ImGui::SameLine();
    if(ImGui::Button("Bright",{envHalf,40})) {state.environmentColor={0.75f,0.78f,0.82f};state.environmentGroundColor={0.30f,0.31f,0.32f};state.environmentIntensity=0.9f;}
    ImGui::Checkbox("Shadows",&state.shadowsEnabled);
    ImGui::DragFloat3("Light direction",&state.lightDirection.x,0.02f,-1.0f,1.0f);
    ImGui::End();
}
void DrawProfilerContents(){
    if(ImGui::Button("Reset profiler"))gmc::core::Profiler::Reset();
    ImGui::Separator();
    ImGui::TextDisabled("CPU PROFILE SAMPLES");
    const auto samples=gmc::core::Profiler::Snapshot();
    if(samples.empty()){ImGui::TextDisabled("No samples yet. Runtime scopes appear while the engine is running.");return;}
    for(const auto& sample:samples){
        ImGui::Text("%s",sample.name.c_str());
        ImGui::Text("Calls: %llu  Last: %.3f ms  Avg: %.3f ms",
            static_cast<unsigned long long>(sample.calls),sample.lastMilliseconds,sample.AverageMilliseconds());
        ImGui::Text("Min: %.3f ms  Max: %.3f ms  Total: %.3f ms",
            sample.minimumMilliseconds,sample.maximumMilliseconds,sample.totalMilliseconds);
        ImGui::Separator();
    }
}
void DrawProfilerPanel(){
    ImGui::SetNextWindowPos({300,180},ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({380,300},ImGuiCond_FirstUseEver);
    ImGui::Begin("Performance Profiler",nullptr,ImGuiWindowFlags_None);
    DrawProfilerContents();
    ImGui::End();
}
void DrawBottomPanel(::gmc::scene::World& world,EditorState& state,float w,float h){
    const float right=std::clamp(w*0.25f,250.0f,330.0f);
    ImGui::SetNextWindowPos({245,h-106},ImGuiCond_FirstUseEver);ImGui::SetNextWindowSize({std::max(220.0f,w-245.0f-right),106},ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints({220,100},{1200,760});
    ImGui::Begin("Content Browser##UnrealLayout",nullptr,ImGuiWindowFlags_NoCollapse);
    ImGui::TextDisabled("CONTENT BROWSER  |  OBJ MODELS  |  IMAGE TEXTURES");ImGui::Separator();
    bool found=false;
    for(const auto entity:world.Entities().Entities()){
        const auto* component=world.Entities().Get<scene::MeshRendererComponent>(entity);
        if(!component)continue;
        const auto* name=world.Entities().Get<scene::Name>(entity);
        if(!component->assetPath.empty()){
            found=true;const std::string label="MODEL  "+(name?name->value:std::string("Mesh"))+"##model"+std::to_string(entity.index);
            if(ImGui::Selectable(label.c_str(),state.selected==entity))state.selected=entity;
            ImGui::SameLine();ImGui::TextDisabled("%s",component->assetPath.c_str());
        }
        if(!component->texturePath.empty()){
            found=true;const std::string label="TEXTURE  "+(name?name->value:std::string("Material"))+"##texture"+std::to_string(entity.index);
            if(ImGui::Selectable(label.c_str(),state.selected==entity))state.selected=entity;
            ImGui::SameLine();ImGui::TextDisabled("%s",component->texturePath.c_str());
        }
    }
    if(!found)ImGui::TextDisabled("Import OBJ models or image textures from the toolbar.");
    ImGui::End();
}
}
void DrawWorkspaceDockspace(const ImVec2& display) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImGuiID dockspaceId = ImGui::GetID("GMC_Editor_Dockspace_2026");
    ImGui::SetNextWindowPos(ImVec2(0.0f, 174.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(display.x, std::max(1.0f, display.y - 174.0f)), ImGuiCond_Always);
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("GMC Workspace Dockspace", nullptr, flags);
    ImGui::PopStyleVar(3);
    const ImGuiDockNodeFlags dockFlags = ImGuiDockNodeFlags_PassthruCentralNode;
    ImGui::DockSpace(dockspaceId, ImVec2(0.0f, 0.0f), dockFlags);
    // Panels are dockable by dragging their title bars into this workspace.
    // Avoid DockBuilder APIs: they are internal and not exported by all ImGui builds.

    ImGui::End();
}
void DrawEditor(::gmc::scene::World& world,EditorState& state,const std::string& scenePath,const std::string& projectPath){
    static bool styled=false;if(!styled){SetEditorStyle();styled=true;}
    const auto d=ImGui::GetIO().DisplaySize;
    DrawMainMenu(world,state,scenePath,projectPath);
    DrawToolbar(world,state,scenePath,projectPath);
    DrawViewportGrid(state,d);

    // Landscape Android uses an Unreal-style editor arrangement: actor palette
    // and outliner on the left, viewport in the middle, details on the right,
    // and a full-width content browser along the bottom.
    if(d.x>d.y*1.25f){
        DrawWorkspaceDockspace(d);
        // Dedicated Unreal-style four-region layout: actor palette, viewport,
        // Details and Outliner. Keep the centre viewport dominant on tablets.
        const float leftWidth=state.showPlaceActors?std::clamp(d.x*0.155f,180.0f,230.0f):0.0f;
        const float detailsWidth=state.showDetails?std::clamp(d.x*0.185f,230.0f,285.0f):0.0f;
        const float outlinerWidth=state.showWorldOutliner?std::clamp(d.x*0.155f,185.0f,235.0f):0.0f;
        const float top=174.0f;
        const float bottomHeight=state.showContentBrowser?std::clamp(d.y*0.27f,150.0f,210.0f):0.0f;
        const float workspaceBottom=d.y-bottomHeight;
        const float outlinerX=d.x-outlinerWidth;
        const float detailsX=outlinerX-detailsWidth;

        ImGui::SetNextWindowPos({0.0f,top},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize({leftWidth,workspaceBottom-top},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSizeConstraints({150.0f,180.0f},{520.0f,1200.0f});
        if(state.showPlaceActors){
        ImGui::Begin("Place Actors##GMC2026_PlaceActors",nullptr,ImGuiWindowFlags_NoCollapse);
        ImGui::TextDisabled("PLACE ACTORS");
        ImGui::Separator();
        ImGui::Text("BASIC");
        const float actorButton=ImGui::GetContentRegionAvail().x;
        if(ImGui::Button("+ Cube",{actorButton,46})&&!state.playing){auto e=world.CreateEntity("Cube");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Cube());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);}
        if(ImGui::Button("+ Sphere",{actorButton,46})&&!state.playing){auto e=world.CreateEntity("Sphere");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::UvSphere());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);}
        if(ImGui::Button("+ Plane",{actorButton,46})&&!state.playing){auto e=world.CreateEntity("Plane");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Plane(4,4));world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);}
        if(ImGui::Button("+ Terrain",{actorButton,46})&&!state.playing){auto e=world.CreateEntity("Terrain");scene::MeshRendererComponent m;m.color={0.24f,0.42f,0.20f};m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Terrain());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);}
        if(ImGui::Button("+ Empty",{actorButton,46})&&!state.playing)SelectEntity(state,world.CreateEntity("Empty Object"));
        ImGui::End();
        }

        ImGui::SetNextWindowPos({detailsX,top},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize({detailsWidth,workspaceBottom-top},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSizeConstraints({220.0f,180.0f},{520.0f,1200.0f});
        if(state.showDetails){
        ImGui::Begin("Details##GMC2026_Details",nullptr,ImGuiWindowFlags_NoCollapse);
        ImGui::TextDisabled("DETAILS");
        ImGui::Separator();
        if(!world.Entities().Valid(state.selected))ImGui::TextDisabled("Select an actor to edit its properties.");
        else{
            auto* name=world.Entities().Get<scene::Name>(state.selected);
            auto* tr=world.Entities().Get<scene::TransformComponent>(state.selected);
            auto* mesh=world.Entities().Get<scene::MeshRendererComponent>(state.selected);
            ImGui::BeginChild("DetailsProperties",ImVec2(0,ImGui::GetContentRegionAvail().y),false);
            ImGui::BeginDisabled(state.playing);
            if(name){char value[128]{};std::snprintf(value,sizeof(value),"%s",name->value.c_str());if(ImGui::InputText("Name",value,sizeof(value)))name->value=value;}
            if(tr){
                ImGui::Separator();ImGui::Text("Transform");
                ImGui::DragFloat3("Location",&tr->value.position.x,0.04f);
                ImGui::DragFloat3("Scale",&tr->value.scale.x,0.04f,0.01f,100.0f);
                math::Quaternion q=tr->value.rotation.normalized();
                const float sr=2.0f*(q.w*q.x+q.y*q.z),cr=1.0f-2.0f*(q.x*q.x+q.y*q.y);
                const float sp=2.0f*(q.w*q.y-q.z*q.x);
                const float pitch=std::abs(sp)>=1.0f?std::copysign(math::pi/2.0f,sp):std::asin(sp);
                const float sy=2.0f*(q.w*q.z+q.x*q.y),cy=1.0f-2.0f*(q.y*q.y+q.z*q.z);
                float e[3]={math::degrees(std::atan2(sr,cr)),math::degrees(pitch),math::degrees(std::atan2(sy,cy))};
                if(ImGui::DragFloat3("Rotation",&e[0],0.7f)){
                    const auto x=math::Quaternion::axisAngle({1,0,0},math::radians(e[0]));
                    const auto y=math::Quaternion::axisAngle({0,1,0},math::radians(e[1]));
                    const auto z=math::Quaternion::axisAngle({0,0,1},math::radians(e[2]));
                    tr->value.rotation=(z*y*x).normalized();
                }
            }
            if(mesh){
                ImGui::Separator();ImGui::Text("MESH RENDERER");
                ImGui::Checkbox("Visible",&mesh->visible);
                DrawMaterialEditor(*mesh,scenePath,&state.status);
                DrawTerrainBrush(state,mesh);
            }
            ImGui::EndDisabled();
            DrawHistoryControls(world,state);
            if(ImGui::Button("Duplicate Actor",{ImGui::GetContentRegionAvail().x*0.48f,48})&&!state.playing){
                const auto src=state.selected;const auto* sn=world.Entities().Get<scene::Name>(src);
                const auto* st=world.Entities().Get<scene::TransformComponent>(src);const auto* sm=world.Entities().Get<scene::MeshRendererComponent>(src);
                const auto copy=world.CreateEntity((sn?sn->value:std::string("Actor"))+" Copy");
                if(st)world.Entities().Get<scene::TransformComponent>(copy)->value=st->value;
                if(auto* ct=world.Entities().Get<scene::TransformComponent>(copy))ct->value.position.x+=1.0f;
                if(sm)world.Entities().Add<scene::MeshRendererComponent>(copy,*sm);
                SelectEntity(state,copy);
            }
            ImGui::SameLine();
            if(ImGui::Button("Delete Actor",{ImGui::GetContentRegionAvail().x,48})&&!state.playing){world.DestroyEntity(state.selected);state.selected={};state.selection.clear();}
            ImGui::EndChild();
        }
        ImGui::End();
        }

        // Separate World Outliner panel, matching the right-side Unreal workflow.
        ImGui::SetNextWindowPos({outlinerX,top},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize({outlinerWidth,workspaceBottom-top},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSizeConstraints({170.0f,180.0f},{420.0f,1200.0f});
        if(state.showWorldOutliner){
        ImGui::Begin("World Outliner##GMC2026_Outliner",nullptr,ImGuiWindowFlags_NoCollapse);
        ImGui::TextDisabled("WORLD  /  ACTORS");
        ImGui::SameLine();
        if(ImGui::SmallButton("+ Add")&&!state.playing){
            ImGui::OpenPopup("OutlinerAddActor");
        }
        if(ImGui::BeginPopup("OutlinerAddActor")){
            if(ImGui::MenuItem("Cube")){auto e=world.CreateEntity("Cube");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Cube());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);}
            if(ImGui::MenuItem("Sphere")){auto e=world.CreateEntity("Sphere");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::UvSphere());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);}
            if(ImGui::MenuItem("Empty"))SelectEntity(state,world.CreateEntity("Empty Actor"));
            ImGui::EndPopup();
        }
        ImGui::Checkbox("Multi-select",&state.multiSelect);
        ImGui::Separator();
        static char outlinerFilter[96]{};
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##world_outliner_search","Search actors...",outlinerFilter,sizeof(outlinerFilter));
        ImGui::Separator();
        ImGui::BeginChild("WorldOutlinerItems",ImVec2(0,0),true);
        for(const auto entity:world.Entities().Entities()){
            const auto* entityName=world.Entities().Get<scene::Name>(entity);
            if(!entityName)continue;
            if(outlinerFilter[0]&&entityName->value.find(outlinerFilter)==std::string::npos)continue;
            char itemLabel[160]{};
            std::snprintf(itemLabel,sizeof(itemLabel),"%s  [%u]",entityName->value.c_str(),entity.index);
            if(ImGui::Selectable(itemLabel,IsSelected(state,entity)||state.selected==entity,0,ImVec2(0,38)))
                SelectEntity(state,entity);
        }
        ImGui::EndChild();
        ImGui::End();
        }

        // Unreal-like Content Browser strip: asset folders plus imported files.
        ImGui::SetNextWindowPos({0.0f,workspaceBottom},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize({d.x,bottomHeight},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSizeConstraints({220.0f,100.0f},{1800.0f,700.0f});
        if(state.showContentBrowser){
        ImGui::Begin("Content Browser##GMC2026_Content",nullptr,ImGuiWindowFlags_NoCollapse);
        ImGui::TextDisabled("CONTENT DRAWER");
        ImGui::SameLine();
        ImGui::TextDisabled("  |  Project Assets");
        ImGui::SameLine();
        ImGui::TextDisabled("  /  Assets");
        ImGui::SameLine();
        if(ImGui::SmallButton("+ Import OBJ"))state.requestModelImport=true;
        ImGui::SameLine();
        if(ImGui::SmallButton("+ Import Texture"))state.requestTextureImport=true;
        ImGui::Separator();
        static int activeContentFilter=0;
        static std::string currentAssetFolder;
        static char assetSearch[128]{};
        const char* folders[]={"All","Models","Textures","Materials","Audio","Scenes"};
        const float folderWidth=std::max(68.0f,(ImGui::GetContentRegionAvail().x-50.0f)/6.0f);
        for(int i=0;i<6;++i){
            if(i)ImGui::SameLine();
            if(activeContentFilter==i)ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0.16f,0.40f,0.66f,1.0f));
            if(ImGui::Button(folders[i],{folderWidth,42}))activeContentFilter=i;
            if(activeContentFilter==i)ImGui::PopStyleColor();
        }
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##asset_search","Search project assets...",assetSearch,sizeof(assetSearch));
        ImGui::BeginChild("ContentBrowserSplit",ImVec2(0,ImGui::GetContentRegionAvail().y),false);
        namespace fs = std::filesystem;
        const fs::path assetsRoot=fs::path(scenePath).parent_path()/"Assets";
        std::error_code contentError;
        fs::create_directories(assetsRoot,contentError);
        const float treeWidth=std::clamp(ImGui::GetContentRegionAvail().x*0.22f,150.0f,250.0f);
        ImGui::BeginChild("ContentFolderTree",ImVec2(treeWidth,0),true);
        ImGui::Text("PROJECT");
        if(ImGui::Selectable("  Content",currentAssetFolder.empty()))currentAssetFolder.clear();
        if(!contentError){
            for(fs::directory_iterator it(assetsRoot,contentError),last;it!=last&&!contentError;it.increment(contentError)){
                if(!it->is_directory(contentError))continue;
                const std::string folder=it->path().filename().string();
                const bool selected=currentAssetFolder==folder;
                const std::string label=std::string("  [Folder] ")+folder;
                if(ImGui::Selectable(label.c_str(),selected))currentAssetFolder=folder;
            }
        }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("ContentAssetGrid",ImVec2(0,0),true);
        const fs::path activeFolder=currentAssetFolder.empty()?assetsRoot:(assetsRoot/currentAssetFolder);
        ImGui::TextDisabled("CONTENT  /  Assets%s%s",currentAssetFolder.empty()?"": " / ",currentAssetFolder.c_str());
        ImGui::Separator();
        int shownAssets=0;
        if(!contentError&&fs::exists(activeFolder,contentError)){
            const float tileWidth=std::clamp((ImGui::GetContentRegionAvail().x-24.0f)/4.0f,105.0f,170.0f);
            int column=0;
            for(fs::directory_iterator it(activeFolder,fs::directory_options::skip_permission_denied,contentError),last;
                it!=last&&shownAssets<250;it.increment(contentError)){
                if(contentError){contentError.clear();continue;}
                const fs::path assetPath=it->path();
                const bool isFolder=it->is_directory(contentError);
                std::string ext=assetPath.extension().string();
                std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char ch){return static_cast<char>(std::tolower(ch));});
                const bool model=ext==".obj"||ext==".fbx"||ext==".gltf"||ext==".glb";
                const bool texture=ext==".png"||ext==".jpg"||ext==".jpeg"||ext==".bmp"||ext==".tga";
                const bool material=ext==".mat"||ext==".gmcmtl";
                const bool audio=ext==".wav"||ext==".ogg"||ext==".mp3";
                const bool sceneFile=ext==".scene"||ext==".gmcscene"||ext==".json";
                const bool matches=isFolder||activeContentFilter==0||(activeContentFilter==1&&model)
                    ||(activeContentFilter==2&&texture)||(activeContentFilter==3&&material)
                    ||(activeContentFilter==4&&audio)||(activeContentFilter==5&&sceneFile);
                const std::string filename=assetPath.filename().string();
                if(!matches||(!assetSearch[0]?false:filename.find(assetSearch)==std::string::npos))continue;
                const char* kind=isFolder?"FOLDER":model?"3D MODEL":texture?"TEXTURE":material?"MATERIAL":audio?"AUDIO":sceneFile?"SCENE":"FILE";
                ImGui::PushID(shownAssets);
                ImGui::BeginGroup();
                ImGui::PushStyleColor(ImGuiCol_Button,isFolder?ImVec4(0.20f,0.22f,0.26f,1.0f):ImVec4(0.13f,0.15f,0.18f,1.0f));
                if(ImGui::Button(isFolder?"[+]":(model?"3D":texture?"IMG":material?"MAT":audio?"SND":sceneFile?"SCN":"FILE"),ImVec2(tileWidth,62))){
                    if(isFolder){currentAssetFolder=assetPath.filename().string();activeContentFilter=0;}
                    else if(material&&world.Entities().Valid(state.selected)){
                        auto* target=world.Entities().Get<scene::MeshRendererComponent>(state.selected);
                        if(target&&scene::MaterialSerializer::Load(*target,assetPath.string()))state.status="Applied material: "+filename;
                        else state.status="Could not apply material: "+filename;
                    }else state.status="Selected asset: "+filename;
                }
                ImGui::PopStyleColor();
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+tileWidth);
                ImGui::TextWrapped("%s",filename.c_str());
                ImGui::TextDisabled("%s",kind);
                ImGui::PopTextWrapPos();
                ImGui::EndGroup();
                ImGui::PopID();
                ++shownAssets;
                ++column;
                if(column<4)ImGui::SameLine();
                else column=0;
            }
        }
        if(contentError)ImGui::TextWrapped("Content Browser error: %s",contentError.message().c_str());
        else if(shownAssets==0)ImGui::TextDisabled("No matching assets in this folder. Import files or choose another category.");
        if(shownAssets>=250)ImGui::TextDisabled("Showing the first 250 assets.");
        ImGui::EndChild();
        ImGui::EndChild();
        ImGui::End();
        }

        DrawTransformGizmo(world,state,d.x,d.y);
        return;
    }

    // Portrait mode retains the touch-first tabbed workspace.
    if(true){ // Portrait Android workspace.
        const float dockHeight=std::clamp(d.y*0.42f,280.0f,410.0f);
        ImGui::SetNextWindowPos({0.0f,std::max(104.0f,d.y-dockHeight)},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize({d.x,dockHeight},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSizeConstraints({d.x,220.0f},{d.x,std::max(220.0f,d.y-104.0f)});
        ImGui::Begin("Mobile Workspace",nullptr,ImGuiWindowFlags_NoCollapse);
        const char* tabs[]={"OUTLINER","DETAILS","CONTENT","VIEW","PROFILER"};
        const float tabWidth=std::max(62.0f,(d.x-30.0f)/5.0f);
        for(int i=0;i<5;++i){
            if(i)ImGui::SameLine();
            const bool active=state.mobilePanel==i;
            if(active)ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0.48f,0.25f,0.12f,1.0f));
            if(ImGui::Button(tabs[i],{tabWidth,62.0f}))state.mobilePanel=i;
            if(active)ImGui::PopStyleColor();
        }
        ImGui::Separator();
        if(state.mobilePanel==0){
            ImGui::TextDisabled("WORLD OUTLINER  /  SCENE ACTORS");
            if(ImGui::Button("+ ADD ACTOR",{ImGui::GetContentRegionAvail().x,52.0f})&&!state.playing)
                ImGui::OpenPopup("MobileAddActor");
            if(ImGui::BeginPopup("MobileAddActor")){
                if(ImGui::MenuItem("Cube")){auto e=world.CreateEntity("Cube");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Cube());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Cube created";}
                if(ImGui::MenuItem("Sphere")){auto e=world.CreateEntity("Sphere");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::UvSphere());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Sphere created";}
                if(ImGui::MenuItem("Plane")){auto e=world.CreateEntity("Plane");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Plane(4,4));world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Plane created";}
                if(ImGui::MenuItem("Terrain")){auto e=world.CreateEntity("Terrain");scene::MeshRendererComponent m;m.color={0.24f,0.42f,0.20f};m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Terrain());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Terrain created";}
                if(ImGui::MenuItem("Empty Actor")){auto e=world.CreateEntity("Empty Actor");SelectEntity(state,e);state.status="Empty actor created";}
                ImGui::EndPopup();
            }
            ImGui::Checkbox("Multi-select", &state.multiSelect);
            ImGui::SameLine();ImGui::TextDisabled("%zu selected  /  %zu actors",state.selection.size(),world.Entities().Entities().size());
            static char mobileOutlinerSearch[96]{};
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputTextWithHint("##mobile_outliner_search","Search actors by name...",mobileOutlinerSearch,sizeof(mobileOutlinerSearch));
            ImGui::BeginChild("MobileHierarchyList",ImVec2(0,ImGui::GetContentRegionAvail().y),false);
            for(const auto e:world.Entities().Entities()){
                const auto* n=world.Entities().Get<scene::Name>(e);if(!n)continue;
                if(mobileOutlinerSearch[0]&&n->value.find(mobileOutlinerSearch)==std::string::npos)continue;
                char label[160]{};std::snprintf(label,sizeof(label),"%s  [%u]",n->value.c_str(),e.index);
                if(ImGui::Selectable(label,IsSelected(state,e)||state.selected==e,0,ImVec2(0,54)))SelectEntity(state,e);
            }
            ImGui::EndChild();
        }else if(state.mobilePanel==1){
            if(!world.Entities().Valid(state.selected)){ImGui::TextDisabled("Select an object in Hierarchy.");}
            else{
                auto* name=world.Entities().Get<scene::Name>(state.selected);
                auto* tr=world.Entities().Get<scene::TransformComponent>(state.selected);
                auto* mesh=world.Entities().Get<scene::MeshRendererComponent>(state.selected);
                ImGui::BeginChild("MobileInspector",ImVec2(0,ImGui::GetContentRegionAvail().y),false);
                ImGui::TextDisabled("%zu OBJECT(S) SELECTED",std::max<std::size_t>(1,state.selection.size()));
                DrawHistoryControls(world,state);
                ImGui::BeginDisabled(state.playing);
                if(name){char b[128]{};std::snprintf(b,sizeof(b),"%s",name->value.c_str());if(ImGui::InputText("Name",b,sizeof(b)))name->value=b;}
                if(tr){
                    ImGui::Text("Transform");
                    ImGui::DragFloat3("Position",&tr->value.position.x,0.04f);
                    ImGui::DragFloat3("Scale",&tr->value.scale.x,0.04f,0.01f,100.0f);
                    math::Quaternion q=tr->value.rotation.normalized();
                    const float sr=2.0f*(q.w*q.x+q.y*q.z),cr=1.0f-2.0f*(q.x*q.x+q.y*q.y);
                    const float sp=2.0f*(q.w*q.y-q.z*q.x);
                    const float pitch=std::abs(sp)>=1.0f?std::copysign(math::pi/2.0f,sp):std::asin(sp);
                    const float sy=2.0f*(q.w*q.z+q.x*q.y),cy=1.0f-2.0f*(q.y*q.y+q.z*q.z);
                    float e[3]={math::degrees(std::atan2(sr,cr)),math::degrees(pitch),math::degrees(std::atan2(sy,cy))};
                    if(ImGui::DragFloat3("Rotation XYZ",e,0.7f)){
                        const auto x=math::Quaternion::axisAngle({1,0,0},math::radians(e[0]));
                        const auto y=math::Quaternion::axisAngle({0,1,0},math::radians(e[1]));
                        const auto z=math::Quaternion::axisAngle({0,0,1},math::radians(e[2]));
                        tr->value.rotation=(z*y*x).normalized();
                    }
                    static int mobileTransformMode=0;
                    static float mobileTransformStep=0.25f;
                    ImGui::Separator();
                    ImGui::Text("TRANSFORM TOOLS");
                    if(ImGui::Button("MOVE",{ImGui::GetContentRegionAvail().x/3.0f-6.0f,52}))mobileTransformMode=0;
                    ImGui::SameLine();
                    if(ImGui::Button("ROTATE",{ImGui::GetContentRegionAvail().x/2.0f-4.0f,52}))mobileTransformMode=1;
                    ImGui::SameLine();
                    if(ImGui::Button("SCALE",{ImGui::GetContentRegionAvail().x,52}))mobileTransformMode=2;
                    ImGui::SetNextItemWidth(-1);
                    ImGui::SliderFloat("Transform step",&mobileTransformStep,0.01f,5.0f,"%.2f");
                    if(ImGui::Button("RESET TRANSFORM",{ImGui::GetContentRegionAvail().x,50.0f})){
                        RecordTransformChange(world,state);
                        tr->value.position={0.0f,0.0f,0.0f};
                        tr->value.rotation=math::Quaternion{};
                        tr->value.scale={1.0f,1.0f,1.0f};
                        state.status="Transform reset";
                    }
                    const float halfWidth=(ImGui::GetContentRegionAvail().x-12.0f)/2.0f;
                    auto applyAxis=[&](int axis,float direction){
                        RecordTransformChange(world,state);
                        const float amount=mobileTransformStep*direction;
                        std::vector<ecs::Entity> targets=state.selection;
                        if(targets.empty())targets.push_back(state.selected);
                        for(const auto target:targets){
                            auto* targetTransform=world.Entities().Get<scene::TransformComponent>(target);
                            if(!targetTransform)continue;
                            auto& value=targetTransform->value;
                            if(mobileTransformMode==0){
                                if(axis==0)value.position.x+=amount;
                                else if(axis==1)value.position.y+=amount;
                                else value.position.z+=amount;
                            }else if(mobileTransformMode==1){
                                const math::Vec3 axisVector=axis==0?math::Vec3{1,0,0}:axis==1?math::Vec3{0,1,0}:math::Vec3{0,0,1};
                                value.rotation=(math::Quaternion::axisAngle(axisVector,math::radians(amount))*value.rotation).normalized();
                            }else{
                                float* component=axis==0?&value.scale.x:axis==1?&value.scale.y:&value.scale.z;
                                *component=std::clamp(*component+amount,0.01f,100.0f);
                            }
                        }
                    };
                    const char* axisNames[]={"X","Y","Z"};
                    for(int axis=0;axis<3;++axis){
                        ImGui::Text("%s axis",axisNames[axis]);
                        const std::string minus=std::string(axisNames[axis])+" -##nudge"+std::to_string(axis);
                        const std::string plus=std::string(axisNames[axis])+" +##nudge"+std::to_string(axis);
                        if(ImGui::Button(minus.c_str(),{halfWidth,52}))applyAxis(axis,-1.0f);
                        ImGui::SameLine();
                        if(ImGui::Button(plus.c_str(),{halfWidth,52}))applyAxis(axis,1.0f);
                    }
                }
                if(mesh){ImGui::Separator();ImGui::Text("Mesh Renderer");ImGui::Checkbox("Visible",&mesh->visible);DrawMaterialEditor(*mesh,scenePath,&state.status);DrawTerrainBrush(state,mesh);}
                ImGui::EndDisabled();
                if(ImGui::Button("Duplicate",{ImGui::GetContentRegionAvail().x*0.48f,58})&&!state.playing){
                    const auto source=state.selected;const auto* sn=world.Entities().Get<scene::Name>(source);
                    const auto* st=world.Entities().Get<scene::TransformComponent>(source);const auto* sm=world.Entities().Get<scene::MeshRendererComponent>(source);
                    const auto copy=world.CreateEntity((sn?sn->value:std::string("Object"))+" Copy");
                    if(st)world.Entities().Get<scene::TransformComponent>(copy)->value=st->value;
                    if(auto* ct=world.Entities().Get<scene::TransformComponent>(copy))ct->value.position.x+=1.0f;
                    if(sm)world.Entities().Add<scene::MeshRendererComponent>(copy,*sm);
                    if(const auto* p=world.Entities().Get<scene::Parent>(source))world.SetParent(copy,p->entity);
                    state.selected=copy;state.status="Object duplicated";
                }
                ImGui::SameLine();
                if(ImGui::Button("Delete",{ImGui::GetContentRegionAvail().x,58})&&!state.playing){world.DestroyEntity(state.selected);state.selected={};state.status="Object deleted";}
                ImGui::EndChild();
            }
        }else if(state.mobilePanel==2){
            ImGui::TextDisabled("PROJECT CONTENT  |  MODELS  TEXTURES  AUDIO  OTHER");
            ImGui::BeginChild("MobileAssetsList",ImVec2(0,ImGui::GetContentRegionAvail().y),false);
            namespace fs = std::filesystem;
            std::error_code fsError;
            const fs::path projectRoot=fs::path(scenePath).parent_path();
            const fs::path assetsRoot=projectRoot/"Assets";
            fs::create_directories(assetsRoot,fsError);
            if(fsError){
                ImGui::TextWrapped("Cannot open project Assets folder: %s",fsError.message().c_str());
            }else{
                ImGui::Text("PROJECT");ImGui::TextWrapped("%s",projectRoot.generic_string().c_str());
                ImGui::Separator();
                ImGui::Text("ASSETS");ImGui::TextWrapped("%s",assetsRoot.generic_string().c_str());
                ImGui::Separator();
                int listed=0;
                for(fs::recursive_directory_iterator it(assetsRoot,fs::directory_options::skip_permission_denied,fsError),end;
                    it!=end&&listed<500;it.increment(fsError)){
                    if(fsError){fsError.clear();continue;}
                    if(it.depth()>4){it.disable_recursion_pending();continue;}
                    const auto entryPath=it->path();
                    const auto relative=entryPath.lexically_relative(assetsRoot);
                    if(it->is_directory(fsError)){
                        ImGui::TextDisabled("[FOLDER] %s/",relative.generic_string().c_str());
                        continue;
                    }
                    if(!it->is_regular_file(fsError))continue;
                    const std::string ext=entryPath.extension().string();
                    const bool model=ext==".obj"||ext==".fbx"||ext==".gltf"||ext==".glb";
                    const bool texture=ext==".png"||ext==".jpg"||ext==".jpeg"||ext==".bmp"||ext==".tga";
                    const bool audio=ext==".wav"||ext==".ogg"||ext==".mp3";
                    const char* kind=model?"MODEL":texture?"TEXTURE":audio?"AUDIO":"FILE";
                    const std::string label=std::string("[")+kind+"] "+relative.generic_string()+"##asset_"+std::to_string(listed);
                    if(ImGui::Selectable(label.c_str(),false,0,ImVec2(0,44))){
                        state.status="Asset selected: "+entryPath.filename().string();
                    }
                    ++listed;
                }
                if(listed==0)ImGui::TextDisabled("Assets folder is empty. Import assets using the toolbar.");
                if(listed>=500)ImGui::TextDisabled("Showing first 500 files. Organise large projects into subfolders.");
            }
            ImGui::Separator();
            ImGui::TextDisabled("SCENE REFERENCES");
            for(const auto e:world.Entities().Entities()){
                const auto* c=world.Entities().Get<scene::MeshRendererComponent>(e);if(!c)continue;
                const auto* n=world.Entities().Get<scene::Name>(e);const char* label=n?n->value.c_str():"Object";
                if(!c->assetPath.empty())ImGui::TextWrapped("MODEL  %s: %s",label,c->assetPath.c_str());
                if(!c->texturePath.empty())ImGui::TextWrapped("TEXTURE  %s: %s",label,c->texturePath.c_str());
            }
            ImGui::EndChild();
        }else if(state.mobilePanel==3){
            ImGui::BeginChild("MobileCameraLighting",ImVec2(0,ImGui::GetContentRegionAvail().y),false);
            ImGui::SetNextItemWidth(-1);ImGui::SliderFloat("Orbit",&state.orbitYaw,-math::pi,math::pi);
            ImGui::SetNextItemWidth(-1);ImGui::SliderFloat("Elevation",&state.orbitPitch,-1.35f,1.35f);
            ImGui::SetNextItemWidth(-1);ImGui::SliderFloat("Distance",&state.orbitDistance,2.0f,30.0f);
            if(ImGui::Button("Reset Camera",{190,56})){state.orbitYaw=0.72f;state.orbitPitch=0.42f;state.orbitDistance=6.0f;state.cameraTarget={0,0,0};}
            ImGui::SameLine();ImGui::Checkbox("Shadows",&state.shadowsEnabled);
            ImGui::SliderFloat("Ambient",&state.ambientLight,0.0f,1.0f);
            ImGui::SliderFloat("Sun intensity",&state.directionalLight,0.0f,2.0f);
            ImGui::Separator();ImGui::Text("Environment Lighting");
            ImGui::ColorEdit3("Sky / upper tint",&state.environmentColor.x);
            ImGui::ColorEdit3("Ground / lower tint",&state.environmentGroundColor.x);
            ImGui::SliderFloat("Environment intensity",&state.environmentIntensity,0.0f,4.0f);
            ImGui::EndChild();
        }else{
            ImGui::BeginChild("MobileProfiler",ImVec2(0,ImGui::GetContentRegionAvail().y),false);
            DrawProfilerContents();
            ImGui::EndChild();
        }
        ImGui::End();
        DrawTransformGizmo(world,state,d.x,d.y);
        return;
    }
    DrawTransformGizmo(world,state,d.x,d.y);
    DrawHierarchy(world,state,d.y);DrawInspector(world,state,d.x,d.y);DrawBottomPanel(world,state,d.x,d.y);DrawViewportControls(world,state,d.x,d.y);DrawProfilerPanel();
}

} // namespace gmc::editor::android
