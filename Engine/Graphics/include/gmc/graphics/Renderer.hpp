#pragma once
#include <cstdint>
namespace gmc::graphics {
enum class Backend : std::uint8_t { OpenGLES3,Vulkan };
struct ClearColor { float r{0.035F},g{0.055F},b{0.10F},a{1.0F}; };
class Renderer {
public:
    virtual ~Renderer()=default;
    virtual bool Initialize(void* nativeWindow)=0;
    virtual void BeginFrame(const ClearColor& color)=0;
    virtual void EndFrame()=0;
    virtual void Shutdown() noexcept=0;
    virtual Backend GetBackend() const noexcept=0;
};
}
