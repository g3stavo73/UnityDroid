#include "test_harness.hpp"
#include "unitydroid/renderer.hpp"

using unitydroid::BackendPreference;
using unitydroid::GraphicsBackend;
using unitydroid::GraphicsCapabilities;
using unitydroid::SelectBackend;
using unitydroid::ToString;

TEST(renderer_prefers_vulkan_when_available) {
  GraphicsCapabilities capabilities;
  capabilities.vulkan = true;
  capabilities.opengl_es3 = true;
  CHECK_EQ(SelectBackend(capabilities, BackendPreference::Auto), GraphicsBackend::Vulkan);
}

TEST(renderer_falls_back_to_gles3) {
  GraphicsCapabilities capabilities;
  capabilities.opengl_es3 = true;
  CHECK_EQ(SelectBackend(capabilities, BackendPreference::Auto), GraphicsBackend::OpenGLES3);
}

TEST(renderer_reports_none_without_graphics) {
  GraphicsCapabilities capabilities;
  CHECK_EQ(SelectBackend(capabilities, BackendPreference::Auto), GraphicsBackend::None);
}

TEST(renderer_honours_forced_preference) {
  GraphicsCapabilities capabilities;
  capabilities.vulkan = true;
  capabilities.opengl_es3 = true;
  CHECK_EQ(SelectBackend(capabilities, BackendPreference::ForceOpenGLES3),
           GraphicsBackend::OpenGLES3);
  CHECK_EQ(SelectBackend(capabilities, BackendPreference::ForceVulkan), GraphicsBackend::Vulkan);

  GraphicsCapabilities gl_only;
  gl_only.opengl_es3 = true;
  CHECK_EQ(SelectBackend(gl_only, BackendPreference::ForceVulkan), GraphicsBackend::None);
}

TEST(renderer_names_are_stable) {
  CHECK_EQ(ToString(GraphicsBackend::Vulkan), std::string("vulkan"));
  CHECK_EQ(ToString(GraphicsBackend::OpenGLES3), std::string("opengl_es3"));
  CHECK_EQ(ToString(GraphicsBackend::None), std::string("none"));
}
