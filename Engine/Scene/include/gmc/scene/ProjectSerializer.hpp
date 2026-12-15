#pragma once
#include <fstream>
#include <iomanip>
#include <string>
#include <utility>
namespace gmc::scene {
struct ProjectData {
    std::string name{"GMC Project"};
    std::string startupScene;
};
class ProjectSerializer {
public:
    static bool Save(const ProjectData& project,const std::string& path) {
        if(path.empty()||project.name.empty()||project.startupScene.empty()||project.name.size()>256||project.startupScene.size()>4096)return false;
        std::ofstream out(path,std::ios::trunc);if(!out)return false;
        out<<"GMC_PROJECT 1\n"<<std::quoted(project.name)<<'\n'<<std::quoted(project.startupScene)<<'\n';
        out.flush();return static_cast<bool>(out);
    }
    static bool Load(ProjectData& project,const std::string& path) {
        if(path.empty())return false;
        std::ifstream in(path);if(!in)return false;
        std::string magic;int version=0;ProjectData candidate;
        if(!(in>>magic>>version)||magic!="GMC_PROJECT"||version!=1||
           !(in>>std::quoted(candidate.name)>>std::quoted(candidate.startupScene))||
           candidate.name.empty()||candidate.name.size()>256||candidate.startupScene.empty()||candidate.startupScene.size()>4096)return false;
        in>>std::ws;if(!in.eof())return false;
        project=std::move(candidate);return true;
    }
};
}
