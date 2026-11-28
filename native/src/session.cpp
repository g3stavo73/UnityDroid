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
  return transition.accepted;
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
  if (width <= 0 || height <= 0 || !(dpi_scale > 0.0f)) {
    Fail("invalid surface configuration");
    return false;
  }
  surface_ = SurfaceSize{width, height};
  dpi_scale_ = dpi_scale;
  overlay_.Resize(width, height);
  RenderOverlay();
  return Apply(RuntimeEvent::Configure, "size=" + std::to_string(width) + "x" +
                                            std::to_string(height) + " dpi=" +
                                            Number(dpi_scale));
}

bool RuntimeSession::SurfaceCreated(int width, int height) {
  if (width <= 0 || height <= 0) {
    Fail("surface created without a size");
    return false;
  }
  surface_ = SurfaceSize{width, height};
  overlay_.Resize(width, height);
  RenderOverlay();
  return Apply(RuntimeEvent::SurfaceCreated,
               "size=" + std::to_string(width) + "x" + std::to_string(height));
}

bool RuntimeSession::SurfaceResized(int width, int height) {
  if (width <= 0 || height <= 0) {
    Fail("surface resized to an empty size");
    return false;
  }
  surface_ = SurfaceSize{width, height};
  overlay_.Resize(width, height);
  RenderOverlay();
  return Apply(RuntimeEvent::SurfaceResized,
               "size=" + std::to_string(width) + "x" + std::to_string(height));
}

bool RuntimeSession::Resume() { return Apply(RuntimeEvent::Resume, "resume"); }

bool RuntimeSession::Pause() { return Apply(RuntimeEvent::Pause, "pause"); }

bool RuntimeSession::SurfaceLost() { return Apply(RuntimeEvent::SurfaceLost, "surface_lost"); }

bool RuntimeSession::Stop() { return Apply(RuntimeEvent::Stop, "stop"); }

void RuntimeSession::Fail(const std::string& reason) { Apply(RuntimeEvent::Fail, reason); }

bool RuntimeSession::Tick(double timestamp_seconds) {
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
      << ", \"dpi_scale\": " << Number(dpi_scale_) << "},\n";
  out << "  \"stats\": {\"frames\": " << stats_.frames
      << ", \"ticks_while_inactive\": " << stats_.ticks_while_inactive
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
