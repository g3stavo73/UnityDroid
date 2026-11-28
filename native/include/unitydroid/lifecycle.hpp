#pragma once

namespace unitydroid {

// Mirrors the Android application lifecycle onto the runtime. The order of the
// states is intentional: a state may only be reached through its predecessor
// (see LifecycleMachine::Apply), which keeps a resumed surface from being
// rendered before it exists.
enum class RuntimeState : int {
  Uninitialized = 0,
  Initialized,
  Configured,
  SurfaceReady,
  Running,
  Suspended,
  Stopped,
  Failed,
};

enum class RuntimeEvent : int {
  Initialize = 0,
  Configure,
  SurfaceCreated,
  SurfaceResized,
  SurfaceLost,
  Resume,
  Pause,
  Stop,
  Fail,
};

const char* ToString(RuntimeState state);
const char* ToString(RuntimeEvent event);

struct Transition {
  bool accepted = false;
  RuntimeState from = RuntimeState::Uninitialized;
  RuntimeState to = RuntimeState::Uninitialized;
  const char* reason = "";
};

class LifecycleMachine {
 public:
  Transition Apply(RuntimeEvent event);
  RuntimeState state() const { return state_; }

 private:
  RuntimeState state_ = RuntimeState::Uninitialized;
};

}  // namespace unitydroid
