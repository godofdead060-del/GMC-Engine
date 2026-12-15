#pragma once
#include "gmc/math/Math.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>
namespace gmc::graphics {
struct Vertex { math::Vec3 position{};math::Vec3 normal{0,1,0};math::Vec2 uv{}; };
struct Bounds { math::Vec3 min{},max{}; };
struct MeshData {
    std::vector<Vertex> vertices;std::vector<std::uint32_t> indices;
    [[nodiscard]] bool IsValid()const noexcept{
        if(vertices.empty()||indices.empty()||indices.size()%3!=0)return false;
        for(auto i:indices)if(i>=vertices.size())return false;return true;
    }
    [[nodiscard]] Bounds CalculateBounds()const noexcept{
        if(vertices.empty())return {};
        Bounds b{vertices.front().position,vertices.front().position};
        for(const auto& v:vertices){b.min.x=std::min(b.min.x,v.position.x);b.min.y=std::min(b.min.y,v.position.y);b.min.z=std::min(b.min.z,v.position.z);
            b.max.x=std::max(b.max.x,v.position.x);b.max.y=std::max(b.max.y,v.position.y);b.max.z=std::max(b.max.z,v.position.z);}return b;
    }
};
class MeshFactory {
public:
    static MeshData Cube(float size=1.0f){
        if(!(size>0))throw std::invalid_argument("Cube size must be positive");
        const float h=size*0.5f;MeshData m;
        const math::Vec3 normals[]={{0,0,1},{0,0,-1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0}};
        const math::Vec3 p[6][4]={{{-h,-h,h},{h,-h,h},{h,h,h},{-h,h,h}},{{h,-h,-h},{-h,-h,-h},{-h,h,-h},{h,h,-h}},
            {{h,-h,h},{h,-h,-h},{h,h,-h},{h,h,h}},{{-h,-h,-h},{-h,-h,h},{-h,h,h},{-h,h,-h}},
            {{-h,h,h},{h,h,h},{h,h,-h},{-h,h,-h}},{{-h,-h,-h},{h,-h,-h},{h,-h,h},{-h,-h,h}}};
        const math::Vec2 uv[4]={{0,0},{1,0},{1,1},{0,1}};
        for(int f=0;f<6;++f){const auto base=static_cast<std::uint32_t>(m.vertices.size());for(int v=0;v<4;++v)m.vertices.push_back({p[f][v],normals[f],uv[v]});
            m.indices.insert(m.indices.end(),{base,base+1,base+2,base,base+2,base+3});}return m;
    }
    static MeshData Plane(float width=1.0f,float depth=1.0f){
        if(!(width>0&&depth>0))throw std::invalid_argument("Plane dimensions must be positive");const float x=width*.5f,z=depth*.5f;
        MeshData m;m.vertices={{{-x,0,-z},{0,1,0},{0,0}},{{x,0,-z},{0,1,0},{1,0}},{{x,0,z},{0,1,0},{1,1}},{{-x,0,z},{0,1,0},{0,1}}};
        m.indices={0,2,1,0,3,2};return m;
    }
    static MeshData UvSphere(float radius=0.5f,std::uint32_t segments=24,std::uint32_t rings=16){
        if(!(radius>0)||segments<3||rings<2)throw std::invalid_argument("Invalid sphere dimensions");MeshData m;
        for(std::uint32_t y=0;y<=rings;++y){const float v=float(y)/rings,phi=v*math::pi;
            for(std::uint32_t x=0;x<=segments;++x){const float u=float(x)/segments,theta=u*2*math::pi;
                math::Vec3 n{std::sin(phi)*std::cos(theta),std::cos(phi),std::sin(phi)*std::sin(theta)};m.vertices.push_back({n*radius,n,{u,v}});}}
        for(std::uint32_t y=0;y<rings;++y)for(std::uint32_t x=0;x<segments;++x){const auto a=y*(segments+1)+x,b=a+segments+1;
            m.indices.insert(m.indices.end(),{a,a+1,b,a+1,b+1,b});}return m;
    }
};
}
