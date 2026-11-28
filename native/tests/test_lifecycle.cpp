#include <cmath>

#include "test_harness.hpp"
#include "unitydroid/lifecycle.hpp"

using unitydroid::LifecycleMachine;
using unitydroid::RuntimeEvent;
using unitydroid::RuntimeState;
using unitydroid::ToString;

TEST(lifecycle_happy_path) {
  LifecycleMachine machine;
  CHECK_EQ(machine.state(), RuntimeState::Uninitialized);
  CHECK(machine.Apply(RuntimeEvent::Initialize).accepted);
  CHECK_EQ(machine.state(), RuntimeState::Initialized);
  CHECK(machine.Apply(RuntimeEvent::Configure).accepted);
  CHECK_EQ(machine.state(), RuntimeState::Configured);
  CHECK(machine.Apply(RuntimeEvent::SurfaceCreated).accepted);
  CHECK_EQ(machine.state(), RuntimeState::SurfaceReady);
  CHECK(machine.Apply(RuntimeEvent::Resume).accepted);
  CHECK_EQ(machine.state(), RuntimeState::Running);
  CHECK(machine.Apply(RuntimeEvent::Pause).accepted);
  CHECK_EQ(machine.state(), RuntimeState::Suspended);
  CHECK(machine.Apply(RuntimeEvent::Resume).accepted);
  CHECK_EQ(machine.state(), RuntimeState::Running);
}

TEST(lifecycle_rejects_events_out_of_order) {
  LifecycleMachine machine;
  const auto configured = machine.Apply(RuntimeEvent::Configure);
  CHECK(!configured.accepted);
  CHECK_EQ(std::string(configured.reason), std::string("configure requires the initialized state"));
  CHECK(!machine.Apply(RuntimeEvent::Resume).accepted);
  CHECK(!machine.Apply(RuntimeEvent::Pause).accepted);
  CHECK(!machine.Apply(RuntimeEvent::SurfaceLost).accepted);
  CHECK_EQ(machine.state(), RuntimeState::Uninitialized);
}

TEST(lifecycle_tolerates_duplicate_android_callbacks) {
  LifecycleMachine machine;
  machine.Apply(RuntimeEvent::Initialize);
  machine.Apply(RuntimeEvent::Configure);
  machine.Apply(RuntimeEvent::SurfaceCreated);
  CHECK(machine.Apply(RuntimeEvent::SurfaceCreated).accepted);
  CHECK(machine.Apply(RuntimeEvent::Resume).accepted);
  CHECK(machine.Apply(RuntimeEvent::Resume).accepted);
  CHECK(machine.Apply(RuntimeEvent::Pause).accepted);
  CHECK(machine.Apply(RuntimeEvent::Pause).accepted);
  CHECK_EQ(machine.state(), RuntimeState::Suspended);
}

TEST(lifecycle_surface_loss_returns_to_configured) {
  LifecycleMachine machine;
  machine.Apply(RuntimeEvent::Initialize);
  machine.Apply(RuntimeEvent::Configure);
  machine.Apply(RuntimeEvent::SurfaceCreated);
  machine.Apply(RuntimeEvent::Resume);
  CHECK(machine.Apply(RuntimeEvent::SurfaceLost).accepted);
  CHECK_EQ(machine.state(), RuntimeState::Configured);
  CHECK(machine.Apply(RuntimeEvent::SurfaceCreated).accepted);
  CHECK(machine.Apply(RuntimeEvent::Resume).accepted);
  CHECK_EQ(machine.state(), RuntimeState::Running);
}

TEST(lifecycle_resize_keeps_state) {
  LifecycleMachine machine;
  machine.Apply(RuntimeEvent::Initialize);
  machine.Apply(RuntimeEvent::Configure);
  machine.Apply(RuntimeEvent::SurfaceCreated);
  CHECK(machine.Apply(RuntimeEvent::SurfaceResized).accepted);
  CHECK_EQ(machine.state(), RuntimeState::SurfaceReady);
  machine.Apply(RuntimeEvent::Resume);
  CHECK(machine.Apply(RuntimeEvent::SurfaceResized).accepted);
  CHECK_EQ(machine.state(), RuntimeState::Running);
}

TEST(lifecycle_stop_is_terminal) {
  LifecycleMachine machine;
  machine.Apply(RuntimeEvent::Initialize);
  CHECK(machine.Apply(RuntimeEvent::Stop).accepted);
  CHECK_EQ(machine.state(), RuntimeState::Stopped);
  const auto after_stop = machine.Apply(RuntimeEvent::Initialize);
  CHECK(!after_stop.accepted);
  CHECK_EQ(std::string(after_stop.reason), std::string("session already stopped"));
  CHECK_EQ(ToString(machine.state()), std::string("stopped"));
}

TEST(lifecycle_failure_state) {
  LifecycleMachine failed_during_init;
  CHECK(failed_during_init.Apply(RuntimeEvent::Fail).accepted);
  CHECK_EQ(failed_during_init.state(), RuntimeState::Failed);
  LifecycleMachine machine;
  machine.Apply(RuntimeEvent::Initialize);
  CHECK(machine.Apply(RuntimeEvent::Fail).accepted);
  CHECK_EQ(machine.state(), RuntimeState::Failed);
  CHECK_EQ(ToString(machine.state()), std::string("failed"));
}

TEST(lifecycle_names_are_stable) {
  CHECK_EQ(ToString(RuntimeState::SurfaceReady), std::string("surface_ready"));
  CHECK_EQ(ToString(RuntimeEvent::SurfaceLost), std::string("surface_lost"));
  CHECK_EQ(ToString(RuntimeEvent::SurfaceResized), std::string("surface_resized"));
}
