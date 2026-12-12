#pragma once
#include "gmc/graphics/Renderer.hpp"
#include <EGL/egl.h>
#include <android/native_window.h>
namespace gmc::platform::android {
class AndroidEglRenderer final:public graphics::Renderer {
public:
    bool Initialize(void* nativeWindow) override;
    void BeginFrame(const graphics::ClearColor& color) override;
    void EndFrame() override;
    void Shutdown() noexcept override;
    graphics::Backend GetBackend() const noexcept override{return graphics::Backend::OpenGLES3;}
private:
    EGLDisplay display_{EGL_NO_DISPLAY};
    EGLSurface surface_{EGL_NO_SURFACE};
    EGLContext context_{EGL_NO_CONTEXT};
    unsigned int program_{0},vao_{0},vbo_{0};
    int mvpLocation_{-1};
    bool CreateDemoPipeline();
    void DestroyDemoPipeline() noexcept;
    void DrawDemoTriangle();
};
}
