#include "AndroidEditorUI.hpp"
#include "AndroidEditorLayout.hpp"
#include "gmc/scene/SceneSerializer.hpp"
#include "gmc/scene/MaterialSerializer.hpp"
#include "gmc/scene/ProjectSerializer.hpp"
#include "gmc/graphics/Mesh.hpp"
#include "gmc/graphics/StarterAssets.hpp"
#include "gmc/graphics/TerrainTools.hpp"
#include "gmc/assets/ObjImporter.hpp"
#include "gmc/assets/StlImporter.hpp"
#include "gmc/assets/PlyImporter.hpp"
#include "gmc/assets/GltfImporter.hpp"
#include "gmc/core/Profiler.hpp"
#include "gmc/core/Log.hpp"
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <cstdint>
#include <system_error>

namespace gmc::editor::android {
namespace {
std::shared_ptr<graphics::TextureData> LoadRgbaTextureAsset(const std::string& path) {
    std::ifstream input(path,std::ios::binary);
    unsigned char header[8]{};
    if(!input.read(reinterpret_cast<char*>(header),8))return {};
    const std::uint32_t width=(std::uint32_t(header[0])<<24)|(std::uint32_t(header[1])<<16)|(std::uint32_t(header[2])<<8)|header[3];
    const std::uint32_t height=(std::uint32_t(header[4])<<24)|(std::uint32_t(header[5])<<16)|(std::uint32_t(header[6])<<8)|header[7];
    const std::uint64_t byteCount=std::uint64_t(width)*height*4u;
    if(byteCount==0||byteCount>64ull*1024ull*1024ull)return {};
    auto texture=std::make_shared<graphics::TextureData>();
    texture->width=width;texture->height=height;texture->rgba.resize(static_cast<std::size_t>(byteCount));
    if(!input.read(reinterpret_cast<char*>(texture->rgba.data()),static_cast<std::streamsize>(byteCount))||!texture->IsValid())return {};
    return texture;
}

void DrawAnimationTimeline(scene::World& world,EditorState& state,const std::string& projectPath) {
    if(!state.showAnimationTimeline)return;
    ImGui::SetNextWindowSize(ImVec2(720.0f,420.0f),ImGuiCond_FirstUseEver);
    if(!ImGui::Begin("Animation Timeline",&state.showAnimationTimeline)){ImGui::End();return;}
    ImGui::TextDisabled("TRANSFORM KEYFRAME EDITOR | Select an object, set a time, and capture its current transform.");
    if(!world.Entities().Valid(state.selected)) {
        ImGui::TextDisabled("Select an object in the Outliner first.");
        ImGui::End();
        return;
    }
    char clipName[128]{};
    std::snprintf(clipName,sizeof(clipName),"%s",state.transformAnimation.name.c_str());
    if(ImGui::InputText("Clip Name",clipName,sizeof(clipName)))state.transformAnimation.name=clipName;
    ImGui::DragFloat("Key Time (seconds)",&state.animationAuthoringTime,0.05f,0.0f,600.0f,"%.2f");
    auto* transform=world.Entities().Get<scene::TransformComponent>(state.selected);
    if(transform && ImGui::Button("Add / Replace Keyframe")) {
        auto it=std::find_if(state.transformAnimation.tracks.begin(),state.transformAnimation.tracks.end(),
            [&](const animation::TransformTrack& track){return track.target==state.selected;});
        if(it==state.transformAnimation.tracks.end()) {
            state.transformAnimation.tracks.push_back({state.selected,{}});
            it=std::prev(state.transformAnimation.tracks.end());
        }
        animation::TransformKeyframe key;
        key.time=state.animationAuthoringTime;
        key.position=transform->value.position;
        key.rotation=transform->value.rotation;
        key.scale=transform->value.scale;
        auto keyIt=std::lower_bound(it->keys.begin(),it->keys.end(),key.time,
            [](const animation::TransformKeyframe& existing,float time){return existing.time<time;});
        if(keyIt!=it->keys.end()&&std::abs(keyIt->time-key.time)<1.0e-4f)*keyIt=key;
        else it->keys.insert(keyIt,key);
        state.transformAnimation.duration=std::max(state.transformAnimation.duration,key.time+0.25f);
        state.transformAnimation.duration=std::max(state.transformAnimation.duration,0.5f);
        state.status="Animation keyframe recorded";
    }
    ImGui::Separator();
    ImGui::Text("Duration: %.2f s | Tracks: %zu",state.transformAnimation.duration,state.transformAnimation.tracks.size());
    ImGui::SameLine();
    if(ImGui::Button("Save Clip")) {
        if(projectPath.empty())state.status="Open a project before saving an animation";
        else {
            const auto folder=std::filesystem::path(projectPath).parent_path()/"Animations";
            std::error_code ec;std::filesystem::create_directories(folder,ec);
            std::ofstream out(folder/"Transform.gmcanim",std::ios::trunc);
            if(out) {
                out<<"GMC_ANIM 1\n"<<std::quoted(state.transformAnimation.name)<<' '
                   <<state.transformAnimation.duration<<' '<<state.transformAnimation.tracks.size()<<'\n';
                for(const auto& track:state.transformAnimation.tracks) {
                    out<<track.target.index<<' '<<track.target.generation<<' '<<track.keys.size()<<'\n';
                    for(const auto& key:track.keys)
                        out<<key.time<<' '<<key.position.x<<' '<<key.position.y<<' '<<key.position.z<<' '
                           <<key.rotation.x<<' '<<key.rotation.y<<' '<<key.rotation.z<<' '<<key.rotation.w<<' '
                           <<key.scale.x<<' '<<key.scale.y<<' '<<key.scale.z<<'\n';
                }
                state.status=out?"Transform animation saved":"Could not write animation clip";
            } else state.status="Could not create Animations/Transform.gmcanim";
        }
    }
    ImGui::SameLine();
    if(ImGui::Button("Load Clip")) {
        if(projectPath.empty())state.status="Open a project before loading an animation";
        else {
            std::ifstream in(std::filesystem::path(projectPath).parent_path()/"Animations"/"Transform.gmcanim");
            std::string magic;int version=0;std::size_t trackCount=0;
            animation::AnimationClip loaded;
            bool valid=static_cast<bool>(in>>(magic>>version>>std::quoted(loaded.name)>>loaded.duration>>trackCount)) &&
                magic=="GMC_ANIM"&&version==1&&trackCount<=4096;
            for(std::size_t i=0;valid&&i<trackCount;++i) {
                std::uint32_t index=0,generation=0;std::size_t keyCount=0;
                valid=static_cast<bool>(in>>index>>generation>>keyCount)&&keyCount>0&&keyCount<=100000;
                if(!valid)break;
                const ecs::Entity target{index,generation};
                if(!world.Entities().Valid(target)){valid=false;break;}
                animation::TransformTrack track;track.target=target;track.keys.reserve(keyCount);
                for(std::size_t k=0;valid&&k<keyCount;++k) {
                    animation::TransformKeyframe key;
                    valid=static_cast<bool>(in>>key.time>>key.position.x>>key.position.y>>key.position.z
                        >>key.rotation.x>>key.rotation.y>>key.rotation.z>>key.rotation.w
                        >>key.scale.x>>key.scale.y>>key.scale.z);
                    if(valid)track.keys.push_back(key);
                }
                if(valid)loaded.tracks.push_back(std::move(track));
            }
            in>>std::ws;
            valid=valid&&in.eof()&&loaded.IsValid();
            if(valid) {
                state.transformAnimation=std::move(loaded);
                state.animationPlayer.Stop();
                state.animationAuthoringTime=0.0f;
                state.status="Transform animation loaded";
            } else state.status="Animation file is missing, invalid, or references deleted objects";
        }
    }
    ImGui::Checkbox("Loop",&state.animationLoop);
    ImGui::SliderFloat("Playback Speed",&state.animationPlaybackSpeed,0.1f,4.0f,"%.2fx");
    if(ImGui::Button("Play / Restart")) {
        if(state.animationPlayer.Play(state.transformAnimation,state.animationLoop))
            state.animationPlayer.SetSpeed(state.animationPlaybackSpeed);
        else state.status="Animation needs at least one valid track and keyframe";
    }
    ImGui::SameLine();
    if(ImGui::Button("Pause"))state.animationPlayer.Pause();
    ImGui::SameLine();
    if(ImGui::Button("Resume"))state.animationPlayer.Resume();
    ImGui::SameLine();
    if(ImGui::Button("Stop"))state.animationPlayer.Stop();
    float timeline=state.animationPlayer.Time();
    const float duration=std::max(0.5f,state.transformAnimation.duration);
    if(ImGui::SliderFloat("Timeline",&timeline,0.0f,duration,"%.2f s") && !state.animationPlayer.IsPlaying()) {
        state.animationPlayer.Seek(world,timeline);
        state.animationAuthoringTime=timeline;
    }
    if(ImGui::Button("Capture Current Transform at Timeline")) {
        state.animationAuthoringTime=timeline;
        if(transform) {
            auto it=std::find_if(state.transformAnimation.tracks.begin(),state.transformAnimation.tracks.end(),
                [&](const animation::TransformTrack& track){return track.target==state.selected;});
            if(it==state.transformAnimation.tracks.end()) {
                state.transformAnimation.tracks.push_back({state.selected,{}});
                it=std::prev(state.transformAnimation.tracks.end());
            }
            animation::TransformKeyframe key{timeline,transform->value.position,transform->value.rotation,transform->value.scale};
            auto keyIt=std::lower_bound(it->keys.begin(),it->keys.end(),timeline,
                [](const animation::TransformKeyframe& existing,float time){return existing.time<time;});
            if(keyIt!=it->keys.end()&&std::abs(keyIt->time-timeline)<1.0e-4f)*keyIt=key;
            else it->keys.insert(keyIt,key);
            state.transformAnimation.duration=std::max(state.transformAnimation.duration,timeline+0.25f);
        }
    }
    for(const auto& track:state.transformAnimation.tracks) {
        ImGui::Separator();
        ImGui::Text("Target entity %u: %zu keyframe(s)",track.target.index,track.keys.size());
        for(const auto& key:track.keys)
            ImGui::BulletText("%.2f s  Pos(%.2f, %.2f, %.2f)",key.time,key.position.x,key.position.y,key.position.z);
    }
    ImGui::End();
}

const char* GraphNodeTypeName(scripting::NodeType type) {
    switch(type) {
        case scripting::NodeType::Constant:return "Constant";
        case scripting::NodeType::Add:return "Add";
        case scripting::NodeType::Subtract:return "Subtract";
        case scripting::NodeType::Multiply:return "Multiply";
        case scripting::NodeType::Divide:return "Divide";
        case scripting::NodeType::Sine:return "Sine";
        case scripting::NodeType::Clamp01:return "Clamp 0-1";
        case scripting::NodeType::Minimum:return "Minimum";
        case scripting::NodeType::Maximum:return "Maximum";
        case scripting::NodeType::Absolute:return "Absolute";
        case scripting::NodeType::Negate:return "Negate";
        case scripting::NodeType::Greater:return "Greater";
        case scripting::NodeType::Less:return "Less";
        case scripting::NodeType::Equal:return "Equal";
        case scripting::NodeType::And:return "And";
        case scripting::NodeType::Or:return "Or";
        case scripting::NodeType::Not:return "Not";
    }
    return "Unknown";
}
void ApplyVisualGraphBinding(scene::World& world, EditorState& state) {
    if(!state.applyVisualGraph || !world.Entities().Valid(state.selected))return;
    auto* transform=world.Entities().Get<scene::TransformComponent>(state.selected);
    if(!transform)return;
    float value=0.0f;
    if(!state.visualGraph.Evaluate(state.graphOutputNode,value))return;
    switch(state.graphTargetChannel) {
        case 0:transform->value.position.x=value;break;
        case 1:transform->value.position.y=value;break;
        case 2:transform->value.position.z=value;break;
        case 3:transform->value.scale.x=std::max(0.01f,value);break;
        case 4:transform->value.scale.y=std::max(0.01f,value);break;
        case 5:transform->value.scale.z=std::max(0.01f,value);break;
        default:break;
    }
}
void DrawVisualScriptingWindow(scene::World& world, EditorState& state,const std::string& projectPath) {
    if(!state.showVisualScripting)return;
    ImGui::SetNextWindowSize(ImVec2(760.0f,560.0f),ImGuiCond_FirstUseEver);
    if(!ImGui::Begin("Visual Scripting",&state.showVisualScripting)) { ImGui::End(); return; }
    ImGui::TextDisabled("NUMERIC NODE GRAPH | Connect node IDs, select an output, and bind it to the selected object's transform.");
    if(ImGui::Button("Add Constant")) {
        const auto id=state.nextGraphNodeId++;
        state.visualGraph.AddNode({id,scripting::NodeType::Constant,1.0f,0,0});
        state.graphOutputNode=id;
    }
    ImGui::SameLine();
    if(ImGui::Button("Add Add Node"))state.visualGraph.AddNode({state.nextGraphNodeId++,scripting::NodeType::Add,0.0f,0,0});
    ImGui::SameLine();
    if(ImGui::Button("Add Multiply"))state.visualGraph.AddNode({state.nextGraphNodeId++,scripting::NodeType::Multiply,0.0f,0,0});
    ImGui::SameLine();
    if(ImGui::Button("Add Sine"))state.visualGraph.AddNode({state.nextGraphNodeId++,scripting::NodeType::Sine,0.0f,0,0});
    ImGui::SameLine();
    if(ImGui::Button("Save Graph")) {
        if(projectPath.empty())state.status="Open a project before saving a visual graph";
        else {
            const auto folder=std::filesystem::path(projectPath).parent_path()/"VisualScripts";
            std::error_code ec;std::filesystem::create_directories(folder,ec);
            std::ofstream out(folder/"Main.gmcgraph",std::ios::trunc);
            if(out) {
                std::vector<std::uint32_t> saveIds;
                for(const auto& [id,node]:state.visualGraph.Nodes()){(void)node;saveIds.push_back(id);}
                std::sort(saveIds.begin(),saveIds.end());
                out<<"GMC_GRAPH 1\n"<<saveIds.size()<<'\n';
                for(const auto id:saveIds)if(const auto* node=state.visualGraph.FindNode(id))
                    out<<node->id<<' '<<static_cast<unsigned int>(node->type)<<' '<<node->value<<' '
                       <<node->inputA<<' '<<node->inputB<<'\n';
                state.status=out?"Visual graph saved":"Could not write visual graph";
            } else state.status="Could not create VisualScripts/Main.gmcgraph";
        }
    }
    ImGui::SameLine();
    if(ImGui::Button("Load Graph")) {
        if(projectPath.empty())state.status="Open a project before loading a visual graph";
        else {
            std::ifstream in(std::filesystem::path(projectPath).parent_path()/"VisualScripts"/"Main.gmcgraph");
            std::string magic;int version=0;std::size_t count=0;
            scripting::VisualGraph loaded;
            std::vector<scripting::FloatNode> pending;
            bool valid=static_cast<bool>(in>>(magic>>version>>count)) && magic=="GMC_GRAPH" && version==1 && count<=512;
            std::uint32_t maxId=0;
            for(std::size_t i=0;valid&&i<count;++i) {
                scripting::FloatNode node;unsigned int type=0;
                valid=static_cast<bool>(in>>node.id>>type>>node.value>>node.inputA>>node.inputB) &&
                    type<=static_cast<unsigned int>(scripting::NodeType::Not);
                if(!valid)break;
                node.type=static_cast<scripting::NodeType>(type);
                valid=loaded.AddNode(node);
                maxId=std::max(maxId,node.id);
                pending.push_back(node);
            }
            for(const auto& node:pending) {
                if(node.inputA && !loaded.Connect(node.inputA,node.id,false))valid=false;
                if(node.inputB && !loaded.Connect(node.inputB,node.id,true))valid=false;
            }
            in>>std::ws;
            valid=valid&&in.eof();
            if(valid) {
                state.visualGraph=std::move(loaded);
                state.nextGraphNodeId=maxId+1;
                if(!state.visualGraph.FindNode(state.graphOutputNode))state.graphOutputNode=0;
                state.status="Visual graph loaded";
            } else state.status="Visual graph file is missing or invalid";
        }
    }
    ImGui::Separator();
    std::vector<std::uint32_t> ids;
    ids.reserve(state.visualGraph.Size());
    for(const auto& [id,node]:state.visualGraph.Nodes()){(void)node;ids.push_back(id);}
    std::sort(ids.begin(),ids.end());
    ImGui::BeginChild("VisualGraphNodeList",ImVec2(0,ImGui::GetContentRegionAvail().y-130.0f),true);
    for(const auto id:ids) {
        const auto* node=state.visualGraph.FindNode(id);
        if(!node)continue;
        ImGui::PushID(static_cast<int>(id));
        ImGui::Text("Node %u | %s",id,GraphNodeTypeName(node->type));
        if(node->type==scripting::NodeType::Constant) {
            float value=node->value;
            if(ImGui::DragFloat("Value",&value,0.01f))state.visualGraph.SetConstant(id,value);
        } else {
            int inputA=static_cast<int>(node->inputA),inputB=static_cast<int>(node->inputB);
            if(ImGui::InputInt("Input A",&inputA)&&inputA>0)
                state.visualGraph.Connect(static_cast<std::uint32_t>(inputA),id,false);
            const bool binary=node->type==scripting::NodeType::Add||node->type==scripting::NodeType::Subtract||
                node->type==scripting::NodeType::Multiply||node->type==scripting::NodeType::Divide||
                node->type==scripting::NodeType::Minimum||node->type==scripting::NodeType::Maximum||
                node->type==scripting::NodeType::Greater||node->type==scripting::NodeType::Less||
                node->type==scripting::NodeType::Equal||node->type==scripting::NodeType::And||
                node->type==scripting::NodeType::Or;
            if(binary&&ImGui::InputInt("Input B",&inputB)&&inputB>0)
                state.visualGraph.Connect(static_cast<std::uint32_t>(inputB),id,true);
        }
        if(ImGui::SmallButton("Use as Output"))state.graphOutputNode=id;
        ImGui::SameLine();
        if(ImGui::SmallButton("Remove")) {
            state.visualGraph.RemoveNode(id);
            if(state.graphOutputNode==id)state.graphOutputNode=0;
            ImGui::PopID();
            break;
        }
        ImGui::Separator();
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::Checkbox("Apply graph to selected object",&state.applyVisualGraph);
    const char* channels[]={"Position X","Position Y","Position Z","Scale X","Scale Y","Scale Z"};
    ImGui::Combo("Target channel",&state.graphTargetChannel,channels,IM_ARRAYSIZE(channels));
    int output=static_cast<int>(state.graphOutputNode);
    if(ImGui::InputInt("Output node ID",&output)&&output>=0)state.graphOutputNode=static_cast<std::uint32_t>(output);
    float preview=0.0f;
    if(state.visualGraph.Evaluate(state.graphOutputNode,preview))ImGui::Text("Output preview: %.4f",preview);
    else ImGui::TextDisabled("Output is not connected or contains an invalid/cyclic path.");
    if(!world.Entities().Valid(state.selected))ImGui::TextDisabled("Select an object to bind the graph.");
    ImGui::End();
}

void DrawCameraInspector(scene::CameraComponent* camera) {
    if (!camera) return;
    ImGui::Separator();
    ImGui::Text("Camera");
    ImGui::Checkbox("Primary Camera / Audio Listener", &camera->primary);
    float fovDegrees = math::degrees(camera->verticalFov);
    if (ImGui::SliderFloat("Vertical FOV", &fovDegrees, 30.0f, 120.0f))
        camera->verticalFov = math::radians(fovDegrees);
    ImGui::DragFloat("Near Clip", &camera->nearPlane, 0.01f, 0.01f, 100.0f, "%.3f");
    ImGui::DragFloat("Far Clip", &camera->farPlane, 1.0f, 1.0f, 10000.0f, "%.1f");
    if (camera->farPlane <= camera->nearPlane)
        camera->farPlane = camera->nearPlane + 1.0f;
    ImGui::TextDisabled("The primary camera is used as the 3D audio listener.");
}

void DrawAudioSourceInspector(EditorState& state,scene::AudioSourceComponent* audio) {
    if (!audio) return;
    ImGui::Separator();
    ImGui::Text("Audio Source");
    ImGui::BeginDisabled(false);
    ImGui::Checkbox("Audio Enabled", &audio->enabled);
    char assetPath[512]{};
    std::snprintf(assetPath, sizeof(assetPath), "%s", audio->assetPath.c_str());
    if (ImGui::InputText("WAV Asset Path", assetPath, sizeof(assetPath)))
        audio->assetPath = assetPath;
    if(ImGui::Button("Preview Audio Once")) {
        state.requestAudioPreview=true;
        state.requestStopAudioPreview=false;
    }
    ImGui::SameLine();
    if(ImGui::Button("Stop Preview"))state.requestStopAudioPreview=true;
    ImGui::SliderFloat("Audio Volume", &audio->volume, 0.0f, 2.0f, "%.2f");
    ImGui::SliderFloat("Audio Pitch", &audio->pitch, 0.25f, 2.0f, "%.2f");
    ImGui::Checkbox("Loop Audio", &audio->loop);
    ImGui::Checkbox("Play On Start", &audio->playOnStart);
    ImGui::Checkbox("Spatial Audio", &audio->spatial);
    if (audio->spatial) {
        ImGui::DragFloat("Min Distance", &audio->minDistance, 0.1f, 0.01f, 1000.0f, "%.2f");
        ImGui::DragFloat("Max Distance", &audio->maxDistance, 0.5f, 0.02f, 5000.0f, "%.2f");
        if (audio->maxDistance <= audio->minDistance)
            audio->maxDistance = audio->minDistance + 0.1f;
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled("Spatial audio follows the primary camera, or the editor viewport camera when no primary camera exists. WAV only; waveform timeline is pending.");
}

void DrawSkeletalAnimationInspector(EditorState& state,scene::MeshRendererComponent* mesh) {
    if(!mesh||!mesh->meshData||mesh->meshData->animations.empty())return;
    ImGui::Separator();
    ImGui::Text("Imported Skeletal Animations");
    const auto& clips=mesh->meshData->animations;
    if(state.skeletalAnimationClipIndex>=clips.size())state.skeletalAnimationClipIndex=0;
    const char* current=clips[state.skeletalAnimationClipIndex].name.c_str();
    if(ImGui::BeginCombo("Animation Clip",current)) {
        for(std::size_t i=0;i<clips.size();++i) {
            const bool selected=i==state.skeletalAnimationClipIndex;
            if(ImGui::Selectable(clips[i].name.c_str(),selected))
                state.skeletalAnimationClipIndex=i;
            if(selected)ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::Checkbox("Loop Imported Animation",&state.skeletalAnimationLoop);
    if(ImGui::Button("Preview Skeletal Animation")) {
        state.requestSkeletalAnimationPreview=true;
        state.requestStopSkeletalAnimationPreview=false;
    }
    ImGui::SameLine();
    if(ImGui::Button("Stop Preview"))state.requestStopSkeletalAnimationPreview=true;
    ImGui::TextDisabled("%zu clip(s) | preview uses the imported joint palette",clips.size());
}

void DrawPhysicsBodyInspector(scene::PhysicsBodyComponent* body) {
    if (!body) return;
    ImGui::Separator();
    ImGui::Text("Physics Body / Box Collider");
    ImGui::Checkbox("Physics Enabled", &body->enabled);
    ImGui::Checkbox("Static Body", &body->isStatic);
    ImGui::Checkbox("Use Gravity", &body->useGravity);
    if (!body->isStatic) ImGui::DragFloat("Mass (kg)", &body->mass, 0.1f, 0.01f, 100000.0f, "%.2f");
    ImGui::DragFloat3("Collider Half Extents", &body->halfExtents.x, 0.02f, 0.01f, 10000.0f);
    ImGui::SliderFloat("Restitution", &body->restitution, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Friction", &body->friction, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Linear Damping", &body->linearDamping, 0.0f, 20.0f, "%.2f");
    ImGui::TextDisabled("Current collider: box. Advanced joints, constraints and vehicle suspension are not yet in this editor.");
}

void SetEditorStyle() {
    ImGuiStyle& s = ImGui::GetStyle();
     s.WindowRounding = 7.0f;
    s.ChildRounding = 6.0f;
    s.FrameRounding = 5.0f;
    s.PopupRounding = 6.0f;
    s.ScrollbarRounding = 7.0f;
    s.GrabRounding = 5.0f;
    s.TabRounding = 5.0f;
    s.WindowBorderSize = 1.0f;
    s.ChildBorderSize = 1.0f;
    s.FrameBorderSize = 0.0f;
    s.PopupBorderSize = 1.0f;
     s.WindowPadding = ImVec2(12.0f, 10.0f);
    s.FramePadding = ImVec2(12.0f, 10.0f);
    s.ItemSpacing = ImVec2(10.0f, 9.0f);
    s.ItemInnerSpacing = ImVec2(8.0f, 7.0f);
    s.ScrollbarSize = 22.0f;
    s.GrabMinSize = 18.0f;
    // Touch-first sizing: keep controls readable without swallowing the viewport.
    s.ScaleAllSizes(1.48f);
    // Android landscape panels have high pixel density; increase glyph size
    // independently so labels remain legible without making every control huge.
    ImGui::GetIO().FontGlobalScale = 2.05f;

    // Unreal-inspired dark slate editor palette with restrained blue selection.
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                 = ImVec4(0.98f,0.985f,1.00f,1.00f);
    c[ImGuiCol_TextDisabled]         = ImVec4(0.72f,0.76f,0.82f,1.00f);
    c[ImGuiCol_WindowBg]             = ImVec4(0.075f,0.086f,0.105f,1.00f);
    c[ImGuiCol_ChildBg]              = ImVec4(0.050f,0.061f,0.078f,1.00f);
    c[ImGuiCol_PopupBg]              = ImVec4(0.095f,0.104f,0.119f,0.99f);
    c[ImGuiCol_Border]               = ImVec4(0.17f,0.19f,0.22f,1.00f);
    c[ImGuiCol_BorderShadow]         = ImVec4(0.00f,0.00f,0.00f,0.00f);
    c[ImGuiCol_FrameBg]              = ImVec4(0.105f,0.125f,0.155f,1.00f);
    c[ImGuiCol_FrameBgHovered]       = ImVec4(0.17f,0.22f,0.29f,1.00f);
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.22f,0.23f,0.25f,1.00f);
    c[ImGuiCol_TitleBg]              = ImVec4(0.055f,0.061f,0.071f,1.00f);
    c[ImGuiCol_TitleBgActive]        = ImVec4(0.105f,0.115f,0.130f,1.00f);
    c[ImGuiCol_TitleBgCollapsed]     = ImVec4(0.055f,0.061f,0.071f,1.00f);
    c[ImGuiCol_MenuBarBg]            = ImVec4(0.085f,0.092f,0.105f,1.00f);
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0.045f,0.050f,0.059f,0.70f);
    c[ImGuiCol_ScrollbarGrab]        = ImVec4(0.24f,0.26f,0.29f,1.00f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.33f,0.35f,0.38f,1.00f);
    c[ImGuiCol_ScrollbarGrabActive]  = ImVec4(0.42f,0.44f,0.47f,1.00f);
    c[ImGuiCol_CheckMark]            = ImVec4(0.18f,0.62f,0.98f,1.00f);
    c[ImGuiCol_SliderGrab]           = ImVec4(0.12f,0.48f,0.82f,1.00f);
    c[ImGuiCol_SliderGrabActive]     = ImVec4(0.30f,0.72f,1.00f,1.00f);
    c[ImGuiCol_Button]               = ImVec4(0.13f,0.18f,0.25f,1.00f);
    c[ImGuiCol_ButtonHovered]        = ImVec4(0.19f,0.31f,0.43f,1.00f);
    c[ImGuiCol_ButtonActive]         = ImVec4(0.12f,0.43f,0.72f,1.00f);
    c[ImGuiCol_Header]               = ImVec4(0.10f,0.28f,0.43f,1.00f);
    c[ImGuiCol_HeaderHovered]        = ImVec4(0.13f,0.38f,0.58f,1.00f);
    c[ImGuiCol_HeaderActive]         = ImVec4(0.16f,0.49f,0.76f,1.00f);
    c[ImGuiCol_Separator]            = ImVec4(0.18f,0.20f,0.23f,1.00f);
    c[ImGuiCol_SeparatorHovered]     = ImVec4(0.18f,0.52f,0.82f,1.00f);
    c[ImGuiCol_SeparatorActive]      = ImVec4(0.22f,0.62f,0.95f,1.00f);
    c[ImGuiCol_ResizeGrip]           = ImVec4(0.16f,0.46f,0.72f,0.35f);
    c[ImGuiCol_ResizeGripHovered]    = ImVec4(0.20f,0.57f,0.88f,0.75f);
    c[ImGuiCol_ResizeGripActive]     = ImVec4(0.28f,0.68f,1.00f,1.00f);
    c[ImGuiCol_Tab]                  = ImVec4(0.10f,0.11f,0.13f,1.00f);
    c[ImGuiCol_TabHovered]           = ImVec4(0.12f,0.39f,0.65f,1.00f);
    c[ImGuiCol_TabSelected]          = ImVec4(0.10f,0.25f,0.40f,1.00f);
    c[ImGuiCol_TabDimmed]            = ImVec4(0.08f,0.09f,0.10f,1.00f);
    c[ImGuiCol_TabDimmedSelected]    = ImVec4(0.10f,0.17f,0.25f,1.00f);
    c[ImGuiCol_DockingPreview]       = ImVec4(0.18f,0.52f,0.84f,0.55f);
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
void DrawMaterialEditor(scene::MeshRendererComponent& mesh,const std::string& projectPath,std::string* status=nullptr){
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
    const auto materialDirectory=std::filesystem::path(projectPath).parent_path()/"Assets"/"Materials";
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
    const auto display=ImGui::GetIO().DisplaySize;
    const AndroidEditorLayout layout(display.x,display.y);
    const float width=display.x;
    ImGui::SetNextWindowPos({0.0f,0.0f},ImGuiCond_Always);
    ImGui::SetNextWindowSize({width,layout.menuHeight},ImGuiCond_Always);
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
            if(ImGui::MenuItem("Add Spot Light",nullptr,false,!state.playing)){auto e=world.CreateEntity("Spot Light");world.Entities().Add<scene::SpotLightComponent>(e);SelectEntity(state,e);state.status="Spot light added. Adjust its position, rotation and beam settings in Details."; }
            if(ImGui::MenuItem("Add Camera",nullptr,false,!state.playing)){for(const auto existing:world.Entities().Entities())if(auto* camera=world.Entities().Get<scene::CameraComponent>(existing))camera->primary=false;auto e=world.CreateEntity("Camera");scene::CameraComponent camera;camera.primary=true;world.Entities().Add<scene::CameraComponent>(e,camera);SelectEntity(state,e);state.status="Primary camera created and assigned as the 3D audio listener.";}
            if(ImGui::MenuItem("Add Audio Source",nullptr,false,!state.playing)){auto e=world.CreateEntity("Audio Source");world.Entities().Add<scene::AudioSourceComponent>(e);SelectEntity(state,e);state.status="Audio Source added. Set a WAV asset path and enable Play On Start in Details.";}
            if(ImGui::MenuItem("Add Physics Body",nullptr,false,!state.playing)){auto e=world.CreateEntity("Physics Body");world.Entities().Add<scene::PhysicsBodyComponent>(e);SelectEntity(state,e);state.status="Rigid body and box collider added. Configure mass and gravity in Details.";}
            if(ImGui::MenuItem("Add Character Blockout",nullptr,false,!state.playing)){auto e=world.CreateEntity("Character Blockout");scene::MeshRendererComponent m;m.color={0.18f,0.48f,0.82f};m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Character());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));scene::PhysicsBodyComponent body;body.mass=75.0f;body.halfExtents={0.4f,0.95f,0.3f};world.Entities().Add<scene::PhysicsBodyComponent>(e,body);SelectEntity(state,e);state.status="Character blockout created. Replace with a rigged GLB/glTF character for realistic visuals and animation.";}
            if(ImGui::MenuItem("Add Vehicle Blockout",nullptr,false,!state.playing)){auto e=world.CreateEntity("Vehicle Blockout");scene::MeshRendererComponent m;m.color={0.16f,0.32f,0.62f};m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Car());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));scene::PhysicsBodyComponent body;body.mass=1200.0f;body.halfExtents={1.1f,0.5f,0.56f};body.friction=0.8f;world.Entities().Add<scene::PhysicsBodyComponent>(e,body);SelectEntity(state,e);state.status="Vehicle blockout created. Add headlights in Details; full vehicle suspension and wheel physics are still pending.";}
            ImGui::EndMenu();
        }
        if(ImGui::BeginMenu("Window")){
            ImGui::MenuItem("Place Actors",nullptr,&state.showPlaceActors);
            ImGui::MenuItem("Details",nullptr,&state.showDetails);
            ImGui::MenuItem("World Outliner",nullptr,&state.showWorldOutliner);
            ImGui::MenuItem("Content Browser",nullptr,&state.showContentBrowser);
            ImGui::MenuItem("Visual Scripting",nullptr,&state.showVisualScripting);
            ImGui::MenuItem("Animation Timeline",nullptr,&state.showAnimationTimeline);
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
    const auto display=ImGui::GetIO().DisplaySize;
    const AndroidEditorLayout layout(display.x,display.y);
    const float width=display.x;
    ImGui::SetNextWindowPos({0,layout.toolbarTop},ImGuiCond_Always);
    ImGui::SetNextWindowSize({width,layout.toolbarHeight},ImGuiCond_Always);
    ImGui::Begin("GMC Toolbar",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar);
    const ImVec2 brandOrigin=ImGui::GetCursorScreenPos();
    ImDrawList* brandDraw=ImGui::GetWindowDrawList();
    const ImU32 logoWhite=IM_COL32(245,246,250,255);
    brandDraw->AddCircle({brandOrigin.x+16.0f,brandOrigin.y+16.0f},14.0f,logoWhite,48,2.4f);
    brandDraw->AddText(ImGui::GetFont(),24.0f,{brandOrigin.x+7.0f,brandOrigin.y+2.0f},logoWhite,"G");
    brandDraw->AddText(ImGui::GetFont(),20.0f,{brandOrigin.x+42.0f,brandOrigin.y+1.0f},logoWhite,"GMC");
    brandDraw->AddText(ImGui::GetFont(),10.0f,{brandOrigin.x+43.0f,brandOrigin.y+23.0f},logoWhite,"GAME ENGINE");
    ImGui::Dummy({170.0f,34.0f});
    ImGui::SameLine();
    const float actionsWidth=std::max(120.0f,width-ImGui::GetCursorPosX()-12.0f);
    ImGui::BeginChild("ToolbarActions",ImVec2(actionsWidth,std::max(38.0f,layout.toolbarHeight-8.0f)),false,ImGuiWindowFlags_HorizontalScrollbar);
    auto toolModeButton=[&](const char* label,GizmoMode mode){
        const bool active=state.gizmoMode==mode;
        if(active)ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0.10f,0.38f,0.62f,1.0f));
        if(ImGui::Button(label,ImVec2(100.0f,std::min(46.0f,layout.toolbarHeight-14.0f))))state.gizmoMode=mode;
        if(active)ImGui::PopStyleColor();
    };
    toolModeButton("SELECT / MOVE",GizmoMode::Move);ImGui::SameLine();
    toolModeButton("ROTATE",GizmoMode::Rotate);ImGui::SameLine();
    toolModeButton("SCALE",GizmoMode::Scale);ImGui::SameLine();
    if(ImGui::Button("IMPORT MODEL",ImVec2(132.0f,42.0f))&&!state.playing)state.requestModelImport=true;
    ImGui::SameLine();
    if(ImGui::Button("+ ACTOR",ImVec2(100.0f,42.0f))&&!state.playing)ImGui::OpenPopup("MobileAddObject");
    if(ImGui::BeginPopup("MobileAddObject")){
        if(ImGui::MenuItem("Cube")){auto e=world.CreateEntity("Cube");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Cube());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Cube created";}
        if(ImGui::MenuItem("Sphere")){auto e=world.CreateEntity("Sphere");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::UvSphere());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Sphere created";}
        if(ImGui::MenuItem("Character Blockout")){auto e=world.CreateEntity("Character Blockout");scene::MeshRendererComponent m;m.color={0.18f,0.48f,0.82f};m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Character());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));scene::PhysicsBodyComponent body;body.mass=75.0f;body.halfExtents={0.4f,0.95f,0.3f};world.Entities().Add<scene::PhysicsBodyComponent>(e,body);SelectEntity(state,e);state.status="Character blockout created; import a rigged GLB/glTF for realistic characters.";}
        if(ImGui::MenuItem("Vehicle Blockout")){auto e=world.CreateEntity("Vehicle Blockout");scene::MeshRendererComponent m;m.color={0.16f,0.32f,0.62f};m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Car());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));scene::PhysicsBodyComponent body;body.mass=1200.0f;body.halfExtents={1.1f,0.5f,0.56f};body.friction=0.8f;world.Entities().Add<scene::PhysicsBodyComponent>(e,body);SelectEntity(state,e);state.status="Vehicle blockout created; full vehicle physics is pending.";}
        if(ImGui::MenuItem("Plane")){auto e=world.CreateEntity("Plane");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Plane(4,4));world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Plane created";}
        if(ImGui::MenuItem("Terrain")){auto e=world.CreateEntity("Terrain");scene::MeshRendererComponent m;m.color={0.24f,0.42f,0.20f};m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Terrain());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Terrain created";}
        if(ImGui::MenuItem("Oak Tree")){auto e=world.CreateEntity("Oak Tree");scene::MeshRendererComponent m;m.color={0.20f,0.42f,0.16f};m.meshData=std::make_shared<graphics::MeshData>(graphics::StarterAssets::Tree());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Oak tree added";}
        if(ImGui::MenuItem("Pine Tree")){auto e=world.CreateEntity("Pine Tree");scene::MeshRendererComponent m;m.color={0.12f,0.34f,0.20f};m.meshData=std::make_shared<graphics::MeshData>(graphics::StarterAssets::Pine());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Pine tree added";}
        if(ImGui::MenuItem("Small House")){auto e=world.CreateEntity("Small House");scene::MeshRendererComponent m;m.color={0.72f,0.57f,0.39f};m.meshData=std::make_shared<graphics::MeshData>(graphics::StarterAssets::House());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="House added";}
        if(ImGui::MenuItem("Rock")){auto e=world.CreateEntity("Rock");scene::MeshRendererComponent m;m.color={0.38f,0.39f,0.37f};m.meshData=std::make_shared<graphics::MeshData>(graphics::StarterAssets::Rock());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Rock added";}
        if(ImGui::MenuItem("Street Lamp")){auto e=world.CreateEntity("Street Lamp");scene::MeshRendererComponent m;m.color={0.20f,0.22f,0.25f};m.meshData=std::make_shared<graphics::MeshData>(graphics::StarterAssets::StreetLamp());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Street lamp added";}
        if(ImGui::MenuItem("Wooden Bench")){auto e=world.CreateEntity("Wooden Bench");scene::MeshRendererComponent m;m.color={0.42f,0.23f,0.10f};m.meshData=std::make_shared<graphics::MeshData>(graphics::StarterAssets::Bench());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Bench added";}
        if(ImGui::MenuItem("Character (Blockout)")){auto e=world.CreateEntity("Character");scene::MeshRendererComponent m;m.color={0.18f,0.48f,0.82f};m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Character());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Stylized character blockout created";}
        if(ImGui::MenuItem("Car (Blockout)")){auto e=world.CreateEntity("Car");scene::MeshRendererComponent m;m.color={0.82f,0.16f,0.10f};m.metallic=0.55f;m.roughness=0.28f;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Car());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);state.status="Stylized car blockout created";}
        if(ImGui::MenuItem("Empty Object")){SelectEntity(state,world.CreateEntity("Empty Object"));state.status="Empty object created";}
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if(ImGui::Button("TEXTURE",ImVec2(112.0f,38.0f))&&!state.playing)state.requestTextureImport=true;
    ImGui::SameLine();
    if(!state.playing){
        if(ImGui::Button("PLAY",ImVec2(86.0f,42.0f))){
            state.snapshotSaved=scene::SceneSerializer::Save(world,scenePath+".play_snapshot");
            if(state.snapshotSaved){state.playing=true;state.paused=false;state.status="Play mode started";}
            else state.status="Could not create play snapshot";
        }
    }else{
        if(ImGui::Button(state.paused?"RESUME":"PAUSE",ImVec2(96.0f,42.0f))){
            state.paused=!state.paused;
            state.status=state.paused?"Play mode paused":"Play mode resumed";
        }
        ImGui::SameLine();
        if(ImGui::Button("STOP",ImVec2(82.0f,42.0f))){
            bool restored=!state.snapshotSaved;
            if(state.snapshotSaved){
                restored=scene::SceneSerializer::Load(world,scenePath+".play_snapshot");
                if(restored){
                    const auto entities=world.Entities().Entities();
                    state.selected=entities.empty()?ecs::Entity{}:entities.front();
                    state.selection.clear();
                    state.resetRenderResources=true;
                }
            }
            std::remove((scenePath+".play_snapshot").c_str());
            state.snapshotSaved=false;state.playing=false;state.paused=false;
            state.status=restored?"Edit mode - runtime changes reverted":"Snapshot restore failed";
        }
    }
    ImGui::SameLine();
    if(ImGui::Button("SAVE",ImVec2(86.0f,42.0f))){
        const bool sceneSaved=scene::SceneSerializer::Save(world,scenePath);
        const bool projectSaved=sceneSaved&&scene::ProjectSerializer::Save({world.GetName(),scenePath},projectPath);
        state.status=projectSaved?"Project saved":"Project save failed";
    }
    ImGui::SameLine();
    if(ImGui::Button("RELOAD",ImVec2(92.0f,42.0f))&&!state.playing){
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
    DrawSkeletalAnimationInspector(state,mesh);
    DrawCameraInspector(world.Entities().Get<scene::CameraComponent>(state.selected));
    DrawAudioSourceInspector(state,world.Entities().Get<scene::AudioSourceComponent>(state.selected));
            DrawPhysicsBodyInspector(world.Entities().Get<scene::PhysicsBodyComponent>(state.selected));
    auto* sprite=world.Entities().Get<scene::SpriteRendererComponent>(state.selected);
    if(sprite){
        ImGui::Spacing();ImGui::Separator();ImGui::Text("Sprite Renderer");
        ImGui::BeginDisabled(state.playing);
        ImGui::Checkbox("Sprite Visible",&sprite->sprite.visible);
        ImGui::DragFloat2("Sprite Size",&sprite->sprite.size.x,1.0f,0.01f,8192.0f);
        float rotationDegrees=math::degrees(sprite->sprite.rotationRadians);
        if(ImGui::DragFloat("Sprite Rotation",&rotationDegrees,0.5f))
            sprite->sprite.rotationRadians=math::radians(rotationDegrees);
        ImGui::DragFloat2("Sprite Origin",&sprite->sprite.origin.x,0.01f,0.0f,1.0f);
        ImGui::DragFloat("Sprite Depth",&sprite->sprite.depth,0.01f,-1000.0f,1000.0f);
        ImGui::DragInt("Sorting Layer",&sprite->sprite.sortingLayer);
        ImGui::EndDisabled();
        if(!sprite->texturePath.empty())ImGui::TextWrapped("Sprite Texture: %s",sprite->texturePath.c_str());
    }else{
        ImGui::BeginDisabled(state.playing);
        if(ImGui::Button("Add Sprite Renderer",{-1,36})){
            scene::SpriteRendererComponent component;
            component.sprite.size={128.0f,128.0f};
            world.Entities().Add<scene::SpriteRendererComponent>(state.selected,std::move(component));
            state.status="Sprite Renderer component added";
        }
        ImGui::EndDisabled();
    }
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
        if(const auto* sourceSprite=world.Entities().Get<scene::SpriteRendererComponent>(source))world.Entities().Add<scene::SpriteRendererComponent>(copy,*sourceSprite);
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

    const AndroidEditorLayout layout(w,h,state.hierarchyWidthRatio,state.inspectorWidthRatio,state.bottomPanelHeightRatio);
    const float viewLeft=layout.viewportLeft;
    const float viewRight=layout.viewportRight;
    const float viewTop=layout.viewportTop;
    const float viewBottom=layout.viewportBottom;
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
    // Match the exact scene viewport used by the renderer, grid and touch picking.
    // Using the full device surface here offsets the gizmo whenever editor panels
    // reserve space around the viewport.
    const float viewWidth=viewRight-viewLeft;
    const float viewHeight=viewBottom-viewTop;
    if(viewWidth<80.0f||viewHeight<80.0f)return;
    const float aspect=std::max(0.1f,viewWidth/viewHeight);
    const auto vp=math::Mat4::perspective(math::radians(55.0f),aspect,0.1f,100.0f)*
                  math::Mat4::lookAt(camera,state.cameraTarget,{0,1,0});
    const auto worldPos=world.WorldMatrix(state.selected).transformPoint({0,0,0});
    const auto ndc=vp.transformPoint(worldPos);
    if(ndc.z>1.0f||ndc.z< -1.0f||ndc.x< -1.0f||ndc.x>1.0f||ndc.y< -1.0f||ndc.y>1.0f)return;
    const ImVec2 center{viewLeft+(ndc.x*0.5f+0.5f)*viewWidth,
                        viewTop+(1.0f-(ndc.y*0.5f+0.5f))*viewHeight};
    const math::Vec3 axes[3]={{1,0,0},{0,1,0},{0,0,1}};
    const ImU32 colors[3]={IM_COL32(245,75,75,255),IM_COL32(90,225,120,255),IM_COL32(80,155,255,255)};
    ImVec2 directions[3]{};
    for(int i=0;i<3;++i){
        const auto projected=vp.transformPoint(worldPos+axes[i]);
        ImVec2 delta{(projected.x-ndc.x)*viewWidth*0.5f,
                     -(projected.y-ndc.y)*viewHeight*0.5f};
        const float len=std::sqrt(delta.x*delta.x+delta.y*delta.y);
        if(len<0.001f)delta=ImVec2(i==0?1.0f:(i==1?0.0f:-0.7f),i==1?-1.0f:(i==2?-0.7f:0.0f));
        else delta=ImVec2(delta.x/len,delta.y/len);
        directions[i]=delta;
    }

    const float gizmoSize=std::min(280.0f,std::min(viewWidth,viewHeight));
    const float halfGizmo=gizmoSize*0.5f;
    const ImVec2 windowPos{
        std::clamp(center.x-halfGizmo,viewLeft,std::max(viewLeft,viewRight-gizmoSize)),
        std::clamp(center.y-halfGizmo,viewTop,std::max(viewTop,viewBottom-gizmoSize))};
    ImGui::SetNextWindowPos(windowPos,ImGuiCond_Always);
    ImGui::SetNextWindowSize({gizmoSize,gizmoSize},ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0.0f,0.0f});
    ImGui::Begin("Viewport Transform Gizmo",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse|ImGuiWindowFlags_NoFocusOnAppearing);
    const ImVec2 localCenter{halfGizmo,halfGizmo};
    auto* draw=ImGui::GetWindowDrawList();
    for(int i=0;i<3;++i){
        const float axisLength=std::max(24.0f,halfGizmo-38.0f);
        const ImVec2 end{localCenter.x+directions[i].x*axisLength,localCenter.y+directions[i].y*axisLength};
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
    const AndroidEditorLayout layout(w,h,state.hierarchyWidthRatio,state.inspectorWidthRatio,state.bottomPanelHeightRatio);
    const float left=layout.viewportLeft;
    const float top=layout.viewportTop;
    const float vw=layout.ViewportWidth(),vh=layout.ViewportHeight();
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
    const AndroidEditorLayout layout(w,h,state.hierarchyWidthRatio,state.inspectorWidthRatio,state.bottomPanelHeightRatio);
    const float left=layout.viewportLeft+12.0f;
    ImGui::SetNextWindowPos({left,layout.viewportTop+12.0f},ImGuiCond_Once);
    ImGui::SetNextWindowSize({std::max(260.0f,std::min(340.0f,layout.ViewportWidth()-24.0f)),420.0f},ImGuiCond_Once);
    ImGui::SetNextWindowCollapsed(false,ImGuiCond_Once);
    ImGui::SetNextWindowBgAlpha(0.88f);
    // Show lighting controls on first launch so sunlight and environment settings are discoverable.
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
    ImGui::SameLine();if(ImGui::Button("Studio Light")){state.ambientLight=0.58f;state.directionalLight=1.85f;state.lightDirection={-0.45f,-1.0f,-0.35f};state.environmentColor={0.68f,0.78f,0.95f};state.environmentGroundColor={0.32f,0.30f,0.27f};state.environmentIntensity=1.15f;}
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
    ImGui::TextDisabled("CONTENT BROWSER  |  OBJ / STL / PLY / GLTF / GLB  |  TEXTURES");ImGui::Separator();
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
    if(!found)ImGui::TextDisabled("No imported 3D assets yet. Use IMPORT 3D MODEL to add OBJ, STL or PLY files.");
    ImGui::End();
}
}
void DrawWorkspaceDockspace(const ImVec2& display) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImGuiID dockspaceId = ImGui::GetID("GMC_Editor_Dockspace_2026");
    const AndroidEditorLayout layout(display.x,display.y);
    ImGui::SetNextWindowPos(ImVec2(0.0f, layout.workspaceTop), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(display.x, std::max(1.0f, display.y - layout.workspaceTop)), ImGuiCond_Always);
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
void DrawHierarchyTreeNode(::gmc::scene::World& world,EditorState& state,ecs::Entity entity,
                             std::vector<ecs::Entity>& visited){
    if(std::find(visited.begin(),visited.end(),entity)!=visited.end())return;
    visited.push_back(entity);
    const auto* name=world.Entities().Get<scene::Name>(entity);
    if(!name)return;
    bool hasChildren=false;
    for(const auto child:world.Entities().Entities()){
        const auto* parent=world.Entities().Get<scene::Parent>(child);
        if(parent&&parent->entity==entity){hasChildren=true;break;}
    }
    ImGui::PushID(static_cast<int>(entity.index));
    ImGui::PushID(static_cast<int>(entity.generation));
    ImGuiTreeNodeFlags flags=ImGuiTreeNodeFlags_SpanAvailWidth|
        ImGuiTreeNodeFlags_OpenOnArrow|ImGuiTreeNodeFlags_OpenOnDoubleClick;
    if(!hasChildren)flags|=ImGuiTreeNodeFlags_Leaf|ImGuiTreeNodeFlags_NoTreePushOnOpen;
    const bool opened=ImGui::TreeNodeEx("##actor",flags,"%s %s",
        world.Entities().Get<scene::MeshRendererComponent>(entity)?"[M]":"[ ]",
        name->value.c_str());
    if(ImGui::IsItemClicked())SelectEntity(state,entity);
    if(opened&&hasChildren){
        for(const auto child:world.Entities().Entities()){
            const auto* parent=world.Entities().Get<scene::Parent>(child);
            if(parent&&parent->entity==entity)DrawHierarchyTreeNode(world,state,child,visited);
        }
        ImGui::TreePop();
    }
    ImGui::PopID();
    ImGui::PopID();
}
void DrawWorkspaceSplitters(EditorState& state,const AndroidEditorLayout& layout){
    const float w=layout.displayWidth,h=layout.displayHeight;
    auto handle=[&](const char* id,ImVec2 pos,ImVec2 size,bool horizontal,float& ratio,float sensitivity,float minRatio,float maxRatio){
        ImGui::SetNextWindowPos(pos,ImGuiCond_Always);
        ImGui::SetNextWindowSize(size,ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0.0f,0.0f));
        ImGui::Begin(id,nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
            ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings|
            ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse|
            ImGuiWindowFlags_NoFocusOnAppearing);
        ImGui::InvisibleButton("##dock_splitter",size);
        const bool active=ImGui::IsItemActive();
        const bool hovered=ImGui::IsItemHovered();
        if(active){
            const ImVec2 delta=ImGui::GetIO().MouseDelta;
            ratio=std::clamp(ratio+(horizontal?-delta.y:delta.x)/sensitivity,minRatio,maxRatio);
        }
        const ImU32 color=active?IM_COL32(75,175,245,245):(hovered?IM_COL32(70,145,205,210):IM_COL32(65,90,120,115));
        ImGui::GetWindowDrawList()->AddRectFilled({pos.x+size.x*0.5f-2.0f,pos.y+size.y*0.5f-2.0f},
            {pos.x+size.x*0.5f+2.0f,pos.y+size.y*0.5f+2.0f},color,2.0f);
        ImGui::End();
        ImGui::PopStyleVar();
    };
    if(layout.landscape){
        handle("Hierarchy Dock Splitter",{layout.leftWidth-9.0f,layout.workspaceTop},
            {18.0f,layout.viewportBottom-layout.workspaceTop},false,state.hierarchyWidthRatio,w,0.12f,0.29f);
        handle("Inspector Dock Splitter",{layout.viewportRight-9.0f,layout.workspaceTop},
            {18.0f,layout.viewportBottom-layout.workspaceTop},false,state.inspectorWidthRatio,-w,0.14f,0.32f);
    }
    handle("Bottom Dock Splitter",{0.0f,layout.viewportBottom-9.0f},
        {w,18.0f},true,state.bottomPanelHeightRatio,h,0.20f,0.48f);
}
void DrawEditor(::gmc::scene::World& world,EditorState& state,const std::string& scenePath,const std::string& projectPath){
    if(ImGui::GetFrameCount()==1){ImGui::StyleColorsDark();SetEditorStyle();}
    const auto d=ImGui::GetIO().DisplaySize;
    const AndroidEditorLayout layout(d.x,d.y,state.hierarchyWidthRatio,state.inspectorWidthRatio,state.bottomPanelHeightRatio);
    DrawMainMenu(world,state,scenePath,projectPath);
    DrawToolbar(world,state,scenePath,projectPath);
    DrawViewportGrid(state,d);

    // Dedicated scene-viewport tab strip, like the Unreal editor viewport header.
    if(layout.landscape&&!state.touchWorkspace){
        const float x=layout.viewportLeft;
        const float y=layout.workspaceTop;
        const float right=layout.viewportRight;
        ImDrawList* draw=ImGui::GetForegroundDrawList();
        draw->AddRectFilled({x,y},{right,y+30.0f},IM_COL32(24,30,39,250));
        draw->AddLine({x,y+29.0f},{right,y+29.0f},IM_COL32(67,81,99,255),1.0f);
        draw->AddText(ImGui::GetFont(),20.0f,{x+14.0f,y+5.0f},IM_COL32(239,243,249,255),"SCENE VIEWPORT");
        draw->AddText(ImGui::GetFont(),17.0f,{x+210.0f,y+7.0f},IM_COL32(151,166,184,255),"PERSPECTIVE");
        draw->AddText(ImGui::GetFont(),17.0f,{x+370.0f,y+7.0f},IM_COL32(151,166,184,255),"LIT");
        draw->AddText(ImGui::GetFont(),17.0f,{std::max(x+470.0f,right-170.0f),y+7.0f},IM_COL32(151,166,184,255),"GMC  |  3D");
    }

    // Unreal-style Android workspace: World Outliner | Scene | Details,
    // with Content Browser and Output Log sharing the bottom dock.
    if(layout.landscape && !state.touchWorkspace){
        const float top=layout.workspaceTop;
        const float leftWidth=layout.leftWidth;
        const float rightWidth=layout.detailsWidth;
        const float bottomHeight=layout.bottomHeight;
        const float bottomY=d.y-bottomHeight;
        const float centreX=leftWidth;
        const float centreWidth=std::max(120.0f,d.x-leftWidth-rightWidth);
        const float contentWidth=std::max(160.0f,centreWidth*0.62f);
        const float consoleWidth=std::max(130.0f,centreWidth-contentWidth);

        // Hierarchy: expandable-style scene list, actor creation and search.
        ImGui::SetNextWindowPos({0.0f,top},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize({leftWidth,bottomY-top},ImGuiCond_FirstUseEver);
        ImGui::Begin("World Outliner",nullptr,ImGuiWindowFlags_NoCollapse);
        ImGui::TextDisabled("SCENE HIERARCHY");
        if(ImGui::Button("+",{42.0f,38.0f})&&!state.playing)ImGui::OpenPopup("HierarchyCreateActor");
        ImGui::SameLine();
        ImGui::TextDisabled("%zu ACTORS",world.Entities().Entities().size());
        if(ImGui::BeginPopup("HierarchyCreateActor")){
            if(ImGui::MenuItem("Cube")){auto e=world.CreateEntity("Cube");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Cube());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);}
            if(ImGui::MenuItem("Sphere")){auto e=world.CreateEntity("Sphere");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::UvSphere());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);}
            if(ImGui::MenuItem("Plane")){auto e=world.CreateEntity("Plane");scene::MeshRendererComponent m;m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Plane(4,4));world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);}
            if(ImGui::MenuItem("Terrain")){auto e=world.CreateEntity("Terrain");scene::MeshRendererComponent m;m.color={0.24f,0.42f,0.20f};m.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Terrain());world.Entities().Add<scene::MeshRendererComponent>(e,std::move(m));SelectEntity(state,e);}
            if(ImGui::MenuItem("Empty Actor"))SelectEntity(state,world.CreateEntity("Empty Actor"));
            ImGui::EndPopup();
        }
        ImGui::SameLine();ImGui::Checkbox("Multi",&state.multiSelect);
        static char hierarchySearch[96]{};
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##unity_hierarchy_search","Search hierarchy...",hierarchySearch,sizeof(hierarchySearch));
        ImGui::Separator();
        ImGui::BeginChild("UnityHierarchyTree",ImVec2(0,0),false);
        std::vector<ecs::Entity> visitedHierarchy;
        if(hierarchySearch[0]){
            for(const auto entity:world.Entities().Entities()){
                const auto* nm=world.Entities().Get<scene::Name>(entity);if(!nm)continue;
                if(nm->value.find(hierarchySearch)==std::string::npos)continue;
                const std::string label=std::string(world.Entities().Get<scene::MeshRendererComponent>(entity)?"[M] ":"[ ] ")+
                    nm->value+"##filtered_"+std::to_string(entity.index);
                if(ImGui::Selectable(label.c_str(),IsSelected(state,entity)||state.selected==entity,0,ImVec2(0,38)))SelectEntity(state,entity);
            }
        }else{
            for(const auto entity:world.Entities().Entities()){
                const auto* parent=world.Entities().Get<scene::Parent>(entity);
                if(!parent||!world.Entities().Valid(parent->entity))
                    DrawHierarchyTreeNode(world,state,entity,visitedHierarchy);
            }
            // Keep orphaned/cyclic data visible rather than silently hiding actors.
            for(const auto entity:world.Entities().Entities())
                if(std::find(visitedHierarchy.begin(),visitedHierarchy.end(),entity)==visitedHierarchy.end())
                    DrawHierarchyTreeNode(world,state,entity,visitedHierarchy);
        }
        ImGui::EndChild();
        ImGui::End();

        // Inspector on the right.
        ImGui::SetNextWindowPos({d.x-rightWidth,top},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize({rightWidth,bottomY-top},ImGuiCond_FirstUseEver);
        ImGui::Begin("Details",nullptr,ImGuiWindowFlags_NoCollapse);
        ImGui::TextDisabled("OBJECT PROPERTIES");
        ImGui::Separator();
        if(!world.Entities().Valid(state.selected))ImGui::TextDisabled("Select an object in the Hierarchy.");
        else{
            auto* nm=world.Entities().Get<scene::Name>(state.selected);
            auto* tr=world.Entities().Get<scene::TransformComponent>(state.selected);
            auto* mesh=world.Entities().Get<scene::MeshRendererComponent>(state.selected);
            ImGui::BeginChild("UnityInspectorProperties",ImVec2(0,0),false);
            ImGui::BeginDisabled(state.playing);
            if(nm){char nameBuffer[128]{};std::snprintf(nameBuffer,sizeof(nameBuffer),"%s",nm->value.c_str());if(ImGui::InputText("Name",nameBuffer,sizeof(nameBuffer)))nm->value=nameBuffer;}
            if(tr){
                ImGui::Separator();ImGui::Text("Transform");
                ImGui::DragFloat3("Position",&tr->value.position.x,0.04f);
                math::Quaternion q=tr->value.rotation.normalized();
                const float sr=2.0f*(q.w*q.x+q.y*q.z),cr=1.0f-2.0f*(q.x*q.x+q.y*q.y);
                const float sp=2.0f*(q.w*q.y-q.z*q.x);
                const float pitch=std::abs(sp)>=1.0f?std::copysign(math::pi/2.0f,sp):std::asin(sp);
                const float sy=2.0f*(q.w*q.z+q.x*q.y),cy=1.0f-2.0f*(q.y*q.y+q.z*q.z);
                float e[3]={math::degrees(std::atan2(sr,cr)),math::degrees(pitch),math::degrees(std::atan2(sy,cy))};
                if(ImGui::DragFloat3("Rotation",e,0.7f)){
                    const auto x=math::Quaternion::axisAngle({1,0,0},math::radians(e[0]));
                    const auto y=math::Quaternion::axisAngle({0,1,0},math::radians(e[1]));
                    const auto z=math::Quaternion::axisAngle({0,0,1},math::radians(e[2]));
                    tr->value.rotation=(z*y*x).normalized();
                }
                ImGui::DragFloat3("Scale",&tr->value.scale.x,0.04f,0.01f,100.0f);
            }
            if(mesh){
                ImGui::Separator();ImGui::Text("Mesh Renderer");
                ImGui::Checkbox("Enabled",&mesh->visible);
                DrawMaterialEditor(*mesh,projectPath,&state.status);
                DrawTerrainBrush(state,mesh);
                DrawSkeletalAnimationInspector(state,mesh);
            }
            DrawCameraInspector(world.Entities().Get<scene::CameraComponent>(state.selected));
            DrawCameraInspector(world.Entities().Get<scene::CameraComponent>(state.selected));
            DrawAudioSourceInspector(state,world.Entities().Get<scene::AudioSourceComponent>(state.selected));
            DrawPhysicsBodyInspector(world.Entities().Get<scene::PhysicsBodyComponent>(state.selected));
            if(mesh&&ImGui::Button("ADD VEHICLE HEADLIGHT PAIR",ImVec2(-1.0f,42.0f))){
                auto addHeadlight=[&](const char* name,float x){
                    const auto lamp=world.CreateEntity(name);
                    auto* lampTransform=world.Entities().Get<scene::TransformComponent>(lamp);
                    if(lampTransform)lampTransform->value.position={x,0.48f,-2.15f};
                    scene::SpotLightComponent light;
                    light.color={1.0f,0.94f,0.78f};light.intensity=24.0f;light.range=28.0f;
                    light.innerAngleDegrees=16.0f;light.outerAngleDegrees=27.0f;
                    world.Entities().Add<scene::SpotLightComponent>(lamp,light);
                    world.SetParent(lamp,state.selected);
                    const auto lens=world.CreateEntity(std::string(name)+" Lens");
                    auto* lensTransform=world.Entities().Get<scene::TransformComponent>(lens);
                    if(lensTransform){lensTransform->value.position={x,0.48f,-2.15f};lensTransform->value.scale={0.16f,0.12f,0.06f};}
                    scene::MeshRendererComponent lensMesh;
                    lensMesh.color={1.0f,0.94f,0.72f};lensMesh.roughness=0.12f;lensMesh.metallic=0.0f;
                    lensMesh.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::UvSphere());
                    world.Entities().Add<scene::MeshRendererComponent>(lens,std::move(lensMesh));
                    world.SetParent(lens,state.selected);
                };
                addHeadlight("Left Vehicle Headlight",-0.72f);
                addHeadlight("Right Vehicle Headlight",0.72f);
                state.status="Two adjustable spotlights added as children of the selected vehicle. Check their direction and placement in the viewport.";
            }
            DrawAudioSourceInspector(state,world.Entities().Get<scene::AudioSourceComponent>(state.selected));
            DrawPhysicsBodyInspector(world.Entities().Get<scene::PhysicsBodyComponent>(state.selected));
            if(auto* light=world.Entities().Get<scene::SpotLightComponent>(state.selected)){
                ImGui::Separator();ImGui::Text("Spot Light");
                ImGui::Checkbox("Light Enabled",&light->enabled);
                ImGui::ColorEdit3("Light Colour",&light->color.x);
                ImGui::DragFloat("Intensity",&light->intensity,0.5f,0.0f,100.0f);
                ImGui::DragFloat("Range",&light->range,0.25f,0.1f,150.0f);
                ImGui::SliderFloat("Inner Cone",&light->innerAngleDegrees,1.0f,85.0f);
                ImGui::SliderFloat("Outer Cone",&light->outerAngleDegrees,light->innerAngleDegrees,89.0f);
                ImGui::TextDisabled("Aim the light with the object's Rotation controls above.");
            }
            ImGui::EndDisabled();
            DrawHistoryControls(world,state);
            ImGui::EndChild();
        }
        ImGui::End();

        // Bottom dock split between Content Browser and Console.
        ImGui::SetNextWindowPos({0.0f,bottomY},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize({leftWidth+contentWidth,bottomHeight},ImGuiCond_FirstUseEver);
        ImGui::Begin("Content Browser",nullptr,ImGuiWindowFlags_NoCollapse);
        ImGui::TextDisabled("PROJECT / ASSETS  ·  MODELS: OBJ / STL / PLY / GLTF / GLB");
        ImGui::SameLine();
        if(ImGui::SmallButton("+ Import 3D Model"))state.requestModelImport=true;
        ImGui::SameLine();
        if(ImGui::SmallButton("+ Import Texture"))state.requestTextureImport=true;
        ImGui::Separator();
        if(ImGui::CollapsingHeader("STARTER CONTENT  |  READY-TO-PLACE ASSETS",ImGuiTreeNodeFlags_DefaultOpen)){
            auto placeStarter=[&](const char* name,math::Vec3 tint,graphics::MeshData mesh){
                if(state.playing)return;
                auto entity=world.CreateEntity(name);
                scene::MeshRendererComponent component;
                component.color=tint;
                component.meshData=std::make_shared<graphics::MeshData>(std::move(mesh));
                world.Entities().Add<scene::MeshRendererComponent>(entity,std::move(component));
                SelectEntity(state,entity);
                state.status=std::string(name)+" added to scene";
            };
            const float cardWidth=std::max(118.0f,(ImGui::GetContentRegionAvail().x-18.0f)/3.0f);
            if(ImGui::Button("OAK TREE",ImVec2(cardWidth,42)))placeStarter("Oak Tree",{0.20f,0.42f,0.16f},graphics::StarterAssets::Tree());
            ImGui::SameLine();
            if(ImGui::Button("PINE TREE",ImVec2(cardWidth,42)))placeStarter("Pine Tree",{0.12f,0.34f,0.20f},graphics::StarterAssets::Pine());
            ImGui::SameLine();
            if(ImGui::Button("SMALL HOUSE",ImVec2(cardWidth,42)))placeStarter("Small House",{0.72f,0.57f,0.39f},graphics::StarterAssets::House());
            if(ImGui::Button("ROCK",ImVec2(cardWidth,42)))placeStarter("Rock",{0.38f,0.39f,0.37f},graphics::StarterAssets::Rock());
            ImGui::SameLine();
            if(ImGui::Button("STREET LAMP",ImVec2(cardWidth,42)))placeStarter("Street Lamp",{0.20f,0.22f,0.25f},graphics::StarterAssets::StreetLamp());
            ImGui::SameLine();
            if(ImGui::Button("WOODEN BENCH",ImVec2(cardWidth,42)))placeStarter("Wooden Bench",{0.42f,0.23f,0.10f},graphics::StarterAssets::Bench());
            if(ImGui::Button("CHARACTER",ImVec2(cardWidth,42)))placeStarter("Character",{0.18f,0.48f,0.82f},graphics::MeshFactory::Character());
            ImGui::SameLine();
            if(ImGui::Button("CORVETTE STINGRAY",ImVec2(cardWidth,42))){
                if(state.playing){state.status="Stop Play mode before adding a vehicle";}
                else {
                    const auto vehiclePath=(std::filesystem::path(projectPath).parent_path()/
                        "Assets"/"Models"/"Vehicles"/"corvette_stingray.glb").string();
                    auto vehicleMesh=std::make_shared<graphics::MeshData>();
                    const auto imported=assets::GltfImporter::Load(vehiclePath,*vehicleMesh);
                    if(imported.success){
                        auto entity=world.CreateEntity("Chevrolet Corvette Stingray");
                        scene::MeshRendererComponent component;
                        component.assetPath=vehiclePath;
                        component.meshData=std::move(vehicleMesh);
                        if(imported.hasMaterial){
                            component.color=imported.baseColor;
                            component.roughness=imported.roughness;
                            component.metallic=imported.metallic;
                            component.albedoTexture=imported.albedoTexture;
                            component.texturePath=imported.albedoTexturePath;
                        }
                        world.Entities().Add<scene::MeshRendererComponent>(entity,std::move(component));
                        SelectEntity(state,entity);
                        state.status="Corvette Stingray added from bundled GLB";
                    }else{
                        state.status="Corvette asset is not packaged. Rebuild with the starter-vehicle asset step enabled.";
                    }
                }
            }
            ImGui::Separator();
            ImGui::Text("PRIMITIVES");
            if(ImGui::Button("CUBE",ImVec2(cardWidth,42)))placeStarter("Cube",{0.55f,0.62f,0.72f},graphics::MeshFactory::Cube());
            ImGui::SameLine();
            if(ImGui::Button("SPHERE",ImVec2(cardWidth,42)))placeStarter("Sphere",{0.55f,0.62f,0.72f},graphics::MeshFactory::UvSphere());
            ImGui::SameLine();
            if(ImGui::Button("PLANE",ImVec2(cardWidth,42)))placeStarter("Plane",{0.42f,0.48f,0.55f},graphics::MeshFactory::Plane(4,4));
            if(ImGui::Button("CYLINDER",ImVec2(cardWidth,42)))placeStarter("Cylinder",{0.55f,0.62f,0.72f},graphics::MeshFactory::Cylinder());
            ImGui::SameLine();
            if(ImGui::Button("CONE",ImVec2(cardWidth,42)))placeStarter("Cone",{0.55f,0.62f,0.72f},graphics::MeshFactory::Cone());
            ImGui::SameLine();
            if(ImGui::Button("CAPSULE",ImVec2(cardWidth,42)))placeStarter("Capsule",{0.55f,0.62f,0.72f},graphics::MeshFactory::Capsule());
            if(ImGui::Button("TORUS",ImVec2(cardWidth,42)))placeStarter("Torus",{0.55f,0.62f,0.72f},graphics::MeshFactory::Torus());
            ImGui::SameLine();
            if(ImGui::Button("PYRAMID",ImVec2(cardWidth,42)))placeStarter("Pyramid",{0.55f,0.62f,0.72f},graphics::MeshFactory::Pyramid());
            ImGui::TextDisabled("Procedural meshes • tap to place in the active scene");
        }
        ImGui::Separator();
        namespace fs = std::filesystem;
        const fs::path assetsRoot=fs::path(projectPath).parent_path()/"Assets";
        static fs::path currentAssetDirectory;
        static std::string selectedAssetPath;
        static char assetSearch[96]{};
        std::error_code assetError;
        fs::create_directories(assetsRoot,assetError);
        if(!assetError){
            if(currentAssetDirectory.empty())currentAssetDirectory=assetsRoot;
            currentAssetDirectory=currentAssetDirectory.lexically_normal();
            const auto relative=currentAssetDirectory.lexically_relative(assetsRoot);
            if(relative.empty()&&currentAssetDirectory!=assetsRoot)currentAssetDirectory=assetsRoot;
            if(relative.is_absolute()||(!relative.empty()&&*relative.begin()==".."))currentAssetDirectory=assetsRoot;
            ImGui::BeginChild("UnityProjectAssets",ImVec2(0,0),false);
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputTextWithHint("##asset_search","Search assets in this folder...",assetSearch,sizeof(assetSearch));
            if(currentAssetDirectory!=assetsRoot){
                if(ImGui::SmallButton("< Parent Folder"))currentAssetDirectory=currentAssetDirectory.parent_path();
                ImGui::SameLine();
            }
            ImGui::TextDisabled("%s",currentAssetDirectory.lexically_relative(assetsRoot).empty()?
                "Assets/":("Assets/"+currentAssetDirectory.lexically_relative(assetsRoot).generic_string()+"/").c_str());
            ImGui::Separator();
            std::vector<fs::directory_entry> folders,files;
            for(fs::directory_iterator it(currentAssetDirectory,fs::directory_options::skip_permission_denied,assetError),last;
                !assetError&&it!=last;it.increment(assetError)){
                std::error_code entryError;
                if(it->is_symlink(entryError)||entryError)continue;
                if(it->is_directory(entryError)&&!entryError)folders.push_back(*it);
                else if(it->is_regular_file(entryError)&&!entryError)files.push_back(*it);
            }
            auto byName=[](const fs::directory_entry& a,const fs::directory_entry& b){
                return a.path().filename().generic_string()<b.path().filename().generic_string();
            };
            std::sort(folders.begin(),folders.end(),byName);
            std::sort(files.begin(),files.end(),byName);
            ImGui::TextDisabled("FOLDERS  (%zu)",folders.size());
            for(const auto& folder:folders){
                const std::string name=folder.path().filename().string();
                if(assetSearch[0]&&name.find(assetSearch)==std::string::npos)continue;
                const std::string label="[DIR]  "+name+"##dir_"+folder.path().generic_string();
                if(ImGui::Selectable(label.c_str(),false,0,ImVec2(0,34)))currentAssetDirectory=folder.path();
            }
            ImGui::Separator();
            ImGui::TextDisabled("FILES  (%zu)",files.size());
            for(const auto& file:files){
                const fs::path path=file.path();
                const std::string name=path.filename().string();
                if(assetSearch[0]&&name.find(assetSearch)==std::string::npos)continue;
                std::string ext=path.extension().string();
                std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
                const bool isModel=(ext==".obj"||ext==".stl"||ext==".ply"||ext==".gltf"||ext==".glb");
                const char* kind=isModel?"3D MODEL":
                    (ext==".png"||ext==".jpg"||ext==".jpeg"||ext==".tga"||ext==".bmp"||ext==".rgba")?"TEXTURE":
                    (ext==".gmcmtl"||ext==".mat")?"MATERIAL":
                    (ext==".wav"||ext==".ogg"||ext==".mp3")?"AUDIO":"FILE";
                const std::string fullPath=path.string();
                const bool selected=selectedAssetPath==fullPath;
                if(ImGui::Selectable((std::string("[")+kind+"]  "+name+"##file_"+fullPath).c_str(),selected,0,ImVec2(0,34)))
                    selectedAssetPath=fullPath;
                if(selected){
                    ImGui::SameLine();
                    if(isModel&&ImGui::SmallButton(("Apply Model##"+fullPath).c_str())&&!state.playing){
                        auto meshData=std::make_shared<graphics::MeshData>();
                        bool imported=false;std::string importError;
                        if(ext==".obj"){
                            const auto result=assets::ObjImporter::Load(fullPath,*meshData);
                            imported=result.success;importError=result.error;
                        }else if(ext==".stl"){
                            const auto result=assets::StlImporter::Load(fullPath,*meshData);
                            imported=result.success;importError=result.error;
                        }else if(ext==".ply"){
                            const auto result=assets::PlyImporter::Load(fullPath,*meshData);
                            imported=result.success;importError=result.error;
                        }else{
                            const auto result=assets::GltfImporter::Load(fullPath,*meshData);
                            imported=result.success;importError=result.error;
                            if(imported&&result.hasMaterial){
                                ecs::Entity target=world.Entities().Valid(state.selected)?state.selected:world.CreateEntity(path.stem().string());
                                auto* component=world.Entities().Get<scene::MeshRendererComponent>(target);
                                if(!component)component=&world.Entities().Add<scene::MeshRendererComponent>(target);
                                component->color=result.baseColor;
                                component->roughness=result.roughness;
                                component->metallic=result.metallic;
                                component->albedoTexture=result.albedoTexture;
                                component->texturePath=result.albedoTexturePath;
                            }
                        }
                        if(imported){
                            ecs::Entity target=world.Entities().Valid(state.selected)?state.selected:world.CreateEntity(path.stem().string());
                            auto* component=world.Entities().Get<scene::MeshRendererComponent>(target);
                            if(!component)component=&world.Entities().Add<scene::MeshRendererComponent>(target);
                            component->assetPath=fullPath;component->meshData=std::move(meshData);
                            state.selected=target;state.selection={target};
                            state.status="Model applied: "+name;
                        }else state.status="Model import failed: "+importError;
                    }
                    if((ext==".gmcmtl"||ext==".mat")&&ImGui::SmallButton(("Apply Material##"+fullPath).c_str())&&!state.playing){
                        auto* target=world.Entities().Valid(state.selected)?
                            world.Entities().Get<scene::MeshRendererComponent>(state.selected):nullptr;
                        state.status=target&&scene::MaterialSerializer::Load(*target,fullPath)?
                            "Material applied: "+name:"Select a mesh and choose a valid material asset";
                    }
                    if(ext==".rgba"&&ImGui::SmallButton(("Apply Sprite##"+fullPath).c_str())&&!state.playing){
                        auto texture=LoadRgbaTextureAsset(fullPath);
                        if(!texture)state.status="Sprite texture could not be decoded";
                        else{
                            auto targetEntity=state.selected;
                            if(!world.Entities().Valid(targetEntity))targetEntity=world.CreateEntity("Sprite");
                            auto* component=world.Entities().Get<scene::SpriteRendererComponent>(targetEntity);
                            if(!component)component=&world.Entities().Add<scene::SpriteRendererComponent>(targetEntity);
                            component->texture=std::move(texture);component->texturePath=fullPath;
                            component->sprite.size={static_cast<float>(component->texture->width),static_cast<float>(component->texture->height)};
                            state.selected=targetEntity;state.selection={targetEntity};
                            state.status="Sprite texture applied: "+name;
                        }
                    }
                    if(ext==".rgba"&&ImGui::SmallButton(("Apply Texture##"+fullPath).c_str())&&!state.playing){
                        std::ifstream input(fullPath,std::ios::binary);
                        unsigned char header[8]{};
                        if(!input.read(reinterpret_cast<char*>(header),8)){
                            state.status="Texture asset header is invalid";
                        }else{
                            const std::uint32_t width=(std::uint32_t(header[0])<<24)|
                                (std::uint32_t(header[1])<<16)|(std::uint32_t(header[2])<<8)|header[3];
                            const std::uint32_t height=(std::uint32_t(header[4])<<24)|
                                (std::uint32_t(header[5])<<16)|(std::uint32_t(header[6])<<8)|header[7];
                            const std::uint64_t byteCount=std::uint64_t(width)*height*4u;
                            if(byteCount==0||byteCount>64ull*1024ull*1024ull){
                                state.status="Texture dimensions exceed the supported limit";
                            }else{
                                auto texture=std::make_shared<graphics::TextureData>();
                                texture->width=width;texture->height=height;
                                texture->rgba.resize(static_cast<std::size_t>(byteCount));
                                if(!input.read(reinterpret_cast<char*>(texture->rgba.data()),static_cast<std::streamsize>(byteCount))||!texture->IsValid()){
                                    state.status="Texture asset data is invalid";
                                }else{
                                    auto targetEntity=state.selected;
                                    if(!world.Entities().Valid(targetEntity)||
                                       !world.Entities().Has<scene::MeshRendererComponent>(targetEntity)){
                                        targetEntity=world.CreateEntity("Textured Object");
                                        scene::MeshRendererComponent component;
                                        component.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Cube());
                                        world.Entities().Add<scene::MeshRendererComponent>(targetEntity,std::move(component));
                                    }
                                    auto* component=world.Entities().Get<scene::MeshRendererComponent>(targetEntity);
                                    component->albedoTexture=std::move(texture);component->texturePath=fullPath;
                                    state.selected=targetEntity;state.selection={targetEntity};
                                    state.status="Texture applied: "+name;
                                }
                            }
                        }
                    }
                }
            }
            if(folders.empty()&&files.empty())ImGui::TextDisabled("This folder is empty.");
            ImGui::EndChild();
        }else ImGui::TextWrapped("Assets folder error: %s",assetError.message().c_str());
        ImGui::End();

        ImGui::SetNextWindowPos({leftWidth+contentWidth,bottomY},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize({consoleWidth+rightWidth,bottomHeight},ImGuiCond_FirstUseEver);
        ImGui::Begin("Output Log",nullptr,ImGuiWindowFlags_NoCollapse);
        ImGui::TextDisabled("RUNTIME LOG  /  EDITOR STATUS");
        ImGui::SameLine();
        if(ImGui::SmallButton("Clear Log"))gmc::Log::Clear();
        ImGui::Separator();
        ImGui::TextWrapped("%s",state.status.c_str());
        ImGui::Separator();
        const auto logEntries=gmc::Log::Snapshot();
        ImGui::TextDisabled("%zu / 500 entries",logEntries.size());
        ImGui::BeginChild("RuntimeLogEntries",ImVec2(0,0),false);
        const bool followLog=ImGui::GetScrollY()>=ImGui::GetScrollMaxY()-2.0f;
        for(const auto& entry:logEntries){
            const char* level=entry.level==gmc::LogLevel::Error?"ERROR":
                entry.level==gmc::LogLevel::Warning?"WARN":"INFO";
            const ImVec4 color=entry.level==gmc::LogLevel::Error?ImVec4(1.0f,0.35f,0.30f,1.0f):
                entry.level==gmc::LogLevel::Warning?ImVec4(1.0f,0.72f,0.28f,1.0f):
                ImVec4(0.78f,0.83f,0.90f,1.0f);
            ImGui::PushStyleColor(ImGuiCol_Text,color);
            ImGui::TextWrapped("[%s] %s",level,entry.message.c_str());
            ImGui::PopStyleColor();
        }
        if(followLog)ImGui::SetScrollHereY(1.0f);
        ImGui::EndChild();
        ImGui::End();

        DrawWorkspaceSplitters(state,layout);
        DrawTransformGizmo(world,state,d.x,d.y);
        ApplyVisualGraphBinding(world,state);
        DrawVisualScriptingWindow(world,state,projectPath);
    DrawAnimationTimeline(world,state,projectPath);
        DrawAnimationTimeline(world,state,projectPath);
        return;
    }

    // Phones always use the touch workspace in both orientations. Desktop-style
    // side docks are reserved for tablets so the viewport cannot collapse.
    {
        const float dockHeight=layout.bottomHeight;
        ImGui::SetNextWindowPos({0.0f,std::max(layout.workspaceTop,d.y-dockHeight)},ImGuiCond_Always);
        ImGui::SetNextWindowSize({d.x,dockHeight},ImGuiCond_Always);
        const float minimumDockHeight=std::min(220.0f,dockHeight);
        ImGui::SetNextWindowSizeConstraints({d.x,minimumDockHeight},
            {d.x,std::max(minimumDockHeight,d.y-layout.workspaceTop)});
        ImGui::Begin("Mobile Workspace",nullptr,ImGuiWindowFlags_NoCollapse);
        const char* tabs[]={"OUTLINER","INSPECTOR","ASSETS","VIEW","PROFILER","CONSOLE"};
        const float tabWidth=std::max(72.0f,(d.x-30.0f)/6.0f);
        for(int i=0;i<6;++i){
            if(i)ImGui::SameLine();
            const bool active=state.mobilePanel==i;
            if(active)ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0.10f,0.36f,0.58f,1.0f));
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
                if(ImGui::MenuItem("Camera")){for(const auto existing:world.Entities().Entities())if(auto* camera=world.Entities().Get<scene::CameraComponent>(existing))camera->primary=false;auto e=world.CreateEntity("Camera");scene::CameraComponent camera;camera.primary=true;world.Entities().Add<scene::CameraComponent>(e,camera);SelectEntity(state,e);state.status="Primary camera created";}
                if(ImGui::MenuItem("Audio Source")){auto e=world.CreateEntity("Audio Source");world.Entities().Add<scene::AudioSourceComponent>(e);SelectEntity(state,e);state.status="Audio Source added";}
                if(ImGui::MenuItem("Physics Body")){auto e=world.CreateEntity("Physics Body");world.Entities().Add<scene::PhysicsBodyComponent>(e);SelectEntity(state,e);state.status="Physics Body added";}
                ImGui::EndPopup();
            }
            ImGui::Checkbox("Multi-select", &state.multiSelect);
            ImGui::SameLine();ImGui::TextDisabled("%zu selected  /  %zu actors",state.selection.size(),world.Entities().Entities().size());
            static char mobileOutlinerSearch[96]{};
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputTextWithHint("##mobile_outliner_search","Search actors by name...",mobileOutlinerSearch,sizeof(mobileOutlinerSearch));
            ImGui::BeginChild("MobileHierarchyList",ImVec2(0,ImGui::GetContentRegionAvail().y),false);
            if(mobileOutlinerSearch[0]){
                for(const auto e:world.Entities().Entities()){
                    const auto* n=world.Entities().Get<scene::Name>(e);if(!n)continue;
                    if(n->value.find(mobileOutlinerSearch)==std::string::npos)continue;
                    char label[160]{};std::snprintf(label,sizeof(label),"%s  [%u]",n->value.c_str(),e.index);
                    if(ImGui::Selectable(label,IsSelected(state,e)||state.selected==e,0,ImVec2(0,54)))SelectEntity(state,e);
                }
            }else{
                std::vector<ecs::Entity> visitedMobileHierarchy;
                for(const auto e:world.Entities().Entities()){
                    const auto* parent=world.Entities().Get<scene::Parent>(e);
                    if(!parent||!world.Entities().Valid(parent->entity))
                        DrawHierarchyTreeNode(world,state,e,visitedMobileHierarchy);
                }
                for(const auto e:world.Entities().Entities())
                    if(std::find(visitedMobileHierarchy.begin(),visitedMobileHierarchy.end(),e)==visitedMobileHierarchy.end())
                        DrawHierarchyTreeNode(world,state,e,visitedMobileHierarchy);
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
                if(mesh){ImGui::Separator();ImGui::Text("Mesh Renderer");ImGui::Checkbox("Visible",&mesh->visible);DrawMaterialEditor(*mesh,projectPath,&state.status);DrawTerrainBrush(state,mesh);}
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
            ImGui::TextDisabled("PROJECT CONTENT  |  3D MODELS  TEXTURES  AUDIO");
            const float importHalf=(ImGui::GetContentRegionAvail().x-10.0f)*0.5f;
            if(ImGui::Button("IMPORT 3D MODEL",{importHalf,64.0f})&&!state.playing)state.requestModelImport=true;
            ImGui::SameLine();
            if(ImGui::Button("IMPORT TEXTURE",{importHalf,64.0f})&&!state.playing)state.requestTextureImport=true;
            ImGui::TextDisabled("Supported 3D formats: OBJ, STL, PLY, glTF and GLB");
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
                    std::string ext=entryPath.extension().string();
                    std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
                    const bool model=ext==".obj"||ext==".stl"||ext==".ply"||ext==".gltf"||ext==".glb";
                    const bool texture=ext==".png"||ext==".jpg"||ext==".jpeg"||ext==".bmp"||ext==".tga";
                    const bool audio=ext==".wav"||ext==".ogg"||ext==".mp3";
                    const char* kind=model?"MODEL":texture?"TEXTURE":audio?"AUDIO":"FILE";
                    const std::string label=std::string("[")+kind+"] "+relative.generic_string()+"##asset_"+std::to_string(listed);
                    if(ImGui::Selectable(label.c_str(),false,0,ImVec2(0,44))){
                        if(model && !state.playing){
                            auto mesh=std::make_shared<graphics::MeshData>();
                            bool imported=false;
                            std::string importError;
                            std::size_t triangles=0;
                            assets::GltfImporter::Result gltfResult;
                            if(ext==".glb"||ext==".gltf"){
                                gltfResult=assets::GltfImporter::Load(entryPath,*mesh);
                                imported=gltfResult.success;importError=gltfResult.error;triangles=gltfResult.triangles;
                            }else if(ext==".obj"){
                                const auto result=assets::ObjImporter::Load(entryPath,*mesh);
                                imported=result.success;importError=result.error;triangles=result.triangles;
                            }else if(ext==".stl"){
                                const auto result=assets::StlImporter::Load(entryPath,*mesh);
                                imported=result.success;importError=result.error;triangles=result.triangles;
                            }else if(ext==".ply"){
                                const auto result=assets::PlyImporter::Load(entryPath,*mesh);
                                imported=result.success;importError=result.error;triangles=result.triangles;
                            }
                            if(imported){
                                const auto entity=world.CreateEntity(entryPath.stem().string());
                                scene::MeshRendererComponent component;
                                component.meshData=std::move(mesh);
                                component.assetPath=entryPath.string();
                                if((ext==".glb"||ext==".gltf")&&gltfResult.hasMaterial){
                                    component.color=gltfResult.baseColor;
                                    component.roughness=gltfResult.roughness;
                                    component.metallic=gltfResult.metallic;
                                    component.albedoTexture=gltfResult.albedoTexture;
                                    component.texturePath=gltfResult.albedoTexturePath;
                                }
                                world.Entities().Add<scene::MeshRendererComponent>(entity,std::move(component));
                                SelectEntity(state,entity);
                                state.status="Placed "+entryPath.filename().string()+" ("+
                                    std::to_string(triangles)+" triangles)";
                            }else{
                                state.status="Could not place "+entryPath.filename().string()+": "+
                                    (importError.empty()?"unsupported or invalid model":importError);
                            }
                        }else if(texture){
                            state.status="Texture asset selected: "+entryPath.filename().string()+
                                ". Use IMPORT TEXTURE to assign it to a mesh.";
                        }else{
                            state.status="Asset selected: "+entryPath.filename().string();
                        }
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
        }else if(state.mobilePanel==4){
            ImGui::BeginChild("MobileProfiler",ImVec2(0,ImGui::GetContentRegionAvail().y),false);
            DrawProfilerContents();
            ImGui::EndChild();
        }else{
            ImGui::TextDisabled("RUNTIME LOG");
            ImGui::SameLine();
            if(ImGui::SmallButton("Clear Log"))gmc::Log::Clear();
            ImGui::Separator();
            ImGui::TextWrapped("%s",state.status.c_str());
            const auto entries=gmc::Log::Snapshot();
            ImGui::TextDisabled("%zu / 500 entries",entries.size());
            ImGui::BeginChild("MobileRuntimeLogEntries",ImVec2(0,ImGui::GetContentRegionAvail().y),false);
            for(const auto& entry:entries){
                const char* level=entry.level==gmc::LogLevel::Error?"ERROR":
                    entry.level==gmc::LogLevel::Warning?"WARN":"INFO";
                const ImVec4 color=entry.level==gmc::LogLevel::Error?ImVec4(1.0f,0.35f,0.30f,1.0f):
                    entry.level==gmc::LogLevel::Warning?ImVec4(1.0f,0.72f,0.28f,1.0f):
                    ImVec4(0.78f,0.83f,0.90f,1.0f);
                ImGui::PushStyleColor(ImGuiCol_Text,color);
                ImGui::TextWrapped("[%s] %s",level,entry.message.c_str());
                ImGui::PopStyleColor();
            }
            ImGui::EndChild();
        }
        ImGui::End();
        DrawWorkspaceSplitters(state,layout);
        DrawTransformGizmo(world,state,d.x,d.y);
        return;
    }
    DrawTransformGizmo(world,state,d.x,d.y);
    DrawHierarchy(world,state,d.y);DrawInspector(world,state,d.x,d.y);DrawBottomPanel(world,state,d.x,d.y);DrawViewportControls(world,state,d.x,d.y);DrawProfilerPanel();
    ApplyVisualGraphBinding(world,state);
    DrawVisualScriptingWindow(world,state,projectPath);
}

} // namespace gmc::editor::android
