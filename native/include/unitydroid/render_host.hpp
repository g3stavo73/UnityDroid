#pragma once

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>

#include "unitydroid/render_loop.hpp"

namespace unitydroid {

/**
 * Keeps one [RenderLoop] per runtime session.
 *
 * Graphics lifetimes are tied to Android surfaces, not to the session state
 * machine: a session can be running with no surface (backgrounded), and a
 * surface can arrive before the session runs. Keeping the loops in their own
 * registry means the deterministic session model stays free of threads, and a
 * test can drive the registry with a fake device factory.
 */
class RenderHost {
 public:
  using DeviceFactory = std::function<std::unique_ptr<RenderDevice>()>;

  explicit RenderHost(DeviceFactory factory, int frame_interval_ms = 16);

  /** Starts rendering into [native_window]. A second start for the same handle is refused. */
  bool Start(long handle, void* native_window, std::string* error);
  void Stop(long handle);
  void StopAll();
  void Suspend(long handle);
  bool Resume(long handle, void* native_window, std::string* error);
  void Resize(long handle, int width, int height);

  bool running(long handle) const;

  /** Diagnostics for the status view: counters, timings, device string. */
  std::string StatsJson(long handle) const;

 private:
  const DeviceFactory factory_;
  const int frame_interval_ms_;
  mutable std::mutex mutex_;
  std::map<long, std::unique_ptr<RenderLoop>> loops_;
};

}  // namespace unitydroid
