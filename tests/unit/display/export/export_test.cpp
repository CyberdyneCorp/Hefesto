// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The view export to SVG and PNG (capability hefesto-rendering "View export
// to SVG and PNG"; openspec/changes/m10-plot-route tasks 8.1, 8.2). Every
// SVG a test writes is also saved (out_dir()), where check_svg.py parses it
// with xml.etree.

#include <catch2/catch_test_macros.hpp>
#include <zlib.h>

#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "hefesto/display/export/export.hpp"

namespace display = hefesto::display;
namespace db = hefesto::db;
namespace view = hefesto::view;

namespace {

constexpr auto kTag = "[cap:hefesto-rendering][req:View export to SVG and PNG]";

/// Opaque style with colour 0xRRGGBB.
display::ResolvedStyle style(std::uint32_t rgb, std::size_t index = 52) {
  display::ResolvedStyle s;
  s.index = index;
  s.r = static_cast<float>((rgb >> 16) & 0xFF) / 255.0F;
  s.g = static_cast<float>((rgb >> 8) & 0xFF) / 255.0F;
  s.b = static_cast<float>(rgb & 0xFF) / 255.0F;
  return s;
}

/// One layout unit per pixel, layout (0,0) on the bottom-left pixel.
view::ViewMapping unit_view(int w, int h) {
  view::ViewMapping m;
  m.screen = view::ScreenRect{0, 0, w - 1, h - 1};
  m.surface = db::Rect{0, 0, w, h};
  return m;
}

display::ExportOptions options(int w, int h) {
  display::ExportOptions o;
  o.width = w;
  o.height = h;
  o.background = 0x000000;
  o.view = unit_view(w, h);
  return o;
}

display::SceneLayer layer(const display::ResolvedStyle& s, std::vector<db::Rect> rects) {
  display::SceneLayer l;
  l.style = s;
  l.rects = std::move(rects);
  return l;
}

/// Where exported files are saved: $HEFESTO_EXPORT_SVG_OUT (check_svg.py
/// sets it), else the build directory's svg/.
std::filesystem::path out_dir() {
  const char* env = std::getenv("HEFESTO_EXPORT_SVG_OUT");  // NOLINT(concurrency-mt-unsafe): no setenv in the tests
  std::filesystem::path dir = env != nullptr && *env != '\0' ? std::filesystem::path{env} : HEFESTO_EXPORT_SVG_DIR;
  std::filesystem::create_directories(dir);
  return dir;
}

std::string save_svg(const std::string& name, const std::string& text) {
  const std::filesystem::path dir = out_dir();
  std::ofstream(dir / (name + ".svg"), std::ios::binary) << text;
  return text;
}

std::string svg_of(const std::string& name, const display::LayoutScene& scene, const display::ExportOptions& o) {
  std::ostringstream out;
  const auto status = display::export_svg(scene, o, out);
  REQUIRE(status.ok());
  return save_svg(name, out.str());
}

std::string png_of(const display::LayoutScene& scene, const display::ExportOptions& o) {
  std::ostringstream out;
  const auto status = display::export_png(scene, o, out);
  REQUIRE(status.ok());
  return out.str();
}

std::uint32_t u32(const std::string& s, std::size_t at) {
  return (std::uint32_t{static_cast<unsigned char>(s[at])} << 24) |
         (std::uint32_t{static_cast<unsigned char>(s[at + 1])} << 16) |
         (std::uint32_t{static_cast<unsigned char>(s[at + 2])} << 8) | static_cast<unsigned char>(s[at + 3]);
}

/// A decoded PNG: chunk types in order, size, channels and pixels (top row first).
struct Png {
  std::vector<std::string> chunks;
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  int channels = 0;
  std::vector<unsigned char> filters;  // filter byte of every row
  std::vector<unsigned char> pixels;

  /// Pixel (x, y) with y counted from the bottom row, as 0xRRGGBB.
  [[nodiscard]] std::uint32_t rgb(std::uint32_t x, std::uint32_t y) const {
    const std::size_t at = (static_cast<std::size_t>(height - 1 - y) * width + x) * static_cast<std::size_t>(channels);
    return (std::uint32_t{pixels[at]} << 16) | (std::uint32_t{pixels[at + 1]} << 8) | pixels[at + 2];
  }
};

Png decode(const std::string& bytes) {
  Png png;
  REQUIRE(bytes.substr(0, 8) == std::string("\x89PNG\r\n\x1a\n", 8));
  std::string idat;
  for (std::size_t at = 8; at + 12 <= bytes.size();) {
    const std::uint32_t len = u32(bytes, at);
    const std::string type = bytes.substr(at + 4, 4);
    const auto* data = reinterpret_cast<const Bytef*>(bytes.data() + at + 4);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
    REQUIRE(crc32(0L, data, len + 4) == u32(bytes, at + 8 + len));
    png.chunks.push_back(type);
    if (type == "IHDR") {
      png.width = u32(bytes, at + 8);
      png.height = u32(bytes, at + 12);
      png.channels = bytes[at + 17] == 6 ? 4 : 3;
      REQUIRE(bytes[at + 16] == 8);
    } else if (type == "IDAT") {
      idat += bytes.substr(at + 8, len);
    }
    at += 12 + len;
  }
  const std::size_t stride = 1 + png.width * static_cast<std::size_t>(png.channels);
  std::vector<unsigned char> raw(stride * png.height);
  uLongf raw_size = static_cast<uLongf>(raw.size());
  REQUIRE(uncompress(raw.data(), &raw_size, reinterpret_cast<const Bytef*>(idat.data()),  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
                     static_cast<uLong>(idat.size())) == Z_OK);
  REQUIRE(raw_size == raw.size());
  for (std::size_t y = 0; y < png.height; ++y) {
    png.filters.push_back(raw[y * stride]);
    png.pixels.insert(png.pixels.end(), raw.begin() + static_cast<std::ptrdiff_t>(y * stride + 1),
                      raw.begin() + static_cast<std::ptrdiff_t>((y + 1) * stride));
  }
  return png;
}

/// metal1 (blue, stippled) with a label, as a headless window shows it.
display::LayoutScene metal1_scene() {
  display::LayoutScene scene;
  display::ResolvedStyle m1 = style(0x0000ff, 60);
  m1.fill = display::FillKind::stipple;
  m1.stipple = {0xCC, 0xCC, 0x33, 0x33, 0xCC, 0xCC, 0x33, 0x33};
  m1.outline = 0xFF;
  display::SceneLayer l = layer(m1, {db::Rect{0, 0, 40, 20}, db::Rect{0, 20, 40, 30}});
  l.outline = display::boundary_segments(l.rects);
  scene.layers.push_back(l);
  display::SceneLabel label;
  label.text = "VDD";
  label.rect = db::Rect{10, 10, 10, 10};
  label.style = style(0xffffff, display::kStyleLabels);
  scene.labels.push_back(label);
  scene.background = style(0x202020, display::kStyleBackground);
  scene.bounds = db::Rect{0, 0, 40, 30};
  return scene;
}

bool contains(const std::string& s, const std::string& what) { return s.find(what) != std::string::npos; }

}  // namespace

TEST_CASE("Headless SVG export", kTag) {
  display::ExportOptions o;
  o.width = 512;
  o.height = 484;  // view::kNullScreen
  const std::string svg = svg_of("headless", metal1_scene(), o);
  CHECK(contains(svg, R"(<svg xmlns="http://www.w3.org/2000/svg" version="1.1" width="512" height="484" viewBox="0 0 512 484")"));
  // metal1: its display colour, through the mask of its stipple pattern.
  CHECK(contains(svg, R"(<pattern id="p0" width="8" height="8" patternUnits="userSpaceOnUse">)"));
  CHECK(contains(svg, R"(<path fill="#0000ff" mask="url(#m0)" d="M)"));
  CHECK(contains(svg, ">VDD</text>"));
  CHECK(contains(svg, R"(<rect width="512" height="484" fill="#202020"/>)"));  // the scene's background style
}

TEST_CASE("SVG export has integer coordinates, no scripts or external references", kTag) {
  const std::string svg = svg_of("integers", metal1_scene(), options(64, 48));
  CHECK_FALSE(contains(svg, "<script"));
  CHECK_FALSE(contains(svg, "href"));
  CHECK_FALSE(contains(svg, "@font-face"));
  std::string body = svg;
  for (const std::string v : {"version=\"1.0\"", "version=\"1.1\""}) body.erase(body.find(v), v.size());
  CHECK_FALSE(contains(body, "."));  // no decimal point anywhere else: integers only, no file names
  // Merged rectangles: the two abutting tiles (same x range) are one subpath.
  CHECK(contains(svg, R"(d="M0 18h40v30h-40z")"));
}

TEST_CASE("SVG stipple pattern rows follow the window's bottom row", kTag) {
  display::LayoutScene scene;
  display::ResolvedStyle s = style(0xff0000);
  s.fill = display::FillKind::stipple;
  s.stipple = {0x80, 0, 0, 0, 0, 0, 0, 0};  // row 0 (bottom), leftmost pixel
  scene.layers.push_back(layer(s, {db::Rect{0, 0, 8, 8}}));
  // H = 13: pattern row ly carries stipple row (13 - 1 - ly) mod 8, so stipple
  // row 0 is pattern row 4 (window rows 4, 12, ... from the top).
  const std::string svg = svg_of("stipple_rows", scene, options(16, 13));
  CHECK(contains(svg, R"(<rect x="0" y="4" width="1" height="1" fill="#ffffff"/>)"));
}

TEST_CASE("SVG export follows the scene order", kTag) {
  display::LayoutScene scene;
  scene.layers.push_back(layer(style(0x111111), {db::Rect{0, 0, 4, 4}}));
  scene.layers.push_back(layer(style(0x222222), {db::Rect{2, 2, 6, 6}}));
  display::SceneCell cell;
  cell.bbox = db::Rect{0, 0, 50, 40};
  cell.name = "inv";
  cell.id = "inv_0";
  cell.style = style(0x333333, display::kStyleCellBox);
  scene.cells.push_back(cell);
  const std::string svg = svg_of("order", scene, options(64, 48));
  const auto first = svg.find("#111111");
  const auto second = svg.find("#222222");
  const auto box = svg.find(R"(<rect x="0" y="8" width="50" height="40" fill="none" stroke="#333333"/>)");
  REQUIRE(first != std::string::npos);
  REQUIRE(second != std::string::npos);
  REQUIRE(box != std::string::npos);
  CHECK(first < second);
  CHECK(second < box);
  CHECK(contains(svg, ">inv</text>"));
  CHECK(contains(svg, ">inv_0</text>"));
}

TEST_CASE("SVG export escapes label text and keeps it well formed", kTag) {
  display::LayoutScene scene = metal1_scene();
  scene.labels[0].text = "a<b&\"c\x01\xff";
  display::ExportOptions o;  // the default fit: big enough for bitmap label text
  o.width = 512;
  o.height = 484;
  const std::string svg = svg_of("escape", scene, o);
  CHECK(contains(svg, ">a&lt;b&amp;&quot;c\xEF\xBF\xBD\xEF\xBF\xBD</text>"));
}

TEST_CASE("SVG export is byte-identical across runs and platforms", kTag) {
  const std::string a = svg_of("identity", metal1_scene(), options(64, 48));
  const std::string b = svg_of("identity", metal1_scene(), options(64, 48));
  CHECK(a == b);
  // The same bytes on Linux x86_64, Linux aarch64 and macOS arm64 (ci.yml):
  // the expected file is committed.
  std::ifstream in(std::string{HEFESTO_TEST_DATA_DIR} + "/metal1_64x48.svg", std::ios::binary);
  REQUIRE(in.good());
  const std::string expected{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  CHECK(a == expected);
}

TEST_CASE("SVG export stops at the element limit and writes nothing", kTag) {
  display::LayoutScene scene;
  display::SceneLayer l = layer(style(0xff0000), {});
  for (int i = 0; i < 10; ++i) l.rects.push_back(db::Rect{2 * i, 0, 2 * i + 1, 1});  // ten unmergeable subpaths
  scene.layers.push_back(l);
  display::ExportOptions o = options(32, 4);
  o.max_elements = 12;
  std::ostringstream out;
  const auto status = display::export_svg(scene, o, out);
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "DISPLAY-EXPORT-002");
  CHECK(out.str().empty());
  o.max_elements = 13;
  CHECK_FALSE(display::export_svg(scene, o, out).ok());
  CHECK(out.str().empty());
  o.max_elements = 14;  // svg, background, g, path and its ten subpaths
  CHECK(display::export_svg(scene, o, out).ok());
}

TEST_CASE("SVG export cap is 2 000 000 elements", kTag) {
  // A checkerboard of 1-pixel rectangles: no two merge, one subpath each.
  display::LayoutScene scene;
  display::SceneLayer l = layer(style(0xff0000), {});
  constexpr int kSide = 2000;
  l.rects.reserve(static_cast<std::size_t>(kSide) * kSide / 2 + 2);
  for (int y = 0; y < kSide; ++y) {
    for (int x = y % 2; x < kSide; x += 2) l.rects.push_back(db::Rect{x, y, x + 1, y + 1});
  }
  l.rects.push_back(db::Rect{0, kSide + 1, 1, kSide + 2});  // 2 000 001 rectangles
  scene.layers.push_back(l);
  display::ExportOptions o = options(kSide, kSide + 2);
  o.max_elements = static_cast<std::size_t>(-1);  // clamped to the cap
  std::ostringstream out;
  const auto status = display::export_svg(scene, o, out);
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "DISPLAY-EXPORT-002");
  CHECK(out.str().empty());
}

TEST_CASE("SVG and PNG export reject a size that is not positive", kTag) {
  std::ostringstream out;
  const auto svg = display::export_svg(metal1_scene(), options(0, 10), out);
  REQUIRE_FALSE(svg.ok());
  CHECK(svg.error().code == "DISPLAY-EXPORT-001");
  const auto png = display::export_png(metal1_scene(), options(10, -1), out);
  REQUIRE_FALSE(png.ok());
  CHECK(png.error().code == "DISPLAY-EXPORT-001");
  CHECK(out.str().empty());
}

TEST_CASE("PNG export caps each side at 16 384 pixels", kTag) {
  std::ostringstream out;
  display::ExportOptions o = options(16385, 1);
  const auto status = display::export_png(metal1_scene(), o, out);
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "DISPLAY-EXPORT-001");
  CHECK(out.str().empty());
  o = options(1, 16385);
  CHECK_FALSE(display::export_png(metal1_scene(), o, out).ok());
  CHECK(out.str().empty());
  o = options(16384, 1);
  CHECK(display::export_png(metal1_scene(), o, out).ok());
}

TEST_CASE("PNG matches the view", kTag) {
  display::LayoutScene scene;
  scene.layers.push_back(layer(style(0xff0000), {db::Rect{1, 1, 5, 4}}));
  scene.layers.push_back(layer(style(0x00ff00), {db::Rect{3, 2, 7, 6}}));  // drawn over the red one
  const Png png = decode(png_of(scene, options(8, 7)));
  CHECK(png.chunks == std::vector<std::string>{"IHDR", "IDAT", "IEND"});
  CHECK(png.width == 8);
  CHECK(png.height == 7);
  CHECK(png.channels == 3);
  CHECK(png.filters == std::vector<unsigned char>(7, 0));  // filter type 0 on every row
  CHECK(png.rgb(0, 0) == 0x000000);  // background
  CHECK(png.rgb(1, 1) == 0xff0000);  // red covers [1,5) x [1,4)
  CHECK(png.rgb(2, 3) == 0xff0000);
  CHECK(png.rgb(3, 2) == 0x00ff00);  // the topmost style drawn there
  CHECK(png.rgb(4, 3) == 0x00ff00);
  CHECK(png.rgb(6, 5) == 0x00ff00);
  CHECK(png.rgb(5, 1) == 0x000000);  // x = 5 is outside the red [1, 5)
  CHECK(png.rgb(7, 6) == 0x000000);  // outside the green [3,7) x [2,6)
}

TEST_CASE("PNG stipples, outlines, triangles and translucent fills on hand-computed pixels", kTag) {
  display::LayoutScene scene;
  display::ResolvedStyle st = style(0xffffff);
  st.fill = display::FillKind::stipple;
  st.stipple = {0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};  // the bottom-left pixel of every 8 x 8 cell
  scene.layers.push_back(layer(st, {db::Rect{0, 0, 16, 16}}));
  display::ResolvedStyle line = style(0x0000ff);
  line.fill = display::FillKind::outline;
  line.outline = 0x0F;  // 4 on, 4 off from the start of the line
  display::SceneLayer outline = layer(line, {});
  outline.outline.push_back(display::SceneSegment{{1, 12}, {15, 12}});
  scene.layers.push_back(outline);
  display::SceneLayer tri = layer(style(0x00ff00), {});
  tri.triangles.push_back(display::SceneTriangle{db::Rect{8, 0, 12, 4}, db::Diagonal::nw_se, false});  // lower-left half
  scene.layers.push_back(tri);
  display::ResolvedStyle half = style(0xff0000);
  half.a = 0.5F;  // supercolor 2c - 0.8: red 1.2 -> 1, green and blue -0.8 -> 0; alpha 128
  scene.layers.push_back(layer(half, {db::Rect{12, 8, 16, 10}}));
  const Png png = decode(png_of(scene, options(16, 16)));
  CHECK(png.rgb(0, 0) == 0xffffff);
  CHECK(png.rgb(8, 8) == 0xffffff);
  CHECK(png.rgb(1, 0) == 0x000000);
  CHECK(png.rgb(0, 1) == 0x000000);
  CHECK(png.rgb(1, 12) == 0x0000ff);  // pixels 1-4 of the dash
  CHECK(png.rgb(4, 12) == 0x0000ff);
  CHECK(png.rgb(5, 12) == 0x000000);  // pixels 5-8 off
  CHECK(png.rgb(9, 12) == 0x0000ff);
  CHECK(png.rgb(8, 0) == 0x00ff00);   // lower-left triangle of [8,12) x [0,4)
  CHECK(png.rgb(9, 1) == 0x00ff00);   // below the diagonal x + y = 12
  CHECK(png.rgb(9, 2) == 0x00ff00);   // centre (9.5, 2.5) on the diagonal: included
  CHECK(png.rgb(11, 3) == 0x000000);  // the upper-right half
  CHECK(png.rgb(13, 9) == 0x800000);  // (255·128 + 0·127 + 127) / 255 = 128
}

TEST_CASE("PNG export with a transparent background is RGBA", kTag) {
  display::LayoutScene scene;
  scene.layers.push_back(layer(style(0xff0000), {db::Rect{0, 0, 1, 1}}));
  display::ExportOptions o = options(2, 1);
  o.transparent_background = true;
  const Png png = decode(png_of(scene, o));
  REQUIRE(png.channels == 4);
  CHECK(png.pixels == std::vector<unsigned char>{0xff, 0, 0, 0xff, 0, 0, 0, 0});
}

TEST_CASE("PNG export draws font label glyphs from their outlines", kTag) {
  display::LayoutScene scene;
  display::SceneLabel label;
  label.text = "I";
  label.font_label = true;
  label.size = 64;  // 8 units high: 8 pixels at one unit per pixel
  label.style = style(0xffff00, display::kStyleLabels);
  label.rect = db::Rect{0, 0, 0, 0};
  label.outline_polygons = {{{2.0, 1.0}, {4.0, 1.0}, {4.0, 7.0}, {2.0, 7.0}}};  // a bar
  scene.labels.push_back(label);
  const Png png = decode(png_of(scene, options(8, 8)));
  CHECK(png.rgb(2, 1) == 0xffff00);
  CHECK(png.rgb(3, 6) == 0xffff00);
  CHECK(png.rgb(4, 3) == 0x000000);  // the bar covers pixel centres 2.5 and 3.5
  CHECK(png.rgb(2, 7) == 0x000000);
  label.size = 32;  // 4 pixels: under the 5-pixel glyph threshold
  scene.labels[0] = label;
  CHECK(decode(png_of(scene, options(8, 8))).rgb(2, 1) == 0x000000);
}

TEST_CASE("PNG export is byte-identical across runs and platforms", kTag) {
  const std::string a = png_of(metal1_scene(), options(64, 48));
  const std::string b = png_of(metal1_scene(), options(64, 48));
  CHECK(a == b);
  std::ofstream(out_dir() / "metal1_64x48.png", std::ios::binary) << a;
  // No rotated label: the same bytes on all three platforms (ci.yml).
  std::ifstream in(std::string{HEFESTO_TEST_DATA_DIR} + "/metal1_64x48.png", std::ios::binary);
  REQUIRE(in.good());
  const std::string expected{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  CHECK(a == expected);
}
