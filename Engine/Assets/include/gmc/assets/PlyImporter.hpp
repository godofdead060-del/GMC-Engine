#pragma once
#include "gmc/graphics/Mesh.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace gmc::assets {

// Dependency-free PLY importer for ASCII PLY 1.0 vertex/face meshes.
class PlyImporter final {
public:
    struct Result { bool success{false}; std::string error; std::size_t vertices{}; std::size_t triangles{}; };

    [[nodiscard]] static Result Load(const std::filesystem::path& path,graphics::MeshData& output) {
        std::ifstream file(path);
        if(!file)return {false,"Could not open PLY file"};
        return Parse(file,output);
    }

    [[nodiscard]] static Result Parse(std::istream& input,graphics::MeshData& output) {
        std::string line;
        if(!std::getline(input,line))return {false,"Not a PLY file"};
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        if(line!="ply")return {false,"Not a PLY file"};
        bool ascii=false,ended=false;
        std::size_t vertexCount=0,faceCount=0;
        enum class Element { None,Vertex,Face,Other } current=Element::None;
        std::vector<std::string> vertexProperties;
        while(std::getline(input,line)){
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            std::istringstream row(line);std::string keyword;
            if(!(row>>keyword)||keyword=="comment"||keyword=="obj_info")continue;
            if(keyword=="format"){
                std::string format,version;row>>format>>version;
                ascii=format=="ascii"&&version=="1.0";
            }else if(keyword=="element"){
                std::string name;std::size_t count=0;
                if(!(row>>name>>count))return {false,"Invalid PLY element declaration"};
                if(name=="vertex"){vertexCount=count;current=Element::Vertex;}
                else if(name=="face"){faceCount=count;current=Element::Face;}
                else current=Element::Other;
            }else if(keyword=="property"&&current==Element::Vertex){
                std::string type,name;
                if(!(row>>type>>name)||type=="list")return {false,"Unsupported PLY vertex property"};
                vertexProperties.push_back(name);
            }else if(keyword=="end_header"){ended=true;break;}
        }
        if(!ended||!ascii)return {false,"Only ASCII PLY 1.0 is supported"};
        if(vertexCount==0||vertexCount>5'000'000||faceCount>5'000'000)
            return {false,"PLY mesh exceeds supported limits"};
        const auto findProperty=[&](const char* a,const char* b=nullptr){
            for(std::size_t i=0;i<vertexProperties.size();++i)
                if(vertexProperties[i]==a||(b&&vertexProperties[i]==b))return static_cast<int>(i);
            return -1;
        };
        const int px=findProperty("x"),py=findProperty("y"),pz=findProperty("z");
        if(px<0||py<0||pz<0)return {false,"PLY vertex positions are missing"};
        const int nx=findProperty("nx"),ny=findProperty("ny"),nz=findProperty("nz");
        const int tu=findProperty("u","s"),tv=findProperty("v","t");
        graphics::MeshData candidate;
        candidate.vertices.reserve(vertexCount);
        std::vector<bool> suppliedNormals;suppliedNormals.reserve(vertexCount);
        std::vector<double> values(vertexProperties.size());
        for(std::size_t i=0;i<vertexCount;++i){
            if(!std::getline(input,line))return {false,"Truncated PLY vertex list"};
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            std::istringstream row(line);
            for(auto& value:values)if(!(row>>value)||!std::isfinite(value))return {false,"Invalid PLY vertex property"};
            graphics::Vertex vertex;
            vertex.position={static_cast<float>(values[px]),static_cast<float>(values[py]),static_cast<float>(values[pz])};
            if(!std::isfinite(vertex.position.x)||!std::isfinite(vertex.position.y)||!std::isfinite(vertex.position.z))
                return {false,"PLY position exceeds floating-point range"};
            const bool hasNormal=nx>=0&&ny>=0&&nz>=0;
            if(hasNormal){
                vertex.normal={static_cast<float>(values[nx]),static_cast<float>(values[ny]),static_cast<float>(values[nz])};
                if(!std::isfinite(vertex.normal.x)||!std::isfinite(vertex.normal.y)||!std::isfinite(vertex.normal.z))
                    return {false,"PLY normal exceeds floating-point range"};
                vertex.normal=vertex.normal.normalized();
            }else vertex.normal={};
            if(tu>=0&&tv>=0)vertex.uv={static_cast<float>(values[tu]),static_cast<float>(values[tv])};
            candidate.vertices.push_back(vertex);suppliedNormals.push_back(hasNormal);
        }
        for(std::size_t face=0;face<faceCount;++face){
            if(!std::getline(input,line))return {false,"Truncated PLY face list"};
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            std::istringstream row(line);std::size_t count=0;
            if(!(row>>count)||count<3||count>1'000'000)return {false,"Invalid PLY face index list"};
            std::vector<std::uint32_t> indices;indices.reserve(count);
            for(std::size_t i=0;i<count;++i){
                std::uint64_t index=0;
                if(!(row>>index)||index>=vertexCount)return {false,"PLY face index is out of range"};
                indices.push_back(static_cast<std::uint32_t>(index));
            }
            for(std::size_t i=1;i+1<indices.size();++i){
                const auto a=indices[0],b=indices[i],c=indices[i+1];
                candidate.indices.insert(candidate.indices.end(),{a,b,c});
                const auto normal=math::Vec3::cross(candidate.vertices[b].position-candidate.vertices[a].position,
                    candidate.vertices[c].position-candidate.vertices[a].position).normalized();
                for(const auto index:{a,b,c})if(!suppliedNormals[index])candidate.vertices[index].normal+=normal;
            }
        }
        if(!candidate.IsValid())return {false,"PLY contains no valid triangle faces"};
        for(std::size_t i=0;i<candidate.vertices.size();++i)
            if(!suppliedNormals[i])candidate.vertices[i].normal=candidate.vertices[i].normal.normalized();
        const auto triangleCount=candidate.indices.size()/3;
        output=std::move(candidate);
        return {true,{},vertexCount,triangleCount};
    }
};

} // namespace gmc::assets
