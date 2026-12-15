#pragma once
#include "gmc/scene/ProjectSerializer.hpp"
#include "gmc/scene/SceneSerializer.hpp"
#include <array>
#include <filesystem>
#include <string>
#include <system_error>

namespace gmc::scene {

class ProjectManager final {
public:
    struct OpenProject {
        ProjectData data;
        std::filesystem::path root;
        std::filesystem::path projectFile;
        std::filesystem::path startupScene;
    };

    static bool Create(const std::filesystem::path& root,std::string name,OpenProject& output) {
        if(root.empty()||name.empty()||name.size()>128)return false;
        for(char& c:name)if(c=='/'||c=='\\'||c==':'||c=='*'||c=='?'||c=='"'||c=='<'||c=='>'||c=='|')c='_';
        std::error_code ec;
        const auto projectFile=root/(name+".gmcproj");
        const auto scenePath=root/"Scenes"/"Main.gmcscene";
        if(std::filesystem::exists(projectFile,ec)||std::filesystem::exists(scenePath,ec)||ec)return false;
        std::filesystem::create_directories(root,ec);if(ec)return false;
        constexpr std::array<const char*,7> folders={"Assets","Assets/Models","Assets/Textures","Assets/Materials","Assets/Audio","Assets/Animations","Plugins"};
        for(const auto* folder:folders){std::filesystem::create_directories(root/folder,ec);if(ec)return false;}
        std::filesystem::create_directories(scenePath.parent_path(),ec);if(ec)return false;
        World world(name);
        if(!SceneSerializer::Save(world,scenePath.string()))return false;
        ProjectData data{name,(std::filesystem::path("Scenes")/"Main.gmcscene").generic_string()};
        if(!ProjectSerializer::Save(data,projectFile.string()))return false;
        output={std::move(data),root,projectFile,scenePath};
        return true;
    }

    static bool Open(const std::filesystem::path& projectFile,OpenProject& output) {
        ProjectData data;
        if(!ProjectSerializer::Load(data,projectFile.string()))return false;
        const auto root=projectFile.parent_path();
        std::filesystem::path scenePath=data.startupScene;
        if(scenePath.is_relative())scenePath=root/scenePath;
        std::error_code ec;
        if(!std::filesystem::is_regular_file(scenePath,ec)||ec)return false;
        output={std::move(data),root,projectFile,scenePath};
        return true;
    }

    static std::filesystem::path Assets(const OpenProject& project) {
        return project.root/"Assets";
    }
};

} // namespace gmc::scene
