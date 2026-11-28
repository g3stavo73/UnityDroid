// Tests for the per-session renderer registry: one loop per handle, no leaks on
// failure, and diagnostics the status view can display.

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>

#include "test_harness.hpp"
#include "unitydroid/render_host.hpp"

using namespace unitydroid;

namespace {

class CountingDevice final : public RenderDevice {
 public:
  std::atomic<int> inits{0};
  std::atomic<int> frames{0};
  std::atomic<int> shutdowns{0};
  std::atomic<int> resumes{0};
  std::atomic<int> resizes{0};
  std::atomic<int> last_width{0};
  bool fail_initialize = false;

  bool Initialize(void* window, std::string* error) override {
    (void)window;
    inits += 1;
    if (fail_initialize) {
      if (error != nullptr) *error = "initialisation refused by the test device";
      return false;
    }
    return true;
  }
  FrameResult RenderFrame(double) override {
    frames += 1;
    return FrameResult::kRendered;
  }
  void Suspend() override {}
  bool Resume(void* window, std::string* error) override {
    (void)window;
    (void)error;
    resumes += 1;
    return true;
  }
  bool Resize(int width, int height, std::string* error) override {
    (void)error;
    resizes += 1;
    last_width = width;
    (void)height;
    return true;
  }
  void Shutdown() override { shutdowns += 1; }
  std::string Describe() const override { static std::string name = "counting device"; return name; }
};

std::shared_ptr<CountingDevice> MakeShared(CountingDevice** raw) {
  auto owned = std::make_shared<CountingDevice>();
  *raw = owned.get();
  return owned;
}

}  // namespace

TEST(render_host_starts_one_loop_per_session) {
  CountingDevice* device = nullptr;
  const auto shared = MakeShared(&device);
  RenderHost host([shared] { return std::unique_ptr<RenderDevice>(new CountingDevice()); }, 1);

  std::string error;
  CHECK(host.Start(7, nullptr, &error));
  CHECK(host.running(7));
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  CHECK(!host.running(99));

  host.Stop(7);
  CHECK_EQ(host.running(7), false);
}

TEST(render_host_refuses_a_second_attach) {
  RenderHost host([] { return std::unique_ptr<RenderDevice>(new CountingDevice()); }, 1);
  std::string error;
  CHECK(host.Start(1, nullptr, &error));
  error.clear();
  CHECK_EQ(host.Start(1, nullptr, &error), false);
  CHECK(error.find("already attached") != std::string::npos);
  host.StopAll();
}

TEST(render_host_reports_a_failed_attach) {
  RenderHost host([] {
    auto device = std::make_unique<CountingDevice>();
    device->fail_initialize = true;
    return std::unique_ptr<RenderDevice>(device.release());
  }, 1);
  std::string error;
  CHECK_EQ(host.Start(5, nullptr, &error), false);
  CHECK(error.find("refused") != std::string::npos);
  CHECK_EQ(host.running(5), false);
  CHECK(host.StatsJson(5).find("\"attached\":false") != std::string::npos);
}

TEST(render_host_stop_of_an_unknown_session_is_a_no_op) {
  RenderHost host([] { return std::unique_ptr<RenderDevice>(new CountingDevice()); }, 1);
  host.Stop(1234);
  host.Suspend(1234);
  std::string error;
  CHECK_EQ(host.Resume(1234, nullptr, &error), false);
  CHECK(!error.empty());
}

TEST(render_host_reports_diagnostics) {
  RenderHost host([] { return std::unique_ptr<RenderDevice>(new CountingDevice()); }, 1);
  std::string error;
  CHECK(host.Start(3, nullptr, &error));
  host.Resize(3, 1080, 2400);
  std::this_thread::sleep_for(std::chrono::milliseconds(25));
  const std::string json = host.StatsJson(3);
  CHECK(json.find("\"attached\":true") != std::string::npos);
  CHECK(json.find("\"frames\":") != std::string::npos);
  CHECK(json.find("\"averageMs\":") != std::string::npos);
  CHECK(json.find("\"deviceLosses\":") != std::string::npos);
  CHECK(json.find("\"width\":1080") != std::string::npos);
  host.Stop(3);
}

TEST(render_host_stop_all_releases_every_session) {
  RenderHost host([] { return std::unique_ptr<RenderDevice>(new CountingDevice()); }, 1);
  std::string error;
  CHECK(host.Start(1, nullptr, &error));
  CHECK(host.Start(2, nullptr, &error));
  host.StopAll();
  CHECK_EQ(host.running(1), false);
  CHECK_EQ(host.running(2), false);
}
