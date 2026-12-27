#include "gmc/core/Engine.hpp"
#include "gmc/core/Log.hpp"
#include "gmc/math/Math.hpp"
#include "gmc/ecs/Registry.hpp"
#include "gmc/scene/World.hpp"
#include "gmc/physics/Collision.hpp"
#include "gmc/jobs/JobSystem.hpp"
#include "gmc/assets/AssetCatalog.hpp"
#include "gmc/input/Input.hpp"
#include "gmc/input/InputState.hpp"
#include "gmc/graphics/Camera.hpp"
#include "gmc/graphics/Renderer.hpp"
#include "gmc/graphics/Sprite2D.hpp"
#include "gmc/graphics/Mesh.hpp"
#include "gmc/graphics/TerrainTools.hpp"
#include "gmc/assets/AssetScanner.hpp"
#include "gmc/assets/ObjImporter.hpp"
#include "gmc/assets/StlImporter.hpp"
#include "gmc/assets/PlyImporter.hpp"
#include "gmc/physics/PhysicsWorld.hpp"
#include "gmc/scene/SceneSerializer.hpp"
#include "gmc/scene/ProjectSerializer.hpp"
#include "gmc/scene/ProjectManager.hpp"
#include "gmc/scene/PrefabSerializer.hpp"
#include "gmc/core/EventBus.hpp"
#include "gmc/core/Profiler.hpp"
#include "gmc/animation/AnimationSystem.hpp"
#include "gmc/audio/AudioMixer.hpp"
#include "gmc/audio/WaveDecoder.hpp"
#include "gmc/scripting/VisualGraph.hpp"
#include "gmc/plugins/PluginHost.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <atomic>
#include <cassert>
#include <cmath>
#include <thread>
struct Position{int x{},y{};};
struct App: gmc::Application{int starts=0,updates=0,stops=0;void OnStart()override{++starts;}void OnUpdate(const gmc::FrameTime& f)override{++updates;assert(f.deltaSeconds>=0&&f.deltaSeconds<=0.25);}void OnStop()override{++stops;}};
static bool near(float a,float b){return std::fabs(a-b)<1e-4f;}
int main(){
    gmc::Log::Clear();
    gmc::Log::Write(gmc::LogLevel::Warning,"runtime log test");
    const auto logSnapshot=gmc::Log::Snapshot();
    assert(logSnapshot.size()==1&&logSnapshot[0].level==gmc::LogLevel::Warning);
    assert(logSnapshot[0].message=="runtime log test");
    gmc::Log::Clear();assert(gmc::Log::Snapshot().empty());
    App app;gmc::Engine engine(app);engine.Start();auto frame=engine.Tick();engine.Stop();
    assert(app.starts==1&&app.updates==1&&app.stops==1&&frame.frameIndex==0);
    using namespace gmc::math;
    auto cross=Vec3::cross({1,0,0},{0,1,0});assert(near(cross.z,1));
    auto q=Quaternion::axisAngle({0,0,1},radians(90));auto v=q.rotate({1,0,0});assert(near(v.x,0)&&near(v.y,1));
    auto m=Mat4::translation({4,0,0})*Mat4::scale({2,2,2});assert(near(m.transformPoint({1,0,0}).x,6));
    gmc::ecs::Registry registry;auto e=registry.Create();registry.Add<Position>(e,Position{3,4});
    assert(registry.Get<Position>(e)->x==3);assert(registry.Destroy(e));assert(!registry.Valid(e));
    auto e2=registry.Create();assert(e2.index==e.index&&e2.generation!=e.generation);
    gmc::scene::World world("Test");auto entity=world.CreateEntity("Player");assert(world.Entities().Has<gmc::scene::Name>(entity));
    world.Entities().Add<gmc::scene::MeshRendererComponent>(entity, gmc::scene::MeshRendererComponent{{0.2f,0.4f,0.8f},true});
    assert(world.Entities().Get<gmc::scene::MeshRendererComponent>(entity)->visible);
    world.Entities().Get<gmc::scene::MeshRendererComponent>(entity)->assetPath = "Assets/meshes/player.obj";
    world.Entities().Get<gmc::scene::MeshRendererComponent>(entity)->roughness = 0.2f;
    world.Entities().Get<gmc::scene::MeshRendererComponent>(entity)->metallic = 0.7f;
    world.Entities().Get<gmc::scene::MeshRendererComponent>(entity)->texturePath = "Assets/textures/player.rgba";
    gmc::scene::SpriteRendererComponent spriteComponent;
    spriteComponent.sprite.size={64.0f,32.0f};
    spriteComponent.sprite.tint={120,200,255,128};
    spriteComponent.sprite.source={16.0f,8.0f,32.0f,16.0f};
    spriteComponent.sprite.sortingLayer=3;
    spriteComponent.texturePath="Assets/textures/ui.rgba";
    world.Entities().Add<gmc::scene::SpriteRendererComponent>(entity,std::move(spriteComponent));
    gmc::scene::SpotLightComponent spotLight;spotLight.intensity=24.0f;spotLight.range=28.0f;spotLight.innerAngleDegrees=16.0f;spotLight.outerAngleDegrees=27.0f;
    world.Entities().Add<gmc::scene::SpotLightComponent>(entity,spotLight);
    gmc::scene::AudioSourceComponent audioSource;
    audioSource.assetPath="Assets/Audio/ambience.wav";audioSource.volume=0.65f;
    audioSource.pitch=1.25f;audioSource.loop=true;audioSource.playOnStart=true;
    audioSource.spatial=true;audioSource.minDistance=2.0f;audioSource.maxDistance=48.0f;
    world.Entities().Add<gmc::scene::AudioSourceComponent>(entity,audioSource);
    gmc::graphics::RenderItem renderItem;renderItem.model=world.WorldMatrix(entity);renderItem.color={0.2f,0.4f,0.8f};
    assert(near(renderItem.color.y,0.4f));
    gmc::physics::Aabb a{{0,0,0},{2,2,2}},b{{1,1,1},{3,3,3}},c{{3,3,3},{4,4,4}};
    assert(a.Intersects(b));assert(!a.Intersects(c));
    gmc::assets::AssetCatalog assets;auto id=assets.Register("assets/mesh.obj","mesh");assert(assets.Find(id));assert(assets.Size()==1);
    gmc::input::EventQueue queue;queue.Push({gmc::input::EventType::TouchDown,0,0.5f,0.5f});gmc::input::Event ev{};assert(queue.Poll(ev)&&ev.type==gmc::input::EventType::TouchDown);
    std::atomic<int> completed{0};{gmc::jobs::JobSystem jobs(2);for(int i=0;i<20;i++)jobs.Submit([&]{++completed;});jobs.WaitIdle();assert(completed==20);}
    // Camera projection and view matrices.
    gmc::graphics::Camera camera;auto vp=camera.ViewProjection(16.0f/9.0f);assert(std::isfinite(vp.data[0])&&vp.data[0]>0);
    // Scene graph: parent transforms compose and cycles are rejected.
    auto parent=world.CreateEntity("Parent"),child=world.CreateEntity("Child");
    world.Entities().Get<gmc::scene::TransformComponent>(parent)->value.position={2,0,0};
    world.Entities().Get<gmc::scene::TransformComponent>(child)->value.position={0,3,0};
    assert(world.SetParent(child,parent));assert(!world.SetParent(parent,child));
    auto worldPos=world.WorldMatrix(child).transformPoint({0,0,0});assert(near(worldPos.x,2)&&near(worldPos.y,3));
    assert(world.ClearParent(child));
    // Scene persistence round trip includes hierarchy and local transforms.
    assert(world.SetParent(child,parent));
    gmc::scene::PhysicsBodyComponent rigidBody;
    rigidBody.mass=12.5f;rigidBody.restitution=0.35f;rigidBody.friction=0.72f;
    rigidBody.linearDamping=0.18f;rigidBody.halfExtents={0.8f,1.1f,0.6f};
    rigidBody.useGravity=false;rigidBody.isStatic=false;rigidBody.enabled=true;
    world.Entities().Add<gmc::scene::PhysicsBodyComponent>(entity,rigidBody);
    const std::string scenePath="gmc_test_scene.gmcscene";assert(gmc::scene::SceneSerializer::Save(world,scenePath));
    gmc::scene::World loaded;assert(gmc::scene::SceneSerializer::Load(loaded,scenePath));
    assert(loaded.GetName()==world.GetName()&&loaded.Entities().Size()==world.Entities().Size());
    const auto loadedMesh = loaded.Entities().Get<gmc::scene::MeshRendererComponent>(
        gmc::ecs::Entity{entity.index, loaded.Entities().GenerationAt(entity.index)});
    assert(loadedMesh && loadedMesh->visible);
    assert(loadedMesh->assetPath == "Assets/meshes/player.obj");
    assert(near(loadedMesh->color.z, 0.8f));
    assert(near(loadedMesh->roughness,0.2f)&&near(loadedMesh->metallic,0.7f));
    assert(loadedMesh->texturePath=="Assets/textures/player.rgba");
    const auto* loadedSprite=loaded.Entities().Get<gmc::scene::SpriteRendererComponent>(
        gmc::ecs::Entity{entity.index,loaded.Entities().GenerationAt(entity.index)});
    assert(loadedSprite&&loadedSprite->texturePath=="Assets/textures/ui.rgba");
    assert(near(loadedSprite->sprite.size.x,64.0f)&&near(loadedSprite->sprite.size.y,32.0f));
    assert(loadedSprite->sprite.tint.r==120&&loadedSprite->sprite.tint.a==128);
    assert(loadedSprite->sprite.sortingLayer==3&&near(loadedSprite->sprite.source.width,32.0f));
    const auto* loadedSpot=loaded.Entities().Get<gmc::scene::SpotLightComponent>(gmc::ecs::Entity{entity.index,loaded.Entities().GenerationAt(entity.index)});
    assert(loadedSpot&&loadedSpot->enabled&&near(loadedSpot->intensity,24.0f)&&near(loadedSpot->range,28.0f));
    assert(near(loadedSpot->innerAngleDegrees,16.0f)&&near(loadedSpot->outerAngleDegrees,27.0f));
    const auto* loadedAudio=loaded.Entities().Get<gmc::scene::AudioSourceComponent>(
        gmc::ecs::Entity{entity.index,loaded.Entities().GenerationAt(entity.index)});
    assert(loadedAudio&&loadedAudio->assetPath=="Assets/Audio/ambience.wav");
    assert(near(loadedAudio->volume,0.65f)&&near(loadedAudio->pitch,1.25f));
    assert(loadedAudio->loop&&loadedAudio->playOnStart&&loadedAudio->spatial);
    assert(near(loadedAudio->minDistance,2.0f)&&near(loadedAudio->maxDistance,48.0f));
    const auto* loadedRigidBody=loaded.Entities().Get<gmc::scene::PhysicsBodyComponent>(
        gmc::ecs::Entity{entity.index,loaded.Entities().GenerationAt(entity.index)});
    assert(loadedRigidBody&&loadedRigidBody->enabled&&!loadedRigidBody->isStatic&&!loadedRigidBody->useGravity);
    assert(near(loadedRigidBody->mass,12.5f)&&near(loadedRigidBody->restitution,0.35f));
    assert(near(loadedRigidBody->friction,0.72f)&&near(loadedRigidBody->linearDamping,0.18f));
    assert(near(loadedRigidBody->halfExtents.x,0.8f)&&near(loadedRigidBody->halfExtents.y,1.1f)&&near(loadedRigidBody->halfExtents.z,0.6f));
    const auto loadedParent=gmc::ecs::Entity{parent.index,loaded.Entities().GenerationAt(parent.index)};
    const auto loadedChild=gmc::ecs::Entity{child.index,loaded.Entities().GenerationAt(child.index)};
    assert(loaded.Entities().Has<gmc::scene::Parent>(loadedChild));
    assert(loaded.Entities().Get<gmc::scene::Parent>(loadedChild)->entity==loadedParent);
    const auto loadedWorldPos=loaded.WorldMatrix(loadedChild).transformPoint({0,0,0});
    assert(near(loadedWorldPos.x,2)&&near(loadedWorldPos.y,3));
    std::filesystem::remove(scenePath);
    const std::string projectPath="gmc_test_project.gmcproj";
    assert(gmc::scene::ProjectSerializer::Save({"Test Project",scenePath},projectPath));
    gmc::scene::ProjectData loadedProject;assert(gmc::scene::ProjectSerializer::Load(loadedProject,projectPath));
    assert(loadedProject.name=="Test Project"&&loadedProject.startupScene==scenePath);
    std::filesystem::remove(projectPath);
    const auto managedRoot=std::filesystem::temp_directory_path()/"gmc_managed_project_test";
    std::filesystem::remove_all(managedRoot);
    const auto prefabPath=(std::filesystem::temp_directory_path()/"gmc_test_prefab.gmcprefab").string();
    assert(gmc::scene::PrefabSerializer::Save(world,entity,prefabPath));
    gmc::ecs::Entity prefabInstance{};
    assert(gmc::scene::PrefabSerializer::Instantiate(world,prefabPath,prefabInstance));
    assert(world.Entities().Valid(prefabInstance));
    assert(world.Entities().Get<gmc::scene::Name>(prefabInstance)->value=="Player");
    const auto* prefabMesh=world.Entities().Get<gmc::scene::MeshRendererComponent>(prefabInstance);
    assert(prefabMesh&&prefabMesh->assetPath=="Assets/meshes/player.obj");
    std::filesystem::remove(prefabPath);
    gmc::scene::ProjectManager::OpenProject managedProject;
    assert(gmc::scene::ProjectManager::Create(managedRoot,"Sample Project",managedProject));
    assert(std::filesystem::is_directory(gmc::scene::ProjectManager::Assets(managedProject)));
    gmc::scene::ProjectManager::OpenProject reopenedProject;
    assert(gmc::scene::ProjectManager::Open(managedProject.projectFile,reopenedProject));
    assert(reopenedProject.data.name=="Sample Project"&&std::filesystem::is_regular_file(reopenedProject.startupScene));
    assert(!gmc::scene::ProjectManager::Create(managedRoot,"Sample Project",reopenedProject));
    std::filesystem::remove_all(managedRoot);
    // A malformed scene must not replace the currently loaded world.
    const auto preservedCount=loaded.Entities().Size();
    const std::string badScenePath="gmc_bad_scene.gmcscene";
    {std::ofstream bad(badScenePath);bad << "GMC_SCENE 2" << '\n' << "\"Broken\"" << '\n' << "1" << '\n' << "0 1 \"bad\" nan 0 0 0 0 0 1 1 1 1 -1" << '\n';}
    assert(!gmc::scene::SceneSerializer::Load(loaded,badScenePath));
    assert(loaded.Entities().Size()==preservedCount);
    std::filesystem::remove(badScenePath);
    // Physics integration and broadphase.
    gmc::physics::PhysicsWorld physics;gmc::physics::BodyState body;body.position={0,2,0};body.body.useGravity=true;physics.AddBody(body);physics.Step(0.1f);
    assert(physics.Bodies()[0].position.y<2.0f);
    gmc::physics::BodyState overlapping;overlapping.position={0,1.5f,0};physics.AddBody(overlapping);assert(!physics.BroadphasePairs().empty());
    // Dynamic AABB body is separated from a static body and receives a restitution impulse.
    gmc::physics::PhysicsWorld contacts;contacts.gravity={0,0,0};
    gmc::physics::BodyState wall;wall.body.isStatic=true;wall.body.inverseMass=0.0f;wall.body.useGravity=false;wall.body.restitution=1.0f;
    contacts.AddBody(wall);
    gmc::physics::BodyState moving;moving.position={0.75f,0,0};moving.body.useGravity=false;
    moving.body.velocity={-1,2,0};moving.body.restitution=1.0f;moving.body.friction=0.5f;contacts.AddBody(moving);
    assert(contacts.BroadphasePairs().size()==1);contacts.Step(0.016f);
    assert(contacts.CollisionEvents().size()==1);
    assert(contacts.CollisionEvents()[0].phase==gmc::physics::CollisionPhase::Enter);
    assert(contacts.Bodies()[1].body.velocity.x>0.9f);
    // A second step after positional separation correctly reports contact exit.
    contacts.Step(0.016f);
    assert(contacts.CollisionEvents().size()==1);
    assert(contacts.CollisionEvents()[0].phase==gmc::physics::CollisionPhase::Exit);
    // Persistent overlapping static bodies exercise the Stay transition.
    gmc::physics::PhysicsWorld persistent;
    gmc::physics::BodyState fixedA;fixedA.body.isStatic=true;fixedA.body.inverseMass=0.0f;fixedA.body.useGravity=false;
    gmc::physics::BodyState fixedB=fixedA;fixedB.position={0.25f,0,0};
    persistent.AddBody(fixedA);persistent.AddBody(fixedB);
    persistent.Step(0.016f);
    assert(persistent.CollisionEvents().size()==1);
    assert(persistent.CollisionEvents()[0].phase==gmc::physics::CollisionPhase::Enter);
    persistent.Step(0.016f);
    assert(persistent.CollisionEvents().size()==1);
    assert(persistent.CollisionEvents()[0].phase==gmc::physics::CollisionPhase::Stay);
        
    assert(contacts.Bodies()[1].body.velocity.y<1.1f); // Tangential velocity is reduced by contact friction.
    // Raycasts return the nearest AABB hit, a world-space point and a face normal.
    {
        gmc::physics::PhysicsWorld rayWorld;
        gmc::physics::BodyState farBody;farBody.position={8,0,0};rayWorld.AddBody(farBody);
        gmc::physics::BodyState nearBody;nearBody.position={5,0,0};rayWorld.AddBody(nearBody);
        gmc::physics::RaycastHit hit;
        assert(rayWorld.Raycast({0,0,0},{2,0,0},10.0f,hit));
        assert(hit.bodyIndex==1&&near(hit.distance,4.5f));
        assert(near(hit.position.x,4.5f)&&near(hit.normal.x,-1.0f));
        assert(!rayWorld.Raycast({0,4,0},{1,0,0},10.0f,hit));
        assert(!rayWorld.Raycast({0,0,0},{0,0,0},10.0f,hit));
    }
    // ASCII STL import preserves triangle geometry and computes normals.
    const std::string stlPath="gmc_test_triangle.stl";
    {std::ofstream stl(stlPath);stl<<"solid test\nfacet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendloop\nendfacet\nendsolid test\n";}
    gmc::graphics::MeshData stlMesh;
    const auto stlResult=gmc::assets::StlImporter::Load(stlPath,stlMesh);
    assert(stlResult.success&&stlResult.triangles==1&&stlMesh.IsValid());
    assert(near(stlMesh.vertices[0].normal.z,1.0f));
    std::filesystem::remove(stlPath);
    const std::string plyPath="gmc_test_triangle.ply";
    {std::ofstream ply(plyPath);ply<<"ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\nelement face 1\nproperty list uchar int vertex_indices\nend_header\n0 0 0\n1 0 0\n0 1 0\n3 0 1 2\n";}
    gmc::graphics::MeshData plyMesh;
    const auto plyResult=gmc::assets::PlyImporter::Load(plyPath,plyMesh);
    assert(plyResult.success&&plyResult.vertices==3&&plyResult.triangles==1&&plyMesh.IsValid());
    assert(near(plyMesh.vertices[0].normal.z,1.0f));
    std::filesystem::remove(plyPath);
    const std::string binaryPlyPath="gmc_test_binary_triangle.ply";
    {std::ofstream ply(binaryPlyPath,std::ios::binary);
     ply<<"ply\nformat binary_little_endian 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\nelement face 1\nproperty list uchar int vertex_indices\nend_header\n";
     const float vertices[]={0,0,0,1,0,0,0,1,0};ply.write(reinterpret_cast<const char*>(vertices),sizeof(vertices));
     const unsigned char indexCount=3;const std::int32_t indices[]={0,1,2};
     ply.write(reinterpret_cast<const char*>(&indexCount),1);
     ply.write(reinterpret_cast<const char*>(indices),sizeof(indices));}
    gmc::graphics::MeshData binaryPlyMesh;
    const auto binaryPlyResult=gmc::assets::PlyImporter::Load(binaryPlyPath,binaryPlyMesh);
    assert(binaryPlyResult.success&&binaryPlyResult.vertices==3&&binaryPlyResult.triangles==1);
    std::filesystem::remove(binaryPlyPath);
    // Input state transitions.
    gmc::input::InputState input;input.Process({gmc::input::EventType::KeyDown,42,0,0});assert(input.IsKeyDown(42)&&input.WasKeyPressed(42));
    input.BeginFrame();input.Process({gmc::input::EventType::KeyUp,42,0,0});assert(!input.IsKeyDown(42)&&input.WasKeyReleased(42));
    // Procedural geometry generation and bounds.
    auto cube=gmc::graphics::MeshFactory::Cube(2.0f);assert(cube.IsValid()&&cube.vertices.size()==24&&cube.indices.size()==36);
    auto cubeBounds=cube.CalculateBounds();assert(near(cubeBounds.min.x,-1)&&near(cubeBounds.max.z,1));
    // Skeletal vertex validation, imported-clip playback and skin palette evaluation.
    {
        auto skinned=gmc::graphics::MeshFactory::Cube();
        skinned.skeleton.joints.push_back({"Root",-1,{},gmc::math::Mat4::identity()});
        for(auto& vertex:skinned.vertices){vertex.joints={0,0,0,0};vertex.weights={1,0,0,0};}
        gmc::graphics::SkeletalAnimationClip clip;clip.name="Move";clip.duration=1.0f;
        gmc::graphics::JointAnimationTrack track;track.jointIndex=0;
        track.translations={{{0.0f},{0,0,0}},{{1.0f},{1,0,0}}};
        clip.tracks.push_back(track);skinned.animations.push_back(clip);
        assert(skinned.IsValid());
        gmc::animation::SkeletalAnimationPlayer player;
        assert(player.Play(skinned,0,false));
        assert(player.Update(0.5f));
        assert(player.JointMatrices().size()==1);
        assert(near(player.JointMatrices()[0].data[12],0.5f));
        assert(player.Update(0.5f)&&!player.IsPlaying());
        assert(near(player.JointMatrices()[0].data[12],1.0f));
    }
    // Transform animation timeline seeking writes sampled keyframes into the scene.
    {
        gmc::scene::World animatedWorld;
        const auto animatedEntity=animatedWorld.CreateEntity("Animated");
        gmc::animation::AnimationClip clip;
        clip.name="Move";clip.duration=2.0f;
        gmc::animation::TransformTrack track;track.target=animatedEntity;
        track.keys.push_back({0.0f,{0,0,0},{},{1,1,1}});
        track.keys.push_back({2.0f,{4,0,0},{},{1,1,1}});
        clip.tracks.push_back(track);
        gmc::animation::AnimationPlayer player;
        assert(player.Play(clip,false));
        assert(player.Seek(animatedWorld,1.0f));
        assert(near(animatedWorld.Entities().Get<gmc::scene::TransformComponent>(animatedEntity)->value.position.x,2.0f));
        assert(player.Update(animatedWorld,0.5f));
        assert(near(animatedWorld.Entities().Get<gmc::scene::TransformComponent>(animatedEntity)->value.position.x,3.0f));
    }
    auto plane=gmc::graphics::MeshFactory::Plane(10,6);assert(plane.IsValid()&&plane.indices.size()==6);
    auto sphere=gmc::graphics::MeshFactory::UvSphere(1,12,8);assert(sphere.IsValid()&&sphere.vertices.size()==117);
    auto terrain=gmc::graphics::MeshFactory::Terrain(10,8,16,12,1.0f,0.2f);
    assert(terrain.IsValid()&&terrain.vertices.size()==221&&terrain.indices.size()==16u*12u*6u);
    const auto terrainBounds=terrain.CalculateBounds();assert(terrainBounds.max.y>terrainBounds.min.y);
    const float terrainBefore=terrain.vertices[terrain.vertices.size()/2].position.y;
    assert(gmc::graphics::TerrainTools::Sculpt(terrain,{0,0},2.0f,1.0f));
    assert(terrain.vertices[terrain.vertices.size()/2].position.y>terrainBefore);
    assert(gmc::graphics::TerrainTools::Paint(terrain,{0,0},2.0f,{0.2f,0.8f,0.15f},1.0f));
    const auto& painted=terrain.vertices[terrain.vertices.size()/2].color;
    assert(painted.y>painted.x&&painted.y>painted.z);
    assert(!gmc::graphics::TerrainTools::Sculpt(terrain,{0,0},0.0f,1.0f));
    // OBJ importer: polygon triangulation, negative indices, UVs and generated normals.
    {
        std::istringstream obj(
            "v 0 0 0\n"
            "v 1 0 0\n"
            "v 1 1 0\n"
            "v 0 1 0\n"
            "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
            "f -4/1 -3/2 -2/3 -1/4\n");
        gmc::graphics::MeshData imported;
        const auto result = gmc::assets::ObjImporter::Parse(obj, imported);
        assert(result.success && result.triangles == 2);
        assert(imported.IsValid() && imported.vertices.size() == 4);
        assert(near(imported.vertices[0].normal.z, 1.0f));
        assert(near(imported.vertices[2].uv.x, 1.0f));
        std::istringstream invalidObj("v 0 0 0\nf 1 2 3\n");
        const auto invalid = gmc::assets::ObjImporter::Parse(invalidObj, imported);
        assert(!invalid.success && imported.IsValid());
    }
    // Asset directory discovery (metadata scan, not decoding/importing).
    const auto assetDir=std::filesystem::temp_directory_path()/"gmc_asset_scan_test";std::filesystem::create_directories(assetDir);
    {std::ofstream f(assetDir/"sample.obj");f<<"placeholder";}
    gmc::assets::AssetCatalog scanned;auto scan=gmc::assets::AssetScanner::Scan(assetDir,scanned);assert(scan.discovered==1&&scanned.Size()==1);
    assert(scanned.Find((assetDir/"sample.obj").generic_string())->type=="model");std::filesystem::remove_all(assetDir);
    // Future-returning worker task.
    {gmc::jobs::JobSystem jobs(1);auto future=jobs.SubmitTask([](int a,int b){return a+b;},19,23);assert(future.get()==42);}
    // Typed event dispatch.
    struct TestEvent{int value;};gmc::EventBus bus;int received=0;bus.Subscribe<TestEvent>([&](const TestEvent& e){received=e.value;});bus.Publish(TestEvent{73});assert(received==73);
    // Thread-safe CPU profiler aggregates named RAII scopes.
    gmc::core::Profiler::Reset();
    { gmc::core::Profiler::Scope scope("unit-test"); }
    { gmc::core::Profiler::Scope scope("unit-test"); }
    const auto profile=gmc::core::Profiler::Snapshot();
    assert(profile.size()==1&&profile[0].name=="unit-test"&&profile[0].calls==2);
    assert(profile[0].totalMilliseconds>=0.0&&profile[0].AverageMilliseconds()>=0.0);
    gmc::core::Profiler::Reset();assert(gmc::core::Profiler::Snapshot().empty());
    // Plugin host enforces unique names and dispatches load/update/unload lifecycle.
    {
        struct TestPlugin final : gmc::plugins::IPlugin {
            int loads{},updates{},unloads{};
            std::string_view Name() const noexcept override{return "test-plugin";}
            bool OnLoad() override{++loads;return true;}
            void OnUpdate(float) override{++updates;}
            void OnUnload() noexcept override{++unloads;}
        };
        auto plugin=std::make_unique<TestPlugin>();
        auto* raw=plugin.get();
        gmc::plugins::PluginHost host;
        assert(host.Register(std::move(plugin)));
        assert(!host.Register(std::make_unique<TestPlugin>()));
        assert(host.LoadAll()&&host.IsLoaded("test-plugin"));
        host.Update(1.0f);host.UnloadAll();
        assert(raw->loads==1&&raw->updates==1&&raw->unloads==1);
    }
    // Visual scripting graph evaluates connected arithmetic nodes and rejects invalid divisions.
    {
        gmc::scripting::VisualGraph graph;
        using gmc::scripting::FloatNode;
        using gmc::scripting::NodeType;
        assert(graph.AddNode({1,NodeType::Constant,6.0f}));
        assert(graph.AddNode({2,NodeType::Constant,7.0f}));
        assert(graph.AddNode({3,NodeType::Multiply,0.0f}));
        assert(graph.AddNode({4,NodeType::Constant,2.0f}));
        assert(graph.AddNode({5,NodeType::Add,0.0f}));
        assert(graph.Connect(1,3));
        assert(graph.Connect(2,3,true));
        assert(graph.Connect(3,5));
        assert(graph.Connect(4,5,true));
        float result=0.0f;
        assert(graph.Evaluate(5,result)&&near(result,44.0f));
        assert(graph.SetConstant(1,5.0f));
        assert(graph.Evaluate(5,result)&&near(result,37.0f));
        assert(!graph.AddNode({1,NodeType::Constant,0.0f}));
    }
    // PCM mixer handles mono-to-stereo conversion, pan, volume and voice lifetime.
    {
        auto clip=std::make_shared<gmc::audio::AudioClip>();
        clip->sampleRate=48000;clip->channels=1;clip->samples={0.25f,0.5f,0.75f,1.0f};
        gmc::audio::AudioMixer mixer(48000);
        const auto voice=mixer.Play(clip,1.0f,-1.0f,false);
        assert(mixer.IsPlaying(voice));
        float output[8]{};
        mixer.Mix(output,4);
        assert(near(output[0],0.25f)&&near(output[1],0.0f));
        assert(near(output[2],0.5f)&&near(output[3],0.0f));
        assert(!mixer.IsPlaying(voice));
        assert(!mixer.Stop(voice));
    }
    // Mixer resampling, looping, stereo pan and stale-handle protection.
    {
        auto clip=std::make_shared<gmc::audio::AudioClip>();
        clip->sampleRate=24000;clip->channels=2;
        clip->samples={0.2f,0.6f,0.4f,0.8f};
        gmc::audio::AudioMixer mixer(48000);
        const auto voice=mixer.Play(clip,0.5f,0.0f,true);
        assert(mixer.IsPlaying(voice));
        float output[8]{};
        mixer.Mix(output,4);
        assert(near(output[0],0.1f)&&near(output[1],0.3f));
        // Half-rate resampling interpolates between the two source frames.
        assert(near(output[2],0.15f)&&near(output[3],0.35f));
        assert(near(output[4],0.2f)&&near(output[5],0.4f));
        assert(mixer.IsPlaying(voice));
        assert(mixer.SetVolume(voice,0.25f));
        assert(mixer.Stop(voice));
        assert(!mixer.IsPlaying(voice));
        const auto reused=mixer.Play(clip,1.0f,1.0f,false);
        assert(reused.index==voice.index&&reused.generation!=voice.generation);
        assert(!mixer.SetVolume(voice,0.0f));
        assert(mixer.SetPitch(reused,2.0f)&&!mixer.SetPitch(reused,5.0f));
        assert(mixer.Pause(reused)&&mixer.IsPaused(reused));
        float paused[2]{1.0f,1.0f};mixer.Mix(paused,1);
        assert(near(paused[0],0.0f)&&near(paused[1],0.0f));
        assert(mixer.Resume(reused)&&!mixer.IsPaused(reused));
        float panned[4]{};mixer.Mix(panned,2);
        assert(near(panned[0],0.0f)&&near(panned[1],0.6f));
        assert(near(panned[2],0.0f)&&near(panned[3],0.8f));
    }
    // RIFF/WAVE PCM16 decoding produces normalized mono floating-point samples.
    {
        std::vector<std::uint8_t> wav(48,0);
        const auto put16=[&](std::size_t o,std::uint16_t v){wav[o]=static_cast<std::uint8_t>(v);wav[o+1]=static_cast<std::uint8_t>(v>>8);};
        const auto put32=[&](std::size_t o,std::uint32_t v){for(int n=0;n<4;++n)wav[o+n]=static_cast<std::uint8_t>(v>>(n*8));};
        const auto tag=[&](std::size_t o,const char* s){for(int n=0;n<4;++n)wav[o+n]=static_cast<std::uint8_t>(s[n]);};
        tag(0,"RIFF");put32(4,40);tag(8,"WAVE");tag(12,"fmt ");put32(16,16);
        put16(20,1);put16(22,1);put32(24,48000);put32(28,96000);put16(32,2);put16(34,16);
        tag(36,"data");put32(40,4);put16(44,16384);put16(46,static_cast<std::uint16_t>(-16384));
        const auto decoded=gmc::audio::WaveDecoder::Decode(wav);
        assert(decoded&&decoded.clip->channels==1&&decoded.clip->sampleRate==48000);
        assert(decoded.clip->samples.size()==2&&near(decoded.clip->samples[0],0.5f)&&near(decoded.clip->samples[1],-0.5f));
        auto broken=wav;broken[0]='X';assert(!gmc::audio::WaveDecoder::Decode(broken));
        auto empty=wav;empty[4]=36;empty[5]=empty[6]=empty[7]=0;
        empty[40]=empty[41]=empty[42]=empty[43]=0;empty.resize(44);
        assert(!gmc::audio::WaveDecoder::Decode(empty));
        auto badRate=wav;badRate[28]=1;badRate[29]=badRate[30]=badRate[31]=0;
        assert(!gmc::audio::WaveDecoder::Decode(badRate));

        // Unsigned PCM8 and signed interleaved PCM24 stereo decoding.
        std::vector<std::uint8_t> pcm8(46,0);
        const auto p8_16=[&](std::size_t o,std::uint16_t v){pcm8[o]=static_cast<std::uint8_t>(v);pcm8[o+1]=static_cast<std::uint8_t>(v>>8);};
        const auto p8_32=[&](std::size_t o,std::uint32_t v){for(int n=0;n<4;++n)pcm8[o+n]=static_cast<std::uint8_t>(v>>(n*8));};
        const auto t8=[&](std::size_t o,const char* v){for(int n=0;n<4;++n)pcm8[o+n]=static_cast<std::uint8_t>(v[n]);};
        t8(0,"RIFF");p8_32(4,38);t8(8,"WAVE");t8(12,"fmt ");p8_32(16,16);
        p8_16(20,1);p8_16(22,1);p8_32(24,48000);p8_32(28,48000);p8_16(32,1);p8_16(34,8);
        t8(36,"data");p8_32(40,1);pcm8[44]=255;
        const auto decoded8=gmc::audio::WaveDecoder::Decode(pcm8);
        assert(decoded8&&decoded8.clip->samples.size()==1&&near(decoded8.clip->samples[0],127.0f/128.0f));

        std::vector<std::uint8_t> pcm24(50,0);
        const auto p24_16=[&](std::size_t o,std::uint16_t v){pcm24[o]=static_cast<std::uint8_t>(v);pcm24[o+1]=static_cast<std::uint8_t>(v>>8);};
        const auto p24_32=[&](std::size_t o,std::uint32_t v){for(int n=0;n<4;++n)pcm24[o+n]=static_cast<std::uint8_t>(v>>(n*8));};
        const auto t24=[&](std::size_t o,const char* v){for(int n=0;n<4;++n)pcm24[o+n]=static_cast<std::uint8_t>(v[n]);};
        t24(0,"RIFF");p24_32(4,42);t24(8,"WAVE");t24(12,"fmt ");p24_32(16,16);
        p24_16(20,1);p24_16(22,2);p24_32(24,48000);p24_32(28,288000);p24_16(32,6);p24_16(34,24);
        t24(36,"data");p24_32(40,6);
        pcm24[44]=0;pcm24[45]=0;pcm24[46]=0x80;
        pcm24[47]=0;pcm24[48]=0;pcm24[49]=0x40;
        const auto decoded24=gmc::audio::WaveDecoder::Decode(pcm24);
        assert(decoded24&&decoded24.clip->channels==2&&decoded24.clip->FrameCount()==1);
        assert(near(decoded24.clip->samples[0],-1.0f)&&near(decoded24.clip->samples[1],0.5f));
    }
    // Runtime transform animation interpolates position, rotation and scale.
    {
        const auto animated=world.CreateEntity("Animated");
        gmc::animation::AnimationClip clip;
        clip.name="Move";
        clip.duration=1.0f;
        gmc::animation::TransformTrack track;
        track.target=animated;
        track.keys.push_back({0.0f,{0,0,0},{0,0,0,1},{1,1,1}});
        track.keys.push_back({1.0f,{10,0,0},Quaternion::axisAngle({0,0,1},radians(90)),{3,3,3}});
        clip.tracks.push_back(track);
        gmc::animation::AnimationPlayer player;
        assert(clip.IsValid());
        assert(player.Play(clip,false));
        auto invalidClip=clip;invalidClip.tracks[0].keys[1].time=0.0f;
        assert(!invalidClip.IsValid()&&!player.Play(invalidClip,false));
        assert(!player.SetSpeed(0.0f)&&player.SetSpeed(1.5f));
        player.SetSpeed(1.0f);
        clip.tracks.clear(); // Player owns a safe copy of the selected clip.
        assert(player.Update(world,0.5f));
        const auto* animatedTransform=world.Entities().Get<gmc::scene::TransformComponent>(animated);
        assert(near(animatedTransform->value.position.x,5.0f));
        assert(near(animatedTransform->value.scale.x,2.0f));
        const auto halfway=animatedTransform->value.rotation.rotate({1,0,0});
        assert(halfway.x>0.6f&&halfway.y>0.6f);
        assert(player.Update(world,0.75f));
        assert(!player.IsPlaying()&&near(player.Time(),1.0f));
        assert(near(world.Entities().Get<gmc::scene::TransformComponent>(animated)->value.position.x,10.0f));
    }
    // 2D sprite validation, camera round-trip, deterministic sorting and frame animation.
    {
        gmc::graphics::Sprite2D sprite;sprite.texturePath="Assets/player.png";
        sprite.source={0,0,32,32};sprite.size={2,3};sprite.sortingLayer=2;
        assert(sprite.IsValid());
        gmc::graphics::SpriteBatch2D batch;
        assert(batch.Submit(7,sprite,{4,5}));
        auto back=sprite;back.sortingLayer=1;
        assert(batch.Submit(8,back,{0,0}));
        auto hidden=sprite;hidden.visible=false;assert(!batch.Submit(9,hidden,{0,0}));
        batch.Sort();assert(batch.Size()==2&&batch.Items()[0].entityIndex==8);
        gmc::graphics::Camera2D camera;camera.position={10,20};camera.viewportSize={800,600};camera.zoom={2,2};
        const gmc::math::Vec2 worldPoint{13,24};const auto screen=camera.WorldToScreen(worldPoint);
        const auto roundTrip=camera.ScreenToWorld(screen);
        assert(near(roundTrip.x,worldPoint.x)&&near(roundTrip.y,worldPoint.y));
        gmc::graphics::SpriteAnimator2D spriteAnimation;
        assert(spriteAnimation.SetFrames({{{0,0,16,16},0.1f},{{16,0,16,16},0.2f}},false));
        assert(spriteAnimation.Play());assert(spriteAnimation.Update(0.15f));
        assert(spriteAnimation.FrameIndex()==1&&spriteAnimation.CurrentFrame());
        assert(spriteAnimation.Update(0.3f));assert(!spriteAnimation.IsPlaying()&&spriteAnimation.FrameIndex()==1);
        assert(!spriteAnimation.SetFrames({{{0,0,-1,16},0.1f}},true));
    }
    return 0;
}
