#include "gmc/core/Engine.hpp"
#include "gmc/core/Log.hpp"
#include "gmc/scene/World.hpp"
#include "gmc/scene/SceneSerializer.hpp"
#include "gmc/graphics/Mesh.hpp"
#include "gmc/assets/AssetCatalog.hpp"
#include "gmc/assets/AssetScanner.hpp"
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>

namespace {
class EditorApplication final : public gmc::Application {
public:
    void OnUpdate(const gmc::FrameTime&) override { ++frames; }
    std::uint64_t frames{};
};
void Help() {
    std::cout << "\nGMC Engine interactive editor (text mode)\n"
              << "  help                         Show commands\n"
              << "  project <name>               Set project/world name\n"
              << "  entity add <name>            Create an entity\n"
              << "  entity list                  List entities and transforms\n"
              << "  entity move <id> <x> <y> <z> Set entity position\n"
              << "  entity delete <id>           Delete an entity\n"
              << "  mesh cube|plane|sphere       Generate and validate a procedural mesh\n"
              << "  scene save <file>            Save scene (.gmcscene)\n"
              << "  scene load <file>            Load scene (.gmcscene)\n"
              << "  assets scan <folder>         Scan model/texture/audio/shader files\n"
              << "  stats                        Show runtime and scene statistics\n"
              << "  quit                         Exit editor\n\n";
}
}
int main(int argc, char** argv) {
    EditorApplication app;
    gmc::Engine engine(app);
    engine.Start();
    gmc::scene::World world("My GMC Project");
    gmc::assets::AssetCatalog catalog;

    std::cout << "Games Master Creator Engine 1.0\n"
              << "Portable scene and project workspace | C++ runtime\n"
              << "Type 'help' for commands.\n";
    if (argc > 1) {
        std::string command = argv[1];
        if (command == "--version" || command == "-v") {
            std::cout << "GMC Engine 1.0.0\n";
            engine.Stop();
            return 0;
        }
    }

    std::string line;
    while (std::cout << "gmc> " && std::getline(std::cin, line)) {
        engine.Tick();
        std::istringstream in(line);
        std::string group, action;
        in >> group;
        if (group.empty()) continue;
        if (group == "quit" || group == "exit") break;
        if (group == "help") { Help(); continue; }
        if (group == "project") {
            std::string name; std::getline(in >> std::ws, name);
            if (name.empty()) std::cout << "Usage: project <name>\n";
            else { world.SetName(name); std::cout << "Project set to: " << world.GetName() << '\n'; }
            continue;
        }
        if (group == "entity") {
            in >> action;
            if (action == "add") {
                std::string name; std::getline(in >> std::ws, name);
                if (name.empty()) name = "Entity";
                auto e = world.CreateEntity(name);
                std::cout << "Created entity id=" << e.index << " name=\"" << name << "\"\n";
            } else if (action == "list") {
                for (auto e : world.Entities().Entities()) {
                    auto* n = world.Entities().Get<gmc::scene::Name>(e);
                    auto* t = world.Entities().Get<gmc::scene::TransformComponent>(e);
                    if (!n || !t) continue;
                    const auto& p = t->value.position;
                    std::cout << '[' << e.index << "] " << n->value << " position=("
                              << p.x << ", " << p.y << ", " << p.z << ")\n";
                }
                if (world.Entities().Size() == 0) std::cout << "Scene is empty.\n";
            } else if (action == "move") {
                std::uint32_t id; float x, y, z;
                if (!(in >> id >> x >> y >> z)) { std::cout << "Usage: entity move <id> <x> <y> <z>\n"; continue; }
                gmc::ecs::Entity e{id, world.Entities().GenerationAt(id)};
                auto* t = world.Entities().Get<gmc::scene::TransformComponent>(e);
                if (!t) std::cout << "Entity not found.\n";
                else { t->value.position = {x,y,z}; std::cout << "Transform updated.\n"; }
            } else if (action == "delete") {
                std::uint32_t id;
                if (!(in >> id)) { std::cout << "Usage: entity delete <id>\n"; continue; }
                gmc::ecs::Entity e{id, world.Entities().GenerationAt(id)};
                std::cout << (world.DestroyEntity(e) ? "Entity deleted.\n" : "Entity not found.\n");
            } else std::cout << "Unknown entity command. Type help.\n";
            continue;
        }
        if (group == "mesh") {
            in >> action;
            try {
                gmc::graphics::MeshData mesh;
                if (action == "cube") mesh = gmc::graphics::MeshFactory::Cube();
                else if (action == "plane") mesh = gmc::graphics::MeshFactory::Plane();
                else if (action == "sphere") mesh = gmc::graphics::MeshFactory::UvSphere();
                else { std::cout << "Usage: mesh cube|plane|sphere\n"; continue; }
                auto b = mesh.CalculateBounds();
                std::cout << "Generated valid " << action << ": " << mesh.vertices.size()
                          << " vertices, " << mesh.indices.size()/3 << " triangles; bounds min=("
                          << b.min.x << ',' << b.min.y << ',' << b.min.z << ") max=("
                          << b.max.x << ',' << b.max.y << ',' << b.max.z << ")\n";
            } catch (const std::exception& ex) { std::cout << "Mesh error: " << ex.what() << '\n'; }
            continue;
        }
        if (group == "scene") {
            in >> action;
            std::string path; in >> std::quoted(path);
            if (path.empty()) { std::cout << "Usage: scene save|load <file>\n"; continue; }
            if (action == "save") std::cout << (gmc::scene::SceneSerializer::Save(world,path) ? "Scene saved.\n" : "Could not save scene.\n");
            else if (action == "load") std::cout << (gmc::scene::SceneSerializer::Load(world,path) ? "Scene loaded.\n" : "Could not load scene.\n");
            else std::cout << "Usage: scene save|load <file>\n";
            continue;
        }
        if (group == "assets") {
            in >> action;
            std::string folder; std::getline(in >> std::ws, folder);
            if (action != "scan" || folder.empty()) { std::cout << "Usage: assets scan <folder>\n"; continue; }
            auto result = gmc::assets::AssetScanner::Scan(folder,catalog);
            std::cout << "Scanned " << result.discovered << " files; errors=" << result.failed << ".\n";
            continue;
        }
        if (group == "stats") {
            std::cout << "Project: " << world.GetName() << "\nEntities: " << world.Entities().Size()
                      << "\nAssets indexed: " << catalog.Size() << "\nEditor updates: " << app.frames << '\n';
            continue;
        }
        std::cout << "Unknown command. Type 'help'.\n";
    }
    engine.Stop();
    std::cout << "GMC editor closed.\n";
    return 0;
}
