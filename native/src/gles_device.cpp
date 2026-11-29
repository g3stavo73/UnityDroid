// OpenGL ES 3 backend. Real EGL initialisation, a real shader program and real
// frame presentation on Android; a device that reports why it cannot render on
// every other platform, so host tests can still compile and exercise the loop.

#include "unitydroid/render_loop.hpp"

#if defined(__ANDROID__)

#include <android/native_window.h>
#include <android/native_window_jni.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <string>

namespace unitydroid {
namespace {

constexpr char kVertexShader[] = R"(#version 300 es
layout(location = 0) in vec2 a_position;
layout(location = 1) in vec3 a_colour;
out vec3 v_colour;
void main() {
  gl_Position = vec4(a_position, 0.0, 1.0);
  v_colour = a_colour;
}
)";

constexpr char kFragmentShader[] = R"(#version 300 es
precision mediump float;
in vec3 v_colour;
out vec4 frag_colour;
void main() {
  frag_colour = vec4(v_colour, 1.0);
}
)";

GLuint CompileShader(GLenum type, const char* source, std::string* error) {
  const GLuint shader = glCreateShader(type);
  if (shader == 0) {
    *error = "glCreateShader failed";
    return 0;
  }
  glShaderSource(shader, 1, &source, nullptr);
  glCompileShader(shader);
  GLint compiled = GL_FALSE;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
  if (compiled != GL_TRUE) {
    GLint length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    std::string log(static_cast<std::size_t>(length > 0 ? length : 1), '\0');
    glGetShaderInfoLog(shader, length, nullptr, log.data());
    *error = "shader compilation failed: " + log;
    glDeleteShader(shader);
    return 0;
  }
  return shader;
}

}  // namespace

class GlesDevice final : public RenderDevice {
 public:
  ~GlesDevice() override { Shutdown(); }

  bool Initialize(void* native_window, std::string* error) override {
    if (native_window == nullptr) {
      *error = "no native window";
      return false;
    }
    // The window is only used to create the surface; EGL keeps its own
    // reference, so nothing here outlives the caller's reference.
    ANativeWindow* window = static_cast<ANativeWindow*>(native_window);

    display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display_ == EGL_NO_DISPLAY) return Fail("eglGetDisplay returned no display", error);
    if (eglInitialize(display_, nullptr, nullptr) != EGL_TRUE) {
      return Fail("eglInitialize failed", error);
    }
    if (eglBindAPI(EGL_OPENGL_ES_API) != EGL_TRUE) {
      return Fail("eglBindAPI(OPENGL_ES) failed", error);
    }

    const EGLint config_attributes[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_SURFACE_TYPE,    EGL_WINDOW_BIT,
        EGL_RED_SIZE,        8,
        EGL_GREEN_SIZE,      8,
        EGL_BLUE_SIZE,       8,
        EGL_ALPHA_SIZE,      8,
        EGL_DEPTH_SIZE,      16,
        EGL_NONE,
    };
    EGLint config_count = 0;
    if (eglChooseConfig(display_, config_attributes, &config_, 1, &config_count) != EGL_TRUE ||
        config_count < 1) {
      return Fail("no EGL configuration supports OpenGL ES 3 with a window", error);
    }

    const EGLint context_attributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    context_ = eglCreateContext(display_, config_, EGL_NO_CONTEXT, context_attributes);
    if (context_ == EGL_NO_CONTEXT) return Fail("eglCreateContext failed", error);

    surface_ = eglCreateWindowSurface(display_, config_, window, nullptr);
    if (surface_ == EGL_NO_SURFACE) return Fail("eglCreateWindowSurface failed", error);

    if (eglMakeCurrent(display_, surface_, surface_, context_) != EGL_TRUE) {
      return Fail("eglMakeCurrent failed", error);
    }

    width_ = ANativeWindow_getWidth(window);
    height_ = ANativeWindow_getHeight(window);
    glViewport(0, 0, width_, height_);
    glClearColor(0.02f, 0.03f, 0.05f, 1.0f);

    if (!BuildScene(error)) return false;

    const auto* vendor = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    const auto* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    describe_ = "GLES3 | vendor=" + std::string(vendor != nullptr ? vendor : "?") +
                " | renderer=" + std::string(renderer != nullptr ? renderer : "?") +
                " | version=" + std::string(version != nullptr ? version : "?") +
                " | egl=" + std::to_string(eglQueryString(display_, EGL_VERSION) != nullptr ? 1 : 0);
    ready_ = true;
    return true;
  }

  FrameResult RenderFrame(double time_seconds) override {
    (void)time_seconds;
    if (!ready_ || display_ == EGL_NO_DISPLAY) return FrameResult::kFatal;
    if (eglMakeCurrent(display_, surface_, surface_, context_) != EGL_TRUE) {
      ClearError("eglMakeCurrent failed while rendering");
      return FrameResult::kDeviceLost;
    }

    glViewport(0, 0, width_, height_);

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(program_);
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    if (eglSwapBuffers(display_, surface_) != EGL_TRUE) {
      const EGLint code = eglGetError();
      if (code == EGL_CONTEXT_LOST) {
        ClearError("the EGL context was lost");
        return FrameResult::kDeviceLost;
      }
      ClearError("eglSwapBuffers failed with EGL error " + std::to_string(code));
      return FrameResult::kFatal;
    }

    const GLenum gl_error = glGetError();
    if (gl_error == GL_OUT_OF_MEMORY) {
      ClearError("the GPU reported GL_OUT_OF_MEMORY");
      return FrameResult::kFatal;
    }
    return FrameResult::kRendered;
  }

  void Suspend() override {
    DestroyScene();
    if (display_ != EGL_NO_DISPLAY) {
      eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
      if (surface_ != EGL_NO_SURFACE) {
        eglDestroySurface(display_, surface_);
        surface_ = EGL_NO_SURFACE;
      }
      if (context_ != EGL_NO_CONTEXT) {
        eglDestroyContext(display_, context_);
        context_ = EGL_NO_CONTEXT;
      }
    }
    ready_ = false;
  }

  bool Resume(void* native_window, std::string* error) override {
    if (display_ == EGL_NO_DISPLAY || config_ == nullptr) {
      return Initialize(native_window, error);
    }
    ANativeWindow* window = static_cast<ANativeWindow*>(native_window);
    if (window == nullptr) return Fail("no native window to resume into", error);

    const EGLint context_attributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    context_ = eglCreateContext(display_, config_, EGL_NO_CONTEXT, context_attributes);
    if (context_ == EGL_NO_CONTEXT) return Fail("eglCreateContext failed on resume", error);
    surface_ = eglCreateWindowSurface(display_, config_, window, nullptr);
    if (surface_ == EGL_NO_SURFACE) return Fail("eglCreateWindowSurface failed on resume", error);
    if (eglMakeCurrent(display_, surface_, surface_, context_) != EGL_TRUE) {
      return Fail("eglMakeCurrent failed on resume", error);
    }
    if (!BuildScene(error)) return false;
    ready_ = true;
    return true;
  }

  bool Resize(int width, int height, std::string* error) override {
    (void)error;
    if (width <= 0 || height <= 0) return false;
    width_ = width;
    height_ = height;
    if (ready_) glViewport(0, 0, width_, height_);
    return true;
  }

  void Shutdown() override {
    DestroyScene();
    if (display_ != EGL_NO_DISPLAY) {
      eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
      if (surface_ != EGL_NO_SURFACE) eglDestroySurface(display_, surface_);
      if (context_ != EGL_NO_CONTEXT) eglDestroyContext(display_, context_);
      eglTerminate(display_);
    }
    surface_ = EGL_NO_SURFACE;
    context_ = EGL_NO_CONTEXT;
    display_ = EGL_NO_DISPLAY;
    ready_ = false;
  }

  std::string LastError() const override { return error_; }
  std::string Describe() const override { return describe_.empty() ? "GLES3 (not initialised)" : describe_; }

 private:
  bool BuildScene(std::string* error) {
    const GLuint vertex = CompileShader(GL_VERTEX_SHADER, kVertexShader, error);
    if (vertex == 0) return false;
    const GLuint fragment = CompileShader(GL_FRAGMENT_SHADER, kFragmentShader, error);
    if (fragment == 0) {
      glDeleteShader(vertex);
      return false;
    }
    program_ = glCreateProgram();
    glAttachShader(program_, vertex);
    glAttachShader(program_, fragment);
    glLinkProgram(program_);
    glDeleteShader(vertex);
    glDeleteShader(fragment);

    GLint linked = GL_FALSE;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
      GLint length = 0;
      glGetProgramiv(program_, GL_INFO_LOG_LENGTH, &length);
      std::string log(static_cast<std::size_t>(length > 0 ? length : 1), '\0');
      glGetProgramInfoLog(program_, length, nullptr, log.data());
      *error = "program link failed: " + log;
      glDeleteProgram(program_);
      program_ = 0;
      return false;
    }

    // A single deterministic triangle: nothing here depends on the device, so
    // the same frame can be compared across runs during a device test.
    const GLfloat vertices[] = {
        -0.6f, -0.5f, 1.0f, 0.25f, 0.25f,
        0.6f,  -0.5f, 0.25f, 1.0f, 0.35f,
        0.0f,  0.7f,  0.3f, 0.4f, 1.0f,
    };
    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(GLfloat), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(
        1, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(GLfloat),
        reinterpret_cast<const void*>(2 * sizeof(GLfloat)));
    glBindVertexArray(0);
    return true;
  }

  void DestroyScene() {
    if (display_ == EGL_NO_DISPLAY) return;
    if (vbo_ != 0) glDeleteBuffers(1, &vbo_);
    if (vao_ != 0) glDeleteVertexArrays(1, &vao_);
    if (program_ != 0) glDeleteProgram(program_);
    vbo_ = 0;
    vao_ = 0;
    program_ = 0;
  }

  bool Fail(const std::string& message, std::string* error) {
    error_ = message;
    if (error != nullptr) *error = message;
    Shutdown();
    return false;
  }

  void ClearError(const std::string& message) { error_ = message; }

  EGLDisplay display_ = EGL_NO_DISPLAY;
  EGLSurface surface_ = EGL_NO_SURFACE;
  EGLContext context_ = EGL_NO_CONTEXT;
  EGLConfig config_ = nullptr;
  GLuint program_ = 0;
  GLuint vao_ = 0;
  GLuint vbo_ = 0;
  int width_ = 0;
  int height_ = 0;
  bool ready_ = false;
  std::string describe_;
  std::string error_;
};

#else

namespace unitydroid {
namespace {

class UnavailableDevice final : public RenderDevice {
 public:
  bool Initialize(void* native_window, std::string* error) override {
    (void)native_window;
    error_ = "OpenGL ES rendering is compiled only for Android; this build has no EGL";
    if (error != nullptr) *error = error_;
    return false;
  }
  FrameResult RenderFrame(double time_seconds) override {
    (void)time_seconds;
    return FrameResult::kFatal;
  }
  std::string LastError() const override { return error_; }
  std::string Describe() const override { return "GLES3 (unavailable on this platform)"; }

 private:
  std::string error_;
};

}  // namespace
#endif  // __ANDROID__

std::unique_ptr<RenderDevice> CreateGlesDevice() {
#if defined(__ANDROID__)
  return std::make_unique<GlesDevice>();
#else
  return std::make_unique<UnavailableDevice>();
#endif
}

}  // namespace unitydroid
