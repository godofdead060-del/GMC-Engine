#include "gmc/core/Engine.hpp"
#include "gmc/core/Log.hpp"
#include "gmc/graphics/Renderer.hpp"
#include "gmc/scene/World.hpp"
#include "gmc/scene/SceneSerializer.hpp"
#include "AndroidEglRenderer.hpp"
#include "AndroidEditorUI.hpp"
#include <imgui.h>
#include <backends/imgui_impl_android.h>
#include <backends/imgui_impl_opengl3.h>
#include <android_native_app_glue.h>
#include <memory>
#include <string>

namespace {
class GMCApplication final : public gmc::Application {
public:
    void OnStart() override { gmc::Log::Write(gmc::LogLevel::Info, "GMC application started."); }
    void OnUpdate(const gmc::FrameTime&) override {}
    void OnStop() override { gmc::Log::Write(gmc::LogLevel::Info, "GMC application stopped."); }
};

struct State {
    GMCApplication application;
    std::unique_ptr<gmc::Engine> engine;
    gmc::scene::World world{"GMC Main Scene"};
    gmc::platform::android::AndroidEglRenderer renderer;
    gmc::editor::android::EditorState editor;
    std::string scenePath;
    bool ready{false};
    bool uiReady{false};
};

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
            if (state->ready) {
                IMGUI_CHECKVERSION();
                ImGui::CreateContext();
                ImGui::GetIO().IniFilename = nullptr;
                ImGui::StyleColorsDark();
                const bool androidBackend = ImGui_ImplAndroid_Init(app->window);
                const bool glBackend = ImGui_ImplOpenGL3_Init("#version 300 es");
                state->uiReady = androidBackend && glBackend;
                if (!state->uiReady) {
                    gmc::Log::Write(gmc::LogLevel::Error, "Android editor UI backend initialization failed.");
                    if (glBackend) ImGui_ImplOpenGL3_Shutdown();
                    if (androidBackend) ImGui_ImplAndroid_Shutdown();
                    ImGui::DestroyContext();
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

int32_t HandleInput(android_app* app, AInputEvent* event) {
    auto* state = static_cast<State*>(app->userData);
    if (!state || !state->uiReady) return 0;
    return ImGui_ImplAndroid_HandleInputEvent(event) ? 1 : 0;
}
}

void android_main(android_app* app) {
    app_dummy();
    State state;
    state.engine = std::make_unique<gmc::Engine>(state.application);
    state.scenePath = std::string(app->activity->internalDataPath) + "/GMC_MainScene.gmc";

    // A starter scene is created once; the editor is the app's primary interface.
    const auto primary = state.world.CreateEntity("Main Cube");
    state.world.Entities().Add<gmc::scene::MeshRendererComponent>(
        primary, gmc::scene::MeshRendererComponent{{0.12f, 0.55f, 0.92f}, true});
    state.editor.selected = primary;

    app->userData = &state;
    app->onAppCmd = HandleCommand;
    app->onInputEvent = HandleInput;
    gmc::Log::Write(gmc::LogLevel::Info, "GMC Android Editor starting.");

    while (!app->destroyRequested) {
        int events = 0;
        android_poll_source* source = nullptr;
        while (ALooper_pollOnce(state.ready ? 0 : -1, nullptr, &events,
                                reinterpret_cast<void**>(&source)) >= 0) {
            if (source) source->process(app, source);
            if (app->destroyRequested) break;
        }

        if (state.ready && !app->destroyRequested) {
            state.engine->Tick();
            const float cp = std::cos(state.editor.orbitPitch);
            const gmc::math::Vec3 cameraOffset{
                std::sin(state.editor.orbitYaw) * cp * state.editor.orbitDistance,
                std::sin(state.editor.orbitPitch) * state.editor.orbitDistance,
                std::cos(state.editor.orbitYaw) * cp * state.editor.orbitDistance
            };
            state.renderer.SetCamera(state.editor.cameraTarget + cameraOffset, state.editor.cameraTarget);
            state.renderer.SetLighting(state.editor.ambientLight, state.editor.directionalLight,
                                       state.editor.lightDirection);
            state.renderer.BeginFrame({0.025f, 0.04f, 0.075f, 1.0f});
            for (const auto entity : state.world.Entities().Entities()) {
                const auto* mesh = state.world.Entities().Get<gmc::scene::MeshRendererComponent>(entity);
                if (!mesh || !mesh->visible) continue;
                gmc::graphics::RenderItem item;
                item.model = state.world.WorldMatrix(entity);
                item.color = mesh->color;
                item.mesh = mesh->meshData.get();
                item.roughness = mesh->roughness;
                item.metallic = mesh->metallic;
                state.renderer.Submit(item);
            }
            state.renderer.EndFrame();

            if (state.uiReady) {
                ImGui_ImplOpenGL3_NewFrame();
                ImGui_ImplAndroid_NewFrame();
                ImGui::NewFrame();
                gmc::editor::android::DrawEditor(state.world, state.editor, state.scenePath);
                ImGui::Render();
                ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            }
            state.renderer.PresentFrame();
        }
    }

    ShutdownEditorUI(state);
    state.renderer.Shutdown();
    state.engine->Stop();
    gmc::Log::Write(gmc::LogLevel::Info, "GMC Android Editor shutdown.");
}
