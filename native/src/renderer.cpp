#include "unitydroid/renderer.hpp"

namespace unitydroid {

const char* ToString(GraphicsBackend backend) {
  switch (backend) {
    case GraphicsBackend::None: return "none";
    case GraphicsBackend::OpenGLES3: return "opengl_es3";
    case GraphicsBackend::Vulkan: return "vulkan";
  }
  return "unknown";
}

GraphicsBackend SelectBackend(const GraphicsCapabilities& capabilities,
                              BackendPreference preference) {
  switch (preference) {
    case BackendPreference::ForceVulkan:
      return capabilities.vulkan ? GraphicsBackend::Vulkan : GraphicsBackend::None;
    case BackendPreference::ForceOpenGLES3:
      return capabilities.opengl_es3 ? GraphicsBackend::OpenGLES3 : GraphicsBackend::None;
    case BackendPreference::Auto:
      if (capabilities.vulkan) return GraphicsBackend::Vulkan;
      if (capabilities.opengl_es3) return GraphicsBackend::OpenGLES3;
      return GraphicsBackend::None;
  }
  return GraphicsBackend::None;
}

}  // namespace unitydroid
