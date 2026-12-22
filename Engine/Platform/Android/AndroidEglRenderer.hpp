#pragma once
#include "gmc/graphics/Renderer.hpp"
#include "gmc/graphics/Sprite2D.hpp"
#include <EGL/egl.h>
#include <android/native_window.h>
#include <cstdint>
#include <array>
#include <vector>
#include <unordered_map>

namespace gmc::platform::android {
class AndroidEglRenderer final : public graphics::Renderer {
public:
    bool Initialize(void* nativeWindow) override;
    void BeginFrame(const graphics::ClearColor& color) override;
    void Submit(const graphics::RenderItem& item) override;
    void SubmitSprite(const graphics::SpriteRenderItem& item) override;
    void SetSpotLights(const graphics::SpotLight* lights,std::size_t count) override;
    void SetCamera2D(const graphics::Camera2D& camera) noexcept;
    void EndFrame() override;
    void PresentFrame();
    void SetCamera(math::Vec3 position, math::Vec3 target) noexcept;
    void SetSceneViewport(int x, int y, int width, int height) noexcept;
    void SetLighting(float ambient, float intensity, math::Vec3 direction) noexcept;
    void SetEnvironmentLighting(math::Vec3 color,float intensity) noexcept;
    void SetEnvironmentLighting(math::Vec3 skyColor,math::Vec3 groundColor,float intensity) noexcept;
    void SetShadowsEnabled(bool enabled) noexcept { shadowsEnabled_=enabled; }
    void ResetAssetCache() noexcept;
    void Shutdown() noexcept override;
    graphics::Backend GetBackend() const noexcept override { return graphics::Backend::OpenGLES3; }

private:
    EGLDisplay display_{EGL_NO_DISPLAY};
    EGLSurface surface_{EGL_NO_SURFACE};
    EGLContext context_{EGL_NO_CONTEXT};
    unsigned int program_{0};
    unsigned int vao_{0};
    unsigned int vbo_{0};
    unsigned int ebo_{0};
    unsigned int skinUbo_{0};
    int skinningEnabledLocation_{-1};
    int mvpLocation_{-1};
    int modelLocation_{-1};
    int lightLocation_{-1};
    int colorLocation_{-1};
    int ambientLocation_{-1};
    int environmentColorLocation_{-1},environmentGroundColorLocation_{-1},environmentIntensityLocation_{-1};
    int intensityLocation_{-1};
    int roughnessLocation_{-1};
    int metallicLocation_{-1};
    int textureLocation_{-1};
    int hasTextureLocation_{-1};
    int metallicRoughnessTextureLocation_{-1},normalTextureLocation_{-1};
    int occlusionTextureLocation_{-1},emissiveTextureLocation_{-1};
    int hasMetallicRoughnessLocation_{-1},hasNormalLocation_{-1};
    int hasOcclusionLocation_{-1},hasEmissiveLocation_{-1};
    int normalScaleLocation_{-1},occlusionStrengthLocation_{-1},emissiveFactorLocation_{-1};
    std::array<int,5> textureUvOffsetLocations_{{-1,-1,-1,-1,-1}};
    std::array<int,5> textureUvScaleLocations_{{-1,-1,-1,-1,-1}};
    std::array<int,5> textureUvRotationLocations_{{-1,-1,-1,-1,-1}};
    std::array<int,5> textureUvSetLocations_{{-1,-1,-1,-1,-1}};
    int lightSpaceLocation_{-1},shadowMapLocation_{-1},shadowsEnabledLocation_{-1},cameraPositionLocation_{-1};
    unsigned int shadowProgram_{0},shadowFramebuffer_{0},shadowTexture_{0};
    unsigned int skyProgram_{0},skyVao_{0};
    int skySunDirectionLocation_{-1};
    int spotLightCountLocation_{-1};
    std::array<int,4> spotPositionLocations_{{-1,-1,-1,-1}};
    std::array<int,4> spotDirectionLocations_{{-1,-1,-1,-1}};
    std::array<int,4> spotColorLocations_{{-1,-1,-1,-1}};
    std::array<int,4> spotIntensityLocations_{{-1,-1,-1,-1}};
    std::array<int,4> spotRangeLocations_{{-1,-1,-1,-1}};
    std::array<int,4> spotInnerLocations_{{-1,-1,-1,-1}};
    std::array<int,4> spotOuterLocations_{{-1,-1,-1,-1}};
    std::array<graphics::SpotLight,4> spotLights_{};
    std::size_t spotLightCount_{0};
    unsigned int spriteProgram_{0},spriteVao_{0},spriteVbo_{0};
    int spriteViewportLocation_{-1},spriteCameraLocation_{-1},spriteZoomLocation_{-1};
    int spriteCameraRotationLocation_{-1},spritePositionLocation_{-1},spriteSizeLocation_{-1};
    int spriteOriginLocation_{-1},spriteRotationLocation_{-1},spriteTintLocation_{-1};
    int spriteSourceLocation_{-1},spriteTextureSizeLocation_{-1},spriteFlipLocation_{-1};
    int spriteTextureLocation_{-1};
    graphics::Camera2D camera2D_{};
    int shadowLightMvpLocation_{-1};
    int shadowSkinningEnabledLocation_{-1};
    int shadowMapSize_{1024};
    int width_{1};
    int height_{1};
    int viewportX_{0};
    int viewportY_{0};
    int viewportWidth_{1};
    int viewportHeight_{1};
    math::Vec3 cameraPosition_{3.2f, 2.4f, 4.2f};
    math::Vec3 cameraTarget_{0.0f, 0.0f, 0.0f};
    math::Vec3 lightDirection_{-0.5f, -1.0f, -0.4f};
    float ambient_{0.42f};
    math::Vec3 environmentColor_{0.62f,0.76f,0.95f};
    math::Vec3 environmentGroundColor_{0.28f,0.27f,0.24f};
    float environmentIntensity_{0.9f};
    float lightIntensity_{1.45f};
    bool shadowsEnabled_{true};
    std::vector<graphics::RenderItem> submitted_;
    std::vector<graphics::SpriteRenderItem> submittedSprites_;
    struct GpuMesh { unsigned int vao{0},vbo{0},ebo{0}; int indexCount{0}; };
    std::unordered_map<const graphics::MeshData*,GpuMesh> meshCache_;
    std::unordered_map<const graphics::TextureData*,unsigned int> textureCache_;
    GpuMesh* UploadMesh(const graphics::MeshData& mesh);
    unsigned int UploadTexture(const graphics::TextureData& texture);

    bool CreateSkyPipeline();
    void DrawSky();
    bool CreateScenePipeline();
    bool CreateSpritePipeline();
    bool CreateShadowResources();
    void DestroyScenePipeline() noexcept;
    void DrawScene();
    void DrawSprites();
};
}
