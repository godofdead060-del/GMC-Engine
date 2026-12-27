#pragma once

#include "gmc/scene/World.hpp"
#include "gmc/ecs/Registry.hpp"
#include "gmc/math/Math.hpp"
#include "gmc/animation/AnimationSystem.hpp"
#include "gmc/scripting/VisualGraph.hpp"
#include <string>
#include <utility>
#include <vector>

namespace gmc::editor::android {
struct TransformHistoryEntry {
    std::vector<std::pair<ecs::Entity, math::Transform>> values;
};
enum class GizmoMode { Move, Rotate, Scale };
struct EditorState {
    ecs::Entity selected{};
    bool playing{false};
    bool paused{false};
    bool snapshotSaved{false};
    bool requestModelImport{false};
    bool requestTextureImport{false};
    std::string status{"Ready"};
    float orbitYaw{0.72f};
    float orbitPitch{0.42f};
    float orbitDistance{6.0f};
    bool showGrid{true};
    float gridSpacing{1.0f};
    bool translationSnapEnabled{false};
    float translationSnap{0.5f};
    bool rotationSnapEnabled{false};
    float rotationSnapDegrees{15.0f};
    bool scaleSnapEnabled{false};
    float scaleSnap{0.1f};
    math::Vec3 cameraTarget{0.0f, 0.0f, 0.0f};
    float ambientLight{0.42f};
    float directionalLight{1.45f};
    math::Vec3 environmentColor{0.62f,0.76f,0.95f};
    math::Vec3 environmentGroundColor{0.28f,0.27f,0.24f};
    float environmentIntensity{0.9f};
    bool shadowsEnabled{true};
    bool resetRenderResources{false};
    math::Vec3 lightDirection{-0.5f, -1.0f, -0.4f};
    int mobilePanel{0};
    bool touchWorkspace{false};
    // User-adjustable dock proportions shared with renderer and touch picking.
    float hierarchyWidthRatio{0.17f};
    float inspectorWidthRatio{0.22f};
    float bottomPanelHeightRatio{0.28f};
    bool showPlaceActors{true};
    bool showDetails{true};
    bool showWorldOutliner{true};
    bool showContentBrowser{true};
    bool multiSelect{false};
    GizmoMode gizmoMode{GizmoMode::Move};
    math::Vec2 terrainBrushCenter{};
    float terrainBrushRadius{2.0f};
    float terrainBrushStrength{0.35f};
    math::Vec3 terrainPaintColor{0.20f,0.55f,0.18f};
    std::vector<ecs::Entity> selection{};
    std::vector<TransformHistoryEntry> undoStack{};
    std::vector<TransformHistoryEntry> redoStack{};
    bool showVisualScripting{false};
    bool applyVisualGraph{false};
    scripting::VisualGraph visualGraph{};
    std::uint32_t nextGraphNodeId{1};
    std::uint32_t graphOutputNode{0};
    int graphTargetChannel{0};
    bool showAnimationTimeline{false};
    animation::AnimationClip transformAnimation{};
    animation::AnimationPlayer animationPlayer{};
    float animationAuthoringTime{0.0f};
    float animationPlaybackSpeed{1.0f};
    bool animationLoop{true};
    bool requestSkeletalAnimationPreview{false};
    bool requestStopSkeletalAnimationPreview{false};
    bool requestAudioPreview{false};
    bool requestStopAudioPreview{false};
    std::size_t skeletalAnimationClipIndex{0};
    bool skeletalAnimationLoop{true};
};
void DrawEditor(::gmc::scene::World& world, EditorState& state, const std::string& scenePath, const std::string& projectPath);
}
