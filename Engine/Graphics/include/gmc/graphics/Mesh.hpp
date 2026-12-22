#pragma once
#include "gmc/math/Math.hpp"
#include "gmc/graphics/Texture.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>
#include <memory>
#include <string>
namespace gmc::graphics {
struct Vertex {
    math::Vec3 position{};
    math::Vec3 normal{0,1,0};
    math::Vec2 uv{};
    math::Vec2 uv1{};
    math::Vec3 color{1,1,1};
    std::array<std::uint16_t,8> joints{};
    std::array<float,8> weights{};
};
struct SkeletonJoint {
    std::string name;
    std::int32_t parent{-1};
    math::Transform bindLocal{};
    math::Mat4 inverseBindMatrix{math::Mat4::identity()};
};
enum class AnimationInterpolation : std::uint8_t { Linear, Step, CubicSpline };
struct Vec3AnimationKey {
    float time{};
    math::Vec3 value{};
    math::Vec3 inTangent{},outTangent{};
};
struct QuaternionAnimationKey {
    float time{};
    math::Quaternion value{};
    math::Quaternion inTangent{},outTangent{};
};
struct JointAnimationTrack {
    std::uint16_t jointIndex{};
    AnimationInterpolation translationInterpolation{AnimationInterpolation::Linear};
    AnimationInterpolation rotationInterpolation{AnimationInterpolation::Linear};
    AnimationInterpolation scaleInterpolation{AnimationInterpolation::Linear};
    std::vector<Vec3AnimationKey> translations,scales;
    std::vector<QuaternionAnimationKey> rotations;
};
struct SkeletalAnimationClip {
    std::string name{"Animation"};
    float duration{};
    std::vector<JointAnimationTrack> tracks;
};
struct Skeleton {
    std::vector<SkeletonJoint> joints;
    [[nodiscard]] bool IsValid() const noexcept {
        if (joints.empty() || joints.size() > 128) return false;
        for (std::size_t i=0;i<joints.size();++i) {
            if (joints[i].parent < -1 || joints[i].parent >= static_cast<std::int32_t>(joints.size()) ||
                joints[i].parent == static_cast<std::int32_t>(i)) return false;
            for (float value : joints[i].inverseBindMatrix.data)
                if (!std::isfinite(value)) return false;
            // Reject indirect parent cycles before recursive pose evaluation.
            std::int32_t parent=joints[i].parent;
            for(std::size_t depth=0;parent>=0;++depth) {
                if(depth>=joints.size())return false;
                parent=joints[static_cast<std::size_t>(parent)].parent;
            }
        }
        return true;
    }
};
struct Bounds { math::Vec3 min{},max{}; };
struct TextureUvTransform {
    math::Vec2 offset{};
    math::Vec2 scale{1.0f,1.0f};
    float rotation{};
    std::uint8_t texCoord{};
};
struct MeshMaterial {
    std::string name;
    math::Vec3 baseColor{1.0f,1.0f,1.0f};
    float roughness{1.0f};
    float metallic{0.0f};
    std::shared_ptr<TextureData> albedoTexture{};
    std::string albedoTexturePath;
    std::shared_ptr<TextureData> metallicRoughnessTexture{};
    std::string metallicRoughnessTexturePath;
    std::shared_ptr<TextureData> normalTexture{};
    std::string normalTexturePath;
    std::shared_ptr<TextureData> occlusionTexture{};
    std::string occlusionTexturePath;
    std::shared_ptr<TextureData> emissiveTexture{};
    std::string emissiveTexturePath;
    TextureUvTransform albedoUvTransform{},metallicRoughnessUvTransform{},normalUvTransform{};
    TextureUvTransform occlusionUvTransform{},emissiveUvTransform{};
    math::Vec3 emissiveFactor{};
    float normalScale{1.0f};
    float occlusionStrength{1.0f};
};
struct SubmeshRange {
    std::uint32_t firstIndex{};
    std::uint32_t indexCount{};
    std::uint32_t materialIndex{};
};
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<MeshMaterial> materials;
    std::vector<SubmeshRange> submeshes;
    Skeleton skeleton{};
    std::vector<SkeletalAnimationClip> animations;
    [[nodiscard]] bool IsValid()const noexcept{
        if(vertices.empty()||indices.empty()||indices.size()%3!=0)return false;
        for(auto i:indices)if(i>=vertices.size())return false;
        if (!skeleton.joints.empty() && !skeleton.IsValid()) return false;
        for(const auto& vertex:vertices){
            float total=0.0f;
            for(std::size_t i=0;i<8;++i){
                if(!std::isfinite(vertex.weights[i])||vertex.weights[i]<0.0f) return false;
                if(vertex.weights[i]>0.0f && vertex.joints[i]>=skeleton.joints.size()) return false;
                total+=vertex.weights[i];
            }
            if(!skeleton.joints.empty()&&total<=math::epsilon)return false;
            if(total>math::epsilon && std::abs(total-1.0f)>0.02f) return false;
        }
        for(const auto& range:submeshes){
            if(range.indexCount==0||range.firstIndex>indices.size()||
               range.indexCount>indices.size()-range.firstIndex||
               (!materials.empty()&&range.materialIndex>=materials.size()))return false;
        }
        return true;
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
    static MeshData Terrain(float width=20.0f,float depth=20.0f,std::uint32_t segmentsX=64,std::uint32_t segmentsZ=64,float amplitude=1.5f,float frequency=0.22f){
        if(!(width>0&&depth>0)||segmentsX<2||segmentsZ<2||segmentsX>256||segmentsZ>256||amplitude<0||frequency<=0)
            throw std::invalid_argument("Invalid terrain dimensions or resolution");
        MeshData m;
        m.vertices.reserve(static_cast<std::size_t>(segmentsX+1)*(segmentsZ+1));
        m.indices.reserve(static_cast<std::size_t>(segmentsX)*segmentsZ*6);
        auto heightAt=[&](float x,float z){
            return amplitude*(0.48f*std::sin(x*frequency)*std::cos(z*frequency*0.83f)
                +0.22f*std::sin((x+z)*frequency*1.9f)
                +0.12f*std::cos((x-z)*frequency*3.1f));
        };
        for(std::uint32_t z=0;z<=segmentsZ;++z){
            const float v=static_cast<float>(z)/segmentsZ;
            for(std::uint32_t x=0;x<=segmentsX;++x){
                const float u=static_cast<float>(x)/segmentsX;
                const float px=(u-0.5f)*width,pz=(v-0.5f)*depth;
                const float h=heightAt(px,pz);
                const float hx=heightAt(px+0.05f,pz)-heightAt(px-0.05f,pz);
                const float hz=heightAt(px,pz+0.05f)-heightAt(px,pz-0.05f);
                const math::Vec3 normal=math::Vec3{-hx,0.1f,-hz}.normalized();
                m.vertices.push_back({{px,h,pz},normal,{u,v}});
            }
        }
        for(std::uint32_t z=0;z<segmentsZ;++z)for(std::uint32_t x=0;x<segmentsX;++x){
            const std::uint32_t a=z*(segmentsX+1)+x,b=a+1,c=a+segmentsX+1,d=c+1;
            m.indices.insert(m.indices.end(),{a,c,b,b,c,d});
        }
        return m;
    }
    // Stylized starter assets assembled from editable mesh primitives.
    // These are built-in blockout assets, not downloaded or photorealistic models.
    static MeshData Character(){
        MeshData out;
        auto add=[&](MeshData part,math::Vec3 scale,math::Vec3 offset){
            const auto base=static_cast<std::uint32_t>(out.vertices.size());
            for(auto v:part.vertices){
                v.position={v.position.x*scale.x+offset.x,v.position.y*scale.y+offset.y,v.position.z*scale.z+offset.z};
                v.normal=math::Vec3{v.normal.x/scale.x,v.normal.y/scale.y,v.normal.z/scale.z}.normalized();
                out.vertices.push_back(v);
            }
            for(auto i:part.indices)out.indices.push_back(base+i);
        };
        add(Cube(),{0.72f,0.92f,0.38f},{0,0.05f,0});       // torso
        add(UvSphere(0.31f,20,14),{1,1,1},{0,0.82f,0});    // head
        add(Cube(),{0.24f,0.78f,0.25f},{-0.48f,-0.05f,0}); // left arm
        add(Cube(),{0.24f,0.78f,0.25f},{0.48f,-0.05f,0});  // right arm
        add(Cube(),{0.29f,0.92f,0.30f},{-0.19f,-0.87f,0}); // left leg
        add(Cube(),{0.29f,0.92f,0.30f},{0.19f,-0.87f,0});  // right leg
        return out;
    }
    static MeshData Car(){
        MeshData out;
        auto add=[&](MeshData part,math::Vec3 scale,math::Vec3 offset){
            const auto base=static_cast<std::uint32_t>(out.vertices.size());
            for(auto v:part.vertices){
                v.position={v.position.x*scale.x+offset.x,v.position.y*scale.y+offset.y,v.position.z*scale.z+offset.z};
                v.normal=math::Vec3{v.normal.x/scale.x,v.normal.y/scale.y,v.normal.z/scale.z}.normalized();
                out.vertices.push_back(v);
            }
            for(auto i:part.indices)out.indices.push_back(base+i);
        };
        add(Cube(),{2.2f,0.48f,1.05f},{0,0.15f,0});         // chassis
        add(Cube(),{1.18f,0.48f,0.88f},{-0.12f,0.58f,0});  // cabin
        add(UvSphere(0.34f,16,10),{1,1,1},{-0.72f,-0.22f,0.56f});
        add(UvSphere(0.34f,16,10),{1,1,1},{0.72f,-0.22f,0.56f});
        add(UvSphere(0.34f,16,10),{1,1,1},{-0.72f,-0.22f,-0.56f});
        add(UvSphere(0.34f,16,10),{1,1,1},{0.72f,-0.22f,-0.56f});
        return out;
    }
    static MeshData Cylinder(float radius=0.5f,float height=1.0f,std::uint32_t segments=24){
        if(!(radius>0&&height>0)||segments<3||segments>512)throw std::invalid_argument("Invalid cylinder dimensions");
        MeshData m;
        for(std::uint32_t i=0;i<=segments;++i){
            const float u=float(i)/segments,a=u*2.0f*math::pi,x=std::cos(a),z=std::sin(a);
            m.vertices.push_back({{x*radius,-height*.5f,z*radius},{x,0,z},{u,0}});
            m.vertices.push_back({{x*radius,height*.5f,z*radius},{x,0,z},{u,1}});
        }
        for(std::uint32_t i=0;i<segments;++i){const auto a=i*2;m.indices.insert(m.indices.end(),{a,a+1,a+2,a+1,a+3,a+2});}
        const auto bottom=static_cast<std::uint32_t>(m.vertices.size());
        m.vertices.push_back({{0,-height*.5f,0},{0,-1,0},{.5f,.5f}});
        const auto top=static_cast<std::uint32_t>(m.vertices.size());
        m.vertices.push_back({{0,height*.5f,0},{0,1,0},{.5f,.5f}});
        for(std::uint32_t i=0;i<segments;++i){
            const float a=float(i)*2.0f*math::pi/segments,b=float(i+1)*2.0f*math::pi/segments;
            const auto base=static_cast<std::uint32_t>(m.vertices.size());
            m.vertices.push_back({{radius*std::cos(a),-height*.5f,radius*std::sin(a)},{0,-1,0},{0,0}});
            m.vertices.push_back({{radius*std::cos(b),-height*.5f,radius*std::sin(b)},{0,-1,0},{1,0}});
            m.indices.insert(m.indices.end(),{bottom,base+1,base});
            const auto upper=static_cast<std::uint32_t>(m.vertices.size());
            m.vertices.push_back({{radius*std::cos(a),height*.5f,radius*std::sin(a)},{0,1,0},{0,0}});
            m.vertices.push_back({{radius*std::cos(b),height*.5f,radius*std::sin(b)},{0,1,0},{1,0}});
            m.indices.insert(m.indices.end(),{top,upper,upper+1});
        }
        return m;
    }
    static MeshData Cone(float radius=0.5f,float height=1.0f,std::uint32_t segments=24){
        if(!(radius>0&&height>0)||segments<3||segments>512)throw std::invalid_argument("Invalid cone dimensions");
        MeshData m;
        const auto tip=std::uint32_t(0);
        m.vertices.push_back({{0,height*.5f,0},{0,1,0},{.5f,1}});
        for(std::uint32_t i=0;i<segments;++i){
            const float a=float(i)*2.0f*math::pi/segments,b=float(i+1)*2.0f*math::pi/segments;
            const auto base=static_cast<std::uint32_t>(m.vertices.size());
            const math::Vec3 na=math::Vec3{std::cos(a),radius/height,std::sin(a)}.normalized();
            const math::Vec3 nb=math::Vec3{std::cos(b),radius/height,std::sin(b)}.normalized();
            m.vertices.push_back({{radius*std::cos(a),-height*.5f,radius*std::sin(a)},na,{float(i)/segments,0}});
            m.vertices.push_back({{radius*std::cos(b),-height*.5f,radius*std::sin(b)},nb,{float(i+1)/segments,0}});
            m.indices.insert(m.indices.end(),{tip,base,base+1});
        }
        const auto center=static_cast<std::uint32_t>(m.vertices.size());
        m.vertices.push_back({{0,-height*.5f,0},{0,-1,0},{.5f,.5f}});
        for(std::uint32_t i=0;i<segments;++i){
            const float a=float(i)*2.0f*math::pi/segments,b=float(i+1)*2.0f*math::pi/segments;
            const auto base=static_cast<std::uint32_t>(m.vertices.size());
            m.vertices.push_back({{radius*std::cos(a),-height*.5f,radius*std::sin(a)},{0,-1,0},{0,0}});
            m.vertices.push_back({{radius*std::cos(b),-height*.5f,radius*std::sin(b)},{0,-1,0},{1,0}});
            m.indices.insert(m.indices.end(),{center,base+1,base});
        }
        return m;
    }
    static MeshData Torus(float majorRadius=0.65f,float minorRadius=0.18f,std::uint32_t majorSegments=32,std::uint32_t minorSegments=12){
        if(!(majorRadius>minorRadius&&minorRadius>0)||majorSegments<3||minorSegments<3||majorSegments>256||minorSegments>128)
            throw std::invalid_argument("Invalid torus dimensions");
        MeshData m;
        for(std::uint32_t i=0;i<=majorSegments;++i){
            const float u=float(i)/majorSegments,a=u*2.0f*math::pi;
            for(std::uint32_t j=0;j<=minorSegments;++j){
                const float v=float(j)/minorSegments,b=v*2.0f*math::pi;
                const math::Vec3 n{std::cos(a)*std::cos(b),std::sin(b),std::sin(a)*std::cos(b)};
                m.vertices.push_back({{(majorRadius+minorRadius*std::cos(b))*std::cos(a),
                    minorRadius*std::sin(b),(majorRadius+minorRadius*std::cos(b))*std::sin(a)},n,{u,v}});
            }
        }
        for(std::uint32_t i=0;i<majorSegments;++i)for(std::uint32_t j=0;j<minorSegments;++j){
            const auto a=i*(minorSegments+1)+j,b=a+minorSegments+1;
            m.indices.insert(m.indices.end(),{a,b,a+1,a+1,b,b+1});
        }
        return m;
    }
    static MeshData Capsule(float radius=0.35f,float height=1.6f,std::uint32_t segments=20,std::uint32_t hemisphereRings=8){
        if(!(radius>0&&height>=2.0f*radius)||segments<3||hemisphereRings<2||segments>256||hemisphereRings>64)
            throw std::invalid_argument("Invalid capsule dimensions");
        MeshData m;
        const float halfCylinder=(height-2.0f*radius)*.5f;
        const std::uint32_t rings=hemisphereRings*2+2;
        for(std::uint32_t y=0;y<=rings;++y){
            float py=0,rr=radius;
            if(y<=hemisphereRings){
                const float t=float(y)/hemisphereRings,angle=-math::pi*.5f+t*math::pi*.5f;
                py=-halfCylinder+radius*std::sin(angle);rr=radius*std::cos(angle);
            }else if(y<=hemisphereRings+1){py=halfCylinder;rr=radius;}
            else{
                const float t=float(y-(hemisphereRings+1))/hemisphereRings,angle=t*math::pi*.5f;
                py=halfCylinder+radius*std::sin(angle);rr=radius*std::cos(angle);
            }
            for(std::uint32_t x=0;x<=segments;++x){
                const float u=float(x)/segments,a=u*2.0f*math::pi;
                const math::Vec3 n{std::cos(a)*rr/radius,(py<-halfCylinder||py>halfCylinder)?(py<0?-1.0f:1.0f):0.0f,std::sin(a)*rr/radius};
                m.vertices.push_back({{rr*std::cos(a),py,rr*std::sin(a)},n.normalized(),{u,float(y)/rings}});
            }
        }
        for(std::uint32_t y=0;y<rings;++y)for(std::uint32_t x=0;x<segments;++x){
            const auto a=y*(segments+1)+x,b=a+segments+1;
            m.indices.insert(m.indices.end(),{a,a+1,b,a+1,b+1,b});
        }
        return m;
    }
    static MeshData Pyramid(float size=1.0f,float height=1.0f){
        if(!(size>0&&height>0))throw std::invalid_argument("Invalid pyramid dimensions");
        const float h=size*.5f;MeshData m;
        const math::Vec3 base[4]={{-h,0,-h},{h,0,-h},{h,0,h},{-h,0,h}};
        const math::Vec3 tip{0,height,0};
        for(int i=0;i<4;++i){
            const auto a=base[i],b=base[(i+1)%4];
            const auto n=math::Vec3::cross(b-a,tip-a).normalized();
            const auto start=static_cast<std::uint32_t>(m.vertices.size());
            m.vertices.push_back({a,n,{0,0}});m.vertices.push_back({b,n,{1,0}});m.vertices.push_back({tip,n,{.5f,1}});
            m.indices.insert(m.indices.end(),{start,start+1,start+2});
        }
        const auto start=static_cast<std::uint32_t>(m.vertices.size());
        for(int i=0;i<4;++i)m.vertices.push_back({base[i],{0,-1,0},{float(i==1||i==2),float(i>=2)}});
        m.indices.insert(m.indices.end(),{start,start+2,start+1,start,start+3,start+2});
        return m;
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
