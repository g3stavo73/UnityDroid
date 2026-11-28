#include "unitydroid/overlay.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>

namespace unitydroid {

Matrix4 OverlayProjection(int width, int height) {
  Matrix4 matrix;
  if (width <= 0 || height <= 0) return matrix;
  matrix.m[0] = 2.0f / static_cast<float>(width);
  matrix.m[5] = -2.0f / static_cast<float>(height);
  matrix.m[12] = -1.0f;
  matrix.m[13] = 1.0f;
  return matrix;
}

Matrix4 Orthographic(float left, float right, float bottom, float top,
                     float near_plane, float far_plane) {
  Matrix4 matrix;
  const float width = right - left;
  const float height = top - bottom;
  const float depth = far_plane - near_plane;
  if (width == 0.0f || height == 0.0f || depth == 0.0f) return matrix;
  matrix.m[0] = 2.0f / width;
  matrix.m[5] = 2.0f / height;
  matrix.m[10] = -2.0f / depth;
  matrix.m[12] = -(right + left) / width;
  matrix.m[13] = -(top + bottom) / height;
  matrix.m[14] = -(far_plane + near_plane) / depth;
  return matrix;
}

OverlaySurface::OverlaySurface(int width, int height) { Resize(width, height); }

void OverlaySurface::Resize(int width, int height) {
  width_ = std::max(width, 0);
  height_ = std::max(height, 0);
  rgba_.assign(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) * 4u, 0u);
}

void OverlaySurface::Clear(Color color) {
  for (std::size_t i = 0; i + 3 < rgba_.size(); i += 4) {
    rgba_[i] = color.r;
    rgba_[i + 1] = color.g;
    rgba_[i + 2] = color.b;
    rgba_[i + 3] = color.a;
  }
}

void OverlaySurface::SetPixel(int x, int y, Color color) {
  if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
  const std::size_t offset = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
                              static_cast<std::size_t>(x)) * 4u;
  rgba_[offset] = color.r;
  rgba_[offset + 1] = color.g;
  rgba_[offset + 2] = color.b;
  rgba_[offset + 3] = color.a;
}

void OverlaySurface::DrawGrid(int step_pixels, Color color) {
  if (step_pixels <= 0) return;
  for (int x = 0; x < width_; x += step_pixels) {
    for (int y = 0; y < height_; ++y) SetPixel(x, y, color);
  }
  for (int y = 0; y < height_; y += step_pixels) {
    for (int x = 0; x < width_; ++x) SetPixel(x, y, color);
  }
}

void OverlaySurface::DrawLine(Point from, Point to, Color color, int thickness) {
  const int x0 = static_cast<int>(std::lround(from.x));
  const int y0 = static_cast<int>(std::lround(from.y));
  const int x1 = static_cast<int>(std::lround(to.x));
  const int y1 = static_cast<int>(std::lround(to.y));
  const int t = std::max(thickness, 1);
  const int dx = std::abs(x1 - x0);
  const int dy = -std::abs(y1 - y0);
  const int sx = x0 < x1 ? 1 : -1;
  const int sy = y0 < y1 ? 1 : -1;
  int error = dx + dy;
  int x = x0;
  int y = y0;
  while (true) {
    for (int oy = 0; oy < t; ++oy) {
      for (int ox = 0; ox < t; ++ox) SetPixel(x + ox, y + oy, color);
    }
    if (x == x1 && y == y1) break;
    const int doubled = 2 * error;
    if (doubled >= dy) {
      error += dy;
      x += sx;
    }
    if (doubled <= dx) {
      error += dx;
      y += sy;
    }
  }
}

void OverlaySurface::DrawRectOutline(const Rect& rect, Color color, int thickness) {
  if (rect.width <= 0.0f || rect.height <= 0.0f) return;
  const float right = rect.x + rect.width;
  const float bottom = rect.y + rect.height;
  DrawLine({rect.x, rect.y}, {right, rect.y}, color, thickness);
  DrawLine({rect.x, bottom}, {right, bottom}, color, thickness);
  DrawLine({rect.x, rect.y}, {rect.x, bottom}, color, thickness);
  DrawLine({right, rect.y}, {right, bottom}, color, thickness);
}

void OverlaySurface::DrawSelection(const Rect& rect, Color color, int thickness) {
  DrawRectOutline(rect, color, thickness);
  const int handle = std::max(thickness * 3, 3);
  const float cx[4] = {rect.x, rect.x + rect.width, rect.x, rect.x + rect.width};
  const float cy[4] = {rect.y, rect.y, rect.y + rect.height, rect.y + rect.height};
  for (int i = 0; i < 4; ++i) {
    const Rect dot{cx[i] - handle / 2.0f, cy[i] - handle / 2.0f, static_cast<float>(handle),
                   static_cast<float>(handle)};
    DrawRectOutline(dot, color, 1);
    // Handles are solid so they stay visible on top of the grid.
    for (int y = 0; y < handle; ++y) {
      for (int x = 0; x < handle; ++x) {
        SetPixel(static_cast<int>(dot.x) + x, static_cast<int>(dot.y) + y, color);
      }
    }
  }
}

std::uint64_t OverlaySurface::Checksum() const {
  std::uint64_t hash = 1469598103934665603ULL;
  for (std::uint8_t byte : rgba_) {
    hash ^= byte;
    hash *= 1099511628211ULL;
  }
  return hash;
}

std::vector<std::uint8_t> OverlaySurface::ToPpm() const {
  std::vector<std::uint8_t> out;
  const std::string header = "P6\n" + std::to_string(width_) + " " + std::to_string(height_) +
                             "\n255\n";
  out.reserve(header.size() + static_cast<std::size_t>(width_) * height_ * 3);
  out.insert(out.end(), header.begin(), header.end());
  for (std::size_t i = 0; i + 3 < rgba_.size(); i += 4) {
    out.push_back(rgba_[i]);
    out.push_back(rgba_[i + 1]);
    out.push_back(rgba_[i + 2]);
  }
  return out;
}

}  // namespace unitydroid
