#pragma once
#include "gmc/graphics/Mesh.hpp"
#include <cmath>
#include <cstdint>

namespace gmc::graphics {

// Procedural starter props are real editable meshes with non-box silhouettes.
// They are deliberately lightweight; higher-detail scanned/PBR packs can be
// added separately without increasing the base editor download.
class StarterAssets {
    static void Append(MeshData& out, const MeshData& part, math::Vec3 scale, math::Vec3 offset) {
        const auto base=static_cast<std::uint32_t>(out.vertices.size());
        for(auto v:part.vertices) {
            v.position={v.position.x*scale.x+offset.x,v.position.y*scale.y+offset.y,v.position.z*scale.z+offset.z};
            v.normal=math::Vec3{v.normal.x/scale.x,v.normal.y/scale.y,v.normal.z/scale.z}.normalized();
            out.vertices.push_back(v);
        }
        for(auto i:part.indices) out.indices.push_back(base+i);
    }
    static MeshData Cylinder(float radius,float height,unsigned sides=16) {
        MeshData m;
        for(unsigned i=0;i<=sides;++i) {
            const float a=2.0f*math::pi*float(i)/float(sides);
            const float x=std::cos(a),z=std::sin(a);
            m.vertices.push_back({{x*radius,-height*.5f,z*radius},{x,0,z},{float(i)/sides,0}});
            m.vertices.push_back({{x*radius,height*.5f,z*radius},{x,0,z},{float(i)/sides,1}});
        }
        for(unsigned i=0;i<sides;++i) {
            const auto a=i*2;
            m.indices.insert(m.indices.end(),{a,a+1,a+2,a+1,a+3,a+2});
        }
        return m;
    }
    static MeshData Cone(float radius,float height,unsigned sides=20) {
        MeshData m;
        m.vertices.push_back({{0,height*.5f,0},{0,1,0},{.5f,1}});
        for(unsigned i=0;i<sides;++i) {
            const float a=2.0f*math::pi*float(i)/float(sides);
            m.vertices.push_back({{radius*std::cos(a),-height*.5f,radius*std::sin(a)},
                math::Vec3{std::cos(a),radius/height,std::sin(a)}.normalized(),
                {float(i)/sides,0}});
        }
        for(unsigned i=0;i<sides;++i) m.indices.insert(m.indices.end(),{0,1+i,1+(i+1)%sides});
        return m;
    }
    static MeshData GableRoof() {
        MeshData m;
        const math::Vec3 p[]={{-1.05f,0.0f,-1.0f},{1.05f,0.0f,-1.0f},{0,0.85f,-1.0f},
            {-1.05f,0.0f,1.0f},{1.05f,0.0f,1.0f},{0,0.85f,1.0f}};
        for(auto v:p)m.vertices.push_back({v,{0,1,0},{0,0}});
        m.indices={0,2,1,3,4,5,0,1,4,0,4,3,0,3,5,0,5,2,1,2,5,1,5,4};
        return m;
    }
public:
    static MeshData Tree() {
        MeshData out;
        Append(out,Cylinder(.16f,2.2f),{1,1,1},{0,1.1f,0});
        const auto leaf=MeshFactory::UvSphere(.78f,24,16);
        Append(out,leaf,{1.0f,1.05f,.95f},{0,2.55f,0});
        Append(out,MeshFactory::UvSphere(.57f,20,14),{1,1,1},{-.48f,2.25f,.18f});
        Append(out,MeshFactory::UvSphere(.56f,20,14),{1,1,1},{.48f,2.28f,-.12f});
        Append(out,MeshFactory::UvSphere(.48f,18,12),{1,1,1},{.05f,2.92f,.08f});
        return out;
    }
    static MeshData Pine() {
        MeshData out;
        Append(out,Cylinder(.13f,2.4f),{1,1,1},{0,1.2f,0});
        Append(out,Cone(1.0f,1.65f,24),{1,1,1},{0,1.85f,0});
        Append(out,Cone(.78f,1.45f,24),{1,1,1},{0,2.55f,0});
        Append(out,Cone(.55f,1.25f,24),{1,1,1},{0,3.15f,0});
        return out;
    }
    static MeshData House() {
        MeshData out;
        Append(out,MeshFactory::Cube(),{2.0f,1.55f,1.8f},{0,.78f,0});
        Append(out,GableRoof(),{1,1,1},{0,1.55f,0});
        Append(out,MeshFactory::Cube(),{.48f,.92f,.10f},{0,.47f,.96f});
        Append(out,MeshFactory::Cube(),{.42f,.48f,.08f},{-.62f,1.02f,.96f});
        Append(out,MeshFactory::Cube(),{.42f,.48f,.08f},{.62f,1.02f,.96f});
        Append(out,Cylinder(.10f,.10f,12),{1,1,1},{.16f,.48f,1.03f});
        return out;
    }
    static MeshData Rock() {
        MeshData out;
        Append(out,MeshFactory::UvSphere(.65f,20,12),{1.25f,.72f,.92f},{0,.42f,0});
        Append(out,MeshFactory::UvSphere(.42f,16,10),{.9f,.85f,.8f},{-.38f,.38f,.08f});
        Append(out,MeshFactory::UvSphere(.35f,16,10),{1.1f,.9f,.9f},{.36f,.32f,-.12f});
        return out;
    }
    static MeshData StreetLamp() {
        MeshData out;
        Append(out,Cylinder(.075f,3.4f,14),{1,1,1},{0,1.7f,0});
        Append(out,Cylinder(.055f,1.0f,12),{1,1,1},{.43f,3.28f,0});
        Append(out,MeshFactory::UvSphere(.22f,16,10),{1,1,1},{.86f,3.2f,0});
        Append(out,Cone(.28f,.25f,16),{1,1,1},{.86f,3.43f,0});
        return out;
    }
    static MeshData Bench() {
        MeshData out;
        for(int i=0;i<4;++i)Append(out,MeshFactory::Cube(),{1.65f,.12f,.20f},{0,.72f,float(i)*.22f-.33f});
        Append(out,MeshFactory::Cube(),{1.65f,.58f,.12f},{0,1.10f,-.42f});
        for(float x:{-.62f,.62f}) {
            Append(out,Cylinder(.065f,.72f,12),{1,1,1},{x,.36f,-.27f});
            Append(out,Cylinder(.065f,.72f,12),{1,1,1},{x,.36f,.27f});
        }
        return out;
    }
};

} // namespace gmc::graphics
