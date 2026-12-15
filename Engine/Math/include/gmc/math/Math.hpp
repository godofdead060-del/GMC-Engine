#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>

namespace gmc::math {
inline constexpr float pi = 3.14159265358979323846f;
inline constexpr float epsilon = 1.0e-6f;
[[nodiscard]] constexpr float radians(float d) noexcept { return d * (pi / 180.0f); }
[[nodiscard]] constexpr float degrees(float r) noexcept { return r * (180.0f / pi); }
[[nodiscard]] constexpr float clamp(float v, float lo, float hi) noexcept {
    return v < lo ? lo : (v > hi ? hi : v);
}
struct Vec2 {
    float x{}, y{};
    constexpr Vec2() = default;
    constexpr Vec2(float X,float Y):x(X),y(Y){}
    [[nodiscard]] constexpr Vec2 operator+(Vec2 v) const noexcept { return {x+v.x,y+v.y}; }
    [[nodiscard]] constexpr Vec2 operator-(Vec2 v) const noexcept { return {x-v.x,y-v.y}; }
    [[nodiscard]] constexpr Vec2 operator*(float s) const noexcept { return {x*s,y*s}; }
    [[nodiscard]] float length() const noexcept { return std::sqrt(x*x+y*y); }
    [[nodiscard]] Vec2 normalized() const noexcept { const auto l=length(); return l<=epsilon?Vec2{}:Vec2{x/l,y/l}; }
    [[nodiscard]] static constexpr float dot(Vec2 a,Vec2 b) noexcept { return a.x*b.x+a.y*b.y; }
};
struct Vec3 {
    float x{}, y{}, z{};
    constexpr Vec3() = default;
    constexpr Vec3(float X,float Y,float Z):x(X),y(Y),z(Z){}
    [[nodiscard]] constexpr Vec3 operator+(Vec3 v) const noexcept { return {x+v.x,y+v.y,z+v.z}; }
    [[nodiscard]] constexpr Vec3 operator-() const noexcept { return {-x,-y,-z}; }
    [[nodiscard]] constexpr Vec3 operator*(float s) const noexcept { return {x*s,y*s,z*s}; }
    [[nodiscard]] constexpr Vec3 operator*(Vec3 v) const noexcept { return {x*v.x,y*v.y,z*v.z}; }
    [[nodiscard]] constexpr Vec3 operator/(float s) const { if(std::abs(s)<=epsilon) throw std::domain_error("Vec3 division by zero"); return {x/s,y/s,z/s}; }
    [[nodiscard]] constexpr Vec3 operator-(Vec3 v) const noexcept { return {x-v.x,y-v.y,z-v.z}; }
    constexpr Vec3& operator+=(Vec3 v) noexcept { x+=v.x;y+=v.y;z+=v.z;return *this; }
    [[nodiscard]] constexpr float lengthSquared() const noexcept { return x*x+y*y+z*z; }
    [[nodiscard]] float length() const noexcept { return std::sqrt(lengthSquared()); }
    [[nodiscard]] Vec3 normalized() const noexcept { const auto l=length();return l<=epsilon?Vec3{}:Vec3{x/l,y/l,z/l}; }
    [[nodiscard]] static constexpr float dot(Vec3 a,Vec3 b) noexcept { return a.x*b.x+a.y*b.y+a.z*b.z; }
    [[nodiscard]] static constexpr Vec3 cross(Vec3 a,Vec3 b) noexcept {
        return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    }
    [[nodiscard]] static float distance(Vec3 a,Vec3 b) noexcept { return (a-b).length(); }
};
[[nodiscard]] constexpr Vec3 operator*(float s,Vec3 v) noexcept { return v*s; }

struct Quaternion {
    float x{},y{},z{},w{1.0f};
    constexpr Quaternion() = default;
    constexpr Quaternion(float X,float Y,float Z,float W):x(X),y(Y),z(Z),w(W){}
    [[nodiscard]] static Quaternion axisAngle(Vec3 axis,float angle) noexcept {
        axis=axis.normalized(); const float h=angle*0.5f,s=std::sin(h);
        return {axis.x*s,axis.y*s,axis.z*s,std::cos(h)};
    }
    [[nodiscard]] Quaternion normalized() const noexcept {
        const float l=std::sqrt(x*x+y*y+z*z+w*w);
        return l<=epsilon?Quaternion{}:Quaternion{x/l,y/l,z/l,w/l};
    }
    [[nodiscard]] constexpr Quaternion conjugate() const noexcept { return {-x,-y,-z,w}; }
    [[nodiscard]] constexpr Quaternion operator*(Quaternion q) const noexcept {
        return {w*q.x+x*q.w+y*q.z-z*q.y,w*q.y-x*q.z+y*q.w+z*q.x,
                w*q.z+x*q.y-y*q.x+z*q.w,w*q.w-x*q.x-y*q.y-z*q.z};
    }
    [[nodiscard]] Vec3 rotate(Vec3 v) const noexcept {
        const auto q=normalized(); const Quaternion p{v.x,v.y,v.z,0};
        const auto r=q*p*q.conjugate(); return {r.x,r.y,r.z};
    }
};
struct Mat4 {
    std::array<float,16> data{};
    [[nodiscard]] static constexpr Mat4 identity() noexcept {
        Mat4 m{};m.data[0]=m.data[5]=m.data[10]=m.data[15]=1;return m;
    }
    [[nodiscard]] static constexpr Mat4 translation(Vec3 t) noexcept {
        auto m=identity();m.data[12]=t.x;m.data[13]=t.y;m.data[14]=t.z;return m;
    }
    [[nodiscard]] static constexpr Mat4 scale(Vec3 s) noexcept {
        Mat4 m{};m.data[0]=s.x;m.data[5]=s.y;m.data[10]=s.z;m.data[15]=1;return m;
    }
    [[nodiscard]] static Mat4 rotation(Quaternion in) noexcept {
        const auto q=in.normalized();const float xx=q.x*q.x,yy=q.y*q.y,zz=q.z*q.z;
        const float xy=q.x*q.y,xz=q.x*q.z,yz=q.y*q.z,wx=q.w*q.x,wy=q.w*q.y,wz=q.w*q.z;
        auto m=identity();
        m.data[0]=1-2*(yy+zz);m.data[1]=2*(xy+wz);m.data[2]=2*(xz-wy);
        m.data[4]=2*(xy-wz);m.data[5]=1-2*(xx+zz);m.data[6]=2*(yz+wx);
        m.data[8]=2*(xz+wy);m.data[9]=2*(yz-wx);m.data[10]=1-2*(xx+yy);return m;
    }
    [[nodiscard]] constexpr float& at(std::size_t r,std::size_t c) noexcept { return data[c*4+r]; }
    [[nodiscard]] constexpr float at(std::size_t r,std::size_t c) const noexcept { return data[c*4+r]; }
    [[nodiscard]] constexpr Mat4 operator*(const Mat4& b) const noexcept {
        Mat4 o{};for(std::size_t c=0;c<4;c++)for(std::size_t r=0;r<4;r++)
        for(std::size_t k=0;k<4;k++)o.at(r,c)+=at(r,k)*b.at(k,c);return o;
    }
    [[nodiscard]] static Mat4 perspective(float fovRadians,float aspect,float nearPlane,float farPlane) {
        if(aspect<=epsilon||nearPlane<=epsilon||farPlane<=nearPlane) throw std::invalid_argument("Invalid perspective parameters");
        const float f=1.0f/std::tan(fovRadians*0.5f); Mat4 m{};
        m.data[0]=f/aspect; m.data[5]=f; m.data[10]=(farPlane+nearPlane)/(nearPlane-farPlane);
        m.data[11]=-1.0f; m.data[14]=(2.0f*farPlane*nearPlane)/(nearPlane-farPlane); return m;
    }
    [[nodiscard]] static Mat4 orthographic(float left,float right,float bottom,float top,float nearPlane,float farPlane) {
        if(std::abs(right-left)<=epsilon||std::abs(top-bottom)<=epsilon||std::abs(farPlane-nearPlane)<=epsilon) throw std::invalid_argument("Invalid orthographic parameters");
        Mat4 m=identity();m.data[0]=2.0f/(right-left);m.data[5]=2.0f/(top-bottom);m.data[10]=-2.0f/(farPlane-nearPlane);
        m.data[12]=-(right+left)/(right-left);m.data[13]=-(top+bottom)/(top-bottom);m.data[14]=-(farPlane+nearPlane)/(farPlane-nearPlane);return m;
    }
    [[nodiscard]] static Mat4 lookAt(Vec3 eye,Vec3 target,Vec3 up) noexcept {
        const Vec3 f=(target-eye).normalized(), s=Vec3::cross(f,up).normalized(), u=Vec3::cross(s,f);
        Mat4 m=identity(); m.data[0]=s.x;m.data[4]=s.y;m.data[8]=s.z;
        m.data[1]=u.x;m.data[5]=u.y;m.data[9]=u.z;
        m.data[2]=-f.x;m.data[6]=-f.y;m.data[10]=-f.z;
        m.data[12]=-Vec3::dot(s,eye);m.data[13]=-Vec3::dot(u,eye);m.data[14]=Vec3::dot(f,eye); return m;
    }
    [[nodiscard]] Vec3 transformPoint(Vec3 v) const noexcept {
        const float x=at(0,0)*v.x+at(0,1)*v.y+at(0,2)*v.z+at(0,3);
        const float y=at(1,0)*v.x+at(1,1)*v.y+at(1,2)*v.z+at(1,3);
        const float z=at(2,0)*v.x+at(2,1)*v.y+at(2,2)*v.z+at(2,3);
        const float w=at(3,0)*v.x+at(3,1)*v.y+at(3,2)*v.z+at(3,3);
        return std::abs(w)<=epsilon?Vec3{x,y,z}:Vec3{x/w,y/w,z/w};
    }
};
struct Transform {
    Vec3 position{};
    Quaternion rotation{};
    Vec3 scale{1,1,1};
    [[nodiscard]] Mat4 matrix() const noexcept {
        return Mat4::translation(position)*Mat4::rotation(rotation)*Mat4::scale(scale);
    }
};
} // namespace gmc::math
