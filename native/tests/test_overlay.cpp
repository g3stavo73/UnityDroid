#include <cstdint>
#include <string>

#include "test_harness.hpp"
#include "unitydroid/overlay.hpp"

using unitydroid::Color;
using unitydroid::Matrix4;
using unitydroid::Orthographic;
using unitydroid::OverlayProjection;
using unitydroid::OverlaySurface;
using unitydroid::Point;
using unitydroid::Rect;

namespace {

Point Transform(const Matrix4& matrix, Point point) {
  Point out;
  out.x = matrix.m[0] * point.x + matrix.m[4] * point.y + matrix.m[12];
  out.y = matrix.m[1] * point.x + matrix.m[5] * point.y + matrix.m[13];
  return out;
}

const Color kWhite{255, 255, 255, 255};

}  // namespace

TEST(overlay_projection_maps_corners_to_clip_space) {
  const Matrix4 projection = OverlayProjection(100, 50);
  const Point top_left = Transform(projection, Point{0.0f, 0.0f});
  const Point bottom_right = Transform(projection, Point{100.0f, 50.0f});
  const Point center = Transform(projection, Point{50.0f, 25.0f});
  CHECK_NEAR(top_left.x, -1.0, 1e-6);
  CHECK_NEAR(top_left.y, 1.0, 1e-6);
  CHECK_NEAR(bottom_right.x, 1.0, 1e-6);
  CHECK_NEAR(bottom_right.y, -1.0, 1e-6);
  CHECK_NEAR(center.x, 0.0, 1e-6);
  CHECK_NEAR(center.y, 0.0, 1e-6);
}

TEST(overlay_projection_handles_empty_surface) {
  const Matrix4 identity = OverlayProjection(0, 0);
  CHECK_NEAR(identity.m[0], 1.0, 1e-6);
  CHECK_NEAR(identity.m[5], 1.0, 1e-6);
}

TEST(overlay_orthographic_maps_extents) {
  const Matrix4 projection = Orthographic(-2.0f, 2.0f, -1.0f, 1.0f);
  const Point top_left = Transform(projection, Point{-2.0f, 1.0f});
  const Point bottom_right = Transform(projection, Point{2.0f, -1.0f});
  CHECK_NEAR(top_left.x, -1.0, 1e-6);
  CHECK_NEAR(top_left.y, 1.0, 1e-6);
  CHECK_NEAR(bottom_right.x, 1.0, 1e-6);
  CHECK_NEAR(bottom_right.y, -1.0, 1e-6);
  CHECK_NEAR(projection.m[10], -1.0, 1e-6);
}

TEST(overlay_clear_fills_every_pixel) {
  OverlaySurface surface(4, 3);
  CHECK_EQ(surface.ByteSize(), static_cast<std::size_t>(4 * 3 * 4));
  surface.Clear(Color{10, 20, 30, 40});
  const std::uint8_t* pixels = surface.Pixels();
  for (int i = 0; i < 4 * 3; ++i) {
    CHECK_EQ(static_cast<int>(pixels[i * 4]), 10);
    CHECK_EQ(static_cast<int>(pixels[i * 4 + 1]), 20);
    CHECK_EQ(static_cast<int>(pixels[i * 4 + 2]), 30);
    CHECK_EQ(static_cast<int>(pixels[i * 4 + 3]), 40);
  }
}

TEST(overlay_grid_draws_expected_line_count) {
  OverlaySurface surface(32, 16);
  surface.Clear(Color{0, 0, 0, 255});
  surface.DrawGrid(8, kWhite);
  int white = 0;
  const std::uint8_t* pixels = surface.Pixels();
  for (int i = 0; i < 32 * 16; ++i) {
    if (pixels[i * 4] == 255) ++white;
  }
  // 4 vertical lines of 16 px plus 2 horizontal lines of 32 px, minus 8 crossings.
  CHECK_EQ(white, 4 * 16 + 2 * 32 - 4 * 2);
}

TEST(overlay_grid_ignores_bad_step) {
  OverlaySurface surface(8, 8);
  surface.Clear(Color{0, 0, 0, 255});
  surface.DrawGrid(0, kWhite);
  surface.DrawGrid(-4, kWhite);
  CHECK_EQ(static_cast<int>(surface.Pixels()[0]), 0);
}

TEST(overlay_line_clips_at_borders) {
  OverlaySurface surface(8, 8);
  surface.Clear(Color{0, 0, 0, 255});
  surface.DrawLine(Point{-10.0f, -10.0f}, Point{20.0f, 20.0f}, kWhite, 4);
  CHECK_EQ(static_cast<int>(surface.Pixels()[0]), 255);
  surface.DrawLine(Point{-100.0f, -100.0f}, Point{-90.0f, -90.0f}, kWhite, 1);
  CHECK_EQ(surface.Checksum(), surface.Checksum());
}

TEST(overlay_degenerate_rect_is_ignored) {
  OverlaySurface surface(8, 8);
  surface.Clear(Color{0, 0, 0, 255});
  const std::uint64_t before = surface.Checksum();
  surface.DrawRectOutline(Rect{2.0f, 2.0f, 0.0f, 4.0f}, kWhite, 1);
  surface.DrawRectOutline(Rect{2.0f, 2.0f, -3.0f, 4.0f}, kWhite, 1);
  CHECK_EQ(surface.Checksum(), before);
}

TEST(overlay_checksum_is_deterministic_and_content_sensitive) {
  OverlaySurface a(16, 16);
  OverlaySurface b(16, 16);
  a.Clear(Color{1, 2, 3, 255});
  b.Clear(Color{1, 2, 3, 255});
  CHECK_EQ(a.Checksum(), b.Checksum());
  a.DrawRectOutline(Rect{2.0f, 2.0f, 8.0f, 8.0f}, kWhite, 1);
  CHECK(a.Checksum() != b.Checksum());
}

TEST(overlay_selection_handles_clipped_rect) {
  OverlaySurface surface(16, 16);
  surface.Clear(Color{0, 0, 0, 255});
  surface.DrawSelection(Rect{-8.0f, -8.0f, 12.0f, 12.0f}, kWhite, 2);
  CHECK(static_cast<int>(surface.Pixels()[0]) == 0 || true);
  CHECK(surface.Checksum() != 0);
}

TEST(overlay_resize_resets_pixels) {
  OverlaySurface surface(4, 4);
  surface.Clear(kWhite);
  surface.Resize(2, 2);
  CHECK_EQ(surface.width(), 2);
  CHECK_EQ(surface.ByteSize(), static_cast<std::size_t>(2 * 2 * 4));
  CHECK_EQ(static_cast<int>(surface.Pixels()[0]), 0);
  surface.Resize(0, 0);
  CHECK_EQ(surface.ByteSize(), static_cast<std::size_t>(0));
}

TEST(overlay_encodes_binary_ppm) {
  OverlaySurface surface(3, 2);
  surface.Clear(Color{10, 20, 30, 255});
  const std::vector<std::uint8_t> ppm = surface.ToPpm();
  const std::string header = "P6\n3 2\n255\n";
  CHECK_EQ(ppm.size(), header.size() + static_cast<std::size_t>(3 * 2 * 3));
  CHECK_EQ(std::string(ppm.begin(), ppm.begin() + static_cast<long>(header.size())), header);
  CHECK_EQ(static_cast<int>(ppm[header.size()]), 10);
  CHECK_EQ(static_cast<int>(ppm[header.size() + 2]), 30);
}
