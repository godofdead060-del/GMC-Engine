#include "gmc/core/Engine.hpp"
#include "gmc/core/Log.hpp"
#include "gmc/graphics/Renderer.hpp"
#include "gmc/scene/World.hpp"
#include "AndroidEglRenderer.hpp"
#include <android_native_app_glue.h>
#include <memory>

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
    gmc::scene::World world{"GMC Runtime Scene"};
    gmc::platform::android::AndroidEglRenderer renderer;
    bool ready{false};
};

void HandleCommand(android_app* app, int32_t command) {
    auto* state = static_cast<State*>(app->userData);
    if (!state) return;
    switch (command) {
    case APP_CMD_INIT_WINDOW:
        if (app->window && !state->ready) {
            state->ready = state->renderer.Initialize(app->window);
            if (state->ready) state->engine->ResetClock();
        }
        break;
    case APP_CMD_TERM_WINDOW:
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
}

void android_main(android_app* app) {
    app_dummy();
    State state;
    state.engine = std::make_unique<gmc::Engine>(state.application);

    // The sample runtime scene is built from ECS entities. The renderer no longer
    // invents a rotating cube internally: every visible object is submitted by the world.
    const auto primary = state.world.CreateEntity("Primary Cube");
    state.world.Entities().Add<gmc::scene::MeshRendererComponent>(
        primary, gmc::scene::MeshRendererComponent{{0.12f, 0.55f, 0.92f}, true});

    const auto secondary = state.world.CreateEntity("Secondary Cube");
    state.world.Entities().Get<gmc::scene::TransformComponent>(secondary)->value.position = {-1.8f, 0.0f, 0.0f};
    state.world.Entities().Get<gmc::scene::TransformComponent>(secondary)->value.scale = {0.55f, 0.55f, 0.55f};
    state.world.Entities().Add<gmc::scene::MeshRendererComponent>(
        secondary, gmc::scene::MeshRendererComponent{{0.95f, 0.42f, 0.12f}, true});

    app->userData = &state;
    app->onAppCmd = HandleCommand;
    gmc::Log::Write(gmc::LogLevel::Info, "GMC Engine 1.0 starting.");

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
            state.renderer.BeginFrame({0.025f, 0.04f, 0.075f, 1.0f});
            for (const auto entity : state.world.Entities().Entities()) {
                const auto* mesh = state.world.Entities().Get<gmc::scene::MeshRendererComponent>(entity);
                if (!mesh || !mesh->visible) continue;
                gmc::graphics::RenderItem item;
                item.model = state.world.WorldMatrix(entity);
                item.color = mesh->color;
                state.renderer.Submit(item);
            }
            state.renderer.EndFrame();
        }
    }

    state.renderer.Shutdown();
    state.engine->Stop();
    gmc::Log::Write(gmc::LogLevel::Info, "GMC Engine shutdown.");
}
