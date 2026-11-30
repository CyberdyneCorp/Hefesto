// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Mesh3dRenderer through the real Vulkan path (openspec/changes/m10-3d-view
// tasks.md 5.3, 5.4; design D8, D10): MoltenVK on macOS, Mesa lavapipe in
// the Linux CI job gpu-readback-lavapipe. The GPU tests SKIP without a
// Vulkan device unless HEFESTO_REQUIRE_VULKAN_DEVICE is set.
//
// Reference images are Hefesto's own (never Magic's pixels): the pick image
// of a scene as a character map (tests/data/render/mesh3d/*.txt; '.' the
// background, 'A' + layer a rectangle face, 'a' + layer a side face, '0' +
// layer a split-tile triangle), compared with a one-pixel edge tolerance,
// plus the color of every interior pixel against the shading of the face
// it shows. HEFESTO_UPDATE_RENDER_REFERENCES=1 rewrites the maps.
// Owner: RENDER3D.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include "../view3d/mesh/mesh_fixture.hpp"
#include "hefesto/render/headless.hpp"
#include "hefesto/render/mesh3d_pick.hpp"
#include "hefesto/render/mesh3d_shading.hpp"
#include "hefesto/render/mesh3d_target.hpp"
#include "hefesto/render/mesh3d_vulkan_renderer.hpp"
#include "hefesto/view3d/camera/view_state.hpp"

namespace db = hefesto::db;
namespace display = hefesto::display;
namespace render = hefesto::render;
namespace view3d = hefesto::view3d;
using db::Rect;

namespace {

// --- device and styles -----------------------------------------------------

std::unique_ptr<render::HeadlessCanvas> make_device() {
  const char* env = std::getenv("HEFESTO_REQUIRE_VULKAN_DEVICE");
  const std::string required = env != nullptr ? env : "";
  std::unique_ptr<render::HeadlessCanvas> canvas;
  try {
    canvas = std::make_unique<render::HeadlessCanvas>(render::HeadlessOptions{16, 16, false});
  } catch (const render::VulkanError& e) {
    if (!required.empty()) {
      FAIL("no Vulkan device, but HEFESTO_REQUIRE_VULKAN_DEVICE=" << required << ": " << e.what());
    }
    SKIP("no Vulkan device: " << e.what());
  }
  if (!required.empty()) {
    REQUIRE(canvas->device_name().find(required) != std::string::npos);
  }
  return canvas;
}

constexpr std::size_t kGreen = display::kFixedStyleCount;
constexpr std::size_t kRed = display::kFixedStyleCount + 1;
constexpr std::size_t kBlue = display::kFixedStyleCount + 2;
constexpr std::size_t kOutline = display::kFixedStyleCount + 3;
constexpr std::size_t kYellow = display::kFixedStyleCount + 4;  // stippled: drawn solid

display::StyleSet style_set() {
  display::StyleSet s;
  s.colors.entries = {{40, 40, 40, "bg"},     {60, 200, 60, "green"}, {220, 60, 60, "red"},
                      {70, 90, 230, "blue"}, {230, 210, 60, "yellow"}};
  s.table.styles.resize(display::kFixedStyleCount + 5);
  s.table.layout_count = 5;
  s.table.styles[display::kStyleTransparent].color = 0;
  const auto set = [&](std::size_t i, std::int32_t color, display::FillKind fill) {
    s.table.styles[i].color = color;
    s.table.styles[i].mask = 127;
    s.table.styles[i].fill = fill;
  };
  set(kGreen, 1, display::FillKind::solid);
  set(kRed, 2, display::FillKind::solid);
  set(kBlue, 3, display::FillKind::solid);
  set(kOutline, 2, display::FillKind::outline);
  set(kYellow, 4, display::FillKind::stipple);
  return s;
}

// --- scenes ----------------------------------------------------------------

constexpr view3d::LayerId kNdiff = 0;  // 'A': green, h 0, t 0.2
constexpr view3d::LayerId kPoly = 1;   // 'B': red, h 0.3, t 0.2
constexpr view3d::LayerId kMetal = 2;  // 'C': blue, h 1.0, t 0.5

struct Scene {
  view3d::test::MeshTech tech = view3d::test::build_tech();
  view3d::LayerStack stack;
  view3d::MeshModel mesh;
  db::Rect bbox;
};

std::vector<view3d::StackLayer> layers_of(const view3d::test::MeshTech& t) {
  return {view3d::test::layer("ndiff", t.ndiff, 0.0F, 0.2F, kGreen),
          view3d::test::layer("poly", t.poly, 0.3F, 0.2F, kRed),
          view3d::test::layer("metal1", t.metal1, 1.0F, 0.5F, kBlue)};
}

view3d::LayerStack stack_for(const view3d::test::MeshTech& t, bool magic_compat) {
  std::vector<view3d::DrawHeight> heights(hefesto::tech::kMaxTileTypes);
  for (const auto& l : layers_of(t)) heights[*l.type] = view3d::DrawHeight{l.height, l.thickness};
  return view3d::LayerStack{layers_of(t), std::move(heights), magic_compat, 0.01};
}

void finish(Scene& s, db::CellDef& cell, const Rect& clip, bool cut_box) {
  db::recompute_bbox(cell);
  s.bbox = cut_box ? clip : cell.bbox();
  auto mesh = view3d::test::build(s.stack, cell, clip, cut_box);
  REQUIRE(mesh.has_value());
  s.mesh = std::move(*mesh);
}

/// ndiff and poly side by side on the active plane, metal1 across both.
Scene basic_scene(bool magic_compat = false) {
  Scene s;
  s.stack = stack_for(s.tech, magic_compat);
  db::CellDef cell("basic", s.tech.tech->plane_count());
  view3d::test::paint(cell, s.tech, Rect{0, 0, 30, 60}, s.tech.ndiff);
  view3d::test::paint(cell, s.tech, Rect{40, 0, 60, 60}, s.tech.poly);
  view3d::test::paint(cell, s.tech, Rect{10, 20, 80, 40}, s.tech.metal1);
  finish(s, cell, Rect{-1, -1, 81, 61}, false);
  return s;
}

/// A metal1 triangle, and an ndiff | poly split tile. With magic-compat ON
/// the poly triangle is drawn with ndiff's h and t (own_height, Q-MISC-79);
/// with it OFF with poly's own.
Scene split_scene(bool magic_compat = true) {
  Scene s;
  s.stack = stack_for(s.tech, magic_compat);
  db::CellDef cell("split", s.tech.tech->plane_count());
  REQUIRE(db::paint_triangle(cell, *s.tech.tech, Rect{0, 0, 40, 40}, db::Diagonal::ne_sw, false, s.tech.metal1).ok());
  view3d::test::paint(cell, s.tech, Rect{50, 0, 90, 40}, s.tech.ndiff);
  REQUIRE(db::paint_triangle(cell, *s.tech.tech, Rect{50, 0, 90, 40}, db::Diagonal::ne_sw, true, s.tech.poly).ok());
  finish(s, cell, Rect{-1, -1, 91, 41}, false);
  return s;
}

/// metal1 and ndiff cut by a cut box: closed faces on the box.
Scene cutbox_scene() {
  Scene s;
  s.stack = stack_for(s.tech, false);
  db::CellDef cell("cut", s.tech.tech->plane_count());
  view3d::test::paint(cell, s.tech, Rect{0, 0, 100, 100}, s.tech.metal1);
  view3d::test::paint(cell, s.tech, Rect{20, 20, 60, 140}, s.tech.ndiff);
  finish(s, cell, Rect{10, 10, 70, 70}, true);
  return s;
}

view3d::ViewState view_of(const Scene& s, view3d::Preset preset) {
  view3d::ViewState v = view3d::default_view(s.bbox, view3d::Mode::layout_layer, 1.0F);
  view3d::apply(v, view3d::Gesture{view3d::Gesture::Kind::preset, 0, 0, 1, false, preset});
  return v;
}

// --- rendering and readback ------------------------------------------------

constexpr int kWidth = 96;
constexpr int kHeight = 64;

struct Rendered {
  render::TargetReadback image;
};

struct Fixture {
  std::unique_ptr<render::HeadlessCanvas> canvas = make_device();
  render::VulkanOffscreenTarget target{canvas->vulkan_device(), kWidth, kHeight};
  render::VulkanMesh3dRenderer renderer{target};
  display::StyleSet styles = style_set();

  render::DrawParams params(const view3d::LayerStack& stack, int level = 0) const {
    render::DrawParams p;
    p.level = level;
    p.stack = &stack;
    p.styles = &styles;
    return p;
  }

  render::TargetReadback draw(const Scene& s, const view3d::ViewState& v, const render::DrawParams& p) {
    renderer.upload(s.mesh);
    renderer.draw(v, p, target);
    return target.read_back();
  }
};

std::size_t pixel(const render::TargetReadback& r, int x, int y) {
  return (static_cast<std::size_t>(y) * static_cast<std::size_t>(r.width)) + static_cast<std::size_t>(x);
}

std::array<int, 3> rgb_of(std::uint32_t c) {
  return {static_cast<int>(c & 0xFFU), static_cast<int>((c >> 8U) & 0xFFU), static_cast<int>((c >> 16U) & 0xFFU)};
}

char map_char(const view3d::MeshModel& mesh, view3d::PickId id) {
  const auto ref = render::decode_pick(mesh, id);
  if (!ref.has_value()) {
    return id == view3d::kNoPick ? '.' : '?';
  }
  const view3d::Chunk& c = mesh.chunks[ref->chunk];
  switch (ref->kind) {
    case render::PickKind::rect:
      return static_cast<char>('A' + c.rects[ref->index].layer);
    case render::PickKind::side:
      return static_cast<char>('a' + c.sides[ref->index].layer);
    case render::PickKind::triangle:
      return static_cast<char>('0' + c.triangles[ref->index].layer);
  }
  return '?';
}

std::vector<std::string> pick_map(const view3d::MeshModel& mesh, const render::TargetReadback& r) {
  std::vector<std::string> rows(static_cast<std::size_t>(r.height), std::string(static_cast<std::size_t>(r.width), '.'));
  for (int y = 0; y < r.height; ++y) {
    for (int x = 0; x < r.width; ++x) {
      rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] = map_char(mesh, r.pick[pixel(r, x, y)]);
    }
  }
  return rows;
}

std::string reference_path(const std::string& name) {
  return std::string(HEFESTO_RENDER_REFERENCE_DIR) + "/" + name + ".txt";
}

std::vector<std::string> read_reference(const std::string& name) {
  std::ifstream in(reference_path(name));
  std::vector<std::string> rows;
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line[0] != '#') rows.push_back(line);
  }
  return rows;
}

void write_reference(const std::string& name, const std::vector<std::string>& rows) {
  std::ofstream out(reference_path(name));
  out << "# Mesh3dRenderer reference pick map '" << name << "' (" << kWidth << "x" << kHeight
      << "): '.' background, 'A'+layer rect, 'a'+layer side, '0'+layer triangle.\n";
  for (const std::string& row : rows) out << row << '\n';
}

bool has_neighbour(const std::vector<std::string>& rows, int x, int y, char c) {
  for (int dy = -1; dy <= 1; ++dy) {
    for (int dx = -1; dx <= 1; ++dx) {
      const int nx = x + dx;
      const int ny = y + dy;
      if (ny >= 0 && ny < static_cast<int>(rows.size()) && nx >= 0 &&
          nx < static_cast<int>(rows[static_cast<std::size_t>(ny)].size()) &&
          rows[static_cast<std::size_t>(ny)][static_cast<std::size_t>(nx)] == c) {
        return true;
      }
    }
  }
  return false;
}

/// Compares a pick map with its reference: a differing pixel must sit on an
/// edge (each side's character appears next to it in the other map), and at
/// most 2% of the pixels may differ.
void check_reference(const std::string& name, const std::vector<std::string>& actual) {
  if (std::getenv("HEFESTO_UPDATE_RENDER_REFERENCES") != nullptr) {
    write_reference(name, actual);
    WARN("rewrote " << reference_path(name));
    return;
  }
  const std::vector<std::string> expected = read_reference(name);
  REQUIRE(expected.size() == actual.size());
  int differing = 0;
  for (int y = 0; y < static_cast<int>(actual.size()); ++y) {
    REQUIRE(expected[static_cast<std::size_t>(y)].size() == actual[static_cast<std::size_t>(y)].size());
    for (int x = 0; x < static_cast<int>(actual[static_cast<std::size_t>(y)].size()); ++x) {
      const char e = expected[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)];
      const char a = actual[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)];
      if (e == a) continue;
      ++differing;
      INFO(name << ": pixel (" << x << ", " << y << ") is '" << a << "', the reference has '" << e << "'");
      CHECK(has_neighbour(expected, x, y, a));
      CHECK(has_neighbour(actual, x, y, e));
    }
  }
  CHECK(differing * 50 <= kWidth * kHeight);
}

/// The outward normal of the face a pick id shows (the top face of a rect
/// or triangle in these views).
std::array<float, 3> face_normal(const view3d::MeshModel& mesh, const render::PickRef& ref) {
  if (ref.kind != render::PickKind::side) {
    return {0.0F, 0.0F, 1.0F};
  }
  const view3d::SideInstance& s = mesh.chunks[ref.chunk].sides[ref.index];
  float dx = s.x1 - s.x0;
  float dy = s.y1 - s.y0;
  if ((s.flags & view3d::side_flag::outward_left) != 0) {
    dx = -dx;
    dy = -dy;
  }
  const float len = std::hypot(dx, dy);
  return {dy / len, -dx / len, 0.0F};
}

view3d::LayerId layer_of(const view3d::MeshModel& mesh, const render::PickRef& ref) {
  const view3d::Chunk& c = mesh.chunks[ref.chunk];
  switch (ref.kind) {
    case render::PickKind::rect:
      return c.rects[ref.index].layer;
    case render::PickKind::side:
      return c.sides[ref.index].layer;
    case render::PickKind::triangle:
      return c.triangles[ref.index].layer;
  }
  return 0;
}

bool interior(const render::TargetReadback& r, int x, int y) {
  if (x < 1 || y < 1 || x + 1 >= r.width || y + 1 >= r.height) return false;
  const std::uint32_t id = r.pick[pixel(r, x, y)];
  for (int dy = -1; dy <= 1; ++dy) {
    for (int dx = -1; dx <= 1; ++dx) {
      if (r.pick[pixel(r, x + dx, y + dy)] != id) return false;
    }
  }
  return true;
}

bool near_rgb(const std::array<int, 3>& a, const std::array<float, 3>& expected, int tolerance) {
  for (std::size_t i = 0; i < 3; ++i) {
    if (std::abs(a[i] - static_cast<int>(std::lround(expected[i] * 255.0F))) > tolerance) return false;
  }
  return true;
}

/// The board intensity of a face with displayed normal `normal` in view `v`.
float board(const view3d::ViewState& v, const std::array<float, 3>& normal) {
  return render::light_intensity(render::Lighting::board, render::board_light(v.view_z), normal);
}

/// Board lighting (both modes, Q-MISC-84): every interior pixel has the lit
/// color of the face its pick id names, and the background elsewhere.
void check_colors(const Scene& s, const display::StyleSet& styles, const render::TargetReadback& r,
                  const view3d::ViewState& v) {
  const auto paints = render::layer_paints(s.stack, &styles);
  const auto bg = render::background_color(&styles);
  int checked = 0;
  for (int y = 0; y < r.height; ++y) {
    for (int x = 0; x < r.width; ++x) {
      if (!interior(r, x, y)) continue;
      const auto ref = render::decode_pick(s.mesh, r.pick[pixel(r, x, y)]);
      const std::array<float, 3> expected =
          ref.has_value() ? render::lit_color(paints[layer_of(s.mesh, *ref)].rgb, board(v, face_normal(s.mesh, *ref)))
                          : bg;
      INFO("pixel (" << x << ", " << y << ")");
      CHECK(near_rgb(rgb_of(r.color[pixel(r, x, y)]), expected, 2));
      ++checked;
    }
  }
  CHECK(checked > kWidth * kHeight / 2);
}

/// The pixel where the model point (x, y, z) (z = -h * s_z) lands: CAMERA's
/// matrix applied to the displayed scene, the model mirrored in z
/// (Q-MISC-84).
std::pair<int, int> project(const view3d::ViewState& v, double x, double y, double z) {
  const view3d::Matrix4 m = view3d::matrix(v, kWidth, kHeight, view3d::ProjectionParams{});
  const auto at = [&](std::size_t i) { return static_cast<double>(m[i]); };
  const double cx = (at(0) * x) + (at(4) * y) - (at(8) * z) + at(12);
  const double cy = (at(1) * x) + (at(5) * y) - (at(9) * z) + at(13);
  const double px = (cx + 1.0) * 0.5 * kWidth;
  const double py = (1.0 - cy) * 0.5 * kHeight;  // y up in the view, down in the image
  return {static_cast<int>(px), static_cast<int>(py)};
}

/// The Vulkan depth of model point (x, y, z) in the renderer's mapping:
/// (w - z') / 2 of the displayed (z-mirrored) scene (Q-MISC-81, Q-MISC-84),
/// higher layers nearer.
float depth_of(const view3d::ViewState& v, double x, double y, double z) {
  const view3d::Matrix4 m = view3d::matrix(v, kWidth, kHeight, view3d::ProjectionParams{});
  const auto at = [&](std::size_t i) { return static_cast<double>(m[i]); };
  const double cz = (at(2) * x) + (at(6) * y) - (at(10) * z) + at(14);
  return static_cast<float>(0.5 * (1.0 - cz));
}

/// Whether `depth` is that of a face of `layer` whose unbiased depth is
/// `expected`, when every layer of the stack is drawn, flat on to the view
/// (no slope): the coplanar bias (task 17.5) moves it toward the viewer by
/// at most kCoplanarBiasConstant * (layer + 1) units of depth resolution
/// (2^-23 below 1).
bool layer_depth(float depth, float expected, view3d::LayerId layer) {
  const float bias = -render::coplanar_bias(std::size_t{layer} + 1U)[0] * 0x1p-23F;
  return depth <= expected + 1e-6F && depth >= expected - 1e-6F - bias;
}

/// The model z of the face at a layer's h + t end, the one the top view
/// shows (z = -(h + t) * s_z).
double far_end_z(const view3d::ViewState& v, float h, float t) {
  return -static_cast<double>(h + t) * static_cast<double>(v.scale_z);
}

view3d::PickId pick_at(Fixture& f, const view3d::ViewState& v, double x, double y, double z) {
  const auto [px, py] = project(v, x, y, z);
  return f.renderer.read_pick(px, py);
}

std::optional<view3d::LayerId> picked_layer(const Scene& s, view3d::PickId id) {
  const auto ref = render::decode_pick(s.mesh, id);
  if (!ref.has_value()) return std::nullopt;
  return layer_of(s.mesh, *ref);
}

}  // namespace

// --- pick ids (no device) ------------------------------------------------------

TEST_CASE("pick ids number every instance of the model from 1, chunk by chunk",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  view3d::MeshModel mesh;
  mesh.chunks.resize(2);
  mesh.chunks[0].rects.resize(2);
  mesh.chunks[0].sides.resize(3);
  mesh.chunks[1].triangles.resize(1);
  mesh.chunks[1].rects.resize(1);
  using render::PickKind;
  using render::PickRef;
  CHECK(render::encode_pick(mesh, PickRef{0, PickKind::rect, 0}) == 1);
  CHECK(render::encode_pick(mesh, PickRef{0, PickKind::side, 2}) == 5);
  CHECK(render::encode_pick(mesh, PickRef{1, PickKind::rect, 0}) == 6);
  CHECK(render::encode_pick(mesh, PickRef{1, PickKind::triangle, 0}) == 7);
  CHECK(render::encode_pick(mesh, PickRef{1, PickKind::side, 0}) == view3d::kNoPick);
  for (view3d::PickId id = 1; id <= 7; ++id) {
    const auto ref = render::decode_pick(mesh, id);
    REQUIRE(ref.has_value());
    CHECK(render::encode_pick(mesh, *ref) == id);
  }
  CHECK_FALSE(render::decode_pick(mesh, view3d::kNoPick).has_value());
  CHECK_FALSE(render::decode_pick(mesh, 8).has_value());
}

TEST_CASE("3D colors: style colors, only solid and stippled styles drawn, the transparent style's background",
          "[cap:view-3d][req:Viewing transform and shading]") {
  const display::StyleSet styles = style_set();
  const auto t = view3d::test::build_tech();
  const view3d::LayerStack stack{view3d::Mode::layout_layer,
                                 {view3d::test::layer("a", t.ndiff, 0, 0, kRed),
                                  view3d::test::layer("b", t.poly, 0, 0, kOutline),
                                  view3d::test::layer("c", t.metal1, 0, 0, kYellow)},
                                 true,
                                 0.01};
  const auto paints = render::layer_paints(stack, &styles);
  REQUIRE(paints.size() == 3);
  CHECK(paints[0] == render::LayerPaint{{220.0F / 255.0F, 60.0F / 255.0F, 60.0F / 255.0F}, true});
  CHECK_FALSE(paints[1].drawable);
  CHECK(paints[2].drawable);
  CHECK(render::background_color(&styles) == std::array<float, 3>{40.0F / 255.0F, 40.0F / 255.0F, 40.0F / 255.0F});
  const auto lit = render::lit_color({0.5F, 0.8F, 0.1F}, 1.6F);  // clamped to 1
  CHECK(std::abs(lit[0] - 0.8F) < 1e-6F);
  CHECK(lit[1] == 1.0F);
  CHECK(std::abs(lit[2] - 0.16F) < 1e-6F);
}

// --- images (device) -------------------------------------------------------------

TEST_CASE("3D renderer top view matches its reference image",
          "[cap:view-3d][req:Viewing transform and shading]") {
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  const render::TargetReadback r = f.draw(s, v, f.params(s.stack));
  check_reference("top", pick_map(s.mesh, r));
  check_colors(s, f.styles, r, v);
  // Higher layers are in front (R1, Q-MISC-81): metal1 covers ndiff and
  // poly where they overlap.
  CHECK(picked_layer(s, pick_at(f, v, 20, 30, 0)) == kMetal);
  CHECK(picked_layer(s, pick_at(f, v, 5, 5, 0)) == kNdiff);
  CHECK(picked_layer(s, pick_at(f, v, 70, 30, 0)) == kMetal);
  CHECK(pick_at(f, v, 35, 50, 0) == view3d::kNoPick);
}

TEST_CASE("3D renderer top view shows metal1 in front of poly where they overlap, magic-compat ON and OFF (R1)",
          "[cap:view-3d][req:Viewing transform and shading]") {
  // Regression (R1, Q-MISC-81, approved 2026-11-22, both modes): the depth
  // used to follow Magic's faces, which put the viewer on the physical
  // underside, so poly (h 0.3) covered metal1 (h 1.0) in the top view.
  Fixture f;
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << (magic_compat ? "ON" : "OFF"));
    const Scene s = basic_scene(magic_compat);
    const view3d::ViewState v = view_of(s, view3d::Preset::top);
    for (const int level : {0, 1}) {
      INFO("level " << level);
      const render::TargetReadback r = f.draw(s, v, f.params(s.stack, level));
      const auto [px, py] = project(v, 50, 30, 0);  // poly under metal1
      const auto ref = render::decode_pick(s.mesh, r.pick[pixel(r, px, py)]);
      REQUIRE(ref.has_value());
      CHECK(ref->kind == render::PickKind::rect);
      CHECK(layer_of(s.mesh, *ref) == kMetal);
      // The face shown is metal1's at h + t (1.5), the nearest.
      CHECK(layer_depth(r.depth[pixel(r, px, py)], depth_of(v, 50, 30, far_end_z(v, 1.0F, 0.5F)), kMetal));
      const auto [qx, qy] = project(v, 50, 50, 0);  // poly alone
      CHECK(picked_layer(s, r.pick[pixel(r, qx, qy)]) == kPoly);
    }
  }
}

TEST_CASE("3D renderer draws the face of each rectangle toward the viewer, from above and from below",
          "[cap:view-3d][req:Viewing transform and shading]") {
  // A rectangle is one 4-vertex strip: the shader emits its h + t face or
  // its h face, whichever faces the viewer (task 13.2), where the rasterizer
  // used to cull one of the two. Seen from below (view_x 180) the h faces
  // are shown and poly (h 0.3) is in front of metal1 (h 1.0); orthographic
  // and perspective, levels 0 and 1.
  Fixture f;
  const Scene s = basic_scene();
  for (const view3d::Projection kind : {view3d::Projection::orthographic, view3d::Projection::perspective}) {
    for (const float view_x : {0.0F, 180.0F}) {
      for (const int level : {0, 1}) {
        INFO("projection " << static_cast<int>(kind) << ", view_x " << view_x << ", level " << level);
        view3d::ViewState v = view_of(s, view3d::Preset::top);
        v.view_x = view_x;
        render::DrawParams p = f.params(s.stack, level);
        p.projection.kind = kind;
        const render::TargetReadback r = f.draw(s, v, p);
        const bool below = view_x > 90.0F;
        // Orthographic pixel positions; the probes sit well inside each
        // region, so the perspective frame (same framing of z = 0) hits them.
        const auto [px, py] = project(v, 50, 30, 0);  // poly under metal1
        CHECK(picked_layer(s, r.pick[pixel(r, px, py)]) == (below ? kPoly : kMetal));
        const auto [mx, my] = project(v, 70, 30, 0);  // metal1 alone
        const auto ref = render::decode_pick(s.mesh, r.pick[pixel(r, mx, my)]);
        REQUIRE(ref.has_value());
        CHECK(ref->kind == render::PickKind::rect);
        CHECK(layer_of(s.mesh, *ref) == kMetal);
        if (kind == view3d::Projection::orthographic) {
          const double z = below ? -1.0 * static_cast<double>(v.scale_z) : far_end_z(v, 1.0F, 0.5F);
          CHECK(layer_depth(r.depth[pixel(r, mx, my)], depth_of(v, 70, 30, z), kMetal));
        }
      }
    }
  }
}

TEST_CASE("3D renderer isometric view matches its reference image",
          "[cap:view-3d][req:Viewing transform and shading]") {
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::isometric);
  const render::TargetReadback r = f.draw(s, v, f.params(s.stack));
  check_reference("isometric", pick_map(s.mesh, r));
  check_colors(s, f.styles, r, v);
}

TEST_CASE("3D renderer draws split tiles as triangles with their own h and t",
          "[cap:view-3d][req:Rendered geometry]") {
  Fixture f;
  const Scene s = split_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::isometric);
  const render::TargetReadback r = f.draw(s, v, f.params(s.stack));
  check_reference("split", pick_map(s.mesh, r));

  // The poly triangle of the ndiff | poly tile sits at ndiff's height (h 0,
  // t 0.2), not poly's (0.3, 0.2): the face the top view shows lies at
  // z = -(0 + 0.2) * s_z.
  const view3d::ViewState top = view_of(s, view3d::Preset::top);
  const render::TargetReadback rt = f.draw(s, top, f.params(s.stack));
  const auto [px, py] = project(top, 85, 10, 0);  // inside the poly triangle (right side)
  const auto ref = render::decode_pick(s.mesh, rt.pick[pixel(rt, px, py)]);
  REQUIRE(ref.has_value());
  CHECK(ref->kind == render::PickKind::triangle);
  CHECK(layer_of(s.mesh, *ref) == kPoly);
  CHECK(layer_depth(rt.depth[pixel(rt, px, py)], depth_of(top, 85, 10, far_end_z(top, 0.0F, 0.2F)), kPoly));
}

TEST_CASE("3D renderer draws a split tile's triangle at its own type's height with magic-compat OFF (Q-MISC-79)",
          "[cap:view-3d][req:Layer height and thickness for the layout-layer view]") {
  Fixture f;
  const Scene s = split_scene(false);
  const view3d::ViewState iso = view_of(s, view3d::Preset::isometric);
  check_colors(s, f.styles, f.draw(s, iso, f.params(s.stack)), iso);
  const view3d::ViewState top = view_of(s, view3d::Preset::top);
  const render::TargetReadback rt = f.draw(s, top, f.params(s.stack));
  const auto [px, py] = project(top, 85, 10, 0);  // inside the poly triangle (right side)
  const auto ref = render::decode_pick(s.mesh, rt.pick[pixel(rt, px, py)]);
  REQUIRE(ref.has_value());
  CHECK(ref->kind == render::PickKind::triangle);
  CHECK(layer_of(s.mesh, *ref) == kPoly);
  // The face shown lies at poly's h + t (0.5), nearer than ndiff's h + t
  // (0.2) where magic-compat ON draws it.
  CHECK(layer_depth(rt.depth[pixel(rt, px, py)], depth_of(top, 85, 10, far_end_z(top, 0.3F, 0.2F)), kPoly));
  CHECK(rt.depth[pixel(rt, px, py)] + 1e-4F < depth_of(top, 85, 10, far_end_z(top, 0.0F, 0.2F)));
}

TEST_CASE("3D renderer closes the faces cut by the cut box", "[cap:view-3d][req:Rendered geometry]") {
  Fixture f;
  const Scene s = cutbox_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::isometric);
  const render::TargetReadback r = f.draw(s, v, f.params(s.stack));
  check_reference("cutbox", pick_map(s.mesh, r));
  check_colors(s, f.styles, r, v);
}

TEST_CASE("3D renderer: a type in two styles shows the last style's color on its top face (Q-MISC-77)",
          "[cap:view-3d][req:Viewing transform and shading]") {
  Fixture f;
  Scene s;
  // metal1 in the blue style, then in the (stippled) yellow style: two
  // coplanar prisms; LESS_OR_EQUAL lets the later one win.
  std::vector<view3d::StackLayer> layers{view3d::test::layer("metal1", s.tech.metal1, 1.0F, 0.5F, kBlue),
                                         view3d::test::layer("metal1", s.tech.metal1, 1.0F, 0.5F, kYellow)};
  s.stack = view3d::LayerStack{view3d::Mode::layout_layer, std::move(layers), false, 0.01};
  db::CellDef cell("two", s.tech.tech->plane_count());
  view3d::test::paint(cell, s.tech, Rect{0, 0, 40, 20}, s.tech.metal1);
  finish(s, cell, Rect{-1, -1, 41, 21}, false);
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  for (const int level : {0, 1}) {
    INFO("level " << level);
    const render::TargetReadback r = f.draw(s, v, f.params(s.stack, level));
    const auto [px, py] = project(v, 20, 10, 0);
    CHECK(picked_layer(s, r.pick[pixel(r, px, py)]) == view3d::LayerId{1});
    const auto yellow = render::lit_color(render::layer_paints(s.stack, &f.styles)[1].rgb, board(v, {0, 0, 1}));
    CHECK(near_rgb(rgb_of(r.color[pixel(r, px, py)]), yellow, 2));
  }
}

TEST_CASE("3D renderer draws the same board-shaded frame with magic-compat ON and OFF (Q-MISC-84)",
          "[cap:view-3d][req:Viewing transform and shading]") {
  // Q-MISC-84 (V1, approved 2026-11-24, both modes): Magic's GL-state
  // lighting (normal (0, 0, 1), positional light at (50, 50, 50), per
  // vertex) is no longer drawn; the metal1 face the top view shows is in
  // its style color (I = 1), flat, with magic-compat ON as with it OFF.
  Fixture f;
  const Scene on = basic_scene(true);
  const Scene off = basic_scene(false);
  for (const view3d::Preset preset : {view3d::Preset::top, view3d::Preset::isometric}) {
    for (const int level : {0, 1}) {
      INFO("preset " << static_cast<int>(preset) << ", level " << level);
      const view3d::ViewState v = view_of(on, preset);
      const render::TargetReadback a = f.draw(on, v, f.params(on.stack, level));
      const render::TargetReadback b = f.draw(off, v, f.params(off.stack, level));
      CHECK(a.color == b.color);
      CHECK(a.pick == b.pick);
    }
  }
  const view3d::ViewState v = view_of(on, view3d::Preset::top);
  const render::TargetReadback r = f.draw(on, v, f.params(on.stack));
  const auto metal = render::layer_paints(on.stack, &f.styles)[kMetal].rgb;
  for (const auto& [x, y] : {std::pair{12.0, 22.0}, std::pair{78.0, 38.0}, std::pair{70.0, 30.0}}) {
    const auto [px, py] = project(v, x, y, 0);
    INFO("pixel (" << px << ", " << py << ")");
    REQUIRE(picked_layer(on, r.pick[pixel(r, px, py)]) == kMetal);
    CHECK(near_rgb(rgb_of(r.color[pixel(r, px, py)]), metal, 1));  // Magic's light varied across the face
  }
}

TEST_CASE("3D renderer at level 1 resolves 4x MSAA and keeps the single-sample pick image",
          "[cap:view-3d][req:Viewing transform and shading]") {
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::isometric);
  const render::TargetReadback r0 = f.draw(s, v, f.params(s.stack, 0));
  const render::TargetReadback r1 = f.draw(s, v, f.params(s.stack, 1));
  CHECK(r0.pick == r1.pick);
  CHECK(r0.depth == r1.depth);
  int differing = 0;
  for (int y = 0; y < kHeight; ++y) {
    for (int x = 0; x < kWidth; ++x) {
      if (!interior(r0, x, y)) continue;
      const auto a = rgb_of(r0.color[pixel(r0, x, y)]);
      const auto b = rgb_of(r1.color[pixel(r1, x, y)]);
      CHECK(std::abs(a[0] - b[0]) <= 2);
      CHECK(std::abs(a[1] - b[1]) <= 2);
      CHECK(std::abs(a[2] - b[2]) <= 2);
    }
  }
  if (f.renderer.multisampling()) {
    // Antialiased edges: some edge pixels take a mix of the two sides.
    for (std::size_t i = 0; i < r0.color.size(); ++i) differing += r0.color[i] != r1.color[i] ? 1 : 0;
    CHECK(differing > 0);
  }
}

TEST_CASE("3D renderer uploads only chunks whose id or version changed",
          "[cap:view-3d][req:Rendered geometry]") {
  Fixture f;
  Scene s = basic_scene();
  f.renderer.upload(s.mesh);
  const std::uint64_t first = f.renderer.chunk_uploads();
  CHECK(first == s.mesh.chunks.size());
  f.renderer.upload(s.mesh);
  CHECK(f.renderer.chunk_uploads() == first);

  view3d::MeshModel changed = s.mesh;
  changed.chunks.front().rects.front().x1 -= 5.0F;
  changed.chunks.front().version = changed.chunks.front().version + 1000;
  f.renderer.upload(changed);
  CHECK(f.renderer.chunk_uploads() == first + 1);
  f.renderer.upload(s.mesh);
  CHECK(f.renderer.chunk_uploads() == first + 2);

  // A model made by hand (version 0) is never taken from the cache.
  view3d::MeshModel by_hand = s.mesh;
  for (view3d::Chunk& c : by_hand.chunks) c.version = 0;
  f.renderer.upload(by_hand);
  f.renderer.upload(by_hand);
  CHECK(f.renderer.chunk_uploads() == first + 2 + (2 * s.mesh.chunks.size()));

  f.renderer.upload(view3d::MeshModel{});
  f.renderer.draw(view_of(s, view3d::Preset::top), f.params(s.stack), f.target);
  CHECK(f.renderer.read_pick(kWidth / 2, kHeight / 2) == view3d::kNoPick);
}

TEST_CASE("3D renderer uploads again after a fresh build of another cell with the same chunk ids",
          "[cap:hefesto-3d-visualization][req:Mesh generation from layout]") {
  // MESH versions are process-wide, so a fresh build never reuses an
  // earlier build's (id, version): the renderer keys its cache on the pair
  // alone (no content fingerprint).
  Fixture f;
  const Scene a = basic_scene();
  Scene b;
  b.stack = stack_for(b.tech, false);
  db::CellDef cell("other", b.tech.tech->plane_count());
  view3d::test::paint(cell, b.tech, Rect{0, 0, 30, 30}, b.tech.metal1);
  finish(b, cell, Rect{-1, -1, 81, 61}, false);
  REQUIRE(a.mesh.chunks.size() == b.mesh.chunks.size());
  for (std::size_t i = 0; i < a.mesh.chunks.size(); ++i) {
    REQUIRE(a.mesh.chunks[i].id == b.mesh.chunks[i].id);
    CHECK(a.mesh.chunks[i].version != b.mesh.chunks[i].version);
  }
  const view3d::ViewState v = view_of(a, view3d::Preset::top);
  (void)f.draw(a, v, f.params(a.stack));
  const std::uint64_t first = f.renderer.chunk_uploads();
  CHECK(picked_layer(a, pick_at(f, v, 50, 50, 0)) == kPoly);
  (void)f.draw(b, v, f.params(b.stack));
  CHECK(f.renderer.chunk_uploads() == first + b.mesh.chunks.size());
  CHECK(pick_at(f, v, 50, 50, 0) == view3d::kNoPick);  // a's poly is gone
  CHECK(picked_layer(b, pick_at(f, v, 15, 15, 0)) == kMetal);
}

namespace {

/// basic_scene's layout with every coordinate multiplied by `k`.
Scene scaled_basic_scene(db::Coord k) {
  Scene s;
  s.stack = stack_for(s.tech, false);
  db::CellDef cell("basic", s.tech.tech->plane_count());
  view3d::test::paint(cell, s.tech, Rect{0, 0, 30 * k, 60 * k}, s.tech.ndiff);
  view3d::test::paint(cell, s.tech, Rect{40 * k, 0, 60 * k, 60 * k}, s.tech.poly);
  view3d::test::paint(cell, s.tech, Rect{10 * k, 20 * k, 80 * k, 40 * k}, s.tech.metal1);
  finish(s, cell, Rect{-k, -k, 81 * k, 61 * k}, false);
  return s;
}

/// Pixels where two pick maps differ; each must sit on an edge of `expected`.
int edge_differences(const std::vector<std::string>& expected, const std::vector<std::string>& actual) {
  int differing = 0;
  for (std::size_t y = 0; y < expected.size(); ++y) {
    for (std::size_t x = 0; x < expected[y].size(); ++x) {
      if (expected[y][x] == actual[y][x]) continue;
      ++differing;
      INFO("pixel (" << x << ", " << y << ")");
      CHECK(has_neighbour(expected, static_cast<int>(x), static_cast<int>(y), actual[y][x]));
    }
  }
  return differing;
}

}  // namespace

TEST_CASE("3D renderer scales x and y by DrawParams::xy_scale",
          "[cap:view-3d][req:Viewing transform and shading]") {
  // Mask-layer mode in P1 draws the layout mesh scaled by Scene::xy_factor:
  // the mesh drawn at xy_scale 10 covers the pixels of the same layout built
  // at ten times the coordinates.
  Fixture f;
  const Scene unit = scaled_basic_scene(1);
  const Scene tenfold = scaled_basic_scene(10);
  for (const view3d::Preset preset : {view3d::Preset::top, view3d::Preset::isometric}) {
    INFO("preset " << static_cast<int>(preset));
    const view3d::ViewState v = view_of(tenfold, preset);
    const auto expected = pick_map(tenfold.mesh, f.draw(tenfold, v, f.params(tenfold.stack)));
    render::DrawParams p = f.params(unit.stack);
    p.xy_scale = 10.0F;
    const auto scaled = pick_map(unit.mesh, f.draw(unit, v, p));
    REQUIRE(scaled.size() == expected.size());
    CHECK(edge_differences(expected, scaled) * 100 <= kWidth * kHeight);
    // Unscaled, the unit mesh covers about a hundredth of that area.
    const auto plain = pick_map(unit.mesh, f.draw(unit, v, f.params(unit.stack)));
    CHECK(plain != scaled);
  }
}

TEST_CASE("3D renderer draws a translucent style opaque in its plain colour, magic-compat ON and OFF (R3)",
          "[cap:view-3d][req:Viewing transform and shading]") {
  // R3 (approved 2026-11-22, both modes): Magic's OpenGL driver sends a
  // translucent style (mask < 127) as 2c - 0.8 blended with alpha
  // mask / 127; the 3D view draws it opaque in c, as the same colour with
  // mask 127.
  Fixture f;
  display::StyleSet translucent = f.styles;
  translucent.table.styles[kBlue].mask = 40;
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << (magic_compat ? "ON" : "OFF"));
    const Scene s = basic_scene(magic_compat);
    const auto opaque_paints = render::layer_paints(s.stack, &f.styles);
    const auto paints = render::layer_paints(s.stack, &translucent);
    CHECK(paints[kMetal] == opaque_paints[kMetal]);
    CHECK(paints[kMetal] == render::LayerPaint{{70.0F / 255.0F, 90.0F / 255.0F, 230.0F / 255.0F}, true});
    const view3d::ViewState v = view_of(s, view3d::Preset::top);
    const render::TargetReadback plain = f.draw(s, v, f.params(s.stack));
    render::DrawParams p = f.params(s.stack);
    p.styles = &translucent;
    const render::TargetReadback r = f.draw(s, v, p);
    CHECK(r.pick == plain.pick);
    const auto [mx, my] = project(v, 75, 30, 0);  // metal1 over the background
    const auto [ox, oy] = project(v, 50, 30, 0);  // metal1 over poly
    for (const auto& [x, y] : {std::pair{mx, my}, std::pair{ox, oy}}) {
      INFO("pixel (" << x << ", " << y << ")");
      CHECK(picked_layer(s, r.pick[pixel(r, x, y)]) == kMetal);
      CHECK(r.color[pixel(r, x, y)] == plain.color[pixel(plain, x, y)]);
      CHECK((r.color[pixel(r, x, y)] >> 24U) == 0xFFU);  // opaque
    }
    const auto lit = render::lit_color(paints[kMetal].rgb, board(v, {0, 0, 1}));
    CHECK(near_rgb(rgb_of(r.color[pixel(r, mx, my)]), lit, 2));
  }
}

// --- picking and transparency (task 5.4) -----------------------------------------

TEST_CASE("3D pick reads the id of the instance at a pixel",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  Fixture f;
  const Scene s = basic_scene();
  CHECK(f.renderer.read_pick(10, 10) == view3d::kNoPick);  // before the first frame
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  (void)f.draw(s, v, f.params(s.stack));
  const view3d::PickId ndiff = pick_at(f, v, 5, 5, 0);
  const auto ref = render::decode_pick(s.mesh, ndiff);
  REQUIRE(ref.has_value());
  CHECK(ref->kind == render::PickKind::rect);
  const view3d::RectInstance& rect = s.mesh.chunks[ref->chunk].rects[ref->index];
  CHECK(rect.layer == kNdiff);
  CHECK(picked_layer(s, pick_at(f, v, 50, 50, 0)) == kPoly);
  CHECK(picked_layer(s, pick_at(f, v, 75, 30, 0)) == kMetal);
  CHECK(f.renderer.read_pick(-1, 0) == view3d::kNoPick);
  CHECK(f.renderer.read_pick(kWidth, 0) == view3d::kNoPick);
}

TEST_CASE("3D pick sees through a transparent layer and skips hidden ones",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  const auto [px, py] = project(v, 50, 30, 0);  // metal1 over poly (R1)

  render::TargetReadback r = f.draw(s, v, f.params(s.stack));
  CHECK(picked_layer(s, r.pick[pixel(r, px, py)]) == kMetal);
  const auto opaque = rgb_of(r.color[pixel(r, px, py)]);

  for (const int level : {0, 1}) {
    INFO("level " << level);
    render::DrawParams p = f.params(s.stack, level);
    p.alpha = {1.0F, 1.0F, 0.5F};  // metal1 half transparent
    r = f.draw(s, v, p);
    CHECK(picked_layer(s, r.pick[pixel(r, px, py)]) == kPoly);
    const auto paints = render::layer_paints(s.stack, &f.styles);
    const float top = board(v, {0, 0, 1});
    const auto poly = render::lit_color(paints[kPoly].rgb, top);
    const auto metal = render::lit_color(paints[kMetal].rgb, top);
    const auto blended = rgb_of(r.color[pixel(r, px, py)]);
    for (std::size_t i = 0; i < 3; ++i) {
      // Blended in linear light (the sRGB view), half and half.
      const float lin = (0.5F * render::srgb_to_linear(poly[i])) + (0.5F * render::srgb_to_linear(metal[i]));
      CHECK(std::abs(blended[i] - static_cast<int>(std::lround(render::linear_to_srgb(lin) * 255.0F))) <= 2);
    }
    CHECK(blended != opaque);
  }

  render::DrawParams hidden = f.params(s.stack);
  hidden.hidden = {false, false, true};
  r = f.draw(s, v, hidden);
  CHECK(picked_layer(s, r.pick[pixel(r, px, py)]) == kPoly);
  const auto [qx, qy] = project(v, 75, 30, 0);  // metal1 alone
  CHECK(r.pick[pixel(r, qx, qy)] == view3d::kNoPick);
}

TEST_CASE("3D renderer places rectangles from the model's layer heights (J1 span), not the stack's",
          "[cap:view-3d][req:Layer height and thickness for the layout-layer view]") {
  Fixture f;
  Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  REQUIRE(s.mesh.layer_heights.size() > kPoly);
  (void)f.draw(s, v, f.params(s.stack));
  CHECK(picked_layer(s, pick_at(f, v, 50, 30, 0)) == kMetal);  // metal1 (h 1.0) in front of poly (h 0.3)

  // The model's heights win over the stack's: poly lifted above metal1 now
  // lies in front of it, as a contact spanned by the J1 option would.
  s.mesh.layer_heights[kPoly] = view3d::DrawHeight{2.0F, 0.2F};
  (void)f.draw(s, v, f.params(s.stack));
  CHECK(picked_layer(s, pick_at(f, v, 50, 30, 0)) == kPoly);
}

TEST_CASE("3D renderer dims what is not in the highlight set",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  render::TargetReadback r = f.draw(s, v, f.params(s.stack));
  const auto [mx, my] = project(v, 75, 30, 0);
  const auto [nx, ny] = project(v, 5, 5, 0);
  const view3d::PickId metal = r.pick[pixel(r, mx, my)];
  const auto metal_full = rgb_of(r.color[pixel(r, mx, my)]);
  const auto ndiff_full = rgb_of(r.color[pixel(r, nx, ny)]);

  view3d::HighlightSet set{{metal}};
  render::DrawParams p = f.params(s.stack);
  p.highlight = &set;
  r = f.draw(s, v, p);
  CHECK(rgb_of(r.color[pixel(r, mx, my)]) == metal_full);
  const auto dimmed = rgb_of(r.color[pixel(r, nx, ny)]);
  for (std::size_t i = 0; i < 3; ++i) {
    const float c = (static_cast<float>(ndiff_full[i]) / 255.0F) * 0.35F;  // dimmed in display values
    CHECK(std::abs(dimmed[i] - static_cast<int>(std::lround(c * 255.0F))) <= 2);
  }
}

TEST_CASE("3D renderer rejects another target", "[cap:view-3d][req:Platform mechanism of the 3D view]") {
  Fixture f;
  render::VulkanOffscreenTarget other(f.canvas->vulkan_device(), 8, 8);
  const view3d::LayerStack stack;
  CHECK_THROWS_AS(f.renderer.draw(view3d::ViewState{}, f.params(stack), other), std::invalid_argument);
}

// --- round 4: the board look (Q-MISC-84, Q-MISC-85; tasks 16.2-16.4) ---------

TEST_CASE("board lighting: top faces in the style color, the two visible sides darker and distinct",
          "[cap:view-3d][req:Viewing transform and shading]") {
  // Q-MISC-84 (V1, both modes): flat per-face directional shading on the
  // face's own normal in the displayed scene; never lighter than the style.
  const auto iso = render::board_light(45.0F);
  const auto at = [&](std::array<float, 3> n) { return render::light_intensity(render::Lighting::board, iso, n); };
  CHECK(at({0, 0, 1}) == 1.0F);
  const float left = at({-1, 0, 0});  // the -x faces, screen left in the isometric preset
  const float right = at({0, -1, 0});  // the -y faces, screen right
  CHECK(std::abs(left - 0.73F) < 1e-4F);
  CHECK(std::abs(right - 0.64F) < 1e-4F);
  CHECK(left - right > 0.05F);
  CHECK(at({1, 0, 0}) == render::kBoardAmbient);
  CHECK(at({0, 1, 0}) == render::kBoardAmbient);
  CHECK(at({0, 0, -1}) == render::kBoardAmbient);
  CHECK(at({0, 0, 0}) == render::kBoardAmbient);
  // The light turns with the camera's azimuth: tops stay at 1 and the faces
  // toward the screen's left stay the lighter side.
  for (float view_z = 0.0F; view_z < 360.0F; view_z += 30.0F) {
    INFO("view_z " << view_z);
    const auto l = render::board_light(view_z);
    CHECK(std::abs(render::light_intensity(render::Lighting::board, l, {0, 0, 1}) - 1.0F) < 1e-6F);
    CHECK(std::abs((l[0] * l[0]) + (l[1] * l[1]) + (l[2] * l[2]) - 1.0F) < 1e-5F);
  }
  // Orbited 90 degrees (view_z 135), the viewer is toward (-1, 1, 1): the +y
  // faces are on the screen left, the -x faces on the right.
  const auto turned = render::board_light(135.0F);
  CHECK(std::abs(render::light_intensity(render::Lighting::board, turned, {0, 1, 0}) - left) < 1e-5F);
  CHECK(std::abs(render::light_intensity(render::Lighting::board, turned, {-1, 0, 0}) - right) < 1e-5F);
}

namespace {

/// The interior pixels of `r` whose pick decodes to a face of `layer` with
/// outward normal `normal` (a rect or triangle top: (0, 0, 1)).
std::vector<std::uint32_t> face_pixels(const Scene& s, const render::TargetReadback& r, view3d::LayerId layer,
                                       const std::array<float, 3>& normal) {
  std::vector<std::uint32_t> out;
  for (int y = 0; y < r.height; ++y) {
    for (int x = 0; x < r.width; ++x) {
      if (!interior(r, x, y)) continue;
      const auto ref = render::decode_pick(s.mesh, r.pick[pixel(r, x, y)]);
      if (!ref.has_value() || layer_of(s.mesh, *ref) != layer) continue;
      const auto n = face_normal(s.mesh, *ref);
      if (std::abs(n[0] - normal[0]) + std::abs(n[1] - normal[1]) + std::abs(n[2] - normal[2]) < 1e-3F) {
        out.push_back(r.color[pixel(r, x, y)]);
      }
    }
  }
  return out;
}

/// The mean pixel row of the faces of `layer` of kind `kind`.
double mean_row(const Scene& s, const render::TargetReadback& r, view3d::LayerId layer, render::PickKind kind) {
  double sum = 0.0;
  int n = 0;
  for (int y = 0; y < r.height; ++y) {
    for (int x = 0; x < r.width; ++x) {
      const auto ref = render::decode_pick(s.mesh, r.pick[pixel(r, x, y)]);
      if (ref.has_value() && ref->kind == kind && layer_of(s.mesh, *ref) == layer) {
        sum += y;
        ++n;
      }
    }
  }
  REQUIRE(n > 0);
  return sum / n;
}

}  // namespace

TEST_CASE("3D renderer shades a prism flat per face in the isometric preset, top lighter than its sides",
          "[cap:view-3d][req:Viewing transform and shading]") {
  Fixture f;
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << (magic_compat ? "ON" : "OFF"));
    const Scene s = basic_scene(magic_compat);
    const view3d::ViewState v = view_of(s, view3d::Preset::isometric);
    const render::TargetReadback r = f.draw(s, v, f.params(s.stack));
    const auto top = face_pixels(s, r, kMetal, {0, 0, 1});
    const auto left = face_pixels(s, r, kMetal, {-1, 0, 0});
    const auto right = face_pixels(s, r, kMetal, {0, -1, 0});
    REQUIRE(top.size() > 10);
    REQUIRE(!left.empty());
    REQUIRE(right.size() > 10);
    // Flat: every pixel of a face has one color.
    for (const auto* face : {&top, &left, &right}) {
      CHECK(std::all_of(face->begin(), face->end(), [&](std::uint32_t c) { return c == face->front(); }));
    }
    const auto t = rgb_of(top.front());
    const auto metal = render::layer_paints(s.stack, &f.styles)[kMetal].rgb;
    CHECK(near_rgb(t, metal, 1));  // the style color: nothing washed to white
    for (const auto* face : {&left, &right}) {
      const auto c = rgb_of(face->front());
      // Darker in every channel, by one factor (the same hue).
      std::array<double, 3> ratio{};
      for (std::size_t i = 0; i < 3; ++i) {
        CHECK(c[i] < t[i]);
        ratio[i] = static_cast<double>(c[i]) / static_cast<double>(t[i]);
      }
      CHECK(std::abs(ratio[0] - ratio[2]) < 0.04);
      CHECK(std::abs(ratio[1] - ratio[2]) < 0.04);
    }
    CHECK(rgb_of(left.front())[2] - rgb_of(right.front())[2] > 10);  // two distinct side shades
    for (const int c : t) CHECK(c < 255);
  }
}

TEST_CASE("3D renderer isometric preset looks from above, metal1 above poly, magic-compat ON and OFF",
          "[cap:view-3d][req:Viewing transform and shading]") {
  // Regression (Q-MISC-84): round 3 mirrored only the depth, so depth put
  // the viewer above while the projection still looked from Magic's
  // underside: tilted views were drawn upside down, the lowest layers at
  // the top of the screen. The model is now drawn mirrored in z.
  Fixture f;
  for (const bool magic_compat : {true, false}) {
    const Scene s = basic_scene(magic_compat);
    const view3d::ViewState v = view_of(s, view3d::Preset::isometric);
    for (const int level : {0, 1}) {
      INFO("magic-compat " << (magic_compat ? "ON" : "OFF") << ", level " << level);
      const render::TargetReadback r = f.draw(s, v, f.params(s.stack, level));
      // metal1's top face (h + t 1.5) lies higher on the screen than poly's
      // (0.5), though its footprint's x + y is about the same.
      CHECK(mean_row(s, r, kMetal, render::PickKind::rect) + 3.0 <
            mean_row(s, r, kPoly, render::PickKind::rect));
      // The faces shown are the h + t ones, where the projection puts them.
      const double metal_top = far_end_z(v, 1.0F, 0.5F);
      const auto [mx, my] = project(v, 70, 30, metal_top);
      const auto ref = render::decode_pick(s.mesh, r.pick[pixel(r, mx, my)]);
      REQUIRE(ref.has_value());
      CHECK(ref->kind == render::PickKind::rect);
      CHECK(layer_of(s.mesh, *ref) == kMetal);
      CHECK(std::abs(r.depth[pixel(r, mx, my)] - depth_of(v, 70, 30, metal_top)) < 1e-4F);
      const double poly_top = far_end_z(v, 0.3F, 0.2F);
      const auto [px, py] = project(v, 55, 5, poly_top);  // poly alone, in front of metal1
      CHECK(picked_layer(s, r.pick[pixel(r, px, py)]) == kPoly);
      CHECK(std::abs(r.depth[pixel(r, px, py)] - depth_of(v, 55, 5, poly_top)) < 1e-4F);
    }
  }
}

TEST_CASE("3D renderer front and side presets show the higher layers up",
          "[cap:view-3d][req:Viewing transform and shading]") {
  Fixture f;
  const Scene s = basic_scene();
  for (const view3d::Preset preset : {view3d::Preset::front, view3d::Preset::side}) {
    INFO("preset " << static_cast<int>(preset));
    const render::TargetReadback r = f.draw(s, view_of(s, preset), f.params(s.stack));
    CHECK(mean_row(s, r, kMetal, render::PickKind::side) < mean_row(s, r, kNdiff, render::PickKind::side));
  }
}

TEST_CASE("3D renderer clears to DrawParams::background", "[cap:view-3d][req:Viewing transform and shading]") {
  // Q-MISC-84: the desktop tab passes its theme token; unset, the
  // transparent style's color (Magic's w3dClear).
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::isometric);
  for (const int level : {0, 1}) {
    INFO("level " << level);
    render::DrawParams p = f.params(s.stack, level);
    const render::TargetReadback plain = f.draw(s, v, p);
    REQUIRE(plain.pick[pixel(plain, 0, 0)] == view3d::kNoPick);
    CHECK(rgb_of(plain.color[pixel(plain, 0, 0)]) == std::array<int, 3>{40, 40, 40});
    p.background = std::array<float, 3>{0.1F, 0.4F, 0.7F};  // display (sRGB) values
    const render::TargetReadback r = f.draw(s, v, p);
    CHECK(near_rgb(rgb_of(r.color[pixel(r, 0, 0)]), *p.background, 1));
    CHECK(near_rgb(rgb_of(r.color[pixel(r, kWidth - 1, kHeight - 1)]), *p.background, 1));
    CHECK(r.pick == plain.pick);
  }
}

namespace {

constexpr view3d::LayerId kDiff = 0;  // green, h 0, t 0.2
constexpr view3d::LayerId kWell = 1;  // blue, h -0.2, t 0.6: encloses the diff

/// A diff inside a well that covers the whole cell (Q-MISC-85).
Scene well_scene(bool magic_compat) {
  Scene s;
  std::vector<view3d::StackLayer> layers{view3d::test::layer("pdiff", s.tech.ndiff, 0.0F, 0.2F, kGreen),
                                         view3d::test::layer("nwell", s.tech.metal1, -0.2F, 0.6F, kBlue)};
  s.stack = view3d::LayerStack{view3d::Mode::layout_layer, std::move(layers), magic_compat, 0.01};
  db::CellDef cell("well", s.tech.tech->plane_count());
  view3d::test::paint(cell, s.tech, Rect{20, 20, 40, 40}, s.tech.ndiff);
  view3d::test::paint(cell, s.tech, Rect{0, 0, 60, 60}, s.tech.metal1);
  finish(s, cell, Rect{-1, -1, 61, 61}, false);
  return s;
}

}  // namespace

TEST_CASE("a ghosted well shows the diff inside it, blended, and passes its pick through",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  // Q-MISC-85 (V2): wells and other non-conducting area layers are ghosted
  // (alpha < 1): drawn after the opaque layers without depth writes or
  // pick ids, from every side.
  Fixture f;
  for (const bool magic_compat : {true, false}) {
    const Scene s = well_scene(magic_compat);
    const auto paints = render::layer_paints(s.stack, &f.styles);
    for (const view3d::Preset preset : {view3d::Preset::top, view3d::Preset::isometric}) {
      const view3d::ViewState v = view_of(s, preset);
      for (const int level : {0, 1}) {
        INFO("magic-compat " << (magic_compat ? "ON" : "OFF") << ", preset " << static_cast<int>(preset)
                             << ", level " << level);
        render::DrawParams p = f.params(s.stack, level);
        p.alpha = {1.0F, 0.2F};
        const render::TargetReadback r = f.draw(s, v, p);
        const double diff_top = far_end_z(v, 0.0F, 0.2F);
        const auto [px, py] = project(v, 30, 30, diff_top);
        CHECK(picked_layer(s, r.pick[pixel(r, px, py)]) == kDiff);
        CHECK(std::abs(r.depth[pixel(r, px, py)] - depth_of(v, 30, 30, diff_top)) < 1e-4F);
        // The well's top face over the diff's: 0.2 of the well, in linear light.
        const auto c = rgb_of(r.color[pixel(r, px, py)]);
        for (std::size_t i = 0; i < 3; ++i) {
          const float lin = (0.2F * render::srgb_to_linear(paints[kWell].rgb[i])) +
                            (0.8F * render::srgb_to_linear(paints[kDiff].rgb[i]));
          CHECK(std::abs(c[i] - static_cast<int>(std::lround(render::linear_to_srgb(lin) * 255.0F))) <= 2);
        }
      }
    }
  }
}

TEST_CASE("a ghosted well's side faces write no depth and no pick id",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  Fixture f;
  const Scene s = well_scene(false);
  const view3d::ViewState v = view_of(s, view3d::Preset::isometric);
  // A point on the well's -y side face with nothing opaque behind it.
  const auto [px, py] = project(v, 30, 0, -0.1 * static_cast<double>(v.scale_z));
  render::DrawParams p = f.params(s.stack);
  const render::TargetReadback opaque = f.draw(s, v, p);
  const auto ref = render::decode_pick(s.mesh, opaque.pick[pixel(opaque, px, py)]);
  REQUIRE(ref.has_value());
  REQUIRE(ref->kind == render::PickKind::side);
  REQUIRE(layer_of(s.mesh, *ref) == kWell);
  p.alpha = {1.0F, 0.2F};
  const render::TargetReadback ghost = f.draw(s, v, p);
  CHECK(ghost.pick[pixel(ghost, px, py)] == view3d::kNoPick);
  CHECK(ghost.depth[pixel(ghost, px, py)] == 1.0F);
  CHECK(ghost.color[pixel(ghost, px, py)] != opaque.color[pixel(opaque, px, py)]);
}

TEST_CASE("a ghosted layer never hides an opaque one, in every preset",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  // The pick image and the depth are those of the scene without the ghost.
  Fixture f;
  const Scene s = well_scene(true);
  for (const view3d::Preset preset :
       {view3d::Preset::top, view3d::Preset::isometric, view3d::Preset::front, view3d::Preset::side}) {
    INFO("preset " << static_cast<int>(preset));
    const view3d::ViewState v = view_of(s, preset);
    render::DrawParams p = f.params(s.stack);
    p.hidden = {false, true};
    const render::TargetReadback without = f.draw(s, v, p);
    p.hidden = {};
    p.alpha = {1.0F, 0.2F};
    const render::TargetReadback ghost = f.draw(s, v, p);
    CHECK(ghost.pick == without.pick);
    CHECK(ghost.depth == without.depth);
  }
}

// --- round 5: the section plane and the substrate slab (SECTION) ------------

namespace {

/// The image column where model x lands in the top view (independent of y and z).
int column_of(const view3d::ViewState& v, double x) {
  return project(v, x, 0.0, 0.0).first;
}

render::SectionPlane plane_x(double position, bool keep_greater) {
  return render::SectionPlane{render::SectionPlane::Axis::x, position, keep_greater};
}

/// The largest x (root coordinates) of the instance a pick id names.
double instance_x1(const view3d::MeshModel& mesh, const render::PickRef& ref) {
  const view3d::Chunk& c = mesh.chunks[ref.chunk];
  switch (ref.kind) {
    case render::PickKind::rect:
      return c.origin_x + static_cast<double>(std::max(c.rects[ref.index].x0, c.rects[ref.index].x1));
    case render::PickKind::side:
      return c.origin_x + static_cast<double>(std::max(c.sides[ref.index].x0, c.sides[ref.index].x1));
    case render::PickKind::triangle: {
      const auto& t = c.triangles[ref.index];
      return c.origin_x + static_cast<double>(std::max({t.x[0], t.x[1], t.x[2]}));
    }
  }
  return 0.0;
}

}  // namespace

TEST_CASE("clipping plane hides one side in the color, pick and depth images, magic-compat ON and OFF",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  Fixture f;
  for (const bool magic_compat : {true, false}) {
    const Scene s = basic_scene(magic_compat);
    const view3d::ViewState v = view_of(s, view3d::Preset::top);
    const int cut = column_of(v, 35.0);
    for (const int level : {0, 1}) {
      INFO("magic-compat " << (magic_compat ? "ON" : "OFF") << ", level " << level);
      render::DrawParams p = f.params(s.stack, level);
      const render::TargetReadback whole = f.draw(s, v, p);
      p.section_plane = plane_x(35.0, true);
      const render::TargetReadback clipped = f.draw(s, v, p);
      const auto bg = rgb_of(clipped.color[pixel(clipped, 0, 0)]);
      int removed = 0;
      int mismatched = 0;
      for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
          const std::size_t i = pixel(clipped, x, y);
          if (x < cut - 1) {
            mismatched += clipped.pick[i] != view3d::kNoPick || clipped.depth[i] != 1.0F ||
                                  rgb_of(clipped.color[i]) != bg
                              ? 1
                              : 0;
            removed += whole.pick[i] != view3d::kNoPick ? 1 : 0;
          } else if (x > cut + 1) {
            mismatched += clipped.pick[i] != whole.pick[i] || clipped.depth[i] != whole.depth[i] ||
                                  clipped.color[i] != whole.color[i]
                              ? 1
                              : 0;
          }
        }
      }
      CHECK(mismatched == 0);
      CHECK(removed > 100);  // ndiff and the left of metal1 were there
      // read_pick agrees: the left part of metal1 picks nothing, its right part metal1.
      CHECK(pick_at(f, v, 20, 30, far_end_z(v, 1.0F, 0.5F)) == view3d::kNoPick);
      CHECK(picked_layer(s, pick_at(f, v, 70, 30, far_end_z(v, 1.0F, 0.5F))) == kMetal);
    }
  }
}

TEST_CASE("clipping plane keeps the lesser side and works along y",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  render::DrawParams p = f.params(s.stack);
  p.section_plane = plane_x(35.0, false);
  f.draw(s, v, p);
  CHECK(picked_layer(s, pick_at(f, v, 5, 5, far_end_z(v, 0.0F, 0.2F))) == kNdiff);
  CHECK(pick_at(f, v, 50, 5, far_end_z(v, 0.3F, 0.2F)) == view3d::kNoPick);
  p.section_plane = render::SectionPlane{render::SectionPlane::Axis::y, 30.0, true};
  f.draw(s, v, p);
  CHECK(pick_at(f, v, 50, 5, far_end_z(v, 0.3F, 0.2F)) == view3d::kNoPick);
  CHECK(picked_layer(s, pick_at(f, v, 50, 50, far_end_z(v, 0.3F, 0.2F))) == kPoly);
  CHECK(picked_layer(s, pick_at(f, v, 50, 35, far_end_z(v, 1.0F, 0.5F))) == kMetal);
}

TEST_CASE("clipping plane in the isometric view: nothing drawn lies wholly on the removed side, cut faces open",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  Fixture f;
  for (const bool magic_compat : {true, false}) {
    const Scene s = basic_scene(magic_compat);
    const view3d::ViewState v = view_of(s, view3d::Preset::isometric);
    for (const int level : {0, 1}) {
      INFO("magic-compat " << (magic_compat ? "ON" : "OFF") << ", level " << level);
      render::DrawParams p = f.params(s.stack, level);
      const render::TargetReadback whole = f.draw(s, v, p);
      p.section_plane = plane_x(45.0, true);
      const render::TargetReadback r = f.draw(s, v, p);
      int before = 0;
      int after = 0;
      int wholly_removed = 0;
      bool poly_through_metal = false;
      for (std::size_t i = 0; i < r.pick.size(); ++i) {
        before += whole.pick[i] != view3d::kNoPick ? 1 : 0;
        if (r.pick[i] == view3d::kNoPick) continue;
        ++after;
        const auto ref = render::decode_pick(s.mesh, r.pick[i]);
        REQUIRE(ref.has_value());
        wholly_removed += instance_x1(s.mesh, *ref) < 45.0 ? 1 : 0;
        // Not capped: where metal1 was cut away, the poly under it shows.
        poly_through_metal = poly_through_metal ||
                             (layer_of(s.mesh, *ref) == kPoly && picked_layer(s, whole.pick[i]) == kMetal);
      }
      CHECK(wholly_removed == 0);
      CHECK(after < before);
      CHECK(poly_through_metal);
    }
  }
}

TEST_CASE("clipping plane also clips the ghosted layers of the transparency pass",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  Fixture f;
  for (const bool magic_compat : {true, false}) {
    const Scene s = well_scene(magic_compat);
    const view3d::ViewState v = view_of(s, view3d::Preset::top);
    for (const int level : {0, 1}) {
      INFO("magic-compat " << (magic_compat ? "ON" : "OFF") << ", level " << level);
      render::DrawParams p = f.params(s.stack, level);
      p.alpha = {1.0F, 0.2F};
      p.section_plane = plane_x(10.0, true);
      const render::TargetReadback r = f.draw(s, v, p);
      const auto bg = rgb_of(r.color[pixel(r, 0, 0)]);
      const auto [lx, ly] = project(v, 5, 30, 0);
      const auto [rx, ry] = project(v, 15, 30, 0);
      CHECK(rgb_of(r.color[pixel(r, lx, ly)]) == bg);  // the well's removed side: nothing drawn
      CHECK(rgb_of(r.color[pixel(r, rx, ry)]) != bg);  // its kept side: the ghost over the background
    }
  }
}

TEST_CASE("substrate slab under the stack in the isometric preset: no pick id, the same in both modes",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  Fixture f;
  for (const int level : {0, 1}) {
    std::vector<std::vector<std::uint32_t>> images;
    for (const bool magic_compat : {true, false}) {
      INFO("magic-compat " << (magic_compat ? "ON" : "OFF") << ", level " << level);
      const Scene s = basic_scene(magic_compat);
      const view3d::ViewState v = view_of(s, view3d::Preset::isometric);
      render::DrawParams p = f.params(s.stack, level);
      const render::TargetReadback without = f.draw(s, v, p);
      p.substrate = view3d::substrate_slab(s.mesh, s.stack);
      REQUIRE(p.substrate.has_value());
      const render::TargetReadback with = f.draw(s, v, p);
      // Nothing picks the slab, and from above it hides nothing.
      CHECK(with.pick == without.pick);
      double slab_rows = 0.0;
      int slab_pixels = 0;
      for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
          const std::size_t i = pixel(with, x, y);
          if (with.pick[i] == view3d::kNoPick && with.depth[i] < 1.0F) {
            slab_rows += y;
            ++slab_pixels;
          }
        }
      }
      REQUIRE(slab_pixels > 50);
      // Under the stack: lower on the screen than metal1's top faces.
      CHECK(slab_rows / slab_pixels > mean_row(s, with, kMetal, render::PickKind::rect));
      // Its top face in its own colour (board top factor 1), where the slab
      // shows beside the layers (model (75, 5): no layer there).
      const double top = far_end_z(v, p.substrate->height, p.substrate->thickness);
      const auto [sx, sy] = project(v, 75, 5, top);
      CHECK(with.pick[pixel(with, sx, sy)] == view3d::kNoPick);
      CHECK(near_rgb(rgb_of(with.color[pixel(with, sx, sy)]), view3d::kSubstrateColor, 2));
      CHECK(std::abs(with.depth[pixel(with, sx, sy)] - depth_of(v, 75, 5, top)) < 1e-4F);
      images.push_back(with.color);
    }
    CHECK(images[0] == images[1]);
  }
}

TEST_CASE("substrate slab is shaded per face, not dimmed by a highlight, and clipped by the section plane",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::isometric);
  render::DrawParams p = f.params(s.stack);
  p.substrate = view3d::substrate_slab(s.mesh, s.stack);
  REQUIRE(p.substrate.has_value());
  const render::TargetReadback plain = f.draw(s, v, p);
  const double mid = static_cast<double>(p.substrate->height) + (0.5 * static_cast<double>(p.substrate->thickness));
  // A point on the slab's -y side face (screen right in the isometric preset).
  const auto [sx, sy] = project(v, 40, s.mesh.region.y0, -mid * static_cast<double>(v.scale_z));
  CHECK(plain.pick[pixel(plain, sx, sy)] == view3d::kNoPick);
  CHECK(plain.depth[pixel(plain, sx, sy)] < 1.0F);
  const std::array<float, 3> expected = render::lit_color(view3d::kSubstrateColor, board(v, {0, -1, 0}));
  CHECK(near_rgb(rgb_of(plain.color[pixel(plain, sx, sy)]), expected, 2));

  view3d::HighlightSet set{{1}};
  p.highlight = &set;
  const render::TargetReadback lit = f.draw(s, v, p);
  CHECK(lit.color[pixel(lit, sx, sy)] == plain.color[pixel(plain, sx, sy)]);

  p.highlight = nullptr;
  p.section_plane = plane_x(60.0, true);
  const render::TargetReadback cut = f.draw(s, v, p);
  CHECK(cut.depth[pixel(cut, sx, sy)] == 1.0F);  // x 40 is on the removed side
}

TEST_CASE("no substrate slab unless DrawParams::substrate is set",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::isometric);
  const render::TargetReadback r = f.draw(s, v, f.params(s.stack));
  int stray = 0;
  for (std::size_t i = 0; i < r.pick.size(); ++i) {
    stray += r.pick[i] == view3d::kNoPick && r.depth[i] != 1.0F ? 1 : 0;
  }
  CHECK(stray == 0);
}

// --- coplanar layers (task 17.5) ---------------------------------------------------

namespace {

/// Mask-layer mode at mask-unit scale: the output style's scale factor
/// (mask units per internal unit); the desktop tab frames that mode at
/// s_z = kBoardScaleZ (1) times f.
constexpr float kMaskFactor = 10.0F;

/// ndiff and metal1 overlapping at mask-unit scale (about 1e5 units), both
/// drawn at the same h and t (h = t = 0: mask layers without `render`), in
/// stack order ndiff then metal1 (`metal_later`) or metal1 then ndiff.
Scene coplanar_scene(bool metal_later, float h, float t, bool magic_compat) {
  Scene s;
  const auto ndiff = view3d::test::layer("ndiff", s.tech.ndiff, h, t, kGreen);
  const auto metal = view3d::test::layer("metal1", s.tech.metal1, h, t, kBlue);
  std::vector<view3d::StackLayer> layers =
      metal_later ? std::vector<view3d::StackLayer>{ndiff, metal} : std::vector<view3d::StackLayer>{metal, ndiff};
  std::vector<view3d::DrawHeight> heights(hefesto::tech::kMaxTileTypes);
  for (const auto& l : layers) heights[*l.type] = view3d::DrawHeight{l.height, l.thickness};
  s.stack = view3d::LayerStack{std::move(layers), std::move(heights), magic_compat, 0.01};
  db::CellDef cell("coplanar", s.tech.tech->plane_count());
  view3d::test::paint(cell, s.tech, Rect{0, 0, 90000, 60000}, s.tech.ndiff);
  view3d::test::paint(cell, s.tech, Rect{30000, 20000, 120000, 80000}, s.tech.metal1);
  finish(s, cell, Rect{-1000, -1000, 121000, 81000}, false);
  return s;
}

/// The mask-layer camera of the desktop tab: Magic's default view of the
/// cell (internal units, rescaled by f), the preset's angles turned by
/// `turn` degrees around z, framed at s_z = f.
view3d::ViewState mask_view(const Scene& s, view3d::Preset preset, float turn, float top) {
  const auto internal = [](db::Coord c) { return static_cast<db::Coord>(static_cast<float>(c) / kMaskFactor); };
  view3d::ViewState v = view3d::default_view(
      Rect{internal(s.bbox.x0), internal(s.bbox.y0), internal(s.bbox.x1), internal(s.bbox.y1)},
      view3d::Mode::mask_layer, kMaskFactor);
  const view3d::Angles a = view3d::preset(preset);
  v.view_x = a.x;
  v.view_y = a.y;
  v.view_z = a.z + turn;
  v.scale_z = kMaskFactor;
  const view3d::Extent3 box{static_cast<double>(s.bbox.x0), static_cast<double>(s.bbox.y0),
                            static_cast<double>(s.bbox.x1), static_cast<double>(s.bbox.y1),
                            0.0, static_cast<double>(top)};
  return view3d::frame_view(v, box, kWidth, kHeight);
}

/// Over a grid inside the overlap (x 30000..90000, y 20000..60000), the
/// samples whose pick id or colour is not the `later` layer's top face.
int coplanar_losses(const Scene& s, const display::StyleSet& styles, const render::TargetReadback& r,
                    const view3d::ViewState& v, view3d::LayerId later, float top) {
  const auto rgb = render::lit_color(render::layer_paints(s.stack, &styles)[later].rgb, board(v, {0, 0, 1}));
  int losses = 0;
  for (int i = 0; i <= 12; ++i) {
    for (int j = 0; j <= 8; ++j) {
      const double x = 33000.0 + (54000.0 * i / 12.0);
      const double y = 23000.0 + (34000.0 * j / 8.0);
      const auto [px, py] = project(v, x, y, -static_cast<double>(top) * static_cast<double>(v.scale_z));
      if (px < 1 || py < 1 || px + 1 >= r.width || py + 1 >= r.height) continue;
      const auto ref = render::decode_pick(s.mesh, r.pick[pixel(r, px, py)]);
      const bool won = ref.has_value() && ref->kind == render::PickKind::rect && layer_of(s.mesh, *ref) == later &&
                       near_rgb(rgb_of(r.color[pixel(r, px, py)]), rgb, 2);
      losses += won ? 0 : 1;
    }
  }
  return losses;
}

}  // namespace

TEST_CASE("coplanar layers: the later layer in stack order wins in colour and pick, magic-compat ON and OFF",
          "[cap:view-3d][req:Viewing transform and shading]") {
  // Regression (task 17.5, both modes): two layers drawn at the same h and
  // t (mask layers without `render` are all at h = t = 0; with magic-compat
  // ON mask-layer heights are µm against mask-unit x and y) z-fought:
  // LESS_OR_EQUAL kept the later layer only where the two faces'
  // interpolated depths came out bit-equal, so in tilted views the earlier
  // layer showed through in speckles that moved with the camera, in the
  // colour and the pick image alike. The later layer in stack order now
  // wins everywhere (Q-MISC-77's rule), in the isometric preset and after
  // small orbits, levels 0 and 1.
  Fixture f;
  for (const bool magic_compat : {true, false}) {
    for (const bool metal_later : {true, false}) {
      for (const auto& [h, t] : {std::pair{0.0F, 0.0F}, std::pair{0.5F, 0.2F}}) {
        const Scene s = coplanar_scene(metal_later, h, t, magic_compat);
        for (const view3d::Preset preset : {view3d::Preset::top, view3d::Preset::isometric}) {
          for (const float turn : {0.0F, 0.5F, 1.0F, 2.0F, 7.0F, 23.0F}) {
            for (const int level : {0, 1}) {
              INFO("magic-compat " << (magic_compat ? "ON" : "OFF") << ", metal later " << metal_later << ", h " << h
                                   << ", t " << t << ", preset " << static_cast<int>(preset) << ", turn " << turn
                                   << ", level " << level);
              const view3d::ViewState v = mask_view(s, preset, turn, h + t);
              const render::TargetReadback r = f.draw(s, v, f.params(s.stack, level));
              CHECK(coplanar_losses(s, f.styles, r, v, view3d::LayerId{1}, h + t) == 0);
              // The same frame again: the same winner at every pixel.
              const render::TargetReadback again = f.draw(s, v, f.params(s.stack, level));
              CHECK(again.pick == r.pick);
              CHECK(again.color == r.color);
            }
          }
        }
      }
    }
  }
}

// --- net overlay (task 10.4) -------------------------------------------------------

namespace {

/// The colour (display values, 0..255) of `under` with the net overlay's
/// top face (intensity 1) blended over it at kOverlayAlpha, in linear light.
std::array<int, 3> overlay_over(const std::array<int, 3>& under) {
  std::array<int, 3> out{};
  for (std::size_t i = 0; i < 3; ++i) {
    const float lin = (render::kOverlayAlpha * render::srgb_to_linear(render::kOverlayColor[i])) +
                      ((1.0F - render::kOverlayAlpha) * render::srgb_to_linear(static_cast<float>(under[i]) / 255.0F));
    out[i] = static_cast<int>(std::lround(render::linear_to_srgb(lin) * 255.0F));
  }
  return out;
}

bool near_int(const std::array<int, 3>& a, const std::array<int, 3>& b, int tolerance) {
  for (std::size_t i = 0; i < 3; ++i) {
    if (std::abs(a[i] - b[i]) > tolerance) return false;
  }
  return true;
}

/// basic_scene in the top view with the ndiff's prism as the net overlay:
/// blended over ndiff alone and over metal1 above the ndiff (still picked).
void check_ndiff_overlay(const Scene& s, const view3d::ViewState& v, const render::TargetReadback& plain,
                         const render::TargetReadback& r) {
  for (const auto& [x, y] : {std::pair{5.0, 5.0}, std::pair{20.0, 30.0}}) {
    const auto [px, py] = project(v, x, y, 0);
    INFO("pixel (" << px << ", " << py << ")");
    const auto expected = overlay_over(rgb_of(plain.color[pixel(plain, px, py)]));
    CHECK(near_int(rgb_of(r.color[pixel(r, px, py)]), expected, 2));
  }
  const auto [mx, my] = project(v, 20, 30, 0);
  CHECK(picked_layer(s, r.pick[pixel(r, mx, my)]) == kMetal);
}

/// Poly, metal1 off the net and the background: unchanged by the overlay.
void check_off_net_unchanged(const view3d::ViewState& v, const render::TargetReadback& plain,
                             const render::TargetReadback& r) {
  for (const auto& [x, y] : {std::pair{50.0, 50.0}, std::pair{70.0, 30.0}, std::pair{35.0, 50.0}}) {
    const auto [px, py] = project(v, x, y, 0);
    CHECK(r.color[pixel(r, px, py)] == plain.color[pixel(plain, px, py)]);
  }
}

}  // namespace

TEST_CASE("Net highlighted over mask-layer geometry: blended over every layer, the pick image unchanged",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  // Task 10.4 (design D10): the net overlay is drawn after the opaque and
  // ghost passes over the mask geometry, even where a higher layer covers
  // the net (here metal1 over the ndiff prism), semi-opaque, and writes no
  // pick id. The same frame with magic-compat ON and OFF.
  Fixture f;
  const std::vector<render::OverlayPrism> net{{0.0F, 0.0F, 30.0F, 60.0F, 0.0F, 0.2F}};  // the ndiff
  std::vector<render::TargetReadback> by_mode;
  for (const bool magic_compat : {true, false}) {
    const Scene s = basic_scene(magic_compat);
    for (const view3d::Preset preset : {view3d::Preset::top, view3d::Preset::isometric}) {
      const view3d::ViewState v = view_of(s, preset);
      for (const int level : {0, 1}) {
        INFO("magic-compat " << (magic_compat ? "ON" : "OFF") << ", preset " << static_cast<int>(preset)
                             << ", level " << level);
        render::DrawParams p = f.params(s.stack, level);
        const render::TargetReadback plain = f.draw(s, v, p);
        p.net_overlay = net;
        const render::TargetReadback r = f.draw(s, v, p);
        CHECK(r.pick == plain.pick);
        CHECK(r.depth == plain.depth);
        if (preset != view3d::Preset::top) {
          CHECK(r.color != plain.color);
          continue;
        }
        if (level == 0) by_mode.push_back(r);
        check_ndiff_overlay(s, v, plain, r);
        check_off_net_unchanged(v, plain, r);
      }
    }
  }
  REQUIRE(by_mode.size() == 2);
  CHECK(by_mode[0].color == by_mode[1].color);
  CHECK(f.renderer.overlay_ready());
}

TEST_CASE("net overlay is clipped by the section plane",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  const std::vector<render::OverlayPrism> net{{10.0F, 20.0F, 80.0F, 40.0F, 1.0F, 1.5F}};  // metal1
  for (const int level : {0, 1}) {
    INFO("level " << level);
    render::DrawParams p = f.params(s.stack, level);
    p.section_plane = plane_x(35.0, true);
    const render::TargetReadback plain = f.draw(s, v, p);
    p.net_overlay = net;
    const render::TargetReadback r = f.draw(s, v, p);
    CHECK(r.pick == plain.pick);
    const auto [lx, ly] = project(v, 20, 30, 0);  // removed: the background, no overlay
    CHECK(r.color[pixel(r, lx, ly)] == plain.color[pixel(plain, lx, ly)]);
    const auto [rx, ry] = project(v, 70, 30, 0);  // kept: blended over metal1
    CHECK(near_int(rgb_of(r.color[pixel(r, rx, ry)]), overlay_over(rgb_of(plain.color[pixel(plain, rx, ry)])), 2));
  }
}

TEST_CASE("no net overlay: nothing drawn and no overlay pipeline built",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::isometric);
  render::DrawParams p = f.params(s.stack, 1);
  const render::TargetReadback plain = f.draw(s, v, p);
  CHECK_FALSE(f.renderer.overlay_ready());
  // A prism with a non-finite field is skipped: still nothing to draw.
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const std::vector<render::OverlayPrism> broken{{0.0F, 0.0F, nan, 60.0F, 0.0F, 0.2F}};
  p.net_overlay = broken;
  const render::TargetReadback r = f.draw(s, v, p);
  CHECK_FALSE(f.renderer.overlay_ready());
  CHECK((r.color == plain.color && r.pick == plain.pick));
}

namespace {

double tops_area(const render::OverlayFaces& faces) {
  double a = 0.0;
  for (const auto& t : faces.tops) a += static_cast<double>(t.x1 - t.x0) * static_cast<double>(t.y1 - t.y0);
  return a;
}

/// Pairs of top rectangles that overlap (share interior).
int overlapping_tops(const render::OverlayFaces& faces) {
  int n = 0;
  for (std::size_t i = 0; i < faces.tops.size(); ++i) {
    for (std::size_t j = i + 1; j < faces.tops.size(); ++j) {
      const auto& a = faces.tops[i];
      const auto& b = faces.tops[j];
      n += a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1 ? 1 : 0;
    }
  }
  return n;
}

double sides_length(const render::OverlayFaces& faces) {
  double len = 0.0;
  for (const auto& e : faces.sides) len += std::hypot(static_cast<double>(e.x1 - e.x0), static_cast<double>(e.y1 - e.y0));
  return len;
}

}  // namespace

TEST_CASE("net overlay faces: the union of each z range, its boundary sides only",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  // CORE's overlay of a net is the merged strips of every layer it lies on,
  // all over the same z range: abutting strips and a metal strip over a
  // poly strip must not blend twice or leave a seam where they meet.
  const std::vector<render::OverlayPrism> net{{0.0F, 0.0F, 10.0F, 4.0F, 0.0F, 2.0F},   // a strip
                                              {0.0F, 4.0F, 4.0F, 10.0F, 0.0F, 2.0F},   // abutting above it
                                              {2.0F, 2.0F, 8.0F, 6.0F, 2.0F, 0.0F}};  // overlapping both, z swapped
  const render::OverlayFaces faces = render::overlay_faces(net);
  // The union: 40 + 24 + the part of the third outside them (4 x 2) = 72, perimeter 10+4+6+2+... = 40.
  CHECK(tops_area(faces) == 72.0);
  CHECK(sides_length(faces) == 40.0);
  CHECK(overlapping_tops(faces) == 0);
  CHECK(std::all_of(faces.tops.begin(), faces.tops.end(),
                    [](const render::OverlayPrism& t) { return t.z_bottom == 0.0F && t.z_top == 2.0F; }));
}

TEST_CASE("net overlay faces: one union per z range, empty and non-finite prisms left out",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  const float inf = std::numeric_limits<float>::infinity();
  const std::vector<render::OverlayPrism> mixed{{0.0F, 0.0F, 10.0F, 4.0F, 0.0F, 2.0F},
                                                {0.0F, 0.0F, 10.0F, 4.0F, 3.0F, 4.0F},
                                                {5.0F, 5.0F, 5.0F, 9.0F, 0.0F, 2.0F},
                                                {0.0F, 0.0F, inf, 4.0F, 0.0F, 2.0F}};
  const render::OverlayFaces two = render::overlay_faces(mixed);
  CHECK(two.tops.size() == 2);
  CHECK(tops_area(two) == 80.0);
  CHECK(sides_length(two) == 56.0);
}

TEST_CASE("net overlay blends once where its prisms overlap or abut",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  Fixture f;
  const Scene s = basic_scene();
  const std::vector<render::OverlayPrism> whole{{10.0F, 20.0F, 80.0F, 40.0F, 0.0F, 1.5F}};
  const std::vector<render::OverlayPrism> pieces{{10.0F, 20.0F, 45.0F, 40.0F, 0.0F, 1.5F},
                                                 {45.0F, 20.0F, 80.0F, 40.0F, 0.0F, 1.5F},
                                                 {30.0F, 25.0F, 60.0F, 35.0F, 0.0F, 1.5F}};
  for (const view3d::Preset preset : {view3d::Preset::top, view3d::Preset::isometric}) {
    const view3d::ViewState v = view_of(s, preset);
    for (const int level : {0, 1}) {
      INFO("preset " << static_cast<int>(preset) << ", level " << level);
      render::DrawParams p = f.params(s.stack, level);
      p.net_overlay = whole;
      const render::TargetReadback one = f.draw(s, v, p);
      p.net_overlay = pieces;
      const render::TargetReadback many = f.draw(s, v, p);
      int differing = 0;
      for (std::size_t i = 0; i < one.color.size(); ++i) {
        const auto a = rgb_of(one.color[i]);
        differing += near_int(a, rgb_of(many.color[i]), 1) ? 0 : 1;
      }
      CHECK(differing == 0);
    }
  }
}

namespace {

/// `n` disjoint unit prisms in a row, one unit apart.
std::vector<render::OverlayPrism> prism_row(int n) {
  std::vector<render::OverlayPrism> row;
  for (int i = 0; i < n; ++i) {
    const auto x = static_cast<float>(2 * i);
    row.push_back({x, 0.0F, x + 1.0F, 1.0F, 0.0F, 1.0F});
  }
  return row;
}

/// `n` horizontal and `n` vertical strips `pitch` apart over [0, n * pitch]:
/// their union's column decomposition has about n * n top rectangles.
std::vector<render::OverlayPrism> strip_grid(int n, float pitch, float width) {
  std::vector<render::OverlayPrism> g;
  const float extent = static_cast<float>(n) * pitch;
  for (int i = 0; i < n; ++i) {
    const float at = static_cast<float>(i) * pitch;
    g.push_back({0.0F, at, extent, at + width, 0.0F, 1.5F});
    g.push_back({at, 0.0F, at + width, extent, 0.0F, 1.5F});
  }
  return g;
}

}  // namespace

TEST_CASE("net overlay faces of a large net: a sweep over the edges, bounded by the overlay limits",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  // Regression: every x slab scanned every prism, so a net of N prisms
  // cost N * 2N per call (65,536 disjoint prisms: about 8.6e9 steps, run on
  // every frame), and nothing bounded the prisms read or the faces emitted
  // (standing crafted-input limit rule of 2026-11-25).
  const auto limit = static_cast<int>(render::kMaxOverlayPrisms);
  const render::OverlayFaces row = render::overlay_faces(prism_row(limit));
  CHECK(row.tops.size() == render::kMaxOverlayPrisms);
  CHECK(row.sides.size() == 4U * render::kMaxOverlayPrisms);
  CHECK_FALSE(row.truncated);
  // Past the prism limit: the first kMaxOverlayPrisms are drawn.
  const render::OverlayFaces cut = render::overlay_faces(prism_row(limit + 10));
  CHECK(cut.tops.size() == render::kMaxOverlayPrisms);
  CHECK(cut.truncated);
  // A crafted grid whose union has about 1e9 pieces: cut at the limits.
  const render::OverlayFaces grid = render::overlay_faces(strip_grid(32768, 4.0F, 1.0F));
  CHECK(grid.truncated);
  CHECK(grid.tops.size() + grid.sides.size() <= render::kMaxOverlayFaces);
  CHECK_FALSE(grid.tops.empty());
}

TEST_CASE("a net overlay with more than 65,535 top faces is drawn",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  // Regression: the 16-bit limit on the side faces' layer entry was checked
  // against the number of top faces, so such an overlay drew nothing. It
  // takes one layer entry per z range.
  // Strips 0.2 wide with 0.05 gaps: wide enough to cover pixels in the top view.
  const std::vector<render::OverlayPrism> grid = strip_grid(300, 0.25F, 0.2F);
  const render::OverlayFaces faces = render::overlay_faces(grid);
  REQUIRE(faces.tops.size() > 0xFFFFU);
  REQUIRE_FALSE(faces.truncated);
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  render::DrawParams p = f.params(s.stack, 0);
  const render::TargetReadback plain = f.draw(s, v, p);
  p.net_overlay = grid;
  const render::TargetReadback r = f.draw(s, v, p);
  CHECK(r.color != plain.color);
  CHECK(r.pick == plain.pick);
  CHECK(f.renderer.overlay_ready());
}

TEST_CASE("net overlay faces are computed once per overlay, not per frame",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  // Regression: overlay_faces ran in every frame's prepare, each frame of
  // an orbit drag included.
  Fixture f;
  const Scene s = basic_scene();
  render::DrawParams p = f.params(s.stack, 0);
  const std::vector<render::OverlayPrism> net{{10.0F, 20.0F, 80.0F, 40.0F, 0.0F, 1.5F}};
  p.net_overlay = net;
  view3d::ViewState v = view_of(s, view3d::Preset::isometric);
  const render::TargetReadback first = f.draw(s, v, p);
  CHECK(f.renderer.overlay_face_builds() == 1);
  for (int i = 0; i < 3; ++i) {
    v.view_z += 5.0F;  // an orbit: new frames, the same overlay
    (void)f.draw(s, v, p);
  }
  CHECK(f.renderer.overlay_face_builds() == 1);
  // The same prisms in another vector are the same overlay.
  const std::vector<render::OverlayPrism> copy = net;
  p.net_overlay = copy;
  (void)f.draw(s, v, p);
  CHECK(f.renderer.overlay_face_builds() == 1);
  // A new overlay is computed again.
  const std::vector<render::OverlayPrism> other{{0.0F, 0.0F, 30.0F, 60.0F, 0.0F, 1.5F}};
  p.net_overlay = other;
  (void)f.draw(s, v, p);
  CHECK(f.renderer.overlay_face_builds() == 2);
  CHECK_FALSE(first.color.empty());
}

TEST_CASE("net overlay prisms relative to DrawParams::overlay_origin draw as the absolute ones",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  // The overlay's coordinates are offsets from a double origin (as a
  // chunk's), so a net far out on a large die keeps its precision.
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  render::DrawParams p = f.params(s.stack, 0);
  const std::vector<render::OverlayPrism> absolute{{10.0F, 20.0F, 80.0F, 40.0F, 0.0F, 1.5F}};
  p.net_overlay = absolute;
  const render::TargetReadback a = f.draw(s, v, p);
  const std::vector<render::OverlayPrism> relative{{0.0F, 0.0F, 70.0F, 20.0F, 0.0F, 1.5F}};
  p.net_overlay = relative;
  p.overlay_origin = {10.0, 20.0};
  const render::TargetReadback b = f.draw(s, v, p);
  CHECK(a.color == b.color);
  CHECK(f.renderer.overlay_face_builds() == 2);
}

// --- parasitic and field overlays: heat map and edges (task 15.1, design D16) -----

namespace {

constexpr std::array<std::uint8_t, 3> kLow{40, 90, 220};
constexpr std::array<std::uint8_t, 3> kMid{60, 200, 90};
constexpr std::array<std::uint8_t, 3> kHigh{230, 60, 40};

std::array<float, 3> display_rgb(const std::array<std::uint8_t, 3>& c) {
  return {static_cast<float>(c[0]) / 255.0F, static_cast<float>(c[1]) / 255.0F, static_cast<float>(c[2]) / 255.0F};
}

std::array<int, 3> int_rgb(const std::array<std::uint8_t, 3>& c) {
  return {c[0], c[1], c[2]};
}

/// A synthetic capacitance dataset on basic_scene: three nets (each its
/// layer's prism) coloured low (ndiff), mid (poly) and high (metal1).
std::vector<render::ColoredPrism> three_nets() {
  return {{0.0F, 0.0F, 30.0F, 60.0F, 0.0F, 0.2F, kLow},
          {40.0F, 0.0F, 60.0F, 60.0F, 0.3F, 0.5F, kMid},
          {10.0F, 20.0F, 80.0F, 40.0F, 1.0F, 1.5F, kHigh}};
}

/// Every interior pixel of a face of `layer` (by its pick id, which the
/// heat map leaves unchanged) shows the net's colour lit by the board
/// factor of that face; returns the top face's pixel count.
std::size_t check_heat_net(const Scene& s, const render::TargetReadback& r, const view3d::ViewState& v,
                           view3d::LayerId layer, const std::array<std::uint8_t, 3>& rgb) {
  const std::array<std::array<float, 3>, 5> normals{{{0, 0, 1}, {-1, 0, 0}, {0, -1, 0}, {1, 0, 0}, {0, 1, 0}}};
  std::size_t top = 0;
  for (const auto& n : normals) {
    const auto pixels = face_pixels(s, r, layer, n);
    if (n[2] == 1.0F) top = pixels.size();
    const auto expected = render::lit_color(display_rgb(rgb), board(v, n));
    for (const std::uint32_t c : pixels) {
      INFO("layer " << int{layer} << ", normal (" << n[0] << ", " << n[1] << ", " << n[2] << ")");
      CHECK(near_rgb(rgb_of(c), expected, 2));
    }
  }
  return top;
}

/// The pixel the renderer draws model point (x, y, z) at (z a stack draw
/// height), through project_to_window.
std::pair<int, int> window_pixel(const view3d::ViewState& v, const render::DrawParams& p, double x, double y,
                                 double z) {
  const auto w = render::project_to_window(v, p, kWidth, kHeight, x, y, z);
  REQUIRE(w.has_value());
  return {static_cast<int>(std::floor(w->x)), static_cast<int>(std::floor(w->y))};
}

std::array<int, 3> color_at(const render::TargetReadback& r, std::pair<int, int> px) {
  return rgb_of(r.color[pixel(r, px.first, px.second)]);
}

/// A synthetic resistance network on basic_scene: along the ndiff, across
/// the poly and under metal1 (h 1.0; drawn on top, so it stays readable).
std::vector<render::OverlayEdge> network() {
  return {{5.0F, 50.0F, 0.2F, 25.0F, 50.0F, 0.2F, kLow},
          {45.0F, 5.0F, 0.5F, 55.0F, 55.0F, 0.5F, kMid},
          {15.0F, 35.0F, 0.2F, 70.0F, 35.0F, 0.2F, kHigh}};
}

/// The pixel of the point at `t` (0..1) along `e`.
std::pair<int, int> edge_pixel(const view3d::ViewState& v, const render::DrawParams& p, const render::OverlayEdge& e,
                               double t) {
  const auto along = [t](float a, float b) {
    return static_cast<double>(a) + (t * (static_cast<double>(b) - static_cast<double>(a)));
  };
  return window_pixel(v, p, along(e.x0, e.x1), along(e.y0, e.y1), along(e.z0, e.z1));
}

/// The distance in pixels from pixel `at`'s centre to `e` as drawn.
double pixel_distance(const view3d::ViewState& v, const render::DrawParams& p, const render::OverlayEdge& e,
                      std::pair<int, int> at) {
  const auto a = render::project_to_window(v, p, kWidth, kHeight, static_cast<double>(e.x0),
                                                 static_cast<double>(e.y0), static_cast<double>(e.z0));
  const auto b = render::project_to_window(v, p, kWidth, kHeight, static_cast<double>(e.x1),
                                                 static_cast<double>(e.y1), static_cast<double>(e.z1));
  REQUIRE((a.has_value() && b.has_value()));
  const double px = at.first + 0.5 - a->x;
  const double py = at.second + 0.5 - a->y;
  const double dx = b->x - a->x;
  const double dy = b->y - a->y;
  const double len2 = (dx * dx) + (dy * dy);
  const double t = len2 > 0.0 ? std::clamp(((px * dx) + (py * dy)) / len2, 0.0, 1.0) : 0.0;
  return std::hypot(px - (t * dx), py - (t * dy));
}

/// Every edge shows its colour at 20, 50 and 80 % of its length, except
/// where a later edge (drawn over it: edges are drawn in span order, on
/// top) passes within the line width of the sample.
void check_edges_drawn(const view3d::ViewState& v, const render::DrawParams& p, const render::TargetReadback& r,
                       std::span<const render::OverlayEdge> edges) {
  for (std::size_t i = 0; i < edges.size(); ++i) {
    const render::OverlayEdge& e = edges[i];
    int checked = 0;
    for (const double t : {0.2, 0.5, 0.8}) {
      const auto at = edge_pixel(v, p, e, t);
      const bool covered = std::ranges::any_of(edges.subspan(i + 1), [&](const render::OverlayEdge& later) {
        return pixel_distance(v, p, later, at) <= static_cast<double>(p.edge_width_px) + 1.0;
      });
      if (covered) continue;
      INFO("edge from (" << e.x0 << ", " << e.y0 << "), t " << t << ", pixel (" << at.first << ", " << at.second
                         << ")");
      CHECK(near_int(color_at(r, at), int_rgb(e.rgb), 1));
      ++checked;
    }
    CHECK(checked >= 2);  // the samples are not all hidden
  }
}

/// The overlap of coplanar_scene's ndiff and metal1 as a heat prism at the
/// layers' own h and t: its top face coplanar with both layers' top faces.
std::vector<render::ColoredPrism> coplanar_heat(float h, float t) {
  return {{30000.0F, 20000.0F, 90000.0F, 60000.0F, h, h + t, kHigh}};
}

/// Over coplanar_losses' grid, the samples that do not show the heat
/// prism's top face (its colour at board factor 1) or whose pick id is not
/// the later layer's top face (the heat map writes no pick id).
int heat_losses(const Scene& s, const render::TargetReadback& r, const view3d::ViewState& v, float top) {
  int losses = 0;
  for (int i = 0; i <= 12; ++i) {
    for (int j = 0; j <= 8; ++j) {
      const double x = 33000.0 + (54000.0 * i / 12.0);
      const double y = 23000.0 + (34000.0 * j / 8.0);
      const auto [px, py] = project(v, x, y, -static_cast<double>(top) * static_cast<double>(v.scale_z));
      if (px < 1 || py < 1 || px + 1 >= r.width || py + 1 >= r.height) continue;
      const auto ref = render::decode_pick(s.mesh, r.pick[pixel(r, px, py)]);
      const bool won = ref.has_value() && ref->kind == render::PickKind::rect && layer_of(s.mesh, *ref) == 1 &&
                       near_int(rgb_of(r.color[pixel(r, px, py)]), int_rgb(kHigh), 2);
      losses += won ? 0 : 1;
    }
  }
  return losses;
}

/// `under` with the heat colour `rgb` (top face, factor 1) blended over it
/// at `alpha` in linear light.
std::array<int, 3> heat_over(const std::array<int, 3>& under, const std::array<std::uint8_t, 3>& rgb, float alpha) {
  std::array<int, 3> out{};
  for (std::size_t i = 0; i < 3; ++i) {
    const float lin = (alpha * render::srgb_to_linear(static_cast<float>(rgb[i]) / 255.0F)) +
                      ((1.0F - alpha) * render::srgb_to_linear(static_cast<float>(under[i]) / 255.0F));
    out[i] = static_cast<int>(std::lround(render::linear_to_srgb(lin) * 255.0F));
  }
  return out;
}

}  // namespace

TEST_CASE("Capacitance heat map: each net in its colour, board-shaded per face, the pick image unchanged",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  // Scenario "Capacitance heat map" at the renderer (task 15.1): three nets
  // of a synthetic dataset coloured low, mid and high, each prism over its
  // net's geometry; every face shows its net's colour with the board factor
  // of the face, the mesh under it keeps its pick ids. Overlays are native:
  // the same image with magic-compat ON and OFF.
  Fixture f;
  const std::vector<render::ColoredPrism> nets = three_nets();
  for (const int level : {0, 1}) {
    std::vector<std::vector<std::uint32_t>> by_mode;
    for (const bool magic_compat : {true, false}) {
      const Scene s = basic_scene(magic_compat);
      for (const view3d::Preset preset : {view3d::Preset::top, view3d::Preset::isometric}) {
        INFO("magic-compat " << (magic_compat ? "ON" : "OFF") << ", preset " << static_cast<int>(preset)
                             << ", level " << level);
        const view3d::ViewState v = view_of(s, preset);
        render::DrawParams p = f.params(s.stack, level);
        const render::TargetReadback plain = f.draw(s, v, p);
        p.heat_prisms = nets;
        const render::TargetReadback r = f.draw(s, v, p);
        CHECK(r.pick == plain.pick);
        CHECK(check_heat_net(s, r, v, kNdiff, kLow) > 10);
        CHECK(check_heat_net(s, r, v, kPoly, kMid) > 10);
        CHECK(check_heat_net(s, r, v, kMetal, kHigh) > 10);
        if (preset == view3d::Preset::isometric) by_mode.push_back(r.color);
      }
    }
    REQUIRE(by_mode.size() == 2);
    CHECK(by_mode[0] == by_mode[1]);
  }
  CHECK(f.renderer.heat_ready());
  CHECK_FALSE(f.renderer.edges_ready());
}

TEST_CASE("Capacitance heat map over the dimmed base: DrawParams::dim_base dims the mesh, not the heat map",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  const std::vector<render::ColoredPrism> metal{three_nets()[2]};
  for (const int level : {0, 1}) {
    INFO("level " << level);
    render::DrawParams p = f.params(s.stack, level);
    const render::TargetReadback plain = f.draw(s, v, p);
    p.heat_prisms = metal;
    const render::TargetReadback lit = f.draw(s, v, p);
    p.dim_base = true;
    const render::TargetReadback dimmed = f.draw(s, v, p);
    CHECK(dimmed.pick == plain.pick);
    const auto m = project(v, 70, 30, 0);
    CHECK(near_int(color_at(dimmed, m), int_rgb(kHigh), 2));  // the heat map is never dimmed
    for (const auto& [x, y] : {std::pair{5.0, 5.0}, std::pair{50.0, 50.0}}) {  // ndiff, poly: off the heat map
      const auto at = project(v, x, y, 0);
      CHECK(color_at(lit, at) == color_at(plain, at));
      const auto full = color_at(plain, at);
      const auto got = color_at(dimmed, at);
      for (std::size_t i = 0; i < 3; ++i) {
        const float c = (static_cast<float>(full[i]) / 255.0F) * 0.35F;  // dimmed in display values
        CHECK(std::abs(got[i] - static_cast<int>(std::lround(c * 255.0F))) <= 2);
      }
    }
    const auto bg = project(v, 70, 55, 0);  // the background is not dimmed
    CHECK(color_at(dimmed, bg) == color_at(plain, bg));
  }
}

TEST_CASE("Capacitance heat map at heat_alpha below 1 blends over the mesh, writes no depth",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  // The reliability overlays' 0-100 % opacity: a blended pass without depth
  // writes; heat_alpha 0 draws nothing.
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  const std::vector<render::ColoredPrism> ndiff{three_nets()[0]};
  for (const int level : {0, 1}) {
    INFO("level " << level);
    render::DrawParams p = f.params(s.stack, level);
    const render::TargetReadback plain = f.draw(s, v, p);
    p.heat_prisms = ndiff;
    p.heat_alpha = 0.5F;
    const render::TargetReadback r = f.draw(s, v, p);
    CHECK(r.pick == plain.pick);
    CHECK(r.depth == plain.depth);
    const auto at = project(v, 5, 5, 0);
    CHECK(near_int(color_at(r, at), heat_over(color_at(plain, at), kLow, 0.5F), 2));
    p.heat_alpha = 0.0F;
    CHECK(f.draw(s, v, p).color == plain.color);
  }
}

TEST_CASE("coplanar heat prism and mesh faces: the heat map wins at every pixel across small orbits",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  // The coplanar rule of task 17.5 extended to the heat map: its depth bias
  // is one ordinal past the last drawn layer's, so a heat prism whose faces
  // coincide with mesh faces (a net's own geometry) shows at every pixel in
  // every orbit, both modes, levels 0 and 1, and the same frame is drawn
  // twice the same.
  Fixture f;
  for (const bool magic_compat : {true, false}) {
    for (const auto& [h, t] : {std::pair{0.0F, 0.0F}, std::pair{0.5F, 0.2F}}) {
      const Scene s = coplanar_scene(true, h, t, magic_compat);
      const std::vector<render::ColoredPrism> heat = coplanar_heat(h, t);
      for (const view3d::Preset preset : {view3d::Preset::top, view3d::Preset::isometric}) {
        for (const float turn : {0.0F, 0.5F, 1.0F, 2.0F, 7.0F, 23.0F}) {
          for (const int level : {0, 1}) {
            INFO("magic-compat " << (magic_compat ? "ON" : "OFF") << ", h " << h << ", t " << t << ", preset "
                                 << static_cast<int>(preset) << ", turn " << turn << ", level " << level);
            const view3d::ViewState v = mask_view(s, preset, turn, h + t);
            render::DrawParams p = f.params(s.stack, level);
            p.heat_prisms = heat;
            const render::TargetReadback r = f.draw(s, v, p);
            CHECK(heat_losses(s, r, v, h + t) == 0);
            const render::TargetReadback again = f.draw(s, v, p);
            CHECK(again.color == r.color);
          }
        }
      }
    }
  }
}

TEST_CASE("Resistance network edges with values: edge pixels along each segment, not in the pick image",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  // Task 15.1 (15.3's renderer part): each network edge is a segment of
  // edge_width_px on the screen in its colour, on top of the mesh (the edge
  // under metal1 stays visible), with no pick id and no depth; the value
  // labels are SHELL's, placed with project_to_window, which this test uses
  // to find the edges. The same image with magic-compat ON and OFF.
  Fixture f;
  const std::vector<render::OverlayEdge> edges = network();
  for (const int level : {0, 1}) {
    std::vector<std::vector<std::uint32_t>> by_mode;
    for (const bool magic_compat : {true, false}) {
      const Scene s = basic_scene(magic_compat);
      for (const view3d::Preset preset : {view3d::Preset::top, view3d::Preset::isometric}) {
        INFO("magic-compat " << (magic_compat ? "ON" : "OFF") << ", preset " << static_cast<int>(preset)
                             << ", level " << level);
        const view3d::ViewState v = view_of(s, preset);
        render::DrawParams p = f.params(s.stack, level);
        const render::TargetReadback plain = f.draw(s, v, p);
        p.overlay_edges = edges;
        p.edge_width_px = 3.0F;
        const render::TargetReadback r = f.draw(s, v, p);
        CHECK(r.pick == plain.pick);
        CHECK(r.depth == plain.depth);
        check_edges_drawn(v, p, r, edges);
        const auto off = project(v, 75, 5, 0);  // far from every edge: unchanged
        CHECK(color_at(r, off) == color_at(plain, off));
        if (preset == view3d::Preset::top) by_mode.push_back(r.color);
      }
    }
    REQUIRE(by_mode.size() == 2);
    CHECK(by_mode[0] == by_mode[1]);
  }
  CHECK(f.renderer.edges_ready());
  CHECK_FALSE(f.renderer.heat_ready());
}

TEST_CASE("edge overlay lines are edge_width_px wide on the screen",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  const std::vector<render::OverlayEdge> edge{network()[0]};  // horizontal, y = 50
  for (const float width : {2.0F, 6.0F}) {
    INFO("width " << width);
    render::DrawParams p = f.params(s.stack, 0);
    p.overlay_edges = edge;
    p.edge_width_px = width;
    const render::TargetReadback r = f.draw(s, v, p);
    const int column = window_pixel(v, p, 15, 50, 0.2).first;
    int rows = 0;
    for (int y = 0; y < kHeight; ++y) {
      rows += near_int(rgb_of(r.color[pixel(r, column, y)]), int_rgb(kLow), 1) ? 1 : 0;
    }
    CHECK(std::abs(rows - static_cast<int>(width)) <= 1);
  }
}

TEST_CASE("Coupling markers filtered by threshold: only the markers passed are drawn",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  // The threshold filter is CORE's (view3d::overlay); the renderer draws
  // exactly the markers it is given: those at or above the threshold show,
  // the filtered one leaves the picture unchanged.
  struct Marker {
    render::OverlayEdge edge;
    double femtofarads;
  };
  const std::array<Marker, 3> markers{{{{15.0F, 10.0F, 0.2F, 50.0F, 10.0F, 0.5F, kHigh}, 0.8},
                                       {{15.0F, 50.0F, 0.2F, 50.0F, 50.0F, 0.5F, kHigh}, 0.1},
                                       {{70.0F, 30.0F, 1.5F, 50.0F, 5.0F, 0.5F, kMid}, 2.0}}};
  constexpr double kThreshold = 0.5;
  std::vector<render::OverlayEdge> passed;
  for (const Marker& m : markers) {
    if (m.femtofarads >= kThreshold) passed.push_back(m.edge);
  }
  REQUIRE(passed.size() == 2);
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  for (const int level : {0, 1}) {
    INFO("level " << level);
    render::DrawParams p = f.params(s.stack, level);
    const render::TargetReadback plain = f.draw(s, v, p);
    p.overlay_edges = passed;
    p.edge_width_px = 3.0F;
    const render::TargetReadback r = f.draw(s, v, p);
    check_edges_drawn(v, p, r, passed);
    const render::OverlayEdge& filtered = markers[1].edge;
    for (const double t : {0.2, 0.5, 0.8}) {
      const auto at = edge_pixel(v, p, filtered, t);
      CHECK(color_at(r, at) == color_at(plain, at));
    }
  }
}

TEST_CASE("heat map and edges are clipped by the section plane",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  const std::vector<render::ColoredPrism> nets = three_nets();
  const std::vector<render::OverlayEdge> edges = network();
  for (const int level : {0, 1}) {
    INFO("level " << level);
    render::DrawParams p = f.params(s.stack, level);
    p.section_plane = plane_x(35.0, true);
    const render::TargetReadback plain = f.draw(s, v, p);
    p.heat_prisms = nets;
    p.overlay_edges = edges;
    p.edge_width_px = 3.0F;
    const render::TargetReadback r = f.draw(s, v, p);
    CHECK(r.pick == plain.pick);
    for (const auto& [x, y] : {std::pair{20.0, 25.0}, std::pair{5.0, 5.0}}) {  // removed: as without overlays
      const auto at = project(v, x, y, 0);
      CHECK(color_at(r, at) == color_at(plain, at));
    }
    const auto cut_edge = window_pixel(v, p, 26, 35, 0.2);  // the removed part of an edge
    CHECK(color_at(r, cut_edge) == color_at(plain, cut_edge));
    CHECK(near_int(color_at(r, project(v, 70, 25, 0)), int_rgb(kHigh), 2));            // kept: the heat map
    CHECK(near_int(color_at(r, window_pixel(v, p, 62, 35, 0.2)), int_rgb(kHigh), 1));  // kept: the edge
  }
}

TEST_CASE("no heat map or edges: nothing drawn and no heat or edge pipeline built",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::isometric);
  render::DrawParams p = f.params(s.stack, 1);
  const render::TargetReadback plain = f.draw(s, v, p);
  CHECK_FALSE(f.renderer.heat_ready());
  CHECK_FALSE(f.renderer.edges_ready());
  // Entries with a non-finite field are skipped: still nothing to draw.
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const std::vector<render::ColoredPrism> broken_heat{{0.0F, 0.0F, nan, 60.0F, 0.0F, 0.2F, kLow}};
  const std::vector<render::OverlayEdge> broken_edges{{0.0F, 0.0F, 0.0F, nan, 1.0F, 0.0F, kLow}};
  p.heat_prisms = broken_heat;
  p.overlay_edges = broken_edges;
  render::TargetReadback r = f.draw(s, v, p);
  CHECK((r.color == plain.color && r.pick == plain.pick));
  // heat_alpha 0: no heat map.
  const std::vector<render::ColoredPrism> nets = three_nets();
  p.heat_prisms = nets;
  p.heat_alpha = 0.0F;
  r = f.draw(s, v, p);
  CHECK(r.color == plain.color);
  CHECK_FALSE(f.renderer.heat_ready());
  CHECK_FALSE(f.renderer.edges_ready());
}

TEST_CASE("heat map and edges past their limits are cut and reported",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  // The crafted-input limits (standing rule of 2026-11-25): only the first
  // kMaxHeatPrisms prisms and kMaxOverlayEdges edges are read.
  Fixture f;
  const Scene s = basic_scene();
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  render::DrawParams p = f.params(s.stack, 0);
  const render::TargetReadback plain = f.draw(s, v, p);
  const float nan = std::numeric_limits<float>::quiet_NaN();
  std::vector<render::ColoredPrism> heat(render::kMaxHeatPrisms + 1U,
                                         render::ColoredPrism{nan, 0.0F, 1.0F, 1.0F, 0.0F, 1.0F, kLow});
  heat.back() = three_nets()[2];  // past the limit: not drawn
  std::vector<render::OverlayEdge> edges(render::kMaxOverlayEdges + 1U,
                                         render::OverlayEdge{nan, 0.0F, 0.0F, 1.0F, 1.0F, 0.0F, kLow});
  edges.back() = network()[2];
  p.heat_prisms = heat;
  p.overlay_edges = edges;
  const render::TargetReadback r = f.draw(s, v, p);
  CHECK(f.renderer.heat_truncated());
  CHECK(f.renderer.edges_truncated());
  CHECK(r.color == plain.color);
  p.heat_prisms = std::span<const render::ColoredPrism>(heat).first(render::kMaxHeatPrisms);
  p.overlay_edges = std::span<const render::OverlayEdge>(edges).first(render::kMaxOverlayEdges);
  static_cast<void>(f.draw(s, v, p));
  CHECK_FALSE(f.renderer.heat_truncated());
  CHECK_FALSE(f.renderer.edges_truncated());
}

TEST_CASE("heat and edge instances are built once per change, not per frame",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  Fixture f;
  const Scene s = basic_scene();
  view3d::ViewState v = view_of(s, view3d::Preset::isometric);
  render::DrawParams p = f.params(s.stack, 0);
  const std::vector<render::ColoredPrism> nets = three_nets();
  std::vector<render::OverlayEdge> edges = network();
  p.heat_prisms = nets;
  p.overlay_edges = edges;
  for (int i = 0; i < 3; ++i) {
    view3d::apply(v, view3d::Gesture{view3d::Gesture::Kind::orbit, 5.0F, 0, 1, false, view3d::Preset::top});
    static_cast<void>(f.draw(s, v, p));
  }
  CHECK(f.renderer.overlay_instance_builds() == 2);
  edges[0].rgb = kHigh;
  static_cast<void>(f.draw(s, v, p));
  CHECK(f.renderer.overlay_instance_builds() == 3);
}

TEST_CASE("project_to_window places a model point where the frame draws it",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  // The helper SHELL places the overlay's 2D value labels with: the frame's
  // own matrices (CAMERA's matrix on the z-mirrored scene, xy_scale and
  // overlay_origin applied as to the overlay's instances).
  const Scene s = basic_scene();
  for (const view3d::Preset preset : {view3d::Preset::top, view3d::Preset::isometric, view3d::Preset::front}) {
    INFO("preset " << static_cast<int>(preset));
    const view3d::ViewState v = view_of(s, preset);
    render::DrawParams p;
    const auto w = render::project_to_window(v, p, kWidth, kHeight, 45.0, 30.0, 1.25);
    REQUIRE(w.has_value());
    const double z = -1.25 * static_cast<double>(v.scale_z);
    const auto [px, py] = project(v, 45.0, 30.0, z);
    CHECK(static_cast<int>(w->x) == px);
    CHECK(static_cast<int>(w->y) == py);
    CHECK(std::abs(w->depth - static_cast<double>(depth_of(v, 45.0, 30.0, z))) < 1e-5);
    p.overlay_origin = {10.0, 20.0};
    p.xy_scale = 0.5F;
    const auto shifted = render::project_to_window(v, p, kWidth, kHeight, 80.0, 40.0, 1.25);
    REQUIRE(shifted.has_value());
    CHECK(std::abs(shifted->x - w->x) < 1e-3);
    CHECK(std::abs(shifted->y - w->y) < 1e-3);
  }
  const view3d::ViewState v = view_of(s, view3d::Preset::top);
  const render::DrawParams p;
  CHECK_FALSE(render::project_to_window(v, p, 0, kHeight, 1.0, 1.0, 0.0).has_value());
  CHECK_FALSE(render::project_to_window(v, p, kWidth, kHeight, std::nan(""), 1.0, 0.0).has_value());
}
