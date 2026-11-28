// Tests for the rendering loop: threading, lifecycle, device loss and
// diagnostics. The GPU work itself is exercised by GlesDevice only on Android;
// what is tested here is every decision around it, which is where the bugs
// usually are.

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "test_harness.hpp"
#include "unitydroid/render_loop.hpp"

using namespace unitydroid;

namespace {

void Sleep(int milliseconds) {
  std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
}

class FakeDevice final : public RenderDevice {
 public:
  std::atomic<int> init_calls{0};
  std::atomic<int> suspend_calls{0};
  std::atomic<int> resume_calls{0};
  std::atomic<int> resize_calls{0};
  std::atomic<int> shutdown_calls{0};
  std::atomic<int> renders{0};
  std::atomic<int> last_width{0};
  std::atomic<int> last_height{0};
  std::atomic<bool> fail_initialize{false};
  std::atomic<bool> fail_resume{false};
  std::atomic<bool> rendered_on_worker{false};

  void Script(std::vector<FrameResult> results) {
    std::lock_guard<std::mutex> lock(mutex_);
    script_ = std::move(results);
    index_ = 0;
  }

  bool Initialize(void* native_window, std::string* error) override {
    (void)native_window;
    init_calls += 1;
    if (fail_initialize) {
      if (error != nullptr) *error = "the fake device refuses to initialise";
      return false;
    }
    return true;
  }

  FrameResult RenderFrame(double time_seconds) override {
    (void)time_seconds;
    renders += 1;
    rendered_on_worker = std::this_thread::get_id() != main_thread_;
    std::lock_guard<std::mutex> lock(mutex_);
    if (script_.empty()) return FrameResult::kRendered;
    const std::size_t index = index_ < script_.size() ? index_ : script_.size() - 1;
    if (index_ < script_.size()) ++index_;
    return script_[index];
  }

  std::string LastError() const override { return "the fake device failed"; }

  void Suspend() override { suspend_calls += 1; }

  bool Resume(void* native_window, std::string* error) override {
    (void)native_window;
    resume_calls += 1;
    if (fail_resume) {
      if (error != nullptr) *error = "the fake device refuses to resume";
      return false;
    }
    return true;
  }

  bool Resize(int width, int height, std::string* error) override {
    (void)error;
    resize_calls += 1;
    last_width = width;
    last_height = height;
    return true;
  }

  void Shutdown() override { shutdown_calls += 1; }

  std::string Describe() const override { return "fake device"; }

  void SetMainThread() { main_thread_ = std::this_thread::get_id(); }

 private:
  mutable std::mutex mutex_;
  std::vector<FrameResult> script_;
  std::size_t index_ = 0;
  std::thread::id main_thread_ = std::this_thread::get_id();
};

struct Harness {
  FakeDevice* device = nullptr;
  std::unique_ptr<RenderLoop> loop;

  Harness() {
    auto owned = std::make_unique<FakeDevice>();
    device = owned.get();
    device->SetMainThread();
    loop = std::make_unique<RenderLoop>(std::move(owned), 1);
  }
};

}  // namespace

TEST(render_loop_renders_on_a_dedicated_thread) {
  Harness harness;
  std::string error;
  CHECK(harness.loop->Start(nullptr, &error));
  CHECK(harness.loop->running());
  Sleep(40);
  CHECK(harness.device->renders.load() > 2);
  CHECK(harness.device->rendered_on_worker.load());
  CHECK_EQ(harness.loop->stats().frames > 0, true);
  harness.loop->Stop();
  CHECK_EQ(harness.loop->running(), false);
  CHECK_EQ(harness.device->shutdown_calls.load(), 1);
}

TEST(render_loop_suspend_stops_frames_and_resume_continues) {
  Harness harness;
  std::string error;
  CHECK(harness.loop->Start(nullptr, &error));
  Sleep(25);
  harness.loop->Suspend();
  CHECK(harness.loop->suspended());
  CHECK_EQ(harness.device->suspend_calls.load(), 1);
  const int frozen = harness.device->renders.load();
  Sleep(30);
  CHECK_EQ(harness.device->renders.load(), frozen);

  CHECK(harness.loop->Resume(nullptr, &error));
  CHECK_EQ(harness.loop->suspended(), false);
  Sleep(30);
  CHECK(harness.device->renders.load() > frozen);
  harness.loop->Stop();
}

TEST(render_loop_recovers_from_device_loss) {
  Harness harness;
  harness.device->Script({FrameResult::kRendered, FrameResult::kDeviceLost});
  std::string error;
  CHECK(harness.loop->Start(nullptr, &error));
  Sleep(40);
  CHECK_EQ(harness.loop->stats().device_losses >= 1, true);
  CHECK_EQ(harness.loop->stats().recoveries >= 1, true);
  CHECK(harness.device->suspend_calls.load() >= 1);
  CHECK(harness.device->resume_calls.load() >= 1);
  CHECK_EQ(harness.loop->failed(), false);
  harness.loop->Stop();
}

TEST(render_loop_reports_a_failed_recovery) {
  Harness harness;
  harness.device->fail_resume = true;
  harness.device->Script({FrameResult::kDeviceLost});
  std::string error;
  CHECK(harness.loop->Start(nullptr, &error));
  Sleep(40);
  CHECK(harness.loop->failed());
  CHECK(!harness.loop->last_error().empty());
  harness.loop->Stop();
}

TEST(render_loop_stops_on_a_fatal_error) {
  Harness harness;
  harness.device->Script({FrameResult::kFatal});
  std::string error;
  CHECK(harness.loop->Start(nullptr, &error));
  Sleep(30);
  CHECK(harness.loop->failed());
  CHECK(harness.loop->last_error().find("fake device") != std::string::npos);
  const int after_failure = harness.device->renders.load();
  Sleep(20);
  CHECK_EQ(harness.device->renders.load(), after_failure);
  harness.loop->Stop();
}

TEST(render_loop_reports_a_failed_initialisation) {
  Harness harness;
  harness.device->fail_initialize = true;
  std::string error;
  CHECK_EQ(harness.loop->Start(nullptr, &error), false);
  CHECK(!error.empty());
  CHECK_EQ(harness.loop->running(), false);
  CHECK(harness.loop->failed());
  CHECK_EQ(harness.device->renders.load(), 0);
}

TEST(render_loop_passes_resizes_to_the_device) {
  Harness harness;
  std::string error;
  CHECK(harness.loop->Start(nullptr, &error));
  harness.loop->RequestResize(800, 600);
  Sleep(30);
  CHECK_EQ(harness.loop->width(), 800);
  CHECK_EQ(harness.loop->height(), 600);
  CHECK_EQ(harness.device->last_width.load(), 800);
  CHECK_EQ(harness.device->last_height.load(), 600);
  harness.loop->Stop();
}

TEST(render_loop_stop_is_idempotent) {
  Harness harness;
  std::string error;
  CHECK(harness.loop->Start(nullptr, &error));
  harness.loop->Stop();
  harness.loop->Stop();
  CHECK_EQ(harness.device->shutdown_calls.load(), 1);
}

TEST(render_loop_frame_statistics_are_consistent) {
  Harness harness;
  std::string error;
  CHECK(harness.loop->Start(nullptr, &error));
  Sleep(40);
  harness.loop->Stop();
  const RenderStats stats = harness.loop->stats();
  CHECK(stats.frames >= 2);
  CHECK(stats.last_ms >= 0.0);
  CHECK(stats.max_ms >= stats.last_ms);
  CHECK(stats.average_ms >= 0.0);
  CHECK(stats.average_ms <= stats.max_ms + 1e-9);
}

#if !defined(__ANDROID__)
TEST(gles_device_reports_that_it_is_android_only) {
  auto device = CreateGlesDevice();
  std::string error;
  CHECK_EQ(device->Initialize(nullptr, &error), false);
  CHECK(error.find("Android") != std::string::npos);
  CHECK(device->Describe().find("unavailable") != std::string::npos);
}
#endif
