#pragma once

#include "gmc/scene/World.hpp"
#include "gmc/ecs/Registry.hpp"
#include <string>

namespace gmc::editor::android {
struct EditorState {
    ecs::Entity selected{};
    bool playing{false};
    std::string status{"Ready"};
};
void DrawEditor(gmc::scene::World& world, EditorState& state, const std::string& scenePath);
}
