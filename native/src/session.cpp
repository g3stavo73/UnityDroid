#include "unitydroid/session.hpp"

#include <cmath>
#include <sstream>
#include <utility>

#include "unitydroid/version.hpp"

namespace unitydroid {
namespace {

constexpr Color kBackground{24, 26, 32, 255};
constexpr Color kGrid{52, 56, 66, 255};
constexpr Color kSafeArea{90, 140, 220, 255};
constexpr Color kPointer{240, 180, 70, 255};
constexpr int kGridStepPixels = 64;

std::string Escape(const std::string& value) {
  std::string out;
  out.reserve(value.size() + 2);
  for (char c : value) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (static_cast<unsigned char>(c) < 0x20) {
          out += '?';
        } else {
          out += c;
        }
    }
  }
  return out;
}

bool ValidSize(int width, int height) {
  return width > 0 && height > 0 && width <= kMaxSurfaceDimension &&
         height <= kMaxSurfaceDimension;
}

bool ValidDpi(float dpi) {
  return std::isfinite(dpi) && dpi >= kMinDpiScale && dpi <= kMaxDpiScale;
}

bool ValidPercent(float value) { return std::isfinite(value) && value >= 0.0f && value <= 1.0f; }

std::string SizeText(int width, int height) {
  return std::to_string(width) + "x" + std::to_string(height);
}

std::string Number(double value) {
  if (!std::isfinite(value)) return "0";
  std::ostringstream stream;
  stream.precision(6);
  stream << std::fixed << value;
  return stream.str();
}

}  // namespace

const char* ToString(InputKind kind) {
  switch (kind) {
    case InputKind::PointerDown: return "pointer_down";
    case InputKind::PointerMove: return "pointer_move";
    case InputKind::PointerUp: return "pointer_up";
    case InputKind::PointerCancel: return "pointer_cancel";
    case InputKind::KeyDown: return "key_down";
    case InputKind::KeyUp: return "key_up";
  }
  return "unknown";
}

RuntimeSession::RuntimeSession(GraphicsCapabilities capabilities, BackendPreference preference)
    : capabilities_(std::move(capabilities)), preference_(preference) {}

RuntimeSession::~RuntimeSession() = default;

bool RuntimeSession::Apply(RuntimeEvent event, const std::string& detail) {
  const Transition transition = lifecycle_.Apply(event);
  log_.push_back(LogEntry{stats_.last_timestamp, event, transition.to, transition.accepted,
                          transition.accepted ? detail : transition.reason});
  if (!transition.accepted) ++stats_.rejected_operations;
  return transition.accepted;
}

bool RuntimeSession::Reject(RuntimeEvent event, const std::string& detail) {
  ++stats_.rejected_operations;
  log_.push_back(LogEntry{stats_.last_timestamp, event, state(), false, detail});
  return false;
}

// Turns the two durable Android facts (activity resumed, surface present) into
// lifecycle transitions. Every entry point that can change either fact calls
// this, so no ordering of callbacks can leave the runtime active with no
// surface or idle with one.
void RuntimeSession::ReconcileRunningState() {
  const bool can_run = app_resumed_ && surface_present_;
  const RuntimeState current = state();
  if (can_run && (current == RuntimeState::SurfaceReady || current == RuntimeState::Suspended)) {
    Apply(RuntimeEvent::Resume, "auto-resume: activity resumed with a surface");
    return;
  }
  if (!can_run && current == RuntimeState::Running) {
    Apply(RuntimeEvent::Pause, "auto-pause: activity paused or surface lost");
  }
}

bool RuntimeSession::CommitSurface(int width, int height) {
  surface_ = SurfaceSize{width, height};
  overlay_.Resize(width, height);
  RenderOverlay();
  return true;
}

bool RuntimeSession::Initialize() {
  if (initialized_) return false;
  initialized_ = true;
  backend_ = SelectBackend(capabilities_, preference_);
  if (backend_ == GraphicsBackend::None) {
    Fail("no supported graphics backend");
    return false;
  }
  return Apply(RuntimeEvent::Initialize,
               std::string("backend=") + ToString(backend_) + " device=" + capabilities_.device_name);
}

bool RuntimeSession::Configure(int width, int height, float dpi_scale) {
  if (!ValidSize(width, height) || !ValidDpi(dpi_scale)) {
    Fail("invalid surface configuration");
    return false;
  }
  // The transition is probed before anything is written, so a rejected
  // configure leaves the previous size, scale and overlay untouched.
  if (!Apply(RuntimeEvent::Configure,
             "size=" + SizeText(width, height) + " dpi=" + Number(dpi_scale))) {
    return false;
  }
  dpi_scale_ = dpi_scale;
  return CommitSurface(width, height);
}

bool RuntimeSession::SurfaceCreated(int width, int height) {
  if (!ValidSize(width, height)) {
    return Reject(RuntimeEvent::SurfaceCreated, "invalid surface size " + SizeText(width, height));
  }
  const RuntimeState current = state();
  if (current == RuntimeState::Running || current == RuntimeState::Suspended) {
    // Some devices deliver surfaceCreated again after a resize instead of
    // surfaceChanged; treat it as the resize it is.
    return SurfaceResized(width, height);
  }
  if (!Apply(RuntimeEvent::SurfaceCreated, "size=" + SizeText(width, height))) return false;
  surface_present_ = true;
  CommitSurface(width, height);
  ReconcileRunningState();
  return true;
}

bool RuntimeSession::SurfaceResized(int width, int height) {
  if (!ValidSize(width, height)) {
    return Reject(RuntimeEvent::SurfaceResized, "invalid surface size " + SizeText(width, height));
  }
  if (!Apply(RuntimeEvent::SurfaceResized, "size=" + SizeText(width, height))) return false;
  surface_present_ = true;
  return CommitSurface(width, height);
}

bool RuntimeSession::Resume() { return Apply(RuntimeEvent::Resume, "resume"); }

bool RuntimeSession::Pause() { return Apply(RuntimeEvent::Pause, "pause"); }

bool RuntimeSession::SurfaceLost() {
  if (!Apply(RuntimeEvent::SurfaceLost, "surface_lost")) return false;
  surface_present_ = false;
  return true;
}

bool RuntimeSession::Stop() {
  app_resumed_ = false;
  return Apply(RuntimeEvent::Stop, "stop");
}

bool RuntimeSession::OnAppResumed() {
  const RuntimeState current = state();
  if (current == RuntimeState::Stopped || current == RuntimeState::Failed) {
    return Reject(RuntimeEvent::Resume, "activity resumed after the session ended");
  }
  app_resumed_ = true;
  if (!surface_present_) ++stats_.deferred_resumes;
  ReconcileRunningState();
  return true;
}

bool RuntimeSession::OnAppPaused() {
  app_resumed_ = false;
  ReconcileRunningState();
  return state() != RuntimeState::Stopped;
}

void RuntimeSession::Fail(const std::string& reason) { Apply(RuntimeEvent::Fail, reason); }

bool RuntimeSession::Tick(double timestamp_seconds) {
  if (!std::isfinite(timestamp_seconds) || timestamp_seconds < 0.0) {
    ++stats_.rejected_operations;
    return false;
  }
  // A clock that moves backwards produces negative frame times and a bogus
  // average; refuse the frame instead of recording nonsense.
  if (stats_.frames > 0 && timestamp_seconds < stats_.last_timestamp) {
    ++stats_.rejected_operations;
    return false;
  }
  stats_.last_timestamp = timestamp_seconds;
  if (state() != RuntimeState::Running) {
    ++stats_.ticks_while_inactive;
    return false;
  }
  if (stats_.frames == 0) {
    stats_.first_timestamp = timestamp_seconds;
  }
  ++stats_.frames;
  RenderOverlay();
  const double elapsed = stats_.last_timestamp - stats_.first_timestamp;
  if (elapsed > 0.0 && stats_.frames > 1) {
    stats_.average_frame_ms = (elapsed * 1000.0) / static_cast<double>(stats_.frames - 1);
  }
  return true;
}

void RuntimeSession::OnInput(const InputEvent& event) {
  const int kind = static_cast<int>(event.kind);
  if (kind < 0 || kind > static_cast<int>(InputKind::KeyUp) || event.pointer_id < 0 ||
      !std::isfinite(event.x) || !std::isfinite(event.y) || !ValidPercent(event.pressure)) {
    ++stats_.rejected_operations;
    return;
  }
  last_input_ = event;
  has_last_input_ = true;
  if (state() == RuntimeState::Running) RenderOverlay();
}

void RuntimeSession::RenderOverlay() {
  if (surface_.width <= 0 || surface_.height <= 0) return;
  overlay_.Clear(kBackground);
  overlay_.DrawGrid(kGridStepPixels, kGrid);
  const float inset_x = static_cast<float>(surface_.width) * 0.08f;
  const float inset_y = static_cast<float>(surface_.height) * 0.08f;
  overlay_.DrawRectOutline(
      Rect{inset_x, inset_y, static_cast<float>(surface_.width) - 2.0f * inset_x,
           static_cast<float>(surface_.height) - 2.0f * inset_y},
      kSafeArea, 2);
  if (has_last_input_) {
    const float size = 18.0f * dpi_scale_;
    overlay_.DrawSelection(Rect{last_input_.x - size / 2.0f, last_input_.y - size / 2.0f, size, size},
                           kPointer, 2);
  }
}

std::string RuntimeSession::ToJson() const {
  std::ostringstream out;
  out << "{\n";
  out << "  \"version\": \"" << VersionString() << "\",\n";
  out << "  \"bridge_api\": " << kBridgeApiVersion << ",\n";
  out << "  \"state\": \"" << ToString(state()) << "\",\n";
  out << "  \"backend\": \"" << ToString(backend_) << "\",\n";
  out << "  \"preference\": " << static_cast<int>(preference_) << ",\n";
  out << "  \"capabilities\": {\"vulkan\": " << (capabilities_.vulkan ? "true" : "false")
      << ", \"opengl_es3\": " << (capabilities_.opengl_es3 ? "true" : "false")
      << ", \"max_texture_size\": " << capabilities_.max_texture_size << ", \"device\": \""
      << Escape(capabilities_.device_name) << "\"},\n";
  out << "  \"surface\": {\"width\": " << surface_.width << ", \"height\": " << surface_.height
      << ", \"dpi_scale\": " << Number(dpi_scale_)
      << ", \"present\": " << (surface_present_ ? "true" : "false") << "},\n";
  out << "  \"app_resumed\": " << (app_resumed_ ? "true" : "false") << ",\n";
  out << "  \"stats\": {\"frames\": " << stats_.frames
      << ", \"ticks_while_inactive\": " << stats_.ticks_while_inactive
      << ", \"deferred_resumes\": " << stats_.deferred_resumes
      << ", \"rejected_operations\": " << stats_.rejected_operations
      << ", \"average_frame_ms\": " << Number(stats_.average_frame_ms)
      << ", \"first_timestamp\": " << Number(stats_.first_timestamp)
      << ", \"last_timestamp\": " << Number(stats_.last_timestamp) << "},\n";
  out << "  \"overlay\": {\"width\": " << overlay_.width() << ", \"height\": " << overlay_.height()
      << ", \"checksum\": " << overlay_.Checksum() << "},\n";
  out << "  \"last_input\": ";
  if (!has_last_input_) {
    out << "null,\n";
  } else {
    out << "{\"kind\": \"" << ToString(last_input_.kind) << "\", \"pointer_id\": "
        << last_input_.pointer_id << ", \"x\": " << Number(last_input_.x)
        << ", \"y\": " << Number(last_input_.y)
        << ", \"pressure\": " << Number(last_input_.pressure)
        << ", \"key_code\": " << last_input_.key_code << "},\n";
  }
  out << "  \"log\": [";
  for (std::size_t i = 0; i < log_.size(); ++i) {
    const LogEntry& entry = log_[i];
    out << (i == 0 ? "\n" : ",\n");
    out << "    {\"t\": " << Number(entry.timestamp) << ", \"event\": \"" << ToString(entry.event)
        << "\", \"state\": \"" << ToString(entry.state) << "\", \"accepted\": "
        << (entry.accepted ? "true" : "false") << ", \"detail\": \"" << Escape(entry.detail)
        << "\"}";
  }
  out << (log_.empty() ? "]\n" : "\n  ]\n");
  out << "}\n";
  return out.str();
}

}  // namespace unitydroid
