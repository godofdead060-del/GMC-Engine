#pragma once
#include "gmc/graphics/Mesh.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

namespace gmc::assets {

class StlImporter final {
public:
    struct Result {
        bool success{false};
        std::string error;
        std::size_t triangles{};
    };

    [[nodiscard]] static Result Load(const std::filesystem::path& path,
                                     graphics::MeshData& output) {
        std::error_code ec;
        const auto fileSize=std::filesystem::file_size(path,ec);
        if(ec||fileSize<5)return {false,"Could not read STL file"};
        std::ifstream file(path,std::ios::binary);
        if(!file)return {false,"Could not open STL file"};
        if(fileSize>=84){
            std::array<char,80> header{};
            std::uint32_t count=0;
            file.read(header.data(),static_cast<std::streamsize>(header.size()));
            std::array<unsigned char,4> countBytes{};
            if(!file.read(reinterpret_cast<char*>(countBytes.data()),4))return {false,"Truncated STL header"};
            count=Read32(countBytes.data());
            const std::uint64_t expected=84ull+static_cast<std::uint64_t>(count)*50ull;
            if(expected==fileSize)return LoadBinary(file,count,output);
        }
        file.clear();file.seekg(0);
        return LoadAscii(file,output);
    }

private:
    static std::uint32_t Read32(const unsigned char* p) noexcept {
        return static_cast<std::uint32_t>(p[0])|
            (static_cast<std::uint32_t>(p[1])<<8)|
            (static_cast<std::uint32_t>(p[2])<<16)|
            (static_cast<std::uint32_t>(p[3])<<24);
    }
    static float ReadFloat(const unsigned char* p) noexcept {
        return std::bit_cast<float>(Read32(p));
    }
    static bool Finite(math::Vec3 v) noexcept {
        return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);
    }
    static Result LoadBinary(std::istream& file,std::uint32_t count,
                             graphics::MeshData& output) {
        constexpr std::uint32_t MaxTriangles=2'000'000;
        if(count==0||count>MaxTriangles)return {false,"STL triangle count is outside supported limits"};
        graphics::MeshData candidate;
        candidate.vertices.reserve(static_cast<std::size_t>(count)*3);
        candidate.indices.reserve(static_cast<std::size_t>(count)*3);
        std::array<unsigned char,50> record{};
        for(std::uint32_t triangle=0;triangle<count;++triangle){
            if(!file.read(reinterpret_cast<char*>(record.data()),static_cast<std::streamsize>(record.size())))
                return {false,"Truncated binary STL triangle data"};
            math::Vec3 normal{ReadFloat(record.data()),ReadFloat(record.data()+4),ReadFloat(record.data()+8)};
            std::array<math::Vec3,3> points{};
            for(std::size_t v=0;v<3;++v){
                const auto* p=record.data()+12+v*12;
                points[v]={ReadFloat(p),ReadFloat(p+4),ReadFloat(p+8)};
                if(!Finite(points[v]))return {false,"Binary STL contains a non-finite vertex"};
            }
            if(!Finite(normal)||normal.lengthSquared()<=math::epsilon)
                normal=math::Vec3::cross(points[1]-points[0],points[2]-points[0]).normalized();
            else normal=normal.normalized();
            const auto base=static_cast<std::uint32_t>(candidate.vertices.size());
            for(const auto point:points)candidate.vertices.push_back({point,normal,{}});
            candidate.indices.insert(candidate.indices.end(),{base,base+1,base+2});
        }
        if(!candidate.IsValid())return {false,"Binary STL contains no valid triangles"};
        output=std::move(candidate);return {true,{},count};
    }
    static Result LoadAscii(std::istream& file,graphics::MeshData& output) {
        graphics::MeshData candidate;
        std::array<math::Vec3,3> triangle{};
        std::size_t vertexCount=0,triangles=0;
        std::string token;
        while(file>>token){
            if(token!="vertex")continue;
            math::Vec3 point{};
            if(!(file>>point.x>>point.y>>point.z)||!Finite(point))
                return {false,"Invalid ASCII STL vertex"};
            triangle[vertexCount++]=point;
            if(vertexCount==3){
                if(++triangles>2'000'000)return {false,"ASCII STL exceeds supported triangle limit"};
                const auto normal=math::Vec3::cross(triangle[1]-triangle[0],triangle[2]-triangle[0]).normalized();
                const auto base=static_cast<std::uint32_t>(candidate.vertices.size());
                for(const auto p:triangle)candidate.vertices.push_back({p,normal,{}});
                candidate.indices.insert(candidate.indices.end(),{base,base+1,base+2});
                vertexCount=0;
            }
        }
        if(file.bad())return {false,"I/O error while reading ASCII STL"};
        if(vertexCount!=0||!candidate.IsValid())return {false,"ASCII STL has incomplete or missing triangles"};
        output=std::move(candidate);return {true,{},triangles};
    }
};

} // namespace gmc::assets
