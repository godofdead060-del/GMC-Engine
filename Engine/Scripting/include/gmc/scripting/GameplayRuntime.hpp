#pragma once

#include "gmc/scene/World.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <utility>

namespace gmc::runtime {

enum class State { Stopped, Running, Paused };

struct RuntimeConfig {
    double fixedStepSeconds{1.0 / 60.0};
    double maximumFrameSeconds{0.25};
    std::size_t maximumSubsteps{8};
};

struct FrameReport {
    std::size_t fixedUpdates{};
    double simulatedSeconds{};
    double interpolationAlpha{};
    bool droppedExcessTime{};
};

// A small deterministic runtime host. Game systems are registered as callbacks;
// the runtime owns lifecycle, fixed-step scheduling, pause/resume and stop state.
// Rendering remains the editor/platform's responsibility.
class GameplayRuntime final {
public:
    using StartCallback = std::function<void(scene::World&)>;
    using UpdateCallback = std::function<void(scene::World&, double)>;
    using StopCallback = std::function<void(scene::World&)>;

    explicit GameplayRuntime(RuntimeConfig config = {}) : config_(config) {
        if (!std::isfinite(config_.fixedStepSeconds) || config_.fixedStepSeconds <= 0.0 ||
            !std::isfinite(config_.maximumFrameSeconds) ||
            config_.maximumFrameSeconds < config_.fixedStepSeconds ||
            config_.maximumSubsteps == 0) {
            config_ = {};
        }
    }

    void SetCallbacks(StartCallback start, UpdateCallback update, StopCallback stop = {}) {
        if (state_ == State::Stopped) {
            onStart_ = std::move(start);
            onUpdate_ = std::move(update);
            onStop_ = std::move(stop);
        }
    }

    bool Start(scene::World& world) {
        if (state_ != State::Stopped || !onUpdate_) return false;
        world_ = &world;
        accumulator_ = 0.0;
        elapsedSeconds_ = 0.0;
        state_ = State::Running;
        if (onStart_) onStart_(*world_);
        return true;
    }

    bool Pause() noexcept {
        if (state_ != State::Running) return false;
        state_ = State::Paused;
        accumulator_ = 0.0;
        return true;
    }

    bool Resume() noexcept {
        if (state_ != State::Paused || !world_) return false;
        state_ = State::Running;
        return true;
    }

    bool Stop() {
        if (state_ == State::Stopped) return false;
        if (world_ && onStop_) onStop_(*world_);
        state_ = State::Stopped;
        world_ = nullptr;
        accumulator_ = 0.0;
        elapsedSeconds_ = 0.0;
        return true;
    }

    FrameReport Tick(double frameSeconds) {
        FrameReport report{};
        if (state_ != State::Running || !world_ || !std::isfinite(frameSeconds) ||
            frameSeconds < 0.0) return report;

        const double accepted = std::min(frameSeconds, config_.maximumFrameSeconds);
        report.droppedExcessTime = frameSeconds > accepted;
        accumulator_ += accepted;

        while (accumulator_ + 1.0e-12 >= config_.fixedStepSeconds &&
               report.fixedUpdates < config_.maximumSubsteps) {
            onUpdate_(*world_, config_.fixedStepSeconds);
            accumulator_ -= config_.fixedStepSeconds;
            elapsedSeconds_ += config_.fixedStepSeconds;
            ++report.fixedUpdates;
            report.simulatedSeconds += config_.fixedStepSeconds;
        }

        if (accumulator_ >= config_.fixedStepSeconds) {
            accumulator_ = std::fmod(accumulator_, config_.fixedStepSeconds);
            report.droppedExcessTime = true;
        }
        report.interpolationAlpha = accumulator_ / config_.fixedStepSeconds;
        return report;
    }

    [[nodiscard]] State GetState() const noexcept { return state_; }
    [[nodiscard]] double ElapsedSeconds() const noexcept { return elapsedSeconds_; }
    [[nodiscard]] const RuntimeConfig& Config() const noexcept { return config_; }

private:
    RuntimeConfig config_{};
    State state_{State::Stopped};
    scene::World* world_{};
    StartCallback onStart_{};
    UpdateCallback onUpdate_{};
    StopCallback onStop_{};
    double accumulator_{};
    double elapsedSeconds_{};
};

} // namespace gmc::runtime
