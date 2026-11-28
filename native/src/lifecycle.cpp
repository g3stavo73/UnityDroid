#include "unitydroid/lifecycle.hpp"

namespace unitydroid {

const char* ToString(RuntimeState state) {
  switch (state) {
    case RuntimeState::Uninitialized: return "uninitialized";
    case RuntimeState::Initialized: return "initialized";
    case RuntimeState::Configured: return "configured";
    case RuntimeState::SurfaceReady: return "surface_ready";
    case RuntimeState::Running: return "running";
    case RuntimeState::Suspended: return "suspended";
    case RuntimeState::Stopped: return "stopped";
    case RuntimeState::Failed: return "failed";
  }
  return "unknown";
}

const char* ToString(RuntimeEvent event) {
  switch (event) {
    case RuntimeEvent::Initialize: return "initialize";
    case RuntimeEvent::Configure: return "configure";
    case RuntimeEvent::SurfaceCreated: return "surface_created";
    case RuntimeEvent::SurfaceResized: return "surface_resized";
    case RuntimeEvent::SurfaceLost: return "surface_lost";
    case RuntimeEvent::Resume: return "resume";
    case RuntimeEvent::Pause: return "pause";
    case RuntimeEvent::Stop: return "stop";
    case RuntimeEvent::Fail: return "fail";
  }
  return "unknown";
}

Transition LifecycleMachine::Apply(RuntimeEvent event) {
  const RuntimeState from = state_;
  Transition result;
  result.from = from;

  const auto reject = [&](const char* reason) {
    result.accepted = false;
    result.to = from;
    result.reason = reason;
    return result;
  };
  const auto accept = [&](RuntimeState to) {
    state_ = to;
    result.accepted = true;
    result.to = to;
    result.reason = "";
    return result;
  };

  if (state_ == RuntimeState::Stopped) {
    return reject("session already stopped");
  }

  switch (event) {
    case RuntimeEvent::Initialize:
      if (from == RuntimeState::Uninitialized) return accept(RuntimeState::Initialized);
      return reject("initialize called twice");

    case RuntimeEvent::Configure:
      if (from == RuntimeState::Initialized) return accept(RuntimeState::Configured);
      if (from == RuntimeState::Configured) return accept(RuntimeState::Configured);
      return reject("configure requires the initialized state");

    case RuntimeEvent::SurfaceCreated:
      if (from == RuntimeState::Configured || from == RuntimeState::SurfaceReady) {
        return accept(RuntimeState::SurfaceReady);
      }
      return reject("surface created before configure");

    case RuntimeEvent::SurfaceResized:
      if (from == RuntimeState::SurfaceReady || from == RuntimeState::Running ||
          from == RuntimeState::Suspended) {
        return accept(from);
      }
      return reject("resize without a surface");

    case RuntimeEvent::SurfaceLost:
      if (from == RuntimeState::SurfaceReady || from == RuntimeState::Running ||
          from == RuntimeState::Suspended) {
        return accept(RuntimeState::Configured);
      }
      return reject("no surface to lose");

    case RuntimeEvent::Resume:
      if (from == RuntimeState::SurfaceReady || from == RuntimeState::Suspended) {
        return accept(RuntimeState::Running);
      }
      if (from == RuntimeState::Running) return accept(RuntimeState::Running);
      // Android delivers onResume before the surface exists, so this ordering
      // is normal and is recorded rather than treated as a defect.
      return reject("resume without a surface");

    case RuntimeEvent::Pause:
      if (from == RuntimeState::Running) return accept(RuntimeState::Suspended);
      if (from == RuntimeState::SurfaceReady) return accept(RuntimeState::Suspended);
      if (from == RuntimeState::Suspended) return accept(RuntimeState::Suspended);
      return reject("pause before the runtime started");

    case RuntimeEvent::Stop:
      return accept(RuntimeState::Stopped);

    case RuntimeEvent::Fail:
      // Initialization failures happen before any state transition, so a
      // failure is legal from every state except the terminal one.
      return accept(RuntimeState::Failed);
  }
  return reject("unknown event");
}

}  // namespace unitydroid
