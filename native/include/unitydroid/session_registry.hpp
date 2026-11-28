#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>

namespace unitydroid {

class RuntimeSession;

// Owns runtime sessions by opaque handle.
//
// A handle is never reused: it is a monotonically increasing counter, so a
// stale handle resolves to nullptr instead of a recycled object. Acquire()
// returns a shared_ptr, which keeps the session alive for the duration of a
// call even when another thread destroys the same handle concurrently. Those
// two properties together remove the use-after-free window that a raw pointer
// plus a volatile Kotlin field leaves open.
class SessionRegistry {
 public:
  using Handle = std::uint64_t;

  SessionRegistry() = default;
  SessionRegistry(const SessionRegistry&) = delete;
  SessionRegistry& operator=(const SessionRegistry&) = delete;

  Handle Register(std::shared_ptr<RuntimeSession> session);

  // Returns nullptr for an unknown, stale or already destroyed handle.
  std::shared_ptr<RuntimeSession> Acquire(Handle handle) const;

  // Returns true when the handle existed and was erased. A second call for the
  // same handle returns false, so double destruction is observable.
  bool Destroy(Handle handle);

  std::size_t size() const;

 private:
  mutable std::mutex mutex_;
  std::map<Handle, std::shared_ptr<RuntimeSession>> sessions_;
  Handle next_handle_ = 1;
};

}  // namespace unitydroid
