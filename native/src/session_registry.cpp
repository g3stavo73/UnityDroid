#include "unitydroid/session_registry.hpp"

#include <utility>

namespace unitydroid {

SessionRegistry::Handle SessionRegistry::Register(std::shared_ptr<RuntimeSession> session) {
  if (!session) return 0;
  const std::lock_guard<std::mutex> lock(mutex_);
  const Handle handle = next_handle_++;
  sessions_.emplace(handle, std::move(session));
  return handle;
}

std::shared_ptr<RuntimeSession> SessionRegistry::Acquire(Handle handle) const {
  if (handle == 0) return nullptr;
  const std::lock_guard<std::mutex> lock(mutex_);
  const auto found = sessions_.find(handle);
  return found == sessions_.end() ? nullptr : found->second;
}

bool SessionRegistry::Destroy(Handle handle) {
  if (handle == 0) return false;
  std::shared_ptr<RuntimeSession> doomed;
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto found = sessions_.find(handle);
    if (found == sessions_.end()) return false;
    // Move the reference out of the map and drop the map entry while the lock
    // is held, but let the destructor run after it is released: destroying a
    // session must not stall every other thread that wants the registry.
    doomed = std::move(found->second);
    sessions_.erase(found);
  }
  return true;
}

std::size_t SessionRegistry::size() const {
  const std::lock_guard<std::mutex> lock(mutex_);
  return sessions_.size();
}

}  // namespace unitydroid
