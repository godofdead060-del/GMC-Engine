#include "gmc/core/Engine.hpp"
#include "gmc/core/Profiler.hpp"
#include <algorithm>
namespace gmc {
Engine::Engine(Application& app) noexcept:app_(app),previous_(Clock::now()){}
void Engine::Start(){if(running_)return;running_=true;ResetClock();app_.OnStart();}
FrameTime Engine::Tick(){
    core::Profiler::Scope profile("Engine.Tick");
    if(!running_)Start();
    const auto now=Clock::now();
    const std::chrono::duration<double> elapsed=now-previous_;previous_=now;
    const double dt=std::clamp(elapsed.count(),0.0,0.25);totalSeconds_+=dt;
    FrameTime frame{dt,frameIndex_++,totalSeconds_};app_.OnUpdate(frame);return frame;
}
void Engine::Stop(){if(!running_)return;app_.OnStop();running_=false;}
void Engine::ResetClock() noexcept{previous_=Clock::now();}
}
