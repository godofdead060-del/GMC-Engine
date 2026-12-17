#pragma once
#include "gmc/graphics/Mesh.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace gmc::assets {

// PLY 1.0 importer for ASCII and binary-little-endian vertex/face meshes.
class PlyImporter final {
public:
    struct Result { bool success{false}; std::string error; std::size_t vertices{}; std::size_t triangles{}; };

    [[nodiscard]] static Result Load(const std::filesystem::path& path,graphics::MeshData& output) {
        std::ifstream file(path,std::ios::binary);
        if(!file)return {false,"Could not open PLY file"};
        return Parse(file,output);
    }

    [[nodiscard]] static Result Parse(std::istream& input,graphics::MeshData& output) {
        std::string line;
        if(!std::getline(input,line))return {false,"Not a PLY file"};
        StripCR(line);if(line!="ply")return {false,"Not a PLY file"};
        bool ascii=false,binaryLittleEndian=false,ended=false;
        std::size_t vertexCount=0,faceCount=0;
        enum class Element { None,Vertex,Face,Other } current=Element::None;
        std::vector<std::string> vertexProperties,vertexTypes;
        std::string faceCountType,faceIndexType;
        while(std::getline(input,line)){
            StripCR(line);std::istringstream row(line);std::string keyword;
            if(!(row>>keyword)||keyword=="comment"||keyword=="obj_info")continue;
            if(keyword=="format"){
                std::string format,version;row>>format>>version;
                ascii=format=="ascii"&&version=="1.0";
                binaryLittleEndian=format=="binary_little_endian"&&version=="1.0";
            }else if(keyword=="element"){
                std::string name;std::size_t count=0;
                if(!(row>>name>>count))return {false,"Invalid PLY element declaration"};
                if(name=="vertex"){vertexCount=count;current=Element::Vertex;}
                else if(name=="face"){faceCount=count;current=Element::Face;}
                else current=Element::Other;
            }else if(keyword=="property"&&current==Element::Vertex){
                std::string type,name;
                if(!(row>>type>>name)||type=="list")return {false,"Unsupported PLY vertex property"};
                vertexTypes.push_back(type);vertexProperties.push_back(name);
            }else if(keyword=="property"&&current==Element::Face){
                std::string listType,countType,indexType,name;
                if(!(row>>listType)||listType!="list"||!(row>>countType>>indexType>>name))
                    return {false,"Unsupported PLY face property"};
                if(name!="vertex_indices"&&name!="vertex_index")return {false,"Unsupported PLY face list"};
                faceCountType=countType;faceIndexType=indexType;
            }else if(keyword=="end_header"){ended=true;break;}
        }
        if(!ended||(!ascii&&!binaryLittleEndian))return {false,"Unsupported PLY encoding; use ASCII or binary little-endian PLY 1.0"};
        if(vertexCount==0||vertexCount>5'000'000||faceCount>5'000'000)
            return {false,"PLY mesh exceeds supported limits"};
        if(faceCount>0&&(faceCountType.empty()||faceIndexType.empty()))return {false,"PLY face index property is missing"};
        const auto findProperty=[&](const char* a,const char* b=nullptr){
            for(std::size_t i=0;i<vertexProperties.size();++i)
                if(vertexProperties[i]==a||(b&&vertexProperties[i]==b))return static_cast<int>(i);
            return -1;
        };
        const int px=findProperty("x"),py=findProperty("y"),pz=findProperty("z");
        if(px<0||py<0||pz<0)return {false,"PLY vertex positions are missing"};
        const int nx=findProperty("nx"),ny=findProperty("ny"),nz=findProperty("nz");
        const int tu=findProperty("u","s"),tv=findProperty("v","t");
        graphics::MeshData candidate;candidate.vertices.reserve(vertexCount);
        std::vector<bool> suppliedNormals;suppliedNormals.reserve(vertexCount);
        std::vector<double> values(vertexProperties.size());
        for(std::size_t i=0;i<vertexCount;++i){
            if(ascii){
                if(!std::getline(input,line))return {false,"Truncated PLY vertex list"};
                StripCR(line);std::istringstream row(line);
                for(auto& value:values)if(!(row>>value)||!std::isfinite(value))return {false,"Invalid PLY vertex property"};
            }else{
                for(std::size_t p=0;p<values.size();++p)
                    if(!ReadNumber(input,vertexTypes[p],values[p])||!std::isfinite(values[p]))
                        return {false,"Invalid or truncated binary PLY vertex"};
            }
            graphics::Vertex vertex;
            vertex.position={static_cast<float>(values[px]),static_cast<float>(values[py]),static_cast<float>(values[pz])};
            if(!Finite(vertex.position))return {false,"PLY position exceeds floating-point range"};
            const bool hasNormal=nx>=0&&ny>=0&&nz>=0;
            if(hasNormal){
                vertex.normal={static_cast<float>(values[nx]),static_cast<float>(values[ny]),static_cast<float>(values[nz])};
                if(!Finite(vertex.normal))return {false,"PLY normal exceeds floating-point range"};
                vertex.normal=vertex.normal.normalized();
            }else vertex.normal={};
            if(tu>=0&&tv>=0)vertex.uv={static_cast<float>(values[tu]),static_cast<float>(values[tv])};
            candidate.vertices.push_back(vertex);suppliedNormals.push_back(hasNormal);
        }
        for(std::size_t face=0;face<faceCount;++face){
            std::size_t count=0;
            std::istringstream asciiRow;
            if(ascii){
                if(!std::getline(input,line))return {false,"Truncated PLY face list"};
                StripCR(line);asciiRow.str(line);
                if(!(asciiRow>>count))return {false,"Invalid PLY face index list"};
            }else{
                double rawCount=0;
                if(!ReadNumber(input,faceCountType,rawCount)||rawCount<3.0||rawCount>1'000'000.0||
                   std::floor(rawCount)!=rawCount)return {false,"Invalid binary PLY face count"};
                count=static_cast<std::size_t>(rawCount);
            }
            if(count<3||count>1'000'000)return {false,"Invalid PLY face index list"};
            std::vector<std::uint32_t> indices;indices.reserve(count);
            for(std::size_t i=0;i<count;++i){
                double rawIndex=0;
                if(ascii){std::uint64_t index=0;if(!(asciiRow>>index))return {false,"Truncated PLY face indices"};rawIndex=static_cast<double>(index);}
                else if(!ReadNumber(input,faceIndexType,rawIndex))return {false,"Truncated binary PLY face indices"};
                if(rawIndex<0.0||rawIndex>=static_cast<double>(vertexCount)||std::floor(rawIndex)!=rawIndex)
                    return {false,"PLY face index is out of range"};
                indices.push_back(static_cast<std::uint32_t>(rawIndex));
            }
            for(std::size_t i=1;i+1<indices.size();++i){
                const auto a=indices[0],b=indices[i],d=indices[i+1];
                candidate.indices.insert(candidate.indices.end(),{a,b,d});
                const auto normal=math::Vec3::cross(candidate.vertices[b].position-candidate.vertices[a].position,
                    candidate.vertices[d].position-candidate.vertices[a].position).normalized();
                for(const auto index:{a,b,d})if(!suppliedNormals[index])candidate.vertices[index].normal+=normal;
            }
        }
        if(!candidate.IsValid())return {false,"PLY contains no valid triangle faces"};
        for(std::size_t i=0;i<candidate.vertices.size();++i)
            if(!suppliedNormals[i])candidate.vertices[i].normal=candidate.vertices[i].normal.normalized();
        const auto triangleCount=candidate.indices.size()/3;
        output=std::move(candidate);
        return {true,{},vertexCount,triangleCount};
    }

private:
    static void StripCR(std::string& line) { if(!line.empty()&&line.back()=='\r')line.pop_back(); }
    static bool Finite(math::Vec3 v) noexcept {
        return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);
    }
    static bool ReadNumber(std::istream& input,const std::string& type,double& value) {
        std::array<unsigned char,8> bytes{};
        std::size_t size=0;
        if(type=="char"||type=="int8")size=1;
        else if(type=="uchar"||type=="uint8")size=1;
        else if(type=="short"||type=="int16")size=2;
        else if(type=="ushort"||type=="uint16")size=2;
        else if(type=="int"||type=="int32"||type=="uint"||type=="uint32"||type=="float")size=4;
        else if(type=="double"||type=="int64"||type=="uint64")size=8;
        else return false;
        if(!input.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size)))return false;
        std::uint64_t raw=0;
        for(std::size_t i=0;i<size;++i)raw|=static_cast<std::uint64_t>(bytes[i])<<(i*8);
        if(type=="char"||type=="int8")value=std::bit_cast<std::int8_t>(static_cast<std::uint8_t>(raw));
        else if(type=="uchar"||type=="uint8")value=static_cast<std::uint8_t>(raw);
        else if(type=="short"||type=="int16")value=std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(raw));
        else if(type=="ushort"||type=="uint16")value=static_cast<std::uint16_t>(raw);
        else if(type=="int"||type=="int32")value=std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(raw));
        else if(type=="uint"||type=="uint32")value=static_cast<std::uint32_t>(raw);
        else if(type=="float")value=std::bit_cast<float>(static_cast<std::uint32_t>(raw));
        else if(type=="double")value=std::bit_cast<double>(raw);
        else if(type=="int64")value=static_cast<double>(std::bit_cast<std::int64_t>(raw));
        else value=static_cast<double>(raw);
        return true;
    }
};

} // namespace gmc::assets
