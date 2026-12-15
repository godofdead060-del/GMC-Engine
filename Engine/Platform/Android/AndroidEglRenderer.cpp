#include "AndroidEglRenderer.hpp"
#include "gmc/core/Log.hpp"
#include "gmc/math/Math.hpp"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <android/native_window.h>
#include <cstdio>
#include <cstddef>
#include <limits>

namespace gmc::platform::android {
namespace {
void LogEglError(const char* stage) {
    char message[160]{};
    std::snprintf(message, sizeof(message), "%s failed. EGL error: 0x%04X",
                  stage, static_cast<unsigned int>(eglGetError()));
    Log::Write(LogLevel::Error, message);
}

GLuint CompileShader(GLenum type, const char* source) {
    const GLuint shader = glCreateShader(type);
    if (!shader) {
        Log::Write(LogLevel::Error, "glCreateShader failed.");
        return 0;
    }
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != GL_TRUE) {
        char message[1024]{};
        glGetShaderInfoLog(shader, sizeof(message), nullptr, message);
        Log::Write(LogLevel::Error, message);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}
}

bool AndroidEglRenderer::CreateScenePipeline() {
    static constexpr char vertexShader[] =
        "#version 300 es\n"
        "layout(location=0) in vec3 aPosition;\n"
        "layout(location=1) in vec3 aNormal;\n"
        "layout(location=2) in vec2 aUv;\n"
        "uniform mat4 uMvp;\n"
        "uniform mat4 uModel;\n"
        "out vec3 vNormal;\n"
        "out vec2 vUv;\n"
        "void main(){ vNormal=mat3(uModel)*aNormal; vUv=aUv; gl_Position=uMvp*vec4(aPosition,1.0); }\n";
    static constexpr char fragmentShader[] =
        "#version 300 es\n"
        "precision mediump float;\n"
        "in vec3 vNormal;\n"
        "in vec2 vUv;\n"
        "uniform vec3 uLightDirection;\n"
        "uniform vec3 uBaseColor;\n"
        "uniform float uAmbient;\n"
        "uniform float uLightIntensity;\n"
        "uniform float uRoughness;\n"
        "uniform float uMetallic;\n"
        "uniform sampler2D uAlbedoTexture;\n"
        "uniform int uHasTexture;\n"
        "out vec4 outColor;\n"
        "void main(){ vec3 n=normalize(vNormal); vec3 l=normalize(-uLightDirection); "
        "float diffuse=max(dot(n,l),0.0); vec3 v=normalize(vec3(0.0,0.0,1.0)); "
        "float specPower=mix(96.0,4.0,clamp(uRoughness,0.0,1.0)); "
        "float spec=pow(max(dot(reflect(-l,n),v),0.0),specPower)*mix(0.04,1.0,uMetallic); "
        "vec3 base=uBaseColor; if(uHasTexture==1) base*=texture(uAlbedoTexture,vUv).rgb; "
        "vec3 lit=base*(uAmbient+uLightIntensity*diffuse)*(1.0-uMetallic*0.55)+vec3(spec); "
        "outColor=vec4(clamp(lit,0.0,1.0),1.0); }\n";

    const GLuint vs = CompileShader(GL_VERTEX_SHADER, vertexShader);
    const GLuint fs = CompileShader(GL_FRAGMENT_SHADER, fragmentShader);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return false;
    }

    program_ = glCreateProgram();
    if (!program_) {
        glDeleteShader(vs);
        glDeleteShader(fs);
        Log::Write(LogLevel::Error, "glCreateProgram failed.");
        return false;
    }
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = GL_FALSE;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        char message[1024]{};
        glGetProgramInfoLog(program_, sizeof(message), nullptr, message);
        Log::Write(LogLevel::Error, message);
        DestroyScenePipeline();
        return false;
    }

    mvpLocation_ = glGetUniformLocation(program_, "uMvp");
    modelLocation_ = glGetUniformLocation(program_, "uModel");
    lightLocation_ = glGetUniformLocation(program_, "uLightDirection");
    colorLocation_ = glGetUniformLocation(program_, "uBaseColor");
    ambientLocation_ = glGetUniformLocation(program_, "uAmbient");
    intensityLocation_ = glGetUniformLocation(program_, "uLightIntensity");
    roughnessLocation_ = glGetUniformLocation(program_, "uRoughness");
    metallicLocation_ = glGetUniformLocation(program_, "uMetallic");
    textureLocation_ = glGetUniformLocation(program_, "uAlbedoTexture");
    hasTextureLocation_ = glGetUniformLocation(program_, "uHasTexture");

    // Initial backend uses a unit cube mesh; scene entities supply their own transforms and colors.
    static constexpr float vertices[] = {
        -1,-1, 1, 0,0,1,   1,-1, 1, 0,0,1,   1, 1, 1, 0,0,1,  -1, 1, 1, 0,0,1,
         1,-1,-1, 0,0,-1, -1,-1,-1, 0,0,-1, -1, 1,-1, 0,0,-1,  1, 1,-1, 0,0,-1,
         1,-1, 1, 1,0,0,   1,-1,-1, 1,0,0,   1, 1,-1, 1,0,0,   1, 1, 1, 1,0,0,
        -1,-1,-1,-1,0,0,  -1,-1, 1,-1,0,0,  -1, 1, 1,-1,0,0,  -1, 1,-1,-1,0,0,
        -1, 1, 1, 0,1,0,   1, 1, 1, 0,1,0,   1, 1,-1, 0,1,0,  -1, 1,-1, 0,1,0,
        -1,-1,-1,0,-1,0,   1,-1,-1,0,-1,0,  1,-1, 1,0,-1,0,  -1,-1, 1,0,-1,0
    };
    static constexpr unsigned short indices[] = {
         0, 1, 2,  2, 3, 0,  4, 5, 6,  6, 7, 4,
         8, 9,10, 10,11, 8, 12,13,14, 14,15,12,
        16,17,18, 18,19,16, 20,21,22, 22,23,20
    };

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ebo_);
    if (!vao_ || !vbo_ || !ebo_) {
        Log::Write(LogLevel::Error, "Failed to create cube GPU buffers.");
        DestroyScenePipeline();
        return false;
    }

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                          reinterpret_cast<void*>(3 * sizeof(float)));
    glBindVertexArray(0);
    return glGetError() == GL_NO_ERROR;
}

void AndroidEglRenderer::DestroyScenePipeline() noexcept {
    if (ebo_) glDeleteBuffers(1, &ebo_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (program_) glDeleteProgram(program_);
    ebo_ = vbo_ = vao_ = program_ = 0;
    mvpLocation_ = modelLocation_ = lightLocation_ = colorLocation_ = -1;
    ambientLocation_ = intensityLocation_ = roughnessLocation_ = metallicLocation_ = textureLocation_ = hasTextureLocation_ = -1;
}

bool AndroidEglRenderer::Initialize(void* nativeWindow) {
    auto* window = static_cast<ANativeWindow*>(nativeWindow);
    if (!window) {
        Log::Write(LogLevel::Error, "Android native window is null.");
        return false;
    }

    display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display_ == EGL_NO_DISPLAY) { LogEglError("eglGetDisplay"); Shutdown(); return false; }
    if (!eglInitialize(display_, nullptr, nullptr)) { LogEglError("eglInitialize"); Shutdown(); return false; }

    const EGLint configAttributes[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 24, EGL_NONE
    };
    EGLConfig config{};
    EGLint configCount = 0;
    if (!eglChooseConfig(display_, configAttributes, &config, 1, &configCount) || configCount == 0) {
        LogEglError("eglChooseConfig"); Shutdown(); return false;
    }

    const EGLint contextAttributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, contextAttributes);
    if (context_ == EGL_NO_CONTEXT) { LogEglError("eglCreateContext"); Shutdown(); return false; }
    surface_ = eglCreateWindowSurface(display_, config, window, nullptr);
    if (surface_ == EGL_NO_SURFACE) { LogEglError("eglCreateWindowSurface"); Shutdown(); return false; }
    if (!eglMakeCurrent(display_, surface_, surface_, context_)) { LogEglError("eglMakeCurrent"); Shutdown(); return false; }

    width_ = ANativeWindow_getWidth(window);
    height_ = ANativeWindow_getHeight(window);
    if (width_ < 1) width_ = 1;
    if (height_ < 1) height_ = 1;
    glViewport(0, 0, width_, height_);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    const GLubyte* version = glGetString(GL_VERSION);
    if (version) Log::Write(LogLevel::Info, reinterpret_cast<const char*>(version));
    if (!CreateScenePipeline()) { Log::Write(LogLevel::Error, "3D renderer pipeline creation failed."); Shutdown(); return false; }
    Log::Write(LogLevel::Info, "GMC ECS scene renderer initialized.");
    return true;
}

void AndroidEglRenderer::BeginFrame(const graphics::ClearColor& color) {
    submitted_.clear();
    glClearColor(color.r, color.g, color.b, color.a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void AndroidEglRenderer::Submit(const graphics::RenderItem& item) {
    submitted_.push_back(item);
}

unsigned int AndroidEglRenderer::UploadTexture(const graphics::TextureData& texture) {
    if(!texture.IsValid())return 0;
    const auto found=textureCache_.find(&texture);
    if(found!=textureCache_.end())return found->second;
    GLuint id=0;glGenTextures(1,&id);if(!id)return 0;
    glBindTexture(GL_TEXTURE_2D,id);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,static_cast<GLsizei>(texture.width),static_cast<GLsizei>(texture.height),0,GL_RGBA,GL_UNSIGNED_BYTE,texture.rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    if(glGetError()!=GL_NO_ERROR){glDeleteTextures(1,&id);return 0;}
    textureCache_.emplace(&texture,id);return id;
}

AndroidEglRenderer::GpuMesh* AndroidEglRenderer::UploadMesh(const graphics::MeshData& mesh) {
    const auto found = meshCache_.find(&mesh);
    if (found != meshCache_.end()) return &found->second;
    if (!mesh.IsValid() || mesh.indices.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) return nullptr;
    GpuMesh gpu;
    glGenVertexArrays(1,&gpu.vao); glGenBuffers(1,&gpu.vbo); glGenBuffers(1,&gpu.ebo);
    if(!gpu.vao||!gpu.vbo||!gpu.ebo){
        if(gpu.ebo)glDeleteBuffers(1,&gpu.ebo);if(gpu.vbo)glDeleteBuffers(1,&gpu.vbo);if(gpu.vao)glDeleteVertexArrays(1,&gpu.vao);return nullptr;
    }
    glBindVertexArray(gpu.vao);
    glBindBuffer(GL_ARRAY_BUFFER,gpu.vbo);
    glBufferData(GL_ARRAY_BUFFER,static_cast<GLsizeiptr>(mesh.vertices.size()*sizeof(graphics::Vertex)),mesh.vertices.data(),GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,gpu.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,static_cast<GLsizeiptr>(mesh.indices.size()*sizeof(std::uint32_t)),mesh.indices.data(),GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(graphics::Vertex),reinterpret_cast<void*>(offsetof(graphics::Vertex,position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(graphics::Vertex),reinterpret_cast<void*>(offsetof(graphics::Vertex,normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(graphics::Vertex),reinterpret_cast<void*>(offsetof(graphics::Vertex,uv)));
    gpu.indexCount=static_cast<int>(mesh.indices.size());
    glBindVertexArray(0);
    if(glGetError()!=GL_NO_ERROR){glDeleteBuffers(1,&gpu.ebo);glDeleteBuffers(1,&gpu.vbo);glDeleteVertexArrays(1,&gpu.vao);return nullptr;}
    return &meshCache_.emplace(&mesh,gpu).first->second;
}

void AndroidEglRenderer::DrawScene() {
    if (!program_ || !vao_ || submitted_.empty()) return;
    using namespace gmc::math;
    const Mat4 view = Mat4::lookAt(cameraPosition_, cameraTarget_, {0,1,0});
    const Mat4 projection = Mat4::perspective(radians(55.0f),
        static_cast<float>(width_) / static_cast<float>(height_), 0.1f, 100.0f);

    glUseProgram(program_);
    if (lightLocation_ >= 0) glUniform3f(lightLocation_, lightDirection_.x, lightDirection_.y, lightDirection_.z);
    if (ambientLocation_ >= 0) glUniform1f(ambientLocation_, ambient_);
    if (intensityLocation_ >= 0) glUniform1f(intensityLocation_, lightIntensity_);
    glBindVertexArray(vao_);
    for (const auto& item : submitted_) {
        const Mat4 mvp = projection * view * item.model;
        if (mvpLocation_ >= 0) glUniformMatrix4fv(mvpLocation_, 1, GL_FALSE, mvp.data.data());
        if (modelLocation_ >= 0) glUniformMatrix4fv(modelLocation_, 1, GL_FALSE, item.model.data.data());
        if (colorLocation_ >= 0) glUniform3f(colorLocation_, item.color.x, item.color.y, item.color.z);
        if (roughnessLocation_ >= 0) glUniform1f(roughnessLocation_, item.roughness);
        if (metallicLocation_ >= 0) glUniform1f(metallicLocation_, item.metallic);
        unsigned int textureId=0;
        if(item.albedoTexture) textureId=UploadTexture(*item.albedoTexture);
        if(hasTextureLocation_>=0)glUniform1i(hasTextureLocation_,textureId?1:0);
        if(textureLocation_>=0)glUniform1i(textureLocation_,0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,textureId);
        if (item.mesh && item.mesh->IsValid()) {
            auto* gpu=UploadMesh(*item.mesh);
            if(gpu){glBindVertexArray(gpu->vao);glDrawElements(GL_TRIANGLES,gpu->indexCount,GL_UNSIGNED_INT,nullptr);glBindVertexArray(vao_);}
        } else {
            glDrawElements(GL_TRIANGLES,36,GL_UNSIGNED_SHORT,nullptr);
        }
    }
    const GLenum error = glGetError();
    if (error != GL_NO_ERROR) {
        char message[128]{};
        std::snprintf(message, sizeof(message), "ECS scene draw OpenGL error: 0x%04X",
                      static_cast<unsigned int>(error));
        Log::Write(LogLevel::Error, message);
    }
    glBindVertexArray(0);
    glUseProgram(0);
}

void AndroidEglRenderer::EndFrame() {
    DrawScene();
}

void AndroidEglRenderer::SetCamera(math::Vec3 position, math::Vec3 target) noexcept {
    cameraPosition_ = position;
    cameraTarget_ = target;
}

void AndroidEglRenderer::SetLighting(float ambient, float intensity, math::Vec3 direction) noexcept {
    ambient_ = math::clamp(ambient, 0.0f, 1.0f);
    lightIntensity_ = math::clamp(intensity, 0.0f, 2.0f);
    lightDirection_ = direction.normalized();
}

void AndroidEglRenderer::PresentFrame() {
    if (display_ != EGL_NO_DISPLAY && surface_ != EGL_NO_SURFACE &&
        !eglSwapBuffers(display_, surface_))
        LogEglError("eglSwapBuffers");
}

void AndroidEglRenderer::Shutdown() noexcept {
    if (display_ != EGL_NO_DISPLAY && context_ != EGL_NO_CONTEXT && eglGetCurrentContext() == context_) {
        for(auto& [key,gpu]:meshCache_){(void)key;if(gpu.ebo)glDeleteBuffers(1,&gpu.ebo);if(gpu.vbo)glDeleteBuffers(1,&gpu.vbo);if(gpu.vao)glDeleteVertexArrays(1,&gpu.vao);}
        meshCache_.clear();
        for(auto& [key,id]:textureCache_){(void)key;if(id)glDeleteTextures(1,&id);}
        textureCache_.clear();
        DestroyScenePipeline();
    }
    if (display_ != EGL_NO_DISPLAY) eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (display_ != EGL_NO_DISPLAY && surface_ != EGL_NO_SURFACE) eglDestroySurface(display_, surface_);
    if (display_ != EGL_NO_DISPLAY && context_ != EGL_NO_CONTEXT) eglDestroyContext(display_, context_);
    if (display_ != EGL_NO_DISPLAY) eglTerminate(display_);
    display_ = EGL_NO_DISPLAY;
    surface_ = EGL_NO_SURFACE;
    context_ = EGL_NO_CONTEXT;
    program_ = vao_ = vbo_ = ebo_ = 0;
    mvpLocation_ = modelLocation_ = lightLocation_ = colorLocation_ = -1;
    submitted_.clear();
}
}
