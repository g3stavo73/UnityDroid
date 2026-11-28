#include <string>

#include "test_harness.hpp"
#include "unitydroid/session.hpp"
#include "unitydroid/version.hpp"

using namespace unitydroid;

namespace {

GraphicsCapabilities VulkanDevice() {
  GraphicsCapabilities capabilities;
  capabilities.vulkan = true;
  capabilities.opengl_es3 = true;
  capabilities.max_texture_size = 8192;
  capabilities.device_name = "test-device";
  return capabilities;
}

void DriveToRunning(RuntimeSession& session, int width = 1280, int height = 720) {
  session.Initialize();
  session.Configure(width, height, 2.0f);
  session.SurfaceCreated(width, height);
  session.Resume();
}

}  // namespace

TEST(session_runs_the_android_lifecycle) {
  RuntimeSession session(VulkanDevice(), BackendPreference::Auto);
  CHECK_EQ(session.state(), RuntimeState::Uninitialized);
  CHECK(session.Initialize());
  CHECK_EQ(session.backend(), GraphicsBackend::Vulkan);
  CHECK(session.Configure(1280, 720, 2.5f));
  CHECK(session.SurfaceCreated(1280, 720));
  CHECK(session.Resume());
  CHECK_EQ(session.state(), RuntimeState::Running);
  CHECK_EQ(session.surface().width, 1280);
  CHECK_NEAR(session.dpi_scale(), 2.5, 1e-4);

  for (int i = 0; i < 60; ++i) CHECK(session.Tick(1.0 / 60.0 * (i + 1)));
  CHECK_EQ(session.stats().frames, static_cast<std::uint64_t>(60));
  CHECK(session.overlay().Checksum() != 0);

  CHECK(session.Pause());
  CHECK_EQ(session.state(), RuntimeState::Suspended);
  CHECK(!session.Tick(2.0));
  CHECK_EQ(session.stats().ticks_while_inactive, static_cast<std::uint64_t>(1));
  CHECK_EQ(session.stats().frames, static_cast<std::uint64_t>(60));

  CHECK(session.Stop());
  CHECK_EQ(session.state(), RuntimeState::Stopped);
  const std::string report = session.ToJson();
  CHECK(report.find("\"state\": \"stopped\"") != std::string::npos);
  CHECK(report.find("\"frames\": 60") != std::string::npos);
  CHECK(report.find("test-device") != std::string::npos);
}

TEST(session_fails_without_graphics_backend) {
  GraphicsCapabilities capabilities;
  capabilities.device_name = "headless";
  RuntimeSession session(capabilities, BackendPreference::Auto);
  CHECK(!session.Initialize());
  CHECK_EQ(session.state(), RuntimeState::Failed);
  CHECK_EQ(session.backend(), GraphicsBackend::None);
  CHECK(!session.log().empty());
  CHECK(session.log().back().detail.find("no supported graphics backend") != std::string::npos);
}

TEST(session_rejects_invalid_configuration) {
  RuntimeSession session(VulkanDevice(), BackendPreference::Auto);
  CHECK(session.Initialize());
  CHECK(!session.Configure(0, 720, 1.0f));
  CHECK_EQ(session.state(), RuntimeState::Failed);
  CHECK(session.log().back().detail.find("invalid surface configuration") != std::string::npos);
}

TEST(session_rejects_resize_before_surface) {
  RuntimeSession session(VulkanDevice(), BackendPreference::Auto);
  session.Initialize();
  session.Configure(640, 480, 1.0f);
  CHECK(!session.SurfaceResized(800, 600));
  CHECK_EQ(session.state(), RuntimeState::Configured);
  CHECK(!session.log().back().accepted);
}

TEST(session_records_input_and_redraws) {
  RuntimeSession session(VulkanDevice(), BackendPreference::Auto);
  DriveToRunning(session, 400, 300);
  CHECK(!session.has_last_input());
  InputEvent event;
  event.kind = InputKind::PointerDown;
  event.pointer_id = 7;
  event.x = 100.0f;
  event.y = 50.0f;
  event.pressure = 0.5f;
  session.OnInput(event);
  CHECK(session.has_last_input());
  CHECK_EQ(session.last_input().pointer_id, 7);
  const std::uint64_t with_pointer = session.overlay().Checksum();

  RuntimeSession plain(VulkanDevice(), BackendPreference::Auto);
  DriveToRunning(plain, 400, 300);
  CHECK(plain.overlay().Checksum() != with_pointer);

  // Input far outside the surface must not corrupt the buffer or crash.
  session.OnInput(InputEvent{InputKind::PointerMove, 7, -5000.0f, 99999.0f, 1.0f, 0});
  CHECK(session.overlay().ByteSize() == static_cast<std::size_t>(400 * 300 * 4));
}

TEST(session_output_is_deterministic) {
  const auto run = [] {
    RuntimeSession session(VulkanDevice(), BackendPreference::Auto);
    DriveToRunning(session, 320, 240);
    session.OnInput(InputEvent{InputKind::PointerDown, 0, 100.0f, 100.0f, 1.0f, 0});
    session.Tick(0.016);
    session.Tick(0.032);
    return session.ToJson();
  };
  CHECK_EQ(run(), run());
}

TEST(session_reports_bridge_metadata) {
  RuntimeSession session(VulkanDevice(), BackendPreference::ForceOpenGLES3);
  DriveToRunning(session);
  CHECK_EQ(session.backend(), GraphicsBackend::OpenGLES3);
  const std::string report = session.ToJson();
  CHECK(report.find(std::string("\"version\": \"") + VersionString() + "\"") != std::string::npos);
  CHECK(report.find("\"bridge_api\": 2") != std::string::npos);
}
