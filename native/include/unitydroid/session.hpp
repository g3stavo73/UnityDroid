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
  double first_timestamp = 0.0;
  double last_timestamp = 0.0;
  double average_frame_ms = 0.0;
};

struct SurfaceSize {
  int width = 0;
  int height = 0;
};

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
  bool Initialize();
  bool Configure(int width, int height, float dpi_scale);
  bool SurfaceCreated(int width, int height);
  bool SurfaceResized(int width, int height);
  bool Resume();
  bool Pause();
  bool SurfaceLost();
  bool Stop();
  void Fail(const std::string& reason);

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

  // Deterministic JSON summary of the session; used by the PoC and by tests.
  std::string ToJson() const;

 private:
  bool Apply(RuntimeEvent event, const std::string& detail);
  void RenderOverlay();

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
};

}  // namespace unitydroid
