#pragma once
#include "gmc/graphics/Renderer.hpp"
#include <EGL/egl.h>
#include <android/native_window.h>
#include <cstdint>

namespace gmc::platform::android {
class AndroidEglRenderer final : public graphics::Renderer {
public:
    bool Initialize(void* nativeWindow) override;
    void BeginFrame(const graphics::ClearColor& color) override;
    void EndFrame() override;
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
    int mvpLocation_{-1};
    int modelLocation_{-1};
    int lightLocation_{-1};
    int width_{1};
    int height_{1};
    std::uint32_t frame_{0};

    bool CreateScenePipeline();
    void DestroyScenePipeline() noexcept;
    void DrawScene();
};
}
