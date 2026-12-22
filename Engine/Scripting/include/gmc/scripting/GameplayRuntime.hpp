#pragma once

#include "gmc/scene/World.hpp"
#include "gmc/animation/AnimationSystem.hpp"
#include "gmc/physics/PhysicsWorld.hpp"
#include "gmc/input/InputState.hpp"
#include "gmc/scripting/VisualGraph.hpp"

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <cstddef>
#include <functional>
#include <utility>
#include <vector>

namespace gmc::runtime {

enum class State { Stopped, Running, Paused };

enum class TransformChannel : std::uint8_t {
    PositionX, PositionY, PositionZ, ScaleX, ScaleY, ScaleZ
};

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

class GameplayRuntime final {
public:
    using StartCallback = std::function<void(scene::World&)>;
    using UpdateCallback = std::function<void(scene::World&, double)>;
    using StopCallback = std::function<void(scene::World&)>;

    explicit GameplayRuntime(RuntimeConfig config = {}) : config_(config) {
        if (!std::isfinite(config_.fixedStepSeconds) || config_.fixedStepSeconds <= 0.0 ||
            !std::isfinite(config_.maximumFrameSeconds) ||
            config_.maximumFrameSeconds < config_.fixedStepSeconds ||
            config_.maximumSubsteps == 0) config_ = {};
    }

    void SetCallbacks(StartCallback start, UpdateCallback update, StopCallback stop = {}) {
        if (state_ == State::Stopped) {
            onStart_ = std::move(start);
            onUpdate_ = std::move(update);
            onStop_ = std::move(stop);
        }
    }

    // Register a rigid body before Start. Its position is initialized from the
    // entity transform, then copied back to the scene after every physics step.
    bool AddPhysicsBody(scene::World& world, ecs::Entity entity, physics::Body body = {},
                        physics::Collider collider = {}) {
        if (state_ != State::Stopped || (configuredWorld_ && configuredWorld_ != &world) ||
            !world.Entities().Valid(entity)) return false;
        configuredWorld_ = &world;
        for (const auto& binding : physicsBindings_) if (binding.entity == entity) return false;
        const auto* transform = world.Entities().Get<scene::TransformComponent>(entity);
        if (!transform) return false;
        physicsWorld_.AddBody({transform->value.position, body, collider});
        physicsBindings_.push_back({entity, physicsWorld_.BodyCount() - 1});
        return true;
    }

    // Bind an entity animation clip to the runtime's fixed-step update.
    bool AddAnimation(scene::World& world, ecs::Entity entity,
                      const animation::AnimationClip& clip, bool loop = true) {
        if (state_ != State::Stopped || (configuredWorld_ && configuredWorld_ != &world) ||
            !world.Entities().Valid(entity)) return false;
        configuredWorld_ = &world;
        animation::AnimationPlayer player;
        if (!player.Play(clip, loop)) return false;
        animations_.push_back({entity, std::move(player)});
        return true;
    }

    // Bind an imported glTF skeletal clip to a mesh entity. The resulting
    // joint palette is published to the scene renderer on every fixed tick.
    bool AddSkeletalAnimation(scene::World& world, ecs::Entity entity,
                              std::size_t clipIndex, bool loop = true) {
        if (state_ != State::Stopped || (configuredWorld_ && configuredWorld_ != &world) ||
            !world.Entities().Valid(entity)) return false;
        auto* component=world.Entities().Get<scene::MeshRendererComponent>(entity);
        if (!component || !component->meshData ||
            component->meshData->skeleton.joints.size()>128) return false;
        animation::SkeletalAnimationPlayer player;
        if (!player.Play(*component->meshData,clipIndex,loop)) return false;
        component->jointMatrices=std::make_shared<std::vector<math::Mat4>>(player.JointMatrices());
        configuredWorld_=&world;
        skeletalAnimations_.push_back({entity,std::move(player),component->jointMatrices});
        return true;
    }

    // Bind a numeric visual graph output to one transform channel. The graph is
    // copied so its lifetime is independent from the editor document that created it.
    bool AddVisualGraphBinding(scene::World& world, ecs::Entity entity,
                               const scripting::VisualGraph& graph,
                               std::uint32_t outputNode, TransformChannel channel) {
        if (state_ != State::Stopped || (configuredWorld_ && configuredWorld_ != &world) ||
            !world.Entities().Valid(entity) ||
            !world.Entities().Get<scene::TransformComponent>(entity)) return false;
        float initialValue = 0.0f;
        if (!graph.Evaluate(outputNode, initialValue)) return false;
        configuredWorld_ = &world;
        graphBindings_.push_back({entity, graph, outputNode, channel});
        return true;
    }

    void QueueInput(input::Event event) { inputQueue_.Push(std::move(event)); }
    [[nodiscard]] const input::InputState& Input() const noexcept { return inputState_; }
    [[nodiscard]] physics::PhysicsWorld& Physics() noexcept { return physicsWorld_; }
    [[nodiscard]] const physics::PhysicsWorld& Physics() const noexcept { return physicsWorld_; }

    bool Start(scene::World& world) {
        if (state_ != State::Stopped || !onUpdate_ ||
            (configuredWorld_ && configuredWorld_ != &world)) return false;
        world_ = &world;
        configuredWorld_ = &world;
        accumulator_ = elapsedSeconds_ = 0.0;
        state_ = State::Running;
        if (onStart_) onStart_(world);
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
        accumulator_ = elapsedSeconds_ = 0.0;
        inputQueue_.Clear();
        inputState_.BeginFrame();
        return true;
    }

    FrameReport Tick(double frameSeconds) {
        FrameReport report{};
        if (state_ != State::Running || !world_ || !std::isfinite(frameSeconds) ||
            frameSeconds < 0.0) return report;

        inputState_.BeginFrame();
        input::Event event{};
        while (inputQueue_.Poll(event)) inputState_.Process(event);

        const double accepted = std::min(frameSeconds, config_.maximumFrameSeconds);
        report.droppedExcessTime = frameSeconds > accepted;
        accumulator_ += accepted;

        while (accumulator_ + 1.0e-12 >= config_.fixedStepSeconds &&
               report.fixedUpdates < config_.maximumSubsteps) {
            const float dt = static_cast<float>(config_.fixedStepSeconds);
            onUpdate_(*world_, config_.fixedStepSeconds);
            for (auto& binding : animations_) binding.player.Update(*world_, dt);
            for (auto& binding : skeletalAnimations_) {
                if (!world_->Entities().Valid(binding.entity)) continue;
                binding.player.Update(dt);
                if (binding.output) *binding.output=binding.player.JointMatrices();
            }
            for (const auto& binding : graphBindings_) {
                auto* transform = world_->Entities().Get<scene::TransformComponent>(binding.entity);
                if (!transform) continue;
                float value = 0.0f;
                if (!binding.graph.Evaluate(binding.outputNode, value)) continue;
                switch (binding.channel) {
                    case TransformChannel::PositionX: transform->value.position.x = value; break;
                    case TransformChannel::PositionY: transform->value.position.y = value; break;
                    case TransformChannel::PositionZ: transform->value.position.z = value; break;
                    case TransformChannel::ScaleX: transform->value.scale.x = value; break;
                    case TransformChannel::ScaleY: transform->value.scale.y = value; break;
                    case TransformChannel::ScaleZ: transform->value.scale.z = value; break;
                }
            }
            if (physicsWorld_.BodyCount() != 0) {
                physicsWorld_.Step(dt);
                const auto& bodies = physicsWorld_.Bodies();
                for (const auto& binding : physicsBindings_) {
                    if (binding.bodyIndex >= bodies.size()) continue;
                    if (auto* transform = world_->Entities().Get<scene::TransformComponent>(binding.entity))
                        transform->value.position = bodies[binding.bodyIndex].position;
                }
            }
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
    struct PhysicsBinding { ecs::Entity entity{}; std::size_t bodyIndex{}; };
    struct AnimationBinding { ecs::Entity entity{}; animation::AnimationPlayer player{}; };
    struct SkeletalAnimationBinding {
        ecs::Entity entity{};
        animation::SkeletalAnimationPlayer player{};
        std::shared_ptr<std::vector<math::Mat4>> output{};
    };
    struct GraphBinding {
        ecs::Entity entity{};
        scripting::VisualGraph graph{};
        std::uint32_t outputNode{};
        TransformChannel channel{TransformChannel::PositionX};
    };

    RuntimeConfig config_{};
    State state_{State::Stopped};
    scene::World* world_{};
    scene::World* configuredWorld_{};
    StartCallback onStart_{};
    UpdateCallback onUpdate_{};
    StopCallback onStop_{};
    double accumulator_{};
    double elapsedSeconds_{};
    physics::PhysicsWorld physicsWorld_{};
    std::vector<PhysicsBinding> physicsBindings_{};
    std::vector<AnimationBinding> animations_{};
    std::vector<SkeletalAnimationBinding> skeletalAnimations_{};
    std::vector<GraphBinding> graphBindings_{};
    input::EventQueue inputQueue_{};
    input::InputState inputState_{};
};

} // namespace gmc::runtime
