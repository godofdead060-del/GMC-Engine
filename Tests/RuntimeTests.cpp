#include "gmc/scripting/GameplayRuntime.hpp"
#include "gmc/scripting/VisualGraph.hpp"

#include <cassert>
#include <cmath>

int main() {
    using namespace gmc;

    scripting::VisualGraph graph;
    assert(graph.AddNode({1, scripting::NodeType::Constant, 2.0f}));
    assert(graph.AddNode({2, scripting::NodeType::Constant, 3.0f}));
    assert(graph.AddNode({3, scripting::NodeType::Multiply, 0.0f}));
    assert(graph.Connect(1, 3));
    assert(graph.Connect(2, 3, true));
    float value = 0.0f;
    assert(graph.Evaluate(3, value) && std::abs(value - 6.0f) < 1.0e-5f);

    assert(graph.AddNode({4, scripting::NodeType::Constant, 4.0f}));
    assert(graph.AddNode({5, scripting::NodeType::Greater, 0.0f}));
    assert(graph.Connect(4, 5));
    assert(graph.Connect(2, 5, true));
    assert(graph.Evaluate(5, value) && value == 1.0f);

    assert(graph.AddNode({6, scripting::NodeType::Not, 0.0f}));
    assert(graph.Connect(2, 6));
    assert(graph.Evaluate(6, value) && value == 0.0f);
    assert(!graph.Connect(5, 5));
    assert(graph.AddNode({7, scripting::NodeType::Divide, 0.0f}));
    assert(graph.Connect(1, 7));
    assert(graph.Connect(1, 7, true));
    assert(graph.SetConstant(1, 0.0f));
    assert(!graph.Evaluate(7, value));

    graphics::MeshData materialMesh;
    materialMesh.vertices = {
        {{0,0,0},{0,0,1},{0,0}}, {{1,0,0},{0,0,1},{1,0}},
        {{0,1,0},{0,0,1},{0,1}}, {{1,1,0},{0,0,1},{1,1}}
    };
    materialMesh.indices = {0,1,2,1,3,2};
    materialMesh.materials.push_back({"Red", {1,0,0}, 0.3f, 0.0f, {}});
    materialMesh.materials.push_back({"Metal", {0.7f,0.7f,0.7f}, 0.2f, 1.0f, {}});
    materialMesh.submeshes = {{0,3,0},{3,3,1}};
    assert(materialMesh.IsValid());
    materialMesh.submeshes[1].materialIndex = 9;
    assert(!materialMesh.IsValid());

    scene::World world("Runtime test");
    const auto moving = world.CreateEntity("Physics actor");
    const auto animated = world.CreateEntity("Animated actor");
    const auto graphDriven = world.CreateEntity("Graph-driven actor");
    runtime::GameplayRuntime integrated({0.01, 0.1, 4});
    physics::Body body;
    body.useGravity = false;
    body.velocity = {1.0f, 0.0f, 0.0f};
    assert(integrated.AddPhysicsBody(world, moving, body));
    animation::AnimationClip clip;
    clip.name = "Move";
    clip.duration = 1.0f;
    animation::TransformTrack track;
    track.target = animated;
    track.keys = {
        {0.0f, {0.0f, 0.0f, 0.0f}, {}, {1.0f, 1.0f, 1.0f}},
        {1.0f, {1.0f, 0.0f, 0.0f}, {}, {1.0f, 1.0f, 1.0f}}
    };
    clip.tracks.push_back(track);
    assert(integrated.AddAnimation(world, animated, clip));
    assert(integrated.AddVisualGraphBinding(world, graphDriven, graph, 4,
        runtime::TransformChannel::PositionY));
    bool sawInput = false;
    integrated.SetCallbacks({}, [&](scene::World&, double) {
        sawInput = integrated.Input().IsKeyDown(42);
    });
    integrated.QueueInput({input::EventType::KeyDown, 42, 0.0f, 0.0f});
    assert(integrated.Start(world));
    assert(integrated.Tick(0.01).fixedUpdates == 1);
    assert(sawInput);
    const auto* physicsTransform = world.Entities().Get<scene::TransformComponent>(moving);
    const auto* animationTransform = world.Entities().Get<scene::TransformComponent>(animated);
    assert(physicsTransform && physicsTransform->value.position.x > 0.0f);
    assert(animationTransform && animationTransform->value.position.x > 0.0f);
    const auto* graphTransform = world.Entities().Get<scene::TransformComponent>(graphDriven);
    assert(graphTransform && std::abs(graphTransform->value.position.y - 4.0f) < 1.0e-5f);
    assert(integrated.Stop());

    // Imported skeletal clip -> runtime palette -> scene render component.
    const auto skinnedEntity=world.CreateEntity("Skinned actor");
    auto skinnedComponent=scene::MeshRendererComponent{};
    skinnedComponent.meshData=std::make_shared<graphics::MeshData>(graphics::MeshFactory::Cube());
    skinnedComponent.meshData->skeleton.joints.push_back({"Root",-1,{},math::Mat4::identity()});
    graphics::SkeletalAnimationClip skeletalClip;
    skeletalClip.name="Armature motion";skeletalClip.duration=1.0f;
    graphics::JointAnimationTrack skeletalTrack;skeletalTrack.jointIndex=0;
    skeletalTrack.translations={ {0.0f,{0,0,0}}, {1.0f,{0,1,0}} };
    skeletalClip.tracks.push_back(skeletalTrack);
    skinnedComponent.meshData->animations.push_back(skeletalClip);
    world.Entities().Add<scene::MeshRendererComponent>(skinnedEntity,std::move(skinnedComponent));
    runtime::GameplayRuntime skeletalRuntime({0.5,0.5,2});
    skeletalRuntime.SetCallbacks({},[](scene::World&,double){});
    assert(skeletalRuntime.AddSkeletalAnimation(world,skinnedEntity,0,false));
    assert(skeletalRuntime.Start(world));
    assert(skeletalRuntime.Tick(0.5).fixedUpdates==1);
    const auto* skinned=world.Entities().Get<scene::MeshRendererComponent>(skinnedEntity);
    assert(skinned&&skinned->jointMatrices&&skinned->jointMatrices->size()==1);
    assert(std::abs(skinned->jointMatrices->front().data[13]-0.5f)<1.0e-4f);
    assert(skeletalRuntime.Stop());

    int starts = 0, updates = 0, stops = 0;
    double updateSum = 0.0;
    runtime::GameplayRuntime game({0.01, 0.1, 4});
    game.SetCallbacks(
        [&](scene::World& w) { ++starts; w.CreateEntity("Started"); },
        [&](scene::World& w, double dt) { ++updates; updateSum += dt; w.CreateEntity("Tick"); },
        [&](scene::World&) { ++stops; });
    assert(game.GetState() == runtime::State::Stopped);
    assert(game.Start(world));
    assert(!game.Start(world));
    auto report = game.Tick(0.035);
    assert(report.fixedUpdates == 3 && updates == 3);
    assert(std::abs(report.simulatedSeconds - 0.03) < 1.0e-9);
    assert(std::abs(report.interpolationAlpha - 0.5) < 1.0e-8);
    assert(game.Pause());
    assert(game.Tick(1.0).fixedUpdates == 0);
    assert(game.Resume());
    report = game.Tick(0.25);
    assert(report.fixedUpdates == 4 && report.droppedExcessTime);
    assert(game.ElapsedSeconds() > 0.06 && updateSum > 0.06);
    assert(game.Stop());
    assert(!game.Stop());
    assert(starts == 1 && stops == 1);
    assert(game.GetState() == runtime::State::Stopped);
    return 0;
}
