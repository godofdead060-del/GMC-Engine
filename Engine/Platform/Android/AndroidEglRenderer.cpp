#include "AndroidEglRenderer.hpp"
#include "gmc/core/Log.hpp"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <cstdio>

namespace gmc::platform::android {
namespace {

void LogEglError(const char* stage) {
    char message[160]{};
    std::snprintf(message, sizeof(message),
                  "%s failed. EGL error: 0x%04X",
                  stage, static_cast<unsigned int>(eglGetError()));
    Log::Write(LogLevel::Error, message);
}

GLuint Compile(GLenum type, const char* source) {
    GLuint shader = glCreateShader(type);
    if (!shader) {
        Log::Write(LogLevel::Error, "glCreateShader failed.");
        return 0;
    }

    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);

    if (ok != GL_TRUE) {
        char message[1024]{};
        glGetShaderInfoLog(shader, sizeof(message), nullptr, message);
        Log::Write(LogLevel::Error, message);
        glDeleteShader(shader);
        return 0;
    }

    return shader;
}

}

bool AndroidEglRenderer::CreateDemoPipeline() {
    const char* vs =
        "#version 300 es\n"
        "layout(location=0) in vec3 aPos;"
        "uniform mat4 uMvp;"
        "void main(){gl_Position=uMvp*vec4(aPos,1.0);}";

    const char* fs =
        "#version 300 es\n"
        "precision mediump float;"
        "out vec4 color;"
        "void main(){color=vec4(0.12,0.72,1.0,1.0);}";

    GLuint v = Compile(GL_VERTEX_SHADER, vs);
    GLuint f = Compile(GL_FRAGMENT_SHADER, fs);

    if (!v || !f) {
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        return false;
    }

    program_ = glCreateProgram();
    if (!program_) {
        glDeleteShader(v);
        glDeleteShader(f);
        Log::Write(LogLevel::Error, "glCreateProgram failed.");
        return false;
    }

    glAttachShader(program_, v);
    glAttachShader(program_, f);
    glLinkProgram(program_);
    glDeleteShader(v);
    glDeleteShader(f);

    GLint ok = GL_FALSE;
    glGetProgramiv(program_, GL_LINK_STATUS, &ok);

    if (ok != GL_TRUE) {
        char message[1024]{};
        glGetProgramInfoLog(program_, sizeof(message), nullptr, message);
        Log::Write(LogLevel::Error, message);
        DestroyDemoPipeline();
        return false;
    }

    mvpLocation_ = glGetUniformLocation(program_, "uMvp");

    const float vertices[] = {
         0.0f,  0.65f, 0.0f,
        -0.58f, -0.48f, 0.0f,
         0.58f, -0.48f, 0.0f
    };

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);

    if (!vao_ || !vbo_) {
        Log::Write(LogLevel::Error, "Failed to create triangle buffers.");
        DestroyDemoPipeline();
        return false;
    }

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE,
                          3 * sizeof(float), nullptr);
    glBindVertexArray(0);

    return true;
}

void AndroidEglRenderer::DestroyDemoPipeline() noexcept {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (program_) glDeleteProgram(program_);

    vbo_ = vao_ = program_ = 0;
    mvpLocation_ = -1;
}

bool AndroidEglRenderer::Initialize(void* nativeWindow) {
    auto* window = static_cast<ANativeWindow*>(nativeWindow);

    if (!window) {
        Log::Write(LogLevel::Error, "Android native window is null.");
        return false;
    }

    display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);

    if (display_ == EGL_NO_DISPLAY) {
        LogEglError("eglGetDisplay");
        Shutdown();
        return false;
    }

    if (!eglInitialize(display_, nullptr, nullptr)) {
        LogEglError("eglInitialize");
        Shutdown();
        return false;
    }

    const EGLint attrs[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR,
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 16,
        EGL_NONE
    };

    EGLConfig config{};
    EGLint count = 0;

    if (!eglChooseConfig(display_, attrs, &config, 1, &count) || count == 0) {
        LogEglError("eglChooseConfig");
        Shutdown();
        return false;
    }

    const EGLint ctx[] = {
        EGL_CONTEXT_CLIENT_VERSION, 3,
        EGL_NONE
    };

    context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, ctx);

    if (context_ == EGL_NO_CONTEXT) {
        LogEglError("eglCreateContext");
        Shutdown();
        return false;
    }

    surface_ = eglCreateWindowSurface(display_, config, window, nullptr);

    if (surface_ == EGL_NO_SURFACE) {
        LogEglError("eglCreateWindowSurface");
        Shutdown();
        return false;
    }

    if (!eglMakeCurrent(display_, surface_, surface_, context_)) {
        LogEglError("eglMakeCurrent");
        Shutdown();
        return false;
    }

    glViewport(0, 0,
               ANativeWindow_getWidth(window),
               ANativeWindow_getHeight(window));
    glEnable(GL_DEPTH_TEST);

    const GLubyte* version = glGetString(GL_VERSION);
    if (version) {
        Log::Write(LogLevel::Info,
                   reinterpret_cast<const char*>(version));
    }

    if (!CreateDemoPipeline()) {
        Log::Write(LogLevel::Error, "Triangle pipeline creation failed.");
        Shutdown();
        return false;
    }

    Log::Write(LogLevel::Info, "GMC OpenGL ES 3 renderer initialized.");
    return true;
}

void AndroidEglRenderer::BeginFrame(const graphics::ClearColor& c) {
    glClearColor(c.r, c.g, c.b, c.a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void AndroidEglRenderer::DrawDemoTriangle() {
    if (!program_ || !vao_) return;

    const float identity[] = {
        1,0,0,0,
        0,1,0,0,
        0,0,1,0,
        0,0,0,1
    };

    glUseProgram(program_);

    if (mvpLocation_ >= 0) {
        glUniformMatrix4fv(mvpLocation_, 1, GL_FALSE, identity);
    }

    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    GLenum drawError = glGetError();
    if (drawError != GL_NO_ERROR) {
        char message[128]{};
        std::snprintf(message, sizeof(message),
                      "Triangle draw OpenGL error: 0x%04X",
                      static_cast<unsigned int>(drawError));
        Log::Write(LogLevel::Error, message);
    }
    glBindVertexArray(0);
    glUseProgram(0);
}

void AndroidEglRenderer::EndFrame() {
    DrawDemoTriangle();

    if (display_ != EGL_NO_DISPLAY &&
        surface_ != EGL_NO_SURFACE) {
        if (!eglSwapBuffers(display_, surface_)) {
            LogEglError("eglSwapBuffers");
        }
    }
}

void AndroidEglRenderer::Shutdown() noexcept {
    if (display_ != EGL_NO_DISPLAY &&
        context_ != EGL_NO_CONTEXT &&
        eglGetCurrentContext() == context_) {
        DestroyDemoPipeline();
    }

    if (display_ != EGL_NO_DISPLAY) {
        eglMakeCurrent(display_,
                       EGL_NO_SURFACE,
                       EGL_NO_SURFACE,
                       EGL_NO_CONTEXT);
    }

    if (display_ != EGL_NO_DISPLAY &&
        surface_ != EGL_NO_SURFACE) {
        eglDestroySurface(display_, surface_);
    }

    if (display_ != EGL_NO_DISPLAY &&
        context_ != EGL_NO_CONTEXT) {
        eglDestroyContext(display_, context_);
    }

    if (display_ != EGL_NO_DISPLAY) {
        eglTerminate(display_);
    }

    display_ = EGL_NO_DISPLAY;
    surface_ = EGL_NO_SURFACE;
    context_ = EGL_NO_CONTEXT;
    program_ = vao_ = vbo_ = 0;
    mvpLocation_ = -1;
}

}
