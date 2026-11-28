#include <atomic>
#include <memory>
#include <thread>
#include <vector>

#include "test_harness.hpp"
#include "unitydroid/session.hpp"
#include "unitydroid/session_registry.hpp"

using namespace unitydroid;

namespace {

GraphicsCapabilities Device() {
  GraphicsCapabilities capabilities;
  capabilities.vulkan = true;
  capabilities.opengl_es3 = true;
  capabilities.max_texture_size = 8192;
  capabilities.device_name = "registry-test";
  return capabilities;
}

std::shared_ptr<RuntimeSession> NewSession() {
  return std::make_shared<RuntimeSession>(Device(), BackendPreference::Auto);
}

}  // namespace

TEST(registry_returns_null_for_unknown_handle) {
  SessionRegistry registry;
  CHECK(registry.Acquire(0) == nullptr);
  CHECK(registry.Acquire(12345) == nullptr);
  CHECK_EQ(registry.size(), static_cast<std::size_t>(0));
}

TEST(registry_never_reuses_handles) {
  SessionRegistry registry;
  auto first = registry.Register(NewSession());
  CHECK(registry.Destroy(first));
  auto second = registry.Register(NewSession());
  CHECK(first != second);
  // The retired handle stays retired: a late call with it must find nothing.
  CHECK(registry.Acquire(first) == nullptr);
  CHECK(registry.Acquire(second) != nullptr);
  registry.Destroy(second);
}

TEST(registry_destroy_is_single_shot) {
  SessionRegistry registry;
  const auto handle = registry.Register(NewSession());
  CHECK(registry.Destroy(handle));
  CHECK(!registry.Destroy(handle));
  CHECK_EQ(registry.size(), static_cast<std::size_t>(0));
}

TEST(registry_acquire_extends_lifetime_past_destroy) {
  SessionRegistry registry;
  auto owned = NewSession();
  const auto handle = registry.Register(owned);
  auto acquired = registry.Acquire(handle);
  std::weak_ptr<RuntimeSession> weak = acquired;
  owned.reset();

  CHECK(registry.Destroy(handle));
  // Destroying the handle does not free an object another thread is using.
  CHECK(!weak.expired());
  CHECK_EQ(acquired->state(), RuntimeState::Uninitialized);
  CHECK(acquired->Initialize());

  acquired.reset();
  CHECK(weak.expired());
}

TEST(registry_register_rejects_null_session) {
  SessionRegistry registry;
  CHECK_EQ(registry.Register(nullptr), static_cast<SessionRegistry::Handle>(0));
  CHECK_EQ(registry.size(), static_cast<std::size_t>(0));
}

TEST(registry_concurrent_acquire_and_destroy) {
  SessionRegistry registry;
  const auto handle = registry.Register(NewSession());

  std::atomic<int> acquired{0};
  std::atomic<int> missed{0};
  std::atomic<bool> stop{false};
  std::vector<std::thread> threads;
  threads.reserve(8);
  for (int worker = 0; worker < 8; ++worker) {
    threads.emplace_back([&] {
      while (!stop.load(std::memory_order_relaxed)) {
        auto session = registry.Acquire(handle);
        if (!session) {
          missed.fetch_add(1, std::memory_order_relaxed);
          continue;
        }
        acquired.fetch_add(1, std::memory_order_relaxed);
        // Touch the object: with a raw pointer this is the use-after-free
        // that a concurrent destroy would trigger.
        if (session->state() == RuntimeState::Uninitialized) {
          static_cast<void>(session->backend());
        }
        session->Tick(0.0);
      }
    });
  }

  std::this_thread::sleep_for(std::chrono::milliseconds(2));
  CHECK(registry.Destroy(handle));
  std::this_thread::sleep_for(std::chrono::milliseconds(2));
  stop.store(true, std::memory_order_relaxed);
  for (auto& thread : threads) thread.join();

  CHECK(acquired.load() > 0);
  CHECK(missed.load() > 0);
  CHECK_EQ(registry.size(), static_cast<std::size_t>(0));
}

TEST(registry_repeated_destroy_from_many_threads) {
  SessionRegistry registry;
  const auto handle = registry.Register(NewSession());

  std::atomic<int> successes{0};
  std::vector<std::thread> threads;
  threads.reserve(8);
  for (int worker = 0; worker < 8; ++worker) {
    threads.emplace_back([&] {
      if (registry.Destroy(handle)) successes.fetch_add(1, std::memory_order_relaxed);
    });
  }
  for (auto& thread : threads) thread.join();

  // Exactly one thread wins; the rest see a retired handle and do nothing.
  CHECK_EQ(successes.load(), 1);
  CHECK_EQ(registry.size(), static_cast<std::size_t>(0));
}
