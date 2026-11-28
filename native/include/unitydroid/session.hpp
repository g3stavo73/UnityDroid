#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "unitydroid/lifecycle.hpp"
#include "unitydroid/overlay.hpp"
#include "unitydroid/renderer.hpp"

namespace unitydroid {

enum class InputKind : int {
  PointerDown = 0,
  PointerMove,
  PointerUp,
  PointerCancel,
  KeyDown,
  KeyUp,
};

const char* ToString(InputKind kind);

struct InputEvent {
  InputKind kind = InputKind::PointerDown;
  int pointer_id = 0;
  float x = 0.0f;
  float y = 0.0f;
  float pressure = 0.0f;
  int key_code = 0;
};

struct LogEntry {
  double timestamp = 0.0;
  RuntimeEvent event = RuntimeEvent::Initialize;
  RuntimeState state = RuntimeState::Uninitialized;
  bool accepted = false;
  std::string detail;
};

struct FrameStats {
  std::uint64_t frames = 0;
  std::uint64_t ticks_while_inactive = 0;
  // Android can deliver onResume before the surface exists; those resumes are
  // held until the surface is ready. The count is evidence, not a defect.
  std::uint64_t deferred_resumes = 0;
  // Requests refused because their inputs were invalid or their transition was
  // illegal. Kept separate from the log so a driver can assert on it.
  std::uint64_t rejected_operations = 0;
  double first_timestamp = 0.0;
  double last_timestamp = 0.0;
  double average_frame_ms = 0.0;
};

struct SurfaceSize {
  int width = 0;
  int height = 0;
};

// Bounds accepted at the platform boundary. A surface larger than this is
// either a driver bug or an attempt to force a huge allocation; both are
// refused with a reason instead of being trusted.
inline constexpr int kMaxSurfaceDimension = 16384;
inline constexpr float kMinDpiScale = 0.1f;
inline constexpr float kMaxDpiScale = 16.0f;

// One running instance of the environment. Owns the lifecycle machine, the
// selected graphics backend and the overlay surface; the platform layers
// (Kotlin on Android, the PoC driver on the host) only forward events and
// timestamps. No global state, so instrumented tests can create several.
class RuntimeSession {
 public:
  RuntimeSession(GraphicsCapabilities capabilities, BackendPreference preference);
  ~RuntimeSession();

  RuntimeSession(const RuntimeSession&) = delete;
  RuntimeSession& operator=(const RuntimeSession&) = delete;

  // Returns false when the transition was rejected; the reason is in the log.
  // A rejected call never modifies session data: inputs are validated and the
  // transition is probed before any field is committed.
  bool Initialize();
  bool Configure(int width, int height, float dpi_scale);
  bool SurfaceCreated(int width, int height);
  bool SurfaceResized(int width, int height);
  bool SurfaceLost();
  bool Stop();
  void Fail(const std::string& reason);

  // Explicit requests, used by the host proof of concept and by tests. They do
  // not defer: a resume without a surface is rejected and stays rejected.
  bool Resume();
  bool Pause();

  // Android's activity callbacks. Unlike Resume()/Pause() these are durable
  // intents: the requested state is remembered and re-applied whenever the
  // surface arrives or disappears, so a resume that lands before the surface
  // cannot be lost.
  bool OnAppResumed();
  bool OnAppPaused();

  // Advances one frame. Returns false when the runtime is not running; the
  // call is still counted so a driver that keeps ticking during a pause is
  // visible in the stats instead of silently ignored.
  bool Tick(double timestamp_seconds);
  void OnInput(const InputEvent& event);

  RuntimeState state() const { return lifecycle_.state(); }
  GraphicsBackend backend() const { return backend_; }
  const SurfaceSize& surface() const { return surface_; }
  float dpi_scale() const { return dpi_scale_; }
  const FrameStats& stats() const { return stats_; }
  const std::vector<LogEntry>& log() const { return log_; }
  const OverlaySurface& overlay() const { return overlay_; }
  const InputEvent& last_input() const { return last_input_; }
  bool has_last_input() const { return has_last_input_; }
  bool app_resumed() const { return app_resumed_; }
  bool surface_present() const { return surface_present_; }

  // Deterministic JSON summary of the session; used by the PoC and by tests.
  std::string ToJson() const;

 private:
  bool Apply(RuntimeEvent event, const std::string& detail);
  bool Reject(RuntimeEvent event, const std::string& detail);
  void ReconcileRunningState();
  void RenderOverlay();
  bool CommitSurface(int width, int height);

  LifecycleMachine lifecycle_;
  GraphicsCapabilities capabilities_;
  BackendPreference preference_;
  GraphicsBackend backend_ = GraphicsBackend::None;
  SurfaceSize surface_;
  float dpi_scale_ = 1.0f;
  FrameStats stats_;
  std::vector<LogEntry> log_;
  OverlaySurface overlay_;
  InputEvent last_input_;
  bool has_last_input_ = false;
  bool initialized_ = false;
  bool app_resumed_ = false;
  bool surface_present_ = false;
};

}  // namespace unitydroid
