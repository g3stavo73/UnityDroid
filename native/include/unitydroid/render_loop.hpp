#pragma once

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace unitydroid {

/** What one frame attempt did. */
enum class FrameResult {
  kRendered,
  kDeviceLost,  // the context is gone but can be recreated (eglSwapBuffers loss)
  kFatal,
};

struct RenderStats {
  std::uint64_t frames = 0;
  std::uint64_t recoveries = 0;
  std::uint64_t device_losses = 0;
  double last_ms = 0.0;
  double average_ms = 0.0;
  double max_ms = 0.0;
};

/**
 * A rendering backend driven by [RenderLoop].
 *
 * Implemented twice and kept separate: `GlesDevice` (EGL + OpenGL ES 3 on
 * Android) and test doubles. `native_window` is an `ANativeWindow*` on Android
 * and opaque elsewhere, which keeps this header usable by host tests.
 */
class RenderDevice {
 public:
  virtual ~RenderDevice() = default;

  virtual bool Initialize(void* native_window, std::string* error) = 0;
  virtual FrameResult RenderFrame(double time_seconds) = 0;
  virtual std::string LastError() const { return {}; }

  /** Releases surface-bound resources without tearing the device down. */
  virtual void Suspend() {}
  virtual bool Resume(void* native_window, std::string* error) {
    (void)native_window;
    (void)error;
    return true;
  }
  virtual bool Resize(int width, int height, std::string* error) {
    (void)width;
    (void)height;
    (void)error;
    return true;
  }
  virtual void Shutdown() {}

  /** Vendor, renderer and GL/EGL version, for diagnostics and bug reports. */
  virtual std::string Describe() const { return "unknown device"; }
};

/**
 * Owns the rendering thread and the device lifecycle.
 *
 * The loop is the only place that calls the device while running; lifecycle
 * calls take the same mutex, so a suspend cannot interleave with a frame. The
 * thread parks on a condition variable between frames instead of spinning, and
 * device loss is recovered in place and counted rather than crashing the app.
 */
class RenderLoop {
 public:
  explicit RenderLoop(std::unique_ptr<RenderDevice> device, int frame_interval_ms = 16);
  ~RenderLoop();

  RenderLoop(const RenderLoop&) = delete;
  RenderLoop& operator=(const RenderLoop&) = delete;

  bool Start(void* native_window, std::string* error);
  void Stop();
  void Suspend();
  bool Resume(void* native_window, std::string* error);
  void RequestResize(int width, int height);

  bool running() const;
  bool suspended() const;
  bool failed() const;
  std::string last_error() const;
  std::string describe() const;
  int width() const;
  int height() const;
  RenderStats stats() const;

 private:
  void Loop();
  void RecoverLocked();

  std::unique_ptr<RenderDevice> device_;
  const int frame_interval_ms_;

  mutable std::mutex mutex_;
  std::condition_variable wake_;
  std::thread worker_;

  bool running_ = false;
  bool suspended_ = false;
  bool stop_requested_ = false;
  bool resize_requested_ = false;
  bool failed_ = false;
  std::string error_;
  void* window_ = nullptr;
  int width_ = 0;
  int height_ = 0;
  double total_ms_ = 0.0;
  RenderStats stats_;
};

/** Creates the OpenGL ES 3 device, or a device that reports it is unavailable. */
std::unique_ptr<RenderDevice> CreateGlesDevice();

}  // namespace unitydroid
