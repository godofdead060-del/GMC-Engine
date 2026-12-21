#pragma once
#include "gmc/math/Math.hpp"
#include "gmc/graphics/Mesh.hpp"
#include "gmc/graphics/Texture.hpp"
#include "gmc/graphics/Sprite2D.hpp"
#include <cstdint>
namespace gmc::graphics {
enum class Backend : std::uint8_t { OpenGLES3,Vulkan };
struct ClearColor { float r{0.035F},g{0.055F},b{0.10F},a{1.0F}; };
struct RenderItem {
    math::Mat4 model{math::Mat4::identity()};
    math::Vec3 color{0.12f,0.55f,0.92f};
    const MeshData* mesh{nullptr};
    const TextureData* albedoTexture{nullptr};
    float roughness{0.55f};
    float metallic{0.0f};
    const math::Mat4* jointMatrices{nullptr};
    std::uint32_t jointMatrixCount{0};
};
struct SpriteRenderItem {
    Sprite2D sprite{};
    math::Vec2 position{};
    const TextureData* texture{nullptr};
};
class Renderer {
public:
    virtual ~Renderer()=default;
    virtual bool Initialize(void* nativeWindow)=0;
    virtual void BeginFrame(const ClearColor& color)=0;
    // Submit world-space render data between BeginFrame and EndFrame.
    virtual void Submit(const RenderItem&) {}
    // Sprites are rendered after the 3D scene with alpha blending enabled.
    virtual void SubmitSprite(const SpriteRenderItem&) {}
    virtual void EndFrame()=0;
    virtual void Shutdown() noexcept=0;
    virtual Backend GetBackend() const noexcept=0;
};
}
