// Host driver for the runtime contract. It walks the same event sequence the
// Android activity produces, so CI can check lifecycle, backend selection,
// frame accounting and overlay output without a device.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "unitydroid/session.hpp"
#include "unitydroid/version.hpp"

namespace {

using namespace unitydroid;

struct Options {
  GraphicsCapabilities capabilities;
  BackendPreference preference = BackendPreference::Auto;
  int width = 1280;
  int height = 720;
  int frames = 30;
  std::string json_path;
  std::string ppm_path;
};

void Usage() {
  std::fprintf(stderr,
               "unitydroid-poc [--vulkan] [--gles3] [--no-graphics] [--force-gles3]\n"
               "               [--force-vulkan] [--size WxH] [--frames N]\n"
               "               [--json PATH] [--ppm PATH]\n");
}

bool ParseSize(const char* text, int* width, int* height) {
  int w = 0;
  int h = 0;
  if (std::sscanf(text, "%dx%d", &w, &h) != 2 || w <= 0 || h <= 0) return false;
  *width = w;
  *height = h;
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  Options options;
  options.capabilities.device_name = "host-poc";

  for (int i = 1; i < argc; ++i) {
    const char* arg = argv[i];
    if (std::strcmp(arg, "--vulkan") == 0) {
      options.capabilities.vulkan = true;
    } else if (std::strcmp(arg, "--gles3") == 0) {
      options.capabilities.opengl_es3 = true;
    } else if (std::strcmp(arg, "--no-graphics") == 0) {
      options.capabilities.vulkan = false;
      options.capabilities.opengl_es3 = false;
    } else if (std::strcmp(arg, "--force-gles3") == 0) {
      options.preference = BackendPreference::ForceOpenGLES3;
    } else if (std::strcmp(arg, "--force-vulkan") == 0) {
      options.preference = BackendPreference::ForceVulkan;
    } else if (std::strcmp(arg, "--size") == 0 && i + 1 < argc) {
      if (!ParseSize(argv[++i], &options.width, &options.height)) {
        std::fprintf(stderr, "invalid size: %s\n", argv[i]);
        return 2;
      }
    } else if (std::strcmp(arg, "--frames") == 0 && i + 1 < argc) {
      options.frames = std::atoi(argv[++i]);
      if (options.frames < 0) options.frames = 0;
    } else if (std::strcmp(arg, "--json") == 0 && i + 1 < argc) {
      options.json_path = argv[++i];
    } else if (std::strcmp(arg, "--ppm") == 0 && i + 1 < argc) {
      options.ppm_path = argv[++i];
    } else if (std::strcmp(arg, "--help") == 0 || std::strcmp(arg, "-h") == 0) {
      Usage();
      return 0;
    } else {
      std::fprintf(stderr, "unknown argument: %s\n", arg);
      Usage();
      return 2;
    }
  }

  RuntimeSession session(options.capabilities, options.preference);
  std::vector<std::string> failures;

  if (!session.Initialize()) failures.emplace_back("initialize rejected");
  if (session.state() == RuntimeState::Failed) {
    std::fprintf(stderr, "runtime failed: %s\n", session.ToJson().c_str());
    return 1;
  }
  if (!session.Configure(options.width, options.height, 2.0f)) {
    failures.emplace_back("configure rejected");
  }
  if (!session.SurfaceCreated(options.width, options.height)) {
    failures.emplace_back("surface creation rejected");
  }
  if (!session.Resume()) failures.emplace_back("resume rejected");

  double timestamp = 0.0;
  const auto tick = [&](int count) {
    for (int i = 0; i < count; ++i) {
      timestamp += 1.0 / 60.0;
      session.Tick(timestamp);
    }
  };

  tick(3);
  InputEvent press;
  press.kind = InputKind::PointerDown;
  press.pointer_id = 0;
  press.x = static_cast<float>(options.width) * 0.5f;
  press.y = static_cast<float>(options.height) * 0.5f;
  press.pressure = 1.0f;
  session.OnInput(press);
  tick(options.frames);

  // Android rotates or resizes the window without recreating the activity.
  if (!session.SurfaceResized(options.width / 2, options.height)) {
    failures.emplace_back("resize rejected");
  }
  tick(5);

  if (!session.Pause()) failures.emplace_back("pause rejected");
  tick(3);  // the driver must not render while suspended
  if (!session.Resume()) failures.emplace_back("resume after pause rejected");
  tick(5);

  // The system can reclaim the surface while the activity stays alive.
  if (!session.SurfaceLost()) failures.emplace_back("surface loss rejected");
  if (!session.SurfaceCreated(options.width, options.height)) {
    failures.emplace_back("surface recreation rejected");
  }
  if (!session.Resume()) failures.emplace_back("resume after surface loss rejected");
  tick(5);

  if (!session.Stop()) failures.emplace_back("stop rejected");
  if (session.Tick(timestamp + 1.0)) failures.emplace_back("tick after stop accepted");

  for (const LogEntry& entry : session.log()) {
    if (!entry.accepted) {
      failures.emplace_back(std::string("rejected transition: ") + ToString(entry.event) + " (" +
                            entry.detail + ")");
    }
  }
  if (session.state() != RuntimeState::Stopped) failures.emplace_back("final state is not stopped");

  const std::string report = session.ToJson();
  std::fputs(report.c_str(), stdout);
  if (!options.json_path.empty()) {
    std::ofstream out(options.json_path, std::ios::binary);
    out << report;
    if (!out) failures.emplace_back("cannot write json report");
  }
  if (!options.ppm_path.empty()) {
    const std::vector<std::uint8_t> ppm = session.overlay().ToPpm();
    std::ofstream out(options.ppm_path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(ppm.data()),
              static_cast<std::streamsize>(ppm.size()));
    if (!out) failures.emplace_back("cannot write ppm image");
  }

  std::fprintf(stderr,
               "unitydroid-poc %s: backend=%s states=%zu frames=%llu inactive_ticks=%llu\n",
               VersionString(), ToString(session.backend()), session.log().size(),
               static_cast<unsigned long long>(session.stats().frames),
               static_cast<unsigned long long>(session.stats().ticks_while_inactive));

  for (const std::string& failure : failures) std::fprintf(stderr, "FAIL: %s\n", failure.c_str());
  return failures.empty() ? 0 : 1;
}
