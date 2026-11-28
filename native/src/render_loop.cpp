#include "unitydroid/render_loop.hpp"

#include <chrono>
#include <utility>

namespace unitydroid {

RenderLoop::RenderLoop(std::unique_ptr<RenderDevice> device, int frame_interval_ms)
    : device_(std::move(device)), frame_interval_ms_(frame_interval_ms) {}

RenderLoop::~RenderLoop() { Stop(); }

bool RenderLoop::Start(void* native_window, std::string* error) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (running_) return true;
  if (device_ == nullptr) {
    if (error != nullptr) *error = "no rendering device";
    return false;
  }
  std::string reason;
  if (!device_->Initialize(native_window, &reason)) {
    failed_ = true;
    error_ = reason.empty() ? "the rendering device did not initialise" : reason;
    if (error != nullptr) *error = error_;
    return false;
  }
  window_ = native_window;
  stop_requested_ = false;
  suspended_ = false;
  resize_requested_ = false;
  failed_ = false;
  error_.clear();
  worker_ = std::thread(&RenderLoop::Loop, this);
  running_ = true;
  return true;
}

void RenderLoop::Stop() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!running_ && !worker_.joinable()) return;
    stop_requested_ = true;
  }
  wake_.notify_all();
  if (worker_.joinable() && worker_.get_id() != std::this_thread::get_id()) {
    worker_.join();
  }
  std::lock_guard<std::mutex> lock(mutex_);
  if (running_ && device_ != nullptr) device_->Shutdown();
  running_ = false;
  window_ = nullptr;
}

void RenderLoop::Suspend() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!running_ || suspended_) return;
  suspended_ = true;
  if (device_ != nullptr) device_->Suspend();
}

bool RenderLoop::Resume(void* native_window, std::string* error) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!running_) return false;
  if (!suspended_) return true;
  std::string reason;
  if (device_ == nullptr || !device_->Resume(native_window, &reason)) {
    failed_ = true;
    error_ = reason.empty() ? "the rendering device did not resume" : reason;
    if (error != nullptr) *error = error_;
    return false;
  }
  window_ = native_window;
  suspended_ = false;
  return true;
}

void RenderLoop::RequestResize(int width, int height) {
  std::lock_guard<std::mutex> lock(mutex_);
  width_ = width;
  height_ = height;
  resize_requested_ = true;
  wake_.notify_all();
}

void RenderLoop::RecoverLocked() {
  // Called with mutex_ held, from the loop thread.
  stats_.device_losses += 1;
  if (device_ == nullptr) return;
  std::string reason;
  device_->Suspend();
  if (!device_->Resume(window_, &reason)) {
    failed_ = true;
    error_ = reason.empty() ? "the renderer could not recover from device loss" : reason;
    return;
  }
  stats_.recoveries += 1;
  if (resize_requested_) {
    device_->Resize(width_, height_, nullptr);
    resize_requested_ = false;
  }
}

void RenderLoop::Loop() {
  using clock = std::chrono::steady_clock;
  const auto interval = std::chrono::milliseconds(frame_interval_ms_ < 1 ? 1 : frame_interval_ms_);

  for (;;) {
    {
      std::unique_lock<std::mutex> lock(mutex_);
      wake_.wait_for(lock, interval, [this] {
        return stop_requested_ || resize_requested_;
      });
      if (stop_requested_) return;
      if (failed_) return;
      if (resize_requested_ && !suspended_) {
        if (device_ != nullptr) device_->Resize(width_, height_, nullptr);
        resize_requested_ = false;
      }
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (stop_requested_ || failed_ || suspended_ || device_ == nullptr) continue;

    const auto begin = clock::now();
    const FrameResult result = device_->RenderFrame(0.0);
    const double elapsed =
        std::chrono::duration<double, std::milli>(clock::now() - begin).count();

    stats_.frames += 1;
    stats_.last_ms = elapsed;
    total_ms_ += elapsed;
    stats_.average_ms = total_ms_ / static_cast<double>(stats_.frames);
    if (elapsed > stats_.max_ms) stats_.max_ms = elapsed;

    if (result == FrameResult::kDeviceLost) {
      RecoverLocked();
    } else if (result == FrameResult::kFatal) {
      failed_ = true;
      const std::string detail = device_->LastError();
      error_ = detail.empty() ? "the renderer reported an unrecoverable error" : detail;
      return;
    }
  }
}

bool RenderLoop::running() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return running_;
}

bool RenderLoop::suspended() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return suspended_;
}

bool RenderLoop::failed() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return failed_;
}

std::string RenderLoop::last_error() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return error_;
}

std::string RenderLoop::describe() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return device_ == nullptr ? "no device" : device_->Describe();
}

int RenderLoop::width() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return width_;
}

int RenderLoop::height() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return height_;
}

RenderStats RenderLoop::stats() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return stats_;
}

}  // namespace unitydroid
