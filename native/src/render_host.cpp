#include "unitydroid/render_host.hpp"

#include <sstream>
#include <utility>

namespace unitydroid {

RenderHost::RenderHost(DeviceFactory factory, int frame_interval_ms)
    : factory_(std::move(factory)), frame_interval_ms_(frame_interval_ms) {}

bool RenderHost::Start(long handle, void* native_window, std::string* error) {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto existing = loops_.find(handle);
  if (existing != loops_.end()) {
    if (error != nullptr) *error = "rendering is already attached to this session";
    return false;
  }
  auto loop = std::make_unique<RenderLoop>(factory_(), frame_interval_ms_);
  std::string reason;
  if (!loop->Start(native_window, &reason)) {
    if (error != nullptr) *error = reason;
    return false;
  }
  loops_.emplace(handle, std::move(loop));
  return true;
}

void RenderHost::Stop(long handle) {
  std::unique_ptr<RenderLoop> doomed;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = loops_.find(handle);
    if (it == loops_.end()) return;
    doomed = std::move(it->second);
    loops_.erase(it);
  }
  // Stop outside the lock: it joins the rendering thread.
  if (doomed != nullptr) doomed->Stop();
}

void RenderHost::StopAll() {
  std::map<long, std::unique_ptr<RenderLoop>> doomed;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    doomed.swap(loops_);
  }
  for (auto& entry : doomed) entry.second->Stop();
}

void RenderHost::Suspend(long handle) {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto it = loops_.find(handle);
  if (it != loops_.end()) it->second->Suspend();
}

bool RenderHost::Resume(long handle, void* native_window, std::string* error) {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto it = loops_.find(handle);
  if (it == loops_.end()) {
    if (error != nullptr) *error = "no renderer is attached to this session";
    return false;
  }
  return it->second->Resume(native_window, error);
}

void RenderHost::Resize(long handle, int width, int height) {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto it = loops_.find(handle);
  if (it != loops_.end()) it->second->RequestResize(width, height);
}

bool RenderHost::running(long handle) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto it = loops_.find(handle);
  return it != loops_.end() && it->second->running();
}

std::string RenderHost::StatsJson(long handle) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto it = loops_.find(handle);
  if (it == loops_.end()) {
    return R"({"attached":false})";
  }
  const RenderLoop& loop = *it->second;
  const RenderStats stats = loop.stats();
  std::ostringstream out;
  out.setf(std::ios::fixed);
  out.precision(3);
  out << R"({"attached":true)"
      << R"(,"running":)" << (loop.running() ? "true" : "false")
      << R"(,"suspended":)" << (loop.suspended() ? "true" : "false")
      << R"(,"failed":)" << (loop.failed() ? "true" : "false")
      << R"(,"frames":)" << stats.frames
      << R"(,"recoveries":)" << stats.recoveries
      << R"(,"deviceLosses":)" << stats.device_losses
      << R"(,"lastMs":)" << stats.last_ms
      << R"(,"averageMs":)" << stats.average_ms
      << R"(,"maxMs":)" << stats.max_ms
      << R"(,"width":)" << loop.width()
      << R"(,"height":)" << loop.height();
  if (loop.failed()) {
    out << R"(,"error":")" << loop.last_error() << '"';
  }
  out << '}';
  return out.str();
}

}  // namespace unitydroid
