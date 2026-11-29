// Ordering and validation tests for the Android lifecycle contract. Every
// sequence here is one that a real device can deliver, including the awkward
// ones: resume before the surface exists, surface loss while running, and a
// surface that arrives after the activity has already been paused.

#include <cmath>
#include <limits>
#include <string>

#include "test_harness.hpp"
#include "unitydroid/session.hpp"

using namespace unitydroid;

namespace {

GraphicsCapabilities Device() {
  GraphicsCapabilities capabilities;
  capabilities.vulkan = true;
  capabilities.opengl_es3 = true;
  capabilities.max_texture_size = 8192;
  capabilities.device_name = "hardening-test";
  return capabilities;
}

void DriveToConfigured(RuntimeSession& session, int width = 720, int height = 1280) {
  session.Initialize();
  session.Configure(width, height, 2.75f);
}

}  // namespace

TEST(hardening_resume_before_surface_is_deferred_then_applied) {
  RuntimeSession session(Device(), BackendPreference::Auto);
  DriveToConfigured(session);

  CHECK(session.OnAppResumed());
  CHECK_EQ(session.state(), RuntimeState::Configured);
  CHECK_EQ(session.stats().deferred_resumes, static_cast<std::uint64_t>(1));
  CHECK(session.app_resumed());
  CHECK(!session.surface_present());

  CHECK(session.SurfaceCreated(720, 1280));
  CHECK_EQ(session.state(), RuntimeState::Running);
  CHECK(session.Tick(0.016));
  CHECK_EQ(session.stats().frames, static_cast<std::uint64_t>(1));
}

TEST(hardening_surface_before_resume_stays_idle) {
  RuntimeSession session(Device(), BackendPreference::Auto);
  DriveToConfigured(session);

  CHECK(session.SurfaceCreated(720, 1280));
  CHECK_EQ(session.state(), RuntimeState::SurfaceReady);
  CHECK(!session.Tick(0.016));
  CHECK_EQ(session.stats().ticks_while_inactive, static_cast<std::uint64_t>(1));

  CHECK(session.OnAppResumed());
  CHECK_EQ(session.state(), RuntimeState::Running);
  CHECK(session.Tick(0.032));
}

TEST(hardening_pause_and_resume_cycle) {
  RuntimeSession session(Device(), BackendPreference::Auto);
  DriveToConfigured(session);
  session.OnAppResumed();
  session.SurfaceCreated(720, 1280);
  CHECK_EQ(session.state(), RuntimeState::Running);

  CHECK(session.OnAppPaused());
  CHECK_EQ(session.state(), RuntimeState::Suspended);
  CHECK(!session.Tick(0.016));

  CHECK(session.OnAppResumed());
  CHECK_EQ(session.state(), RuntimeState::Running);
  CHECK(session.Tick(0.032));
}

TEST(hardening_surface_loss_stops_frames_and_recovery_resumes) {
  RuntimeSession session(Device(), BackendPreference::Auto);
  DriveToConfigured(session);
  session.OnAppResumed();
  session.SurfaceCreated(720, 1280);
  CHECK_EQ(session.state(), RuntimeState::Running);

  CHECK(session.SurfaceLost());
  CHECK_EQ(session.state(), RuntimeState::Configured);
  CHECK(!session.surface_present());
  CHECK(!session.Tick(0.016));
  // The activity is still resumed, so the intent survives the surface loss.
  CHECK(session.app_resumed());

  CHECK(session.SurfaceCreated(720, 1280));
  CHECK_EQ(session.state(), RuntimeState::Running);
  CHECK(session.Tick(0.032));
}

TEST(hardening_recreated_surface_while_paused_does_not_run) {
  RuntimeSession session(Device(), BackendPreference::Auto);
  DriveToConfigured(session);
  session.OnAppResumed();
  session.SurfaceCreated(720, 1280);
  session.OnAppPaused();
  CHECK_EQ(session.state(), RuntimeState::Suspended);

  CHECK(session.SurfaceLost());
  CHECK_EQ(session.state(), RuntimeState::Configured);
  CHECK(session.SurfaceCreated(720, 1280));
  CHECK_EQ(session.state(), RuntimeState::SurfaceReady);
  CHECK(!session.Tick(0.016));
}

TEST(hardening_duplicate_activity_events_are_idempotent) {
  RuntimeSession session(Device(), BackendPreference::Auto);
  DriveToConfigured(session);
  CHECK(session.OnAppResumed());
  CHECK(session.OnAppResumed());
  CHECK(session.SurfaceCreated(720, 1280));
  CHECK_EQ(session.state(), RuntimeState::Running);
  CHECK(session.SurfaceCreated(720, 1280));
  CHECK_EQ(session.state(), RuntimeState::Running);
  CHECK(session.OnAppPaused());
  CHECK(session.OnAppPaused());
  CHECK_EQ(session.state(), RuntimeState::Suspended);
}

TEST(hardening_repeated_surface_created_while_running_resizes) {
  RuntimeSession session(Device(), BackendPreference::Auto);
  DriveToConfigured(session);
  session.OnAppResumed();
  session.SurfaceCreated(720, 1280);
  CHECK_EQ(session.state(), RuntimeState::Running);

  CHECK(session.SurfaceCreated(1080, 1920));
  CHECK_EQ(session.state(), RuntimeState::Running);
  CHECK_EQ(session.surface().width, 1080);
  CHECK_EQ(session.surface().height, 1920);
}

TEST(hardening_rejected_reconfigure_changes_nothing) {
  RuntimeSession session(Device(), BackendPreference::Auto);
  DriveToConfigured(session, 640, 480);
  session.OnAppResumed();
  session.SurfaceCreated(640, 480);
  CHECK_EQ(session.state(), RuntimeState::Running);

  // Configure is illegal once a surface exists; the earlier values must
  // survive the refusal untouched.
  CHECK(!session.Configure(800, 600, 3.5f));
  CHECK_EQ(session.surface().width, 640);
  CHECK_EQ(session.surface().height, 480);
  CHECK_NEAR(session.dpi_scale(), 2.75, 1e-4);
  CHECK_EQ(session.overlay().width(), 640);
  CHECK_EQ(session.overlay().height(), 480);
  CHECK_EQ(session.state(), RuntimeState::Running);
}

TEST(hardening_rejected_surface_events_change_nothing) {
  RuntimeSession session(Device(), BackendPreference::Auto);
  DriveToConfigured(session, 640, 480);
  const std::uint64_t before = session.stats().rejected_operations;

  CHECK(!session.SurfaceResized(800, 600));
  CHECK_EQ(session.surface().width, 640);
  CHECK_EQ(session.stats().rejected_operations, before + 1);

  CHECK(!session.SurfaceResized(0, 600));
  CHECK(!session.SurfaceResized(640, -1));
  CHECK(!session.SurfaceResized(kMaxSurfaceDimension + 1, 600));
  CHECK_EQ(session.surface().height, 480);
  CHECK_EQ(session.state(), RuntimeState::Configured);
}

TEST(hardening_non_finite_configuration_is_refused) {
  const float infinite = std::numeric_limits<float>::infinity();
  const float not_a_number = std::numeric_limits<float>::quiet_NaN();
  const float scales[] = {infinite, not_a_number, 0.0f, -1.0f, kMaxDpiScale + 1.0f};

  for (const float scale : scales) {
    RuntimeSession session(Device(), BackendPreference::Auto);
    CHECK(session.Initialize());
    CHECK(!session.Configure(640, 480, scale));
    // An unusable configuration is a startup failure, not a silent downgrade.
    CHECK_EQ(session.state(), RuntimeState::Failed);
    CHECK_EQ(session.surface().width, 0);
  }
}

TEST(hardening_tick_rejects_bad_clocks) {
  RuntimeSession session(Device(), BackendPreference::Auto);
  DriveToConfigured(session);
  session.OnAppResumed();
  session.SurfaceCreated(720, 1280);

  const std::uint64_t frames = session.stats().frames;
  CHECK(!session.Tick(std::numeric_limits<double>::quiet_NaN()));
  CHECK(!session.Tick(-1.0));
  CHECK(!session.Tick(std::numeric_limits<double>::infinity()));
  CHECK_EQ(session.stats().frames, frames);

  CHECK(session.Tick(0.016));
  CHECK(!session.Tick(0.008));
  CHECK_EQ(session.stats().frames, frames + 1);
}

TEST(hardening_input_validation_rejects_garbage) {
  RuntimeSession session(Device(), BackendPreference::Auto);
  DriveToConfigured(session);
  session.OnAppResumed();
  session.SurfaceCreated(720, 1280);

  CHECK(!session.has_last_input());
  session.OnInput(InputEvent{static_cast<InputKind>(42), 0, 1.0f, 1.0f, 0.5f, 0});
  CHECK(!session.has_last_input());

  session.OnInput(InputEvent{InputKind::PointerDown, -1, 1.0f, 1.0f, 0.5f, 0});
  CHECK(!session.has_last_input());

  session.OnInput(InputEvent{InputKind::PointerDown, 0,
                             std::numeric_limits<float>::quiet_NaN(), 1.0f, 0.5f, 0});
  CHECK(!session.has_last_input());

  session.OnInput(InputEvent{InputKind::PointerDown, 0, 1.0f, 1.0f, 2.0f, 0});
  CHECK(!session.has_last_input());

  session.OnInput(InputEvent{InputKind::PointerDown, 0, 10.0f, 20.0f, 0.5f, 0});
  CHECK(session.has_last_input());
  CHECK_EQ(session.last_input().pointer_id, 0);
}

TEST(hardening_stop_ends_activity_intents) {
  RuntimeSession session(Device(), BackendPreference::Auto);
  DriveToConfigured(session);
  session.OnAppResumed();
  session.SurfaceCreated(720, 1280);
  CHECK(session.Stop());
  CHECK_EQ(session.state(), RuntimeState::Stopped);

  CHECK(!session.OnAppResumed());
  CHECK(!session.OnAppPaused());
  CHECK_EQ(session.state(), RuntimeState::Stopped);
  CHECK_EQ(session.stats().rejected_operations, static_cast<std::uint64_t>(1));
}

TEST(hardening_report_exposes_ordering_evidence) {
  RuntimeSession session(Device(), BackendPreference::Auto);
  DriveToConfigured(session);
  session.OnAppResumed();  // deferred: no surface yet
  session.SurfaceCreated(720, 1280);

  const std::string report = session.ToJson();
  CHECK(report.find("\"deferred_resumes\": 1") != std::string::npos);
  CHECK(report.find("\"present\": true") != std::string::npos);
  CHECK(report.find("\"app_resumed\": true") != std::string::npos);
  CHECK(report.find("auto-resume") != std::string::npos);
}
