#pragma once
#include <chrono>
#include <cstdint>
namespace gmc {
struct FrameTime { double deltaSeconds{0.0}; std::uint64_t frameIndex{0}; double totalSeconds{0.0}; };
class Application {
public:
    virtual ~Application() = default;
    virtual void OnStart() {}
    virtual void OnUpdate(const FrameTime&) {}
    virtual void OnStop() {}
};
class Engine final {
public:
    explicit Engine(Application& app) noexcept;
    void Start();
    FrameTime Tick();
    void Stop();
    void ResetClock() noexcept;
    [[nodiscard]] bool IsRunning() const noexcept{return running_;}
private:
    Application& app_;
    using Clock=std::chrono::steady_clock;
    Clock::time_point previous_;
    std::uint64_t frameIndex_{0};
    double totalSeconds_{0.0};
    bool running_{false};
};
}
