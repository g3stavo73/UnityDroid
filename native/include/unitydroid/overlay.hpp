#pragma once

#include <cstdint>
#include <vector>

namespace unitydroid {

struct Color {
  std::uint8_t r = 0, g = 0, b = 0, a = 255;
};

struct Point {
  float x = 0.0f, y = 0.0f;
};

struct Rect {
  float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
};

// Column-major 4x4 matrix, the layout expected by glUniformMatrix4fv and by
// vkCmdPushConstants for a mat4 push constant block.
struct Matrix4 {
  float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

// Maps points in overlay space (pixels, origin at the top-left) to clip space.
Matrix4 OverlayProjection(int width, int height);

// Orthographic projection with the given half extents around the origin.
Matrix4 Orthographic(float left, float right, float bottom, float top,
                     float near_plane = -1.0f, float far_plane = 1.0f);

// CPU-side renderer for the editor overlay (grid, selection, guides). It is not
// the game renderer: it exists so overlay output can be checked pixel by pixel
// in a headless test, on a device and in CI, without a GPU.
class OverlaySurface {
 public:
  OverlaySurface() = default;
  OverlaySurface(int width, int height);

  void Resize(int width, int height);
  void Clear(Color color);
  void DrawGrid(int step_pixels, Color color);
  void DrawLine(Point from, Point to, Color color, int thickness = 1);
  void DrawRectOutline(const Rect& rect, Color color, int thickness = 1);
  void DrawSelection(const Rect& rect, Color color, int thickness = 2);

  std::uint8_t* Pixels() { return rgba_.data(); }
  const std::uint8_t* Pixels() const { return rgba_.data(); }
  int width() const { return width_; }
  int height() const { return height_; }
  std::size_t ByteSize() const { return rgba_.size(); }

  // FNV-1a over the RGBA buffer. Stable across runs and machines; used as a
  // golden value instead of shipping large binary snapshots.
  std::uint64_t Checksum() const;

  // Encodes the surface as a binary PPM (P6), which every image viewer reads.
  std::vector<std::uint8_t> ToPpm() const;

 private:
  void SetPixel(int x, int y, Color color);
  int width_ = 0;
  int height_ = 0;
  std::vector<std::uint8_t> rgba_;
};

}  // namespace unitydroid
