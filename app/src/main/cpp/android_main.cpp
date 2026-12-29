#include "gmc/core/Engine.hpp"
#include "gmc/animation/AnimationSystem.hpp"
#include "gmc/core/Log.hpp"
#include "gmc/audio/AudioDevice.hpp"
#include "gmc/audio/WaveDecoder.hpp"
#include "gmc/graphics/Renderer.hpp"
#include "gmc/scene/World.hpp"
#include "gmc/scene/SceneSerializer.hpp"
#include "gmc/scene/ProjectSerializer.hpp"
#include "gmc/physics/PhysicsWorld.hpp"
#include "AndroidEglRenderer.hpp"
#include "AndroidEditorUI.hpp"
#include "AndroidEditorLayout.hpp"
#include "gmc/assets/ObjImporter.hpp"
#include "gmc/assets/GltfImporter.hpp"
#include "gmc/assets/StlImporter.hpp"
#include "gmc/assets/PlyImporter.hpp"
#include <jni.h>
#include <cmath>
#include <chrono>
#include <cctype>
#include <algorithm>
#include <array>
#include <limits>
#include <mutex>
#include <filesystem>
#include <fstream>
#include <imgui.h>
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#include <backends/imgui_impl_android.h>
#include <backends/imgui_impl_opengl3.h>
#include <android_native_app_glue.h>
#include <android/asset_manager.h>
#include <memory>
#include <unordered_map>
#include <vector>
#include <string>

namespace {
class GMCApplication final : public gmc::Application {
public:
    void OnStart() override { gmc::Log::Write(gmc::LogLevel::Info, "GMC application started."); }
    void OnUpdate(const gmc::FrameTime&) override {}
    void OnStop() override { gmc::Log::Write(gmc::LogLevel::Info, "GMC application stopped."); }
};

struct SkeletalPreview {
    gmc::ecs::Entity entity{};
    gmc::animation::SkeletalAnimationPlayer player{};
    std::shared_ptr<std::vector<gmc::math::Mat4>> palette{};
};

struct State {
    GMCApplication application;
    std::unique_ptr<gmc::Engine> engine;
    gmc::audio::AudioDevice audioDevice;
    gmc::audio::VoiceHandle audioPreviewVoice{};
    bool hasAudioPreviewVoice{false};
    std::unordered_map<std::uint64_t, gmc::audio::VoiceHandle> sceneAudioVoices;
    gmc::scene::World world{"GMC Main Scene"};
    gmc::physics::PhysicsWorld physicsWorld;
    std::vector<std::pair<gmc::ecs::Entity, std::size_t>> physicsBindings;
    bool physicsWasPlaying{false};
    std::vector<SkeletalPreview> skeletalPreviews;
    gmc::platform::android::AndroidEglRenderer renderer;
    gmc::editor::android::EditorState editor;
    std::string scenePath;
    std::string projectPath;
    std::string imguiLayoutPath;
    AAssetManager* assetManager{nullptr};
    bool ready{false};
    bool uiReady{false};
    bool startupDiagnosticShown{false};
    std::mutex importMutex;
    std::string pendingModelPath;
    std::string pendingTexturePath;
    std::string pendingProjectPath;
    bool showProjectLauncher{true};
    bool existingProjectLoaded{false};
    bool requestProjectOpen{false};
    bool launcherSettings{false};
    bool launcherAssetStore{false};
    bool launcherFavorite{false};
    char projectFilter[128]{};
    std::vector<std::string> discoveredProjects;
    std::string selectedProjectPath;
    std::string projectScanRoot;
    bool projectScanCompleted{false};
    bool showCreateProjectDialog{false};
    int newProjectType{1};
    char newProjectName[96]="My Game";
    bool cameraGesture{false};
    bool cameraGestureMoved{false};
    float gestureStartX{0},gestureStartY{0};
    float gestureX{0},gestureY{0},pinchDistance{0},pinchCenterX{0},pinchCenterY{0};
    int gesturePointers{0};
};
State* gState = nullptr;

// Show a one-time Android toast when native graphics startup fails. This gives
// device-only users a visible diagnostic even when the editor UI cannot start.
void ShowStartupDiagnostic(android_app* app, State& state, const char* message) {
    if (state.startupDiagnosticShown || !app || !app->activity ||
        !app->activity->vm || !app->activity->clazz) return;
    state.startupDiagnosticShown = true;
    JavaVM* vm = app->activity->vm;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
        attached = true;
    }
    jclass toastClass = env->FindClass("android/widget/Toast");
    jclass contextClass = env->FindClass("android/content/Context");
    jmethodID makeText = toastClass ? env->GetStaticMethodID(
        toastClass, "makeText",
        "(Landroid/content/Context;Ljava/lang/CharSequence;I)Landroid/widget/Toast;") : nullptr;
    jmethodID show = toastClass ? env->GetMethodID(toastClass, "show", "()V") : nullptr;
    jstring text = env->NewStringUTF(message ? message : "GMC graphics startup failed");
    jobject toast = (makeText && text)
        ? env->CallStaticObjectMethod(toastClass, makeText, app->activity->clazz, text, 1)
        : nullptr;
    if (toast && show) env->CallVoidMethod(toast, show);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (toast) env->DeleteLocalRef(toast);
    if (text) env->DeleteLocalRef(text);
    if (contextClass) env->DeleteLocalRef(contextClass);
    if (toastClass) env->DeleteLocalRef(toastClass);
    if (attached) vm->DetachCurrentThread();
}

// Starts serialized play-on-start WAV sources once per entity. The mixer owns
// decoded clips after Play(), while this table tracks voice lifetime by ECS identity.
void SyncSceneAudio(State& state) {
    if (!state.audioDevice.IsRunning()) return;

    // Prefer the active primary scene camera as the listener. While editing a
    // scene without a camera, use the current orbit viewport camera instead.
    gmc::math::Vec3 listenerPosition{};
    gmc::math::Vec3 listenerRight{1.0f, 0.0f, 0.0f};
    bool hasListener = false;
    for (const auto entity : state.world.Entities().Entities()) {
        const auto* camera = state.world.Entities().Get<gmc::scene::CameraComponent>(entity);
        if (!camera || !camera->primary) continue;
        const auto matrix = state.world.WorldMatrix(entity);
        listenerPosition = {matrix.at(0, 3), matrix.at(1, 3), matrix.at(2, 3)};
        listenerRight = gmc::math::Vec3{
            matrix.at(0, 0), matrix.at(1, 0), matrix.at(2, 0)}.normalized();
        if (listenerRight.lengthSquared() <= 1.0e-8f)
            listenerRight = {1.0f, 0.0f, 0.0f};
        hasListener = true;
        break;
    }
    if (!hasListener) {
        const float cp = std::cos(state.editor.orbitPitch);
        const gmc::math::Vec3 offset{
            std::sin(state.editor.orbitYaw) * cp * state.editor.orbitDistance,
            std::sin(state.editor.orbitPitch) * state.editor.orbitDistance,
            std::cos(state.editor.orbitYaw) * cp * state.editor.orbitDistance};
        listenerPosition = state.editor.cameraTarget + offset;
        const auto forward = (state.editor.cameraTarget - listenerPosition).normalized();
        listenerRight = gmc::math::Vec3::cross(forward, {0.0f, 1.0f, 0.0f}).normalized();
        if (listenerRight.lengthSquared() <= 1.0e-8f)
            listenerRight = {1.0f, 0.0f, 0.0f};
    }

    std::unordered_map<std::uint64_t, bool> live;
    for (const auto entity : state.world.Entities().Entities()) {
        const auto* source = state.world.Entities().Get<gmc::scene::AudioSourceComponent>(entity);
        if (!source || !source->enabled || !source->playOnStart || source->assetPath.empty()) continue;
        const std::uint64_t key = (static_cast<std::uint64_t>(entity.generation) << 32u) | entity.index;
        live.emplace(key, true);

        float attenuation = 1.0f;
        float pan = 0.0f;
        if (source->spatial) {
            const auto matrix = state.world.WorldMatrix(entity);
            const gmc::math::Vec3 sourcePosition{
                matrix.at(0, 3), matrix.at(1, 3), matrix.at(2, 3)};
            const auto offset = sourcePosition - listenerPosition;
            const float distance = std::sqrt(offset.lengthSquared());
            const float minDistance = std::max(0.01f,
                std::isfinite(source->minDistance) ? source->minDistance : 1.0f);
            const float maxDistance = std::max(minDistance + 0.01f,
                std::isfinite(source->maxDistance) ? source->maxDistance : 30.0f);
            if (distance > minDistance) {
                const float normalizedDistance = std::clamp(
                    (distance - minDistance) / (maxDistance - minDistance), 0.0f, 1.0f);
                attenuation = 1.0f - normalizedDistance;
            }
            if (distance > 1.0e-4f)
                pan = std::clamp(gmc::math::Vec3::dot(offset / distance, listenerRight), -1.0f, 1.0f);
        }
        const float runtimeVolume = source->volume * attenuation;

        if (const auto playing = state.sceneAudioVoices.find(key);
            playing != state.sceneAudioVoices.end()) {
            state.audioDevice.SetVolume(playing->second, runtimeVolume);
            state.audioDevice.SetPan(playing->second, pan);
            state.audioDevice.SetPitch(playing->second, source->pitch);
            state.audioDevice.SetLooping(playing->second, source->loop);
            continue;
        }

        std::filesystem::path assetPath(source->assetPath);
        if (assetPath.is_relative() && !state.projectPath.empty())
            assetPath = std::filesystem::path(state.projectPath).parent_path() / assetPath;
        std::ifstream input(assetPath, std::ios::binary | std::ios::ate);
        if (!input) {
            gmc::Log::Write(gmc::LogLevel::Warning, "Audio source could not open: " + assetPath.string());
            continue;
        }
        const auto end = input.tellg();
        if (end <= 0 || static_cast<std::uint64_t>(end) > 64ull * 1024ull * 1024ull) {
            gmc::Log::Write(gmc::LogLevel::Warning, "Audio source exceeds the 64 MiB WAV limit: " + assetPath.string());
            continue;
        }
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(end));
        input.seekg(0);
        if (!input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
            gmc::Log::Write(gmc::LogLevel::Warning, "Audio source read failed: " + assetPath.string());
            continue;
        }
        const auto decoded = gmc::audio::WaveDecoder::Decode(bytes);
        if (!decoded) {
            gmc::Log::Write(gmc::LogLevel::Warning, "Audio source WAV decode failed: " + std::string(decoded.error));
            continue;
        }
        const auto voice = state.audioDevice.Play(decoded.clip, runtimeVolume, pan, source->loop);
        if (state.audioDevice.SetPitch(voice, source->pitch))
            state.sceneAudioVoices.emplace(key, voice);
        else
            state.audioDevice.StopVoice(voice);
    }
    for (auto it = state.sceneAudioVoices.begin(); it != state.sceneAudioVoices.end();) {
        if (!live.contains(it->first)) {
            state.audioDevice.StopVoice(it->second);
            it = state.sceneAudioVoices.erase(it);
        } else {
            ++it;
        }
    }
}

void LaunchModelPicker(android_app* app) {
    if (!app || !app->activity || !app->activity->vm) return;
    JNIEnv* env=nullptr;
    bool attached=false;
    if(app->activity->vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6)!=JNI_OK){
        if(app->activity->vm->AttachCurrentThread(&env,nullptr)!=JNI_OK)return;
        attached=true;
    }
    jclass cls=env->GetObjectClass(app->activity->clazz);
    jmethodID method=cls?env->GetMethodID(cls,"openModelPicker","()V"):nullptr;
    if(method)env->CallVoidMethod(app->activity->clazz,method);
    if(env->ExceptionCheck()){env->ExceptionDescribe();env->ExceptionClear();}
    if(cls)env->DeleteLocalRef(cls);
    if(attached)app->activity->vm->DetachCurrentThread();
}

void LaunchProjectPicker(android_app* app) {
    if(!app||!app->activity||!app->activity->vm)return;
    JNIEnv* env=nullptr;bool attached=false;
    if(app->activity->vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6)!=JNI_OK){if(app->activity->vm->AttachCurrentThread(&env,nullptr)!=JNI_OK)return;attached=true;}
    jclass cls=env->GetObjectClass(app->activity->clazz);
    jmethodID method=cls?env->GetMethodID(cls,"openProjectPicker","()V"):nullptr;
    if(method)env->CallVoidMethod(app->activity->clazz,method);
    if(env->ExceptionCheck()){env->ExceptionDescribe();env->ExceptionClear();}
    if(cls)env->DeleteLocalRef(cls);if(attached)app->activity->vm->DetachCurrentThread();
}

void LaunchTexturePicker(android_app* app) {
    if(!app||!app->activity||!app->activity->vm)return;
    JNIEnv* env=nullptr;bool attached=false;
    if(app->activity->vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6)!=JNI_OK){if(app->activity->vm->AttachCurrentThread(&env,nullptr)!=JNI_OK)return;attached=true;}
    jclass cls=env->GetObjectClass(app->activity->clazz);
    jmethodID method=cls?env->GetMethodID(cls,"openTexturePicker","()V"):nullptr;
    if(method)env->CallVoidMethod(app->activity->clazz,method);
    if(env->ExceptionCheck()){env->ExceptionDescribe();env->ExceptionClear();}
    if(cls)env->DeleteLocalRef(cls);if(attached)app->activity->vm->DetachCurrentThread();
}

void LaunchTextEntry(android_app* app,int field,const char* initialValue) {
    if(!app||!app->activity||!app->activity->vm)return;
    JNIEnv* env=nullptr;bool attached=false;
    if(app->activity->vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6)!=JNI_OK){
        if(app->activity->vm->AttachCurrentThread(&env,nullptr)!=JNI_OK)return;
        attached=true;
    }
    jclass cls=env->GetObjectClass(app->activity->clazz);
    jmethodID method=cls?env->GetMethodID(cls,"showTextEntry","(ILjava/lang/String;)V"):nullptr;
    jstring value=env->NewStringUTF(initialValue?initialValue:"");
    if(method&&value)env->CallVoidMethod(app->activity->clazz,method,field,value);
    if(env->ExceptionCheck()){env->ExceptionDescribe();env->ExceptionClear();}
    if(value)env->DeleteLocalRef(value);
    if(cls)env->DeleteLocalRef(cls);
    if(attached)app->activity->vm->DetachCurrentThread();
}

std::shared_ptr<gmc::graphics::TextureData> LoadRgbaTextureFile(const std::string& path) {
    // Android's document picker stores decoded images as big-endian width/height
    // followed by RGBA8 pixels. Read that format explicitly before using stb.
    if(std::filesystem::path(path).extension()==".rgba") {
        std::ifstream input(path,std::ios::binary);
        std::uint8_t header[8]{};
        if(!input.read(reinterpret_cast<char*>(header),8))return {};
        const auto read32=[](const std::uint8_t* p)->std::uint32_t {
            return (std::uint32_t(p[0])<<24)|(std::uint32_t(p[1])<<16)|
                   (std::uint32_t(p[2])<<8)|std::uint32_t(p[3]);
        };
        auto texture=std::make_shared<gmc::graphics::TextureData>();
        texture->width=read32(header);texture->height=read32(header+4);
        const std::uint64_t bytes=std::uint64_t(texture->width)*texture->height*4u;
        if(bytes==0||bytes>64ull*1024ull*1024ull)return {};
        texture->rgba.resize(static_cast<std::size_t>(bytes));
        if(!input.read(reinterpret_cast<char*>(texture->rgba.data()),static_cast<std::streamsize>(bytes))||
           input.peek()!=std::char_traits<char>::eof()||!texture->IsValid())return {};
        return texture;
    }
    int width=0,height=0,channels=0;
    stbi_uc* pixels=stbi_load(path.c_str(),&width,&height,&channels,STBI_rgb_alpha);
    if(!pixels||width<=0||height<=0){if(pixels)stbi_image_free(pixels);return {};}
    const std::uint64_t bytes=static_cast<std::uint64_t>(width)*static_cast<std::uint64_t>(height)*4u;
    if(bytes==0||bytes>64ull*1024ull*1024ull){stbi_image_free(pixels);return {};}
    auto texture=std::make_shared<gmc::graphics::TextureData>();
    texture->width=static_cast<std::uint32_t>(width);
    texture->height=static_cast<std::uint32_t>(height);
    texture->rgba.assign(pixels,pixels+static_cast<std::size_t>(bytes));
    stbi_image_free(pixels);
    if(!texture->IsValid())return {};
    return texture;
}

bool EnsureBundledCorvette(State& state) {
    if(!state.assetManager || state.projectPath.empty()) return false;
    const auto destination=std::filesystem::path(state.projectPath).parent_path() /
        "Assets" / "Models" / "Vehicles" / "corvette_stingray.glb";
    std::error_code ec;
    if(std::filesystem::exists(destination,ec) && !ec) return true;
    AAsset* asset=AAssetManager_open(state.assetManager,
        "StarterContent/Models/Vehicles/corvette_stingray.glb",AASSET_MODE_STREAMING);
    if(!asset) return false;
    std::filesystem::create_directories(destination.parent_path(),ec);
    if(ec){AAsset_close(asset);return false;}
    std::ofstream output(destination,std::ios::binary|std::ios::trunc);
    if(!output){AAsset_close(asset);return false;}
    char buffer[64*1024];
    bool ok=true;
    for(;;){
        const int count=AAsset_read(asset,buffer,sizeof(buffer));
        if(count<0){ok=false;break;}
        if(count==0)break;
        output.write(buffer,count);
        if(!output){ok=false;break;}
    }
    AAsset_close(asset);
    output.close();
    if(!ok || !output){
        std::filesystem::remove(destination,ec);
        return false;
    }
    return true;
}

void ReloadSceneAssets(State& state) {
    auto& world=state.world;
    for(const auto entity:world.Entities().Entities()){
        auto* component=world.Entities().Get<gmc::scene::MeshRendererComponent>(entity);
        if(!component)continue;
        if(!component->meshData&&!component->assetPath.empty()){
            auto mesh=std::make_shared<gmc::graphics::MeshData>();
            std::string extension=std::filesystem::path(component->assetPath).extension().string();
            std::transform(extension.begin(),extension.end(),extension.begin(),
                [](unsigned char c){return static_cast<char>(std::tolower(c));});
            bool imported=false;
            if(extension==".stl")imported=gmc::assets::StlImporter::Load(component->assetPath,*mesh).success;
            else if(extension==".ply")imported=gmc::assets::PlyImporter::Load(component->assetPath,*mesh).success;
            else if(extension==".gltf"||extension==".glb"){
                const auto result=gmc::assets::GltfImporter::Load(component->assetPath,*mesh);
                imported=result.success;
                if(imported&&result.hasMaterial){
                    component->color=result.baseColor;
                    component->roughness=result.roughness;
                    component->metallic=result.metallic;
                    component->albedoTexture=result.albedoTexture;
                    component->texturePath=result.albedoTexturePath;
                }
            }
            else if(extension==".obj")imported=gmc::assets::ObjImporter::Load(component->assetPath,*mesh).success;
            if(imported)component->meshData=std::move(mesh);
        }
        if(!component->albedoTexture&&!component->texturePath.empty())
            component->albedoTexture=LoadRgbaTextureFile(component->texturePath);
        if(component->meshData && !component->jointMatrices &&
           !component->meshData->skeleton.joints.empty() &&
           !component->meshData->animations.empty()){
            SkeletalPreview preview;
            preview.entity=entity;
            if(preview.player.Play(*component->meshData,0,true)){
                preview.palette=std::make_shared<std::vector<gmc::math::Mat4>>(
                    preview.player.JointMatrices());
                component->jointMatrices=preview.palette;
                state.skeletalPreviews.push_back(std::move(preview));
            }
        }
    }
}


void ShutdownEditorUI(State& state) {
    if (!state.uiReady) return;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplAndroid_Shutdown();
    ImGui::DestroyContext();
    state.uiReady = false;
}

void HandleCommand(android_app* app, int32_t command) {
    auto* state = static_cast<State*>(app->userData);
    if (!state) return;
    switch (command) {
    case APP_CMD_INIT_WINDOW:
        if (app->window && !state->ready) {
            state->ready = state->renderer.Initialize(app->window);
            if (!state->ready) {
                gmc::Log::Write(gmc::LogLevel::Error,
                    "Android EGL/renderer initialization failed; see preceding graphics errors.");
                ShowStartupDiagnostic(app, *state,
                    "GMC: graphics startup failed. Check device compatibility.");
            }
            if (state->ready) {
                IMGUI_CHECKVERSION();
                ImGui::CreateContext();
                state->imguiLayoutPath = std::string(app->activity->internalDataPath) + "/GMC_EditorLayout_BlenderUnreal_v3.ini";
                ImGuiIO& imguiIO = ImGui::GetIO();
                imguiIO.IniFilename = state->imguiLayoutPath.c_str();
                imguiIO.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
                imguiIO.ConfigDockingWithShift = false;
                ImGui::StyleColorsDark();
                // Increase touch-target and editor text readability on phone displays.
                ImGui::GetStyle().ScaleAllSizes(1.12f);
                imguiIO.FontGlobalScale=1.12f;
                const bool androidBackend = ImGui_ImplAndroid_Init(app->window);
                const bool glBackend = ImGui_ImplOpenGL3_Init("#version 300 es");
                state->uiReady = androidBackend && glBackend;
                if (!state->uiReady) {
                    gmc::Log::Write(gmc::LogLevel::Error,
                        "Android editor UI backend initialization failed; keeping the EGL renderer alive for a visible fallback frame.");
                    ShowStartupDiagnostic(app, *state,
                        "GMC: editor UI failed to start. Graphics fallback is active.");
                    // EGL has already initialized and presented a verified
                    // startup frame. Keep it alive if ImGui initialization
                    // fails so the main loop can still draw and present the
                    // scene/sky instead of leaving the app surface black.
                    if (glBackend) ImGui_ImplOpenGL3_Shutdown();
                    if (androidBackend) ImGui_ImplAndroid_Shutdown();
                    ImGui::DestroyContext();
                    state->uiReady = false;
                }
                state->engine->ResetClock();
            }
        }
        break;
    case APP_CMD_TERM_WINDOW:
        ShutdownEditorUI(*state);
        state->renderer.Shutdown();
        state->ready = false;
        break;
    case APP_CMD_LOST_FOCUS:
        state->engine->ResetClock();
        break;
    default:
        break;
    }
}

void SelectEntityAtScreen(State& state,float touchX,float touchY,float displayWidth,float displayHeight) {
    using namespace gmc::math;
    const gmc::editor::android::AndroidEditorLayout layout(displayWidth,displayHeight,
        state.editor.hierarchyWidthRatio,state.editor.inspectorWidthRatio,state.editor.bottomPanelHeightRatio);
    const float vx=layout.viewportLeft;
    const float vy=layout.viewportTop;
    const float vw=layout.ViewportWidth(),vh=layout.ViewportHeight();
    if(vw<=1.0f||vh<=1.0f||touchX<vx||touchX>vx+vw||touchY<vy||touchY>vy+vh)return;
    const float cp=std::cos(state.editor.orbitPitch);
    const Vec3 offset{std::sin(state.editor.orbitYaw)*cp*state.editor.orbitDistance,
                      std::sin(state.editor.orbitPitch)*state.editor.orbitDistance,
                      std::cos(state.editor.orbitYaw)*cp*state.editor.orbitDistance};
    const Vec3 eye=state.editor.cameraTarget+offset;
    const Vec3 forward=(state.editor.cameraTarget-eye).normalized();
    const Vec3 right=Vec3::cross(forward,{0,1,0}).normalized();
    const Vec3 up=Vec3::cross(right,forward).normalized();
    const float tanHalf=std::tan(radians(55.0f)*0.5f);
    const float ndcX=((touchX-vx)/vw)*2.0f-1.0f;
    const float ndcY=1.0f-((touchY-vy)/vh)*2.0f;
    const Vec3 rayDirection=(forward+right*(ndcX*tanHalf*vw/vh)+up*(ndcY*tanHalf)).normalized();
    auto rayTriangle=[&](Vec3 a,Vec3 b,Vec3 c,float& distance){
        const Vec3 edge1=b-a,edge2=c-a;
        const Vec3 p=Vec3::cross(rayDirection,edge2);
        const float determinant=Vec3::dot(edge1,p);
        if(std::abs(determinant)<1.0e-7f)return false;
        const float inverse=1.0f/determinant;
        const Vec3 t=eye-a;
        const float u=Vec3::dot(t,p)*inverse;
        if(u<0.0f||u>1.0f)return false;
        const Vec3 q=Vec3::cross(t,edge1);
        const float v=Vec3::dot(rayDirection,q)*inverse;
        if(v<0.0f||u+v>1.0f)return false;
        const float hit=Vec3::dot(edge2,q)*inverse;
        if(hit<=0.001f)return false;
        distance=hit;return true;
    };
    float nearest=std::numeric_limits<float>::max();
    gmc::ecs::Entity best{};
    for(const auto entity:state.world.Entities().Entities()){
        const auto* component=state.world.Entities().Get<gmc::scene::MeshRendererComponent>(entity);
        if(!component||!component->visible||!component->meshData||!component->meshData->IsValid())continue;
        const auto* mesh=component->meshData.get();
        const auto world=state.world.WorldMatrix(entity);
        for(std::size_t i=0;i+2<mesh->indices.size();i+=3){
            const auto a=world.transformPoint(mesh->vertices[mesh->indices[i]].position);
            const auto b=world.transformPoint(mesh->vertices[mesh->indices[i+1]].position);
            const auto c=world.transformPoint(mesh->vertices[mesh->indices[i+2]].position);
            float hit=0.0f;
            if(rayTriangle(a,b,c,hit)&&hit<nearest){nearest=hit;best=entity;}
        }
    }
    if(state.world.Entities().Valid(best)){
        state.editor.selected=best;
        state.editor.selection={best};
        state.editor.status="Selected object by mesh intersection";
    }else{
        state.editor.selected={};
        state.editor.selection.clear();
        state.editor.status="No object at that position";
    }
}

int32_t HandleInput(android_app* app, AInputEvent* event) {
    auto* state = static_cast<State*>(app->userData);
    if (!state || !state->uiReady) return 0;
    // Give ImGui first chance to claim taps on editor controls. Scene navigation
    // must not run at the same time as a gizmo, toolbar or panel interaction.
    const bool imguiHandled = ImGui_ImplAndroid_HandleInputEvent(event);
    const bool uiCapturesPointer = ImGui::GetIO().WantCaptureMouse;
    if(AInputEvent_getType(event)==AINPUT_EVENT_TYPE_MOTION && app->window){
        const int action=AMotionEvent_getAction(event)&AMOTION_EVENT_ACTION_MASK;
        const size_t count=AMotionEvent_getPointerCount(event);
        const float width=static_cast<float>(ANativeWindow_getWidth(app->window));
        const float height=static_cast<float>(ANativeWindow_getHeight(app->window));
        if(action==AMOTION_EVENT_ACTION_DOWN){
            const float x=AMotionEvent_getX(event,0),y=AMotionEvent_getY(event,0);
            const gmc::editor::android::AndroidEditorLayout layout(width,height,
                state->editor.hierarchyWidthRatio,state->editor.inspectorWidthRatio,state->editor.bottomPanelHeightRatio);
            state->cameraGesture=(!uiCapturesPointer&&x>=layout.viewportLeft&&x<=layout.viewportRight&&
                                  y>=layout.viewportTop&&y<=layout.viewportBottom);
            state->cameraGestureMoved=false;state->gestureStartX=x;state->gestureStartY=y;
            state->gestureX=x;state->gestureY=y;state->gesturePointers=1;state->pinchDistance=0;
        }else if(action==AMOTION_EVENT_ACTION_POINTER_DOWN||action==AMOTION_EVENT_ACTION_MOVE){
            if(uiCapturesPointer){
                state->cameraGesture=false;
                state->cameraGestureMoved=true;
            }
            if(action==AMOTION_EVENT_ACTION_POINTER_DOWN&&state->cameraGesture){
                // A multi-touch gesture is navigation, never an object-selection tap.
                state->cameraGestureMoved=true;
            }
            if(state->cameraGesture&&count>=2){
                const float x0=AMotionEvent_getX(event,0),y0=AMotionEvent_getY(event,0);
                const float x1=AMotionEvent_getX(event,1),y1=AMotionEvent_getY(event,1);
                const float dx=x1-x0,dy=y1-y0;
                const float distance=std::sqrt(dx*dx+dy*dy);
                const float cx=(x0+x1)*0.5f,cy=(y0+y1)*0.5f;
                if(state->gesturePointers>=2&&state->pinchDistance>1.0f&&distance>1.0f){
                    state->editor.orbitDistance=gmc::math::clamp(state->editor.orbitDistance*state->pinchDistance/distance,1.0f,100.0f);
                    const float cp=std::cos(state->editor.orbitPitch);
                    const gmc::math::Vec3 offset{
                        std::sin(state->editor.orbitYaw)*cp,
                        std::sin(state->editor.orbitPitch),
                        std::cos(state->editor.orbitYaw)*cp};
                    const auto forward=(-offset).normalized();
                    const auto right=gmc::math::Vec3::cross(forward,{0,1,0}).normalized();
                    const auto up=gmc::math::Vec3::cross(right,forward).normalized();
                    const gmc::editor::android::AndroidEditorLayout layout(width,height,
                    state->editor.hierarchyWidthRatio,state->editor.inspectorWidthRatio,
                    state->editor.bottomPanelHeightRatio);
                    const float viewportHeight=layout.ViewportHeight();
                    const float worldPerPixel=2.0f*state->editor.orbitDistance*
                        std::tan(gmc::math::radians(55.0f)*0.5f)/viewportHeight;
                    const float dx=cx-state->pinchCenterX,dy=cy-state->pinchCenterY;
                    state->editor.cameraTarget+=right*(-dx*worldPerPixel)+up*(dy*worldPerPixel);
                }
                state->pinchDistance=distance;state->pinchCenterX=cx;state->pinchCenterY=cy;state->gesturePointers=2;
            }else if(state->cameraGesture&&count==1&&action==AMOTION_EVENT_ACTION_MOVE&&state->gesturePointers==1){
                const float x=AMotionEvent_getX(event,0),y=AMotionEvent_getY(event,0);
                const float totalX=x-state->gestureStartX,totalY=y-state->gestureStartY;
                if(totalX*totalX+totalY*totalY>144.0f)state->cameraGestureMoved=true;
                const gmc::editor::android::AndroidEditorLayout layout(width,height,
                    state->editor.hierarchyWidthRatio,state->editor.inspectorWidthRatio,
                    state->editor.bottomPanelHeightRatio);
                const float viewportHeight=layout.ViewportHeight();
                const float orbitSensitivity=2.0f* gmc::math::pi / viewportHeight;
                state->editor.orbitYaw=std::remainder(state->editor.orbitYaw-(x-state->gestureX)*orbitSensitivity,(2.0f*gmc::math::pi));
                state->editor.orbitPitch=gmc::math::clamp(state->editor.orbitPitch+(y-state->gestureY)*orbitSensitivity,-1.50f,1.50f);
                state->editor.orbitDistance=gmc::math::clamp(state->editor.orbitDistance,1.0f,100.0f);
                state->gestureX=x;state->gestureY=y;
            }
        }else if(action==AMOTION_EVENT_ACTION_POINTER_UP){
            const int lifted=(AMotionEvent_getAction(event)&AMOTION_EVENT_ACTION_POINTER_INDEX_MASK)>>AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
            const int remaining=lifted==0?1:0;
            if(count>1){state->gestureX=AMotionEvent_getX(event,remaining);state->gestureY=AMotionEvent_getY(event,remaining);}
            state->gesturePointers=1;state->pinchDistance=0;
        }else if(action==AMOTION_EVENT_ACTION_UP||action==AMOTION_EVENT_ACTION_CANCEL){
            if(action==AMOTION_EVENT_ACTION_UP&&state->cameraGesture&&!state->cameraGestureMoved&&state->gesturePointers==1){
                SelectEntityAtScreen(*state,AMotionEvent_getX(event,0),AMotionEvent_getY(event,0),width,height);
            }
            state->cameraGesture=false;state->cameraGestureMoved=false;state->gesturePointers=0;state->pinchDistance=0;
        }
    }
    return imguiHandled ? 1 : 0;
}
}

void android_main(android_app* app) {
    app_dummy();
    State state;
    gState=&state;
    state.engine = std::make_unique<gmc::Engine>(state.application);
    if(state.audioDevice.Start())gmc::Log::Write(gmc::LogLevel::Info,"Android audio output device started.");
    else gmc::Log::Write(gmc::LogLevel::Warning,"Android audio output device could not be started.");
    state.scenePath = std::string(app->activity->internalDataPath) + "/GMC_MainScene.gmc";
    state.projectPath = std::string(app->activity->internalDataPath) + "/GMC_Project.gmcproj";
    state.projectScanRoot = std::string(app->activity->internalDataPath) + "/Projects";
    state.assetManager = app->activity->assetManager;

    gmc::scene::ProjectData project;
    const bool loadedProject=gmc::scene::ProjectSerializer::Load(project,state.projectPath)&&
                             gmc::scene::SceneSerializer::Load(state.world,project.startupScene);
    if(loadedProject){
        state.existingProjectLoaded=true;
        state.scenePath=project.startupScene;
        const auto entities=state.world.Entities().Entities();
        if(!entities.empty())state.editor.selected=entities.front();
        state.editor.status="Project restored";
        ReloadSceneAssets(state);
    }else{
        // Start with a genuinely empty scene. Primitive meshes are created only
        // when the user explicitly chooses an Add command.
        state.editor.selected = {};
        state.editor.selection.clear();
        state.editor.status = "Empty scene — import a model or add an object";
    }

    app->userData = &state;
    app->onAppCmd = HandleCommand;
    app->onInputEvent = HandleInput;
    gmc::Log::Write(gmc::LogLevel::Info, "GMC Android Editor starting.");

    // A failed EGL/GL initialization must not put the native activity into
    // an infinite blocking poll. Android may deliver INIT_WINDOW only once,
    // so retry renderer + ImGui startup with a short backoff while a window
    // exists. This also keeps lifecycle/input events responsive during recovery.
    auto nextRendererRetry = std::chrono::steady_clock::now();
    while (!app->destroyRequested) {
        int events = 0;
        android_poll_source* source = nullptr;
        const int pollTimeout = state.ready ? 0 : (app->window ? 100 : -1);
        while (ALooper_pollOnce(pollTimeout, nullptr, &events,
                                reinterpret_cast<void**>(&source)) >= 0) {
            if (source) source->process(app, source);
            if (app->destroyRequested) break;
        }

        if (!app->destroyRequested && app->window && !state.ready &&
            std::chrono::steady_clock::now() >= nextRendererRetry) {
            gmc::Log::Write(gmc::LogLevel::Warning,
                "Android renderer is not ready; retrying EGL and editor initialization.");
            HandleCommand(app, APP_CMD_INIT_WINDOW);
            nextRendererRetry = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        }

        if (state.ready && !app->destroyRequested) {
            std::string importedPath, importedTexturePath, importedProjectPath;
            { std::lock_guard<std::mutex> lock(state.importMutex); importedPath.swap(state.pendingModelPath); importedTexturePath.swap(state.pendingTexturePath); importedProjectPath.swap(state.pendingProjectPath); }
            if(!importedProjectPath.empty()){
                gmc::scene::ProjectData openedProject;
                if(gmc::scene::ProjectSerializer::Load(openedProject,importedProjectPath) &&
                   gmc::scene::SceneSerializer::Load(state.world,openedProject.startupScene)){
                    state.skeletalPreviews.clear();
                    state.projectPath=importedProjectPath;
                    state.scenePath=openedProject.startupScene;
                    state.existingProjectLoaded=true;
                    state.showProjectLauncher=false;
                    state.editor.selected={};state.editor.selection.clear();
                    const auto entities=state.world.Entities().Entities();
                    if(!entities.empty()){state.editor.selected=entities.front();state.editor.selection={entities.front()};}
                    state.editor.status="Project opened: "+openedProject.name;
                    ReloadSceneAssets(state);
                }else state.editor.status="Could not open project: check its project and startup scene files";
            }
            try {
            if(!importedTexturePath.empty()){
                auto texture=LoadRgbaTextureFile(importedTexturePath);
                if(texture){
                    std::string persistentTexturePath=importedTexturePath;
                    if(state.existingProjectLoaded&&!state.projectPath.empty()){
                        const auto textureDirectory=std::filesystem::path(state.projectPath).parent_path()/"Assets"/"Textures";
                        std::error_code copyError;
                        std::filesystem::create_directories(textureDirectory,copyError);
                        const auto source=std::filesystem::path(importedTexturePath);
                        const auto destination=textureDirectory/source.filename();
                        if(!copyError)std::filesystem::copy_file(source,destination,
                            std::filesystem::copy_options::overwrite_existing,copyError);
                        if(!copyError)persistentTexturePath=destination.string();
                        else state.editor.status="Texture loaded, but project copy failed: "+copyError.message();
                    }
                    auto entity=state.editor.selected;
                    if(!state.world.Entities().Valid(entity)||!state.world.Entities().Has<gmc::scene::MeshRendererComponent>(entity)){
                        entity=state.world.CreateEntity("Textured Object");
                        gmc::scene::MeshRendererComponent texturedMesh;
                        texturedMesh.meshData=std::make_shared<gmc::graphics::MeshData>(gmc::graphics::MeshFactory::Cube());
                        state.world.Entities().Add<gmc::scene::MeshRendererComponent>(entity,std::move(texturedMesh));
                    }
                    auto* component=state.world.Entities().Get<gmc::scene::MeshRendererComponent>(entity);
                    component->albedoTexture=std::move(texture);
                    component->texturePath=persistentTexturePath;
                    state.editor.selected=entity;
                    if(state.editor.status.find("project copy failed")==std::string::npos)
                        state.editor.status="Texture imported and saved into project Assets/Textures";
                }else state.editor.status="Texture import failed: unsupported, corrupt, or larger than 64 MiB";
            }
            if(!importedPath.empty()){
                // Keep imported models inside the active GMC project so scene
                // references survive when the original Downloads/temporary file
                // is moved or deleted. GLB embeds its textures, so a single-file
                // copy preserves this Corvette asset without sidecar handling.
                std::string modelPath=importedPath;
                if(state.existingProjectLoaded&&!state.projectPath.empty()){
                    std::error_code copyError;
                    const auto assetDirectory=std::filesystem::path(state.projectPath).parent_path()/"Assets"/"Models";
                    std::filesystem::create_directories(assetDirectory,copyError);
                    if(!copyError){
                        const auto source=std::filesystem::path(importedPath);
                        auto destination=assetDirectory/source.filename();
                        if(std::filesystem::equivalent(source,destination,copyError))copyError.clear();
                        else{
                            copyError.clear();
                            if(std::filesystem::exists(destination,copyError)){
                                copyError.clear();
                                const auto stem=source.stem().string();
                                const auto ext=source.extension().string();
                                std::uint32_t suffix=1;
                                do{
                                    destination=assetDirectory/(stem+"_"+std::to_string(suffix++)+ext);
                                    copyError.clear();
                                }while(std::filesystem::exists(destination,copyError)&&!copyError);
                            }
                            if(!copyError){
                                std::filesystem::copy_file(source,destination,
                                    std::filesystem::copy_options::skip_existing,copyError);
                                if(!copyError)modelPath=destination.string();
                            }
                        }
                    }
                    if(copyError)state.editor.status="Could not copy model into project Assets/Models: "+copyError.message();
                }
                std::error_code modelSizeError;
                const auto modelBytes=std::filesystem::file_size(modelPath,modelSizeError);
                if(modelSizeError||modelBytes==0){
                    state.editor.status=modelSizeError?"Cannot read selected model file size":"Selected model file is empty";
                }else{
                auto mesh=std::make_shared<gmc::graphics::MeshData>();
                std::string extension=std::filesystem::path(modelPath).extension().string();
                std::transform(extension.begin(),extension.end(),extension.begin(),
                    [](unsigned char c){return static_cast<char>(std::tolower(c));});
                bool imported=false;
                std::string importError;
                std::size_t triangleCount=0;
                gmc::assets::GltfImporter::Result gltfResult;
                if(extension==".obj"){
                    const auto result=gmc::assets::ObjImporter::Load(modelPath,*mesh);
                    imported=result.success;importError=result.error;triangleCount=result.triangles;
                }else if(extension==".stl"){
                    const auto result=gmc::assets::StlImporter::Load(modelPath,*mesh);
                    imported=result.success;importError=result.error;triangleCount=result.triangles;
                }else if(extension==".ply"){
                    const auto result=gmc::assets::PlyImporter::Load(modelPath,*mesh);
                    imported=result.success;importError=result.error;triangleCount=result.triangles;
                }else if(extension==".gltf"||extension==".glb"){
                    gltfResult=gmc::assets::GltfImporter::Load(modelPath,*mesh);
                    imported=gltfResult.success;importError=gltfResult.error;triangleCount=gltfResult.triangles;
                }else importError="Unsupported model format (supported: OBJ, STL, PLY, glTF, GLB)";
                if(imported){
                    auto entity=state.editor.selected;
                    if(!state.world.Entities().Valid(entity)||!state.world.Entities().Has<gmc::scene::MeshRendererComponent>(entity)){
                        entity=state.world.CreateEntity("Imported Model");
                        state.world.Entities().Add<gmc::scene::MeshRendererComponent>(entity);
                    }
                    auto* component=state.world.Entities().Get<gmc::scene::MeshRendererComponent>(entity);
                    component->meshData=std::move(mesh);component->assetPath=modelPath;
                    if((extension==".gltf"||extension==".glb")&&gltfResult.hasMaterial){
                        component->color=gltfResult.baseColor;
                        component->roughness=gltfResult.roughness;
                        component->metallic=gltfResult.metallic;
                        if(gltfResult.albedoTexture){
                            component->albedoTexture=gltfResult.albedoTexture;
                            component->texturePath=gltfResult.albedoTexturePath;
                        }else if(!gltfResult.albedoTexturePath.empty()){
                            component->texturePath=gltfResult.albedoTexturePath;
                            component->albedoTexture=LoadRgbaTextureFile(component->texturePath);
                        }
                    }
                    // Start the first imported glTF skeletal clip as an editor preview.
                    // The same joint palette is consumed by the Android GLES skinning shader.
                    std::erase_if(state.skeletalPreviews,[&](const SkeletalPreview& preview){
                        return preview.entity==entity;
                    });
                    component->jointMatrices.reset();
                    if(!component->meshData->skeleton.joints.empty() &&
                       !component->meshData->animations.empty()){
                        SkeletalPreview preview;
                        preview.entity=entity;
                        if(preview.player.Play(*component->meshData,0,true)){
                            preview.palette=std::make_shared<std::vector<gmc::math::Mat4>>(
                                preview.player.JointMatrices());
                            component->jointMatrices=preview.palette;
                            state.skeletalPreviews.push_back(std::move(preview));
                        }
                    }
                    state.editor.selected=entity;
                    state.editor.status="Imported "+extension+": "+std::to_string(triangleCount)+
                        " triangles"+(component->jointMatrices?" | skeletal animation preview playing":"");
                } else state.editor.status="Model import failed: "+importError;
                }
            }
            ReloadSceneAssets(state);
            } catch (...) {
                state.editor.status="Import stopped safely: the selected asset is too large, unsupported, or could not be processed.";
                gmc::Log::Write(gmc::LogLevel::Error,"Asset import/reload failed; editor loop recovered without terminating.");
            }
            const auto frameTime=state.engine->Tick();
            if (frameTime.deltaSeconds > 0.0 && state.editor.animationPlayer.IsPlaying())
                state.editor.animationPlayer.Update(state.world, static_cast<float>(std::min(frameTime.deltaSeconds, 0.1)));

            // Build the physics world once when Play begins, preserving body
            // velocities across frames. Scene components remain the source of
            // authored mass, collider, gravity and material settings.
            if (state.editor.playing && !state.physicsWasPlaying) {
                state.physicsWorld.Clear();
                state.physicsBindings.clear();
                for (const auto entity : state.world.Entities().Entities()) {
                    const auto* component = state.world.Entities().Get<gmc::scene::PhysicsBodyComponent>(entity);
                    const auto* transform = state.world.Entities().Get<gmc::scene::TransformComponent>(entity);
                    if (!component || !component->enabled || !transform) continue;
                    gmc::physics::Body body;
                    body.isStatic = component->isStatic;
                    body.inverseMass = component->isStatic ? 0.0f : 1.0f / std::max(0.01f, component->mass);
                    body.restitution = component->restitution;
                    body.friction = component->friction;
                    body.linearDamping = component->linearDamping;
                    body.useGravity = component->useGravity;
                    const auto half = component->halfExtents;
                    gmc::physics::Collider collider;
                    collider.localBounds = {{-half.x,-half.y,-half.z},{half.x,half.y,half.z}};
                    const auto bodyIndex = state.physicsWorld.BodyCount();
                    state.physicsWorld.AddBody({transform->value.position, body, collider});
                    state.physicsBindings.emplace_back(entity, bodyIndex);
                }
                state.physicsWasPlaying = true;
            } else if (!state.editor.playing && state.physicsWasPlaying) {
                state.physicsWorld.Clear();
                state.physicsBindings.clear();
                state.physicsWasPlaying = false;
            }

            if (state.editor.playing && !state.editor.paused && frameTime.deltaSeconds > 0.0 &&
                state.physicsWorld.BodyCount() > 0) {
                state.physicsWorld.Step(static_cast<float>(std::min(frameTime.deltaSeconds, 0.25)));
                const auto& bodies = state.physicsWorld.Bodies();
                for (const auto& [entity, bodyIndex] : state.physicsBindings) {
                    if (bodyIndex >= bodies.size()) continue;
                    if (auto* transform = state.world.Entities().Get<gmc::scene::TransformComponent>(entity))
                        transform->value.position = bodies[bodyIndex].position;
                }
            }

            SyncSceneAudio(state);
            for(auto it=state.skeletalPreviews.begin();it!=state.skeletalPreviews.end();){
                if(!state.world.Entities().Valid(it->entity) ||
                   !state.world.Entities().Has<gmc::scene::MeshRendererComponent>(it->entity)){
                    it=state.skeletalPreviews.erase(it);
                    continue;
                }
                if(frameTime.deltaSeconds>0.0)
                    it->player.Update(static_cast<float>(std::min(frameTime.deltaSeconds,0.1)));
                if(it->palette)*it->palette=it->player.JointMatrices();
                ++it;
            }
            const float cp = std::cos(state.editor.orbitPitch);
            const gmc::math::Vec3 cameraOffset{
                std::sin(state.editor.orbitYaw) * cp * state.editor.orbitDistance,
                std::sin(state.editor.orbitPitch) * state.editor.orbitDistance,
                std::cos(state.editor.orbitYaw) * cp * state.editor.orbitDistance
            };
            state.renderer.SetCamera(state.editor.cameraTarget + cameraOffset, state.editor.cameraTarget);
            state.renderer.SetLighting(state.editor.ambientLight, state.editor.directionalLight,
                                       state.editor.lightDirection);
            state.renderer.SetEnvironmentLighting(state.editor.environmentColor,state.editor.environmentGroundColor,state.editor.environmentIntensity);
            const int displayWidth = ANativeWindow_getWidth(app->window);
            const int displayHeight = ANativeWindow_getHeight(app->window);
            // Render only inside the responsive Scene View, exactly matching UI and touch geometry.
            const gmc::editor::android::AndroidEditorLayout layout(
                static_cast<float>(displayWidth),static_cast<float>(displayHeight),
                state.editor.hierarchyWidthRatio,state.editor.inspectorWidthRatio,
                state.editor.bottomPanelHeightRatio);
            const int viewportLeft=static_cast<int>(layout.viewportLeft);
            const int viewportTop=static_cast<int>(layout.viewportTop);
            const int viewportBottom=static_cast<int>(layout.viewportBottom);
            const int viewportHeight=std::max(1,viewportBottom-viewportTop);
            state.renderer.SetSceneViewport(viewportLeft,displayHeight-viewportBottom,
                std::max(1,static_cast<int>(layout.ViewportWidth())),viewportHeight);
            std::array<gmc::graphics::SpotLight,4> sceneSpotLights{};
            std::size_t sceneSpotLightCount=0;
            for(const auto lightEntity:state.world.Entities().Entities()){
                const auto* light=state.world.Entities().Get<gmc::scene::SpotLightComponent>(lightEntity);
                if(!light||!light->enabled||sceneSpotLightCount>=sceneSpotLights.size())continue;
                const auto world=state.world.WorldMatrix(lightEntity);
                auto& out=sceneSpotLights[sceneSpotLightCount++];
                out.position={world.data[12],world.data[13],world.data[14]};
                out.direction=gmc::math::Vec3{-world.data[8],-world.data[9],-world.data[10]}.normalized();
                if(out.direction.lengthSquared()<=gmc::math::epsilon)out.direction=light->direction.normalized();
                out.color=light->color;out.intensity=light->intensity;out.range=light->range;
                out.innerCos=std::cos(gmc::math::radians(light->innerAngleDegrees));
                out.outerCos=std::cos(gmc::math::radians(light->outerAngleDegrees));
            }
            state.renderer.SetSpotLights(sceneSpotLights.data(),sceneSpotLightCount);
            state.renderer.SetShadowsEnabled(state.editor.shadowsEnabled);
            gmc::graphics::Camera2D camera2D;
            camera2D.viewportSize={layout.ViewportWidth(),layout.ViewportHeight()};
            state.renderer.SetCamera2D(camera2D);
            state.renderer.BeginFrame({0.30f, 0.48f, 0.68f, 1.0f});
            for (const auto entity : state.world.Entities().Entities()) {
                const auto* mesh = state.world.Entities().Get<gmc::scene::MeshRendererComponent>(entity);
                if (!mesh || !mesh->visible) continue;
                gmc::graphics::RenderItem item;
                item.model = state.world.WorldMatrix(entity);
                item.color = mesh->color;
                item.mesh = mesh->meshData.get();
                item.albedoTexture = mesh->albedoTexture.get();
                item.roughness = mesh->roughness;
                item.metallic = mesh->metallic;
                item.jointMatrices = mesh->jointMatrices && !mesh->jointMatrices->empty()
                    ? mesh->jointMatrices->data() : nullptr;
                item.jointMatrixCount = mesh->jointMatrices
                    ? static_cast<std::uint32_t>(mesh->jointMatrices->size()) : 0u;
                state.renderer.Submit(item);
            }
            // Submit scene sprites after the 3D actors. Parent transforms are
            // resolved through WorldMatrix so 2D children follow their hierarchy.
            for(const auto entity:state.world.Entities().Entities()){
                auto* spriteComponent=state.world.Entities().Get<gmc::scene::SpriteRendererComponent>(entity);
                if(!spriteComponent||!spriteComponent->sprite.visible)continue;
                if(!spriteComponent->texture&&!spriteComponent->texturePath.empty())
                    spriteComponent->texture=LoadRgbaTextureFile(spriteComponent->texturePath);
                if(!spriteComponent->texture)continue;
                const auto world=state.world.WorldMatrix(entity);
                auto sprite=spriteComponent->sprite;
                const float scaleX=std::sqrt(world.data[0]*world.data[0]+world.data[1]*world.data[1]+world.data[2]*world.data[2]);
                const float scaleY=std::sqrt(world.data[4]*world.data[4]+world.data[5]*world.data[5]+world.data[6]*world.data[6]);
                sprite.size.x*=scaleX;sprite.size.y*=scaleY;
                sprite.rotationRadians+=std::atan2(world.data[1],world.data[0]);
                gmc::graphics::SpriteRenderItem spriteItem;
                spriteItem.sprite=std::move(sprite);
                spriteItem.position={world.data[12],world.data[13]};
                spriteItem.texture=spriteComponent->texture.get();
                state.renderer.SubmitSprite(spriteItem);
            }
            state.renderer.EndFrame();

            if (state.uiReady) {
                ImGui_ImplOpenGL3_NewFrame();
                ImGui_ImplAndroid_NewFrame();
                ImGui::NewFrame();
                if(state.showProjectLauncher){
                    ImGuiIO& io=ImGui::GetIO();
                    ImGui::SetNextWindowPos(ImVec2(0,0),ImGuiCond_Always);
                    ImGui::SetNextWindowSize(io.DisplaySize,ImGuiCond_Always);
                    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(18,12));
                    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(10,9));
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(12,10));
                    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);
                    ImGui::PushStyleColor(ImGuiCol_WindowBg,ImVec4(0.055f,0.067f,0.086f,1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(0.075f,0.088f,0.108f,1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0.12f,0.22f,0.34f,1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(0.16f,0.34f,0.52f,1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(0.10f,0.42f,0.70f,1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Header,ImVec4(0.10f,0.28f,0.44f,1.0f));
                    ImGui::Begin("GMC Project Manager",nullptr,ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoTitleBar);
                    ImGui::SetWindowFontScale(1.60f);
                    const float width=ImGui::GetContentRegionAvail().x;
                    const float height=ImGui::GetContentRegionAvail().y;
                    auto scanProjects=[&](){
                        state.discoveredProjects.clear();
                        std::error_code scanError;
                        const std::filesystem::path root(state.projectScanRoot);
                        const std::filesystem::path legacyProject=std::filesystem::path(app->activity->internalDataPath)/"GMC_Project.gmcproj";
                        if(std::filesystem::is_regular_file(legacyProject,scanError))
                            state.discoveredProjects.push_back(legacyProject.string());
                        scanError.clear();
                        if(std::filesystem::exists(root,scanError)){
                            for(std::filesystem::recursive_directory_iterator it(root,std::filesystem::directory_options::skip_permission_denied,scanError),end;
                                !scanError&&it!=end;it.increment(scanError)){
                                if(it.depth()>4){it.disable_recursion_pending();continue;}
                                if(it->is_symlink(scanError)||scanError){scanError.clear();continue;}
                                if(it->is_regular_file(scanError)&&!scanError&&it->path().extension()==".gmcproj")
                                    state.discoveredProjects.push_back(it->path().string());
                            }
                        }
                        if(state.existingProjectLoaded)state.discoveredProjects.push_back(state.projectPath);
                        std::sort(state.discoveredProjects.begin(),state.discoveredProjects.end());
                        state.discoveredProjects.erase(std::unique(state.discoveredProjects.begin(),state.discoveredProjects.end()),state.discoveredProjects.end());
                        state.projectScanCompleted=true;
                    };
                    if(!state.projectScanCompleted)scanProjects();
                    ImGui::TextColored(ImVec4(0.34f,0.68f,0.96f,1),"GMC");
                    ImGui::SameLine();ImGui::TextUnformatted("GAME ENGINE");
                    ImGui::SameLine();ImGui::TextDisabled("  /  PROJECT HUB");
                    ImGui::SameLine(width*0.39f);
                    if(ImGui::Selectable("  PROJECTS  ",!state.launcherAssetStore&&!state.launcherSettings,ImGuiSelectableFlags_None,ImVec2(130,38))){state.launcherAssetStore=false;state.launcherSettings=false;}
                    ImGui::SameLine();
                    if(ImGui::Selectable("  ASSET LIBRARY  ",state.launcherAssetStore,ImGuiSelectableFlags_None,ImVec2(165,38))){state.launcherAssetStore=true;state.launcherSettings=false;}
                    ImGui::SameLine(width-95);
                    if(ImGui::Selectable("SETTINGS",state.launcherSettings,ImGuiSelectableFlags_None,ImVec2(105,38))){state.launcherSettings=true;state.launcherAssetStore=false;}
                    ImGui::Separator();
                    if(state.launcherSettings){
                        ImGui::Spacing();ImGui::TextUnformatted("PROJECT MANAGER SETTINGS");
                        ImGui::TextWrapped("GMC Engine project manager settings will appear here.");
                    }else if(state.launcherAssetStore){
                        ImGui::Spacing();ImGui::TextUnformatted("ASSET LIBRARY");
                        ImGui::TextWrapped("Import your existing models, textures and audio through the project editor. Online asset-store integration is not available yet.");
                    }else{
                        if(ImGui::Button("+ CREATE",ImVec2(135,44)))state.showCreateProjectDialog=true;
                        ImGui::SameLine();
                        if(ImGui::Button("IMPORT EXISTING PROJECT",ImVec2(205,44)))state.requestProjectOpen=true;
                        ImGui::SameLine();
                        if(ImGui::Button("SCAN PROJECTS",ImVec2(145,44))){
                            state.projectScanCompleted=false;
                            scanProjects();
                            state.editor.status="Project scan found "+std::to_string(state.discoveredProjects.size())+" GMC project(s).";
                        }
                        ImGui::SameLine();
                        ImGui::SetNextItemWidth(std::max(150.0f,width-720.0f));
                        ImGui::InputTextWithHint("##project_filter","Filter Projects",state.projectFilter,sizeof(state.projectFilter));
                        if(ImGui::IsItemActivated())LaunchTextEntry(app,1,state.projectFilter);
                        ImGui::SameLine();ImGui::TextUnformatted("Sort:");ImGui::SameLine();
                        ImGui::SetNextItemWidth(145);
                        static int sortMode=0;
                        const char* sortNames[]={"Last Edited","Name","Path"};
                        ImGui::Combo("##project_sort",&sortMode,sortNames,3);
                        ImGui::Spacing();
                        const float actionsWidth=std::clamp(width*0.19f,230.0f,285.0f);
                        const float listWidth=std::max(260.0f,width-actionsWidth-12.0f);
                        ImGui::BeginChild("##project_list",ImVec2(listWidth,std::max(120.0f,height-118.0f)),true);
                        const std::string currentPath=state.existingProjectLoaded?state.projectPath:std::string();
                        bool anyVisible=false;
                        auto drawProjectRow=[&](const std::string& path,bool current){
                            const std::string label=std::filesystem::path(path).stem().string();
                            if(state.projectFilter[0]!='\0'&&label.find(state.projectFilter)==std::string::npos&&path.find(state.projectFilter)==std::string::npos)return;
                            anyVisible=true;
                            ImGui::PushID(path.c_str());
                            const bool selected=state.selectedProjectPath==path||(state.selectedProjectPath.empty()&&current);
                            if(ImGui::Selectable("##project_row",selected,ImGuiSelectableFlags_AllowDoubleClick,ImVec2(0,122))){
                                state.selectedProjectPath=path;
                                if(ImGui::IsMouseDoubleClicked(0)&&current)state.showProjectLauncher=false;
                            }
                            const ImVec2 rowMin=ImGui::GetItemRectMin();
                            const ImVec2 rowMax=ImGui::GetItemRectMax();
                            ImDrawList* rowDraw=ImGui::GetWindowDrawList();
                            rowDraw->AddRectFilled(rowMin,rowMax,selected?IM_COL32(28,61,91,255):IM_COL32(24,31,41,255),7.0f);
                            rowDraw->AddRect(rowMin,rowMax,selected?IM_COL32(54,137,207,255):IM_COL32(47,60,76,255),7.0f,0,1.2f);
                            const ImVec2 iconMin(rowMin.x+14.0f,rowMin.y+13.0f);
                            const ImVec2 iconMax(iconMin.x+88.0f,iconMin.y+88.0f);
                            rowDraw->AddRectFilled(iconMin,iconMax,IM_COL32(32,83,132,255),12.0f);
                            rowDraw->AddRect(iconMin,iconMax,IM_COL32(82,151,211,255),12.0f,0,2.0f);
                            rowDraw->AddText(ImGui::GetFont(),ImGui::GetFontSize()*1.65f,ImVec2(iconMin.x+27.0f,iconMin.y+17.0f),IM_COL32(245,249,255,255),"G");
                            const ImVec2 textPos(rowMin.x+122.0f,rowMin.y+19.0f);
                            rowDraw->AddText(ImGui::GetFont(),ImGui::GetFontSize()*1.35f,textPos,IM_COL32(245,247,250,255),label.c_str());
                            rowDraw->AddText(ImGui::GetFont(),ImGui::GetFontSize()*0.95f,ImVec2(textPos.x,textPos.y+35.0f),IM_COL32(157,166,178,255),path.c_str());
                            rowDraw->AddText(ImGui::GetFont(),ImGui::GetFontSize()*0.82f,ImVec2(textPos.x,textPos.y+65.0f),IM_COL32(105,174,226,255),current?"CURRENT PROJECT":"GMC PROJECT");
                            ImGui::PopID();
                        };
                        if(state.existingProjectLoaded)drawProjectRow(currentPath,true);
                        for(const auto& path:state.discoveredProjects)if(path!=currentPath)drawProjectRow(path,false);
                        if(!anyVisible){
                            const float emptyW=ImGui::GetContentRegionAvail().x;
                            ImGui::Dummy(ImVec2(1.0f,36.0f));
                            ImGui::SetCursorPosX(std::max(18.0f,(emptyW-520.0f)*0.5f));
                            ImGui::TextColored(ImVec4(0.32f,0.66f,0.95f,1.0f),"G M C   /   PROJECT HUB");
                            ImGui::SetCursorPosX(std::max(18.0f,(emptyW-520.0f)*0.5f));
                            ImGui::Text(state.discoveredProjects.empty()&&!state.existingProjectLoaded?"Welcome to GMC Engine":"No projects match your search");
                            ImGui::SetCursorPosX(std::max(18.0f,(emptyW-520.0f)*0.5f));
                            ImGui::TextDisabled(state.discoveredProjects.empty()&&!state.existingProjectLoaded?
                                "Create a new project or import an existing GMC project to get started.":
                                "Try another project name or clear the filter.");
                            ImGui::SetCursorPosX(std::max(18.0f,(emptyW-520.0f)*0.5f));
                            if(state.discoveredProjects.empty()&&!state.existingProjectLoaded){
                                if(ImGui::Button("CREATE PROJECT",ImVec2(220,54)))state.showCreateProjectDialog=true;
                                ImGui::SameLine();
                                if(ImGui::Button("IMPORT PROJECT",ImVec2(220,54)))state.requestProjectOpen=true;
                            }
                        }
                        ImGui::EndChild();
                        ImGui::SameLine();
                        ImGui::BeginChild("##project_actions",ImVec2(actionsWidth,std::max(120.0f,height-118.0f)),true);
                        ImGui::TextUnformatted("PROJECT DETAILS");ImGui::Separator();
                        if(ImGui::Button("OPEN IN EDITOR",ImVec2(-1,52))){
                            const std::string target=state.selectedProjectPath.empty()?state.projectPath:state.selectedProjectPath;
                            if(!target.empty()&&target==state.projectPath&&state.existingProjectLoaded)state.showProjectLauncher=false;
                            else if(!target.empty()){std::lock_guard<std::mutex> lock(state.importMutex);state.pendingProjectPath=target;}
                        }
                        if(ImGui::Button("RUN PROJECT",ImVec2(-1,52)))state.editor.status="Open the project in Edit before running it.";
                        if(ImGui::Button("RENAME",ImVec2(-1,52)))state.editor.status="Rename is not available yet.";
                        if(ImGui::Button("DUPLICATE",ImVec2(-1,52)))state.editor.status="Project duplication is not available yet.";
                        if(ImGui::Button("REMOVE",ImVec2(-1,52)))state.editor.status="No project was removed.";
                        ImGui::EndChild();
                    }
                    ImGui::Separator();
                    ImGui::TextDisabled("GMC Engine | Existing projects");

                    ImGui::End();
                    if(state.showCreateProjectDialog){
                        ImGui::SetNextWindowSize(ImVec2(480,330),ImGuiCond_Appearing);
                        if(ImGui::Begin("Create New GMC Project",&state.showCreateProjectDialog,ImGuiWindowFlags_NoCollapse)){
                            ImGui::TextUnformatted("Create a project in GMC Engine");
                            ImGui::Spacing();
                            ImGui::TextUnformatted("Project Name");
                            ImGui::SetNextItemWidth(-1);
                            ImGui::InputText("##new_project_name",state.newProjectName,sizeof(state.newProjectName));
                            if(ImGui::IsItemActivated())LaunchTextEntry(app,2,state.newProjectName);
                            ImGui::Spacing();
                            ImGui::TextUnformatted("Project Type");
                            ImGui::RadioButton("3D Project",&state.newProjectType,1);ImGui::SameLine();
                            ImGui::RadioButton("2D Project",&state.newProjectType,0);
                            ImGui::Spacing();
                            ImGui::TextWrapped("Location: GMC internal Projects folder. Existing projects will not be modified.");
                            if(ImGui::Button("CREATE PROJECT",ImVec2(210,48))){
                                std::string name(state.newProjectName);
                                while(!name.empty()&&(name.back()==' '||name.back()=='.'))name.pop_back();
                                const bool valid=!name.empty()&&name.size()<=80&&name.find_first_of("/\\\\:")==std::string::npos&&name!="."&&name!="..";
                                if(!valid)state.editor.status="Enter a valid project name (1-80 characters).";
                                else{
                                    std::error_code ec;
                                    const auto root=std::filesystem::path(state.projectScanRoot)/name;
                                    const auto assets=root/"Assets";
                                    const auto scenes=root/"Scenes";
                                    if(std::filesystem::exists(root,ec))state.editor.status="A project with that name already exists. Choose another name.";
                                    else if(!std::filesystem::create_directories(assets,ec)||ec)state.editor.status="Could not create project Assets folder.";
                                    else if(!std::filesystem::create_directories(scenes,ec)||ec)state.editor.status="Could not create project Scenes folder.";
                                    else{
                                        const auto scene=scenes/"Main.gmcscene";
                                        gmc::scene::World fresh(name+" Main Scene");
                                        const std::string sceneFile=scene.string();
                                        gmc::scene::ProjectData data;data.name=name;data.startupScene=sceneFile;
                                        const auto projectFile=(root/(name+".gmcproj")).string();
                                        if(gmc::scene::SceneSerializer::Save(fresh,sceneFile)&&gmc::scene::ProjectSerializer::Save(data,projectFile)){
                                            state.world=std::move(fresh);
                                            state.scenePath=sceneFile;state.projectPath=projectFile;
                                            state.existingProjectLoaded=true;state.showProjectLauncher=false;
                                            state.editor.selected={};state.editor.selection.clear();
                                            state.editor.status=state.newProjectType==0?"New 2D project created.":"New 3D project created.";
                                            state.discoveredProjects.push_back(projectFile);
                                            state.selectedProjectPath=projectFile;
                                            state.showCreateProjectDialog=false;
                                        }else state.editor.status="Project creation failed while saving project or scene.";
                                    }
                                }
                            }
                            ImGui::SameLine();
                            if(ImGui::Button("CANCEL",ImVec2(130,48)))state.showCreateProjectDialog=false;
                        }
                        ImGui::End();
                    }
                    ImGui::PopStyleColor(6);
                    ImGui::PopStyleVar(4);
                    if(state.requestProjectOpen){state.requestProjectOpen=false;LaunchProjectPicker(app);}
                }else {
                    EnsureBundledCorvette(state);
                    gmc::editor::android::DrawEditor(state.world, state.editor, state.scenePath, state.projectPath);
                }
                if(state.editor.requestStopAudioPreview) {
                    state.editor.requestStopAudioPreview=false;
                    if(state.hasAudioPreviewVoice)state.audioDevice.StopVoice(state.audioPreviewVoice);
                    state.hasAudioPreviewVoice=false;
                    state.editor.status="Audio preview stopped";
                }
                if(state.editor.requestAudioPreview) {
                    state.editor.requestAudioPreview=false;
                    if(state.hasAudioPreviewVoice)state.audioDevice.StopVoice(state.audioPreviewVoice);
                    state.hasAudioPreviewVoice=false;
                    const auto* source=state.world.Entities().Get<gmc::scene::AudioSourceComponent>(state.editor.selected);
                    if(!source||source->assetPath.empty()) {
                        state.editor.status="Set a WAV asset path before previewing";
                    } else if(!state.audioDevice.IsRunning()) {
                        state.editor.status="Audio output device is not running";
                    } else {
                        std::filesystem::path audioPath(source->assetPath);
                        if(audioPath.is_relative()&&!state.projectPath.empty())
                            audioPath=std::filesystem::path(state.projectPath).parent_path()/audioPath;
                        std::ifstream input(audioPath,std::ios::binary|std::ios::ate);
                        if(!input)state.editor.status="Could not open WAV file: "+audioPath.string();
                        else {
                            const auto size=input.tellg();
                            if(size<=0||static_cast<std::uint64_t>(size)>64ull*1024ull*1024ull) {
                                state.editor.status="WAV preview is empty or exceeds the 64 MiB safety limit";
                            } else {
                                std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
                                input.seekg(0);
                                if(!input.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()))) {
                                    state.editor.status="Could not read WAV preview";
                                } else {
                                    const auto decoded=gmc::audio::WaveDecoder::Decode(bytes);
                                    if(!decoded)state.editor.status="WAV preview decode failed: "+std::string(decoded.error);
                                    else {
                                        state.audioPreviewVoice=state.audioDevice.Play(decoded.clip,source->volume,0.0f,false);
                                        state.hasAudioPreviewVoice=true;
                                        state.editor.status="Playing WAV preview";
                                    }
                                }
                            }
                        }
                    }
                }
                if(state.editor.requestSkeletalAnimationPreview) {
                    state.editor.requestSkeletalAnimationPreview=false;
                    const auto entity=state.editor.selected;
                    auto* mesh=state.world.Entities().Get<gmc::scene::MeshRendererComponent>(entity);
                    if(mesh&&mesh->meshData&&state.editor.skeletalAnimationClipIndex<mesh->meshData->animations.size()) {
                        SkeletalPreview preview;
                        preview.entity=entity;
                        if(preview.player.Play(*mesh->meshData,state.editor.skeletalAnimationClipIndex,state.editor.skeletalAnimationLoop)) {
                            preview.palette=std::make_shared<std::vector<gmc::math::Mat4>>(preview.player.JointMatrices());
                            mesh->jointMatrices=preview.palette;
                            state.skeletalPreviews.erase(std::remove_if(state.skeletalPreviews.begin(),state.skeletalPreviews.end(),
                                [&](const SkeletalPreview& existing){return existing.entity==entity;}),state.skeletalPreviews.end());
                            state.skeletalPreviews.push_back(std::move(preview));
                            state.editor.status="Imported skeletal animation preview started";
                        } else state.editor.status="Selected skeletal animation could not be played";
                    }
                }
                if(state.editor.requestStopSkeletalAnimationPreview) {
                    state.editor.requestStopSkeletalAnimationPreview=false;
                    const auto entity=state.editor.selected;
                    state.skeletalPreviews.erase(std::remove_if(state.skeletalPreviews.begin(),state.skeletalPreviews.end(),
                        [&](const SkeletalPreview& existing){return existing.entity==entity;}),state.skeletalPreviews.end());
                    if(auto* mesh=state.world.Entities().Get<gmc::scene::MeshRendererComponent>(entity))mesh->jointMatrices.reset();
                    state.editor.status="Skeletal animation preview stopped";
                }
                if(state.editor.requestModelImport){state.editor.requestModelImport=false;LaunchModelPicker(app);}
                if(state.editor.requestTextureImport){state.editor.requestTextureImport=false;LaunchTexturePicker(app);}
                if(state.editor.resetRenderResources){state.renderer.ResetAssetCache();state.editor.resetRenderResources=false;}
                ImGui::Render();
                ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            }
            state.renderer.PresentFrame();
        }
    }

    ShutdownEditorUI(state);
    state.audioDevice.Stop();
    state.renderer.Shutdown();
    state.engine->Stop();
    gState=nullptr;
    gmc::Log::Write(gmc::LogLevel::Info, "GMC Android Editor shutdown.");
}

extern "C" JNIEXPORT void JNICALL
Java_com_gmc_engine_MainActivity_nativeOnModelPicked(JNIEnv* env,jclass,jstring pathValue){
    if(!gState||!pathValue)return;
    const char* raw=env->GetStringUTFChars(pathValue,nullptr);
    if(!raw)return;
    const std::string path(raw);
    env->ReleaseStringUTFChars(pathValue,raw);
    { std::lock_guard<std::mutex> lock(gState->importMutex); gState->pendingModelPath=path; }
}

extern "C" JNIEXPORT void JNICALL
Java_com_gmc_engine_MainActivity_nativeOnTexturePicked(JNIEnv* env,jclass,jstring pathValue){
    if(!gState||!pathValue)return;
    const char* raw=env->GetStringUTFChars(pathValue,nullptr);if(!raw)return;
    const std::string path(raw);env->ReleaseStringUTFChars(pathValue,raw);
    {std::lock_guard<std::mutex> lock(gState->importMutex);gState->pendingTexturePath=path;}
}

extern "C" JNIEXPORT void JNICALL
Java_com_gmc_engine_MainActivity_nativeOnTextEntry(JNIEnv* env,jclass,jint field,jstring value){
    if(!gState||!value)return;
    const char* raw=env->GetStringUTFChars(value,nullptr);
    if(!raw)return;
    if(field==1){
        std::snprintf(gState->projectFilter,sizeof(gState->projectFilter),"%s",raw);
    }else if(field==2){
        std::snprintf(gState->newProjectName,sizeof(gState->newProjectName),"%s",raw);
    }
    env->ReleaseStringUTFChars(value,raw);
}

extern "C" JNIEXPORT void JNICALL
Java_com_gmc_engine_MainActivity_nativeOnProjectPicked(JNIEnv* env,jclass,jstring pathValue){
    if(!gState||!pathValue)return;
    const char* raw=env->GetStringUTFChars(pathValue,nullptr);if(!raw)return;
    const std::string path(raw);env->ReleaseStringUTFChars(pathValue,raw);
    {std::lock_guard<std::mutex> lock(gState->importMutex);gState->pendingProjectPath=path;}
}
