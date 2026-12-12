#include "gmc/core/Engine.hpp"
#include "gmc/core/Log.hpp"
#include "gmc/graphics/Renderer.hpp"
#include "AndroidEglRenderer.hpp"
#include <android_native_app_glue.h>
#include <memory>
namespace {
class GMCApplication final:public gmc::Application {
public:
    void OnStart() override {gmc::Log::Write(gmc::LogLevel::Info,"GMC application started.");}
    void OnUpdate(const gmc::FrameTime&) override {}
    void OnStop() override {gmc::Log::Write(gmc::LogLevel::Info,"GMC application stopped.");}
};
struct State { GMCApplication application;std::unique_ptr<gmc::Engine> engine;gmc::platform::android::AndroidEglRenderer renderer;bool ready{false}; };
void HandleCommand(android_app* app,int32_t command){
    auto* s=static_cast<State*>(app->userData);if(!s)return;
    switch(command){
    case APP_CMD_INIT_WINDOW:
        if(app->window&&!s->ready){s->ready=s->renderer.Initialize(app->window);if(s->ready)s->engine->ResetClock();}
        break;
    case APP_CMD_TERM_WINDOW:s->renderer.Shutdown();s->ready=false;break;
    case APP_CMD_LOST_FOCUS:s->engine->ResetClock();break;
    default:break;
    }
}
}
void android_main(android_app* app){
    app_dummy();State state;state.engine=std::make_unique<gmc::Engine>(state.application);
    app->userData=&state;app->onAppCmd=HandleCommand;
    gmc::Log::Write(gmc::LogLevel::Info,"GMC Engine 1.0 starting.");
    while(!app->destroyRequested){
        int events=0;android_poll_source* source=nullptr;
        const int timeout=state.ready?0:-1;
        while(ALooper_pollOnce(timeout,nullptr,&events,reinterpret_cast<void**>(&source))>=0){
            if(source)source->process(app,source);if(app->destroyRequested)break;
        }
        if(state.ready&&!app->destroyRequested){state.engine->Tick();state.renderer.BeginFrame({0.025f,0.04f,0.075f,1.0f});state.renderer.EndFrame();}
    }
    state.renderer.Shutdown();state.engine->Stop();
    gmc::Log::Write(gmc::LogLevel::Info,"GMC Engine shutdown.");
}
