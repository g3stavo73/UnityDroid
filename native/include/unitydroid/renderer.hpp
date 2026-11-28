#pragma once

#include <string>

namespace unitydroid {

enum class GraphicsBackend : int {
  None = 0,
  OpenGLES3,
  Vulkan,
};

const char* ToString(GraphicsBackend backend);

// Requested policy. Auto follows the capability order documented in
// docs/01-architecture.md; the explicit values exist for diagnostics and for
// devices whose Vulkan driver is present but unusable.
enum class BackendPreference : int {
  Auto = 0,
  ForceOpenGLES3,
  ForceVulkan,
};

struct GraphicsCapabilities {
  bool vulkan = false;
  bool opengl_es3 = false;
  bool vulkan_validation_layer = false;
  int max_texture_size = 0;
  std::string device_name;
};

GraphicsBackend SelectBackend(const GraphicsCapabilities& capabilities,
                              BackendPreference preference);

}  // namespace unitydroid
