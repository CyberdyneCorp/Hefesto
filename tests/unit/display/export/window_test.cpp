// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The window export behind `plot svg` (capability plot-output "SVG plot";
// openspec/changes/m10-plot-route task 8.3): a layout window's scene at the
// pixel size of its screen area. The SVG documents are saved where
// check_svg.py parses them.

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/label.hpp"
#include "hefesto/display/export/export.hpp"
#include "hefesto/display/font.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tech/technology.hpp"

namespace display = hefesto::display;
namespace db = hefesto::db;
namespace tech = hefesto::tech;
namespace view = hefesto::view;

namespace {

constexpr auto kTag = "[cap:plot-output][req:SVG plot]";

/// One plane `metal1` with type metal1 drawn in layout style 0 (solid, colour 1 = #010000).
struct Fixture {
  std::shared_ptr<const tech::Technology> tech;
  tech::TileType metal1 = 0;
  tech::PlaneId plane = 0;
  display::StyleSet styles;
  display::FontRegistry fonts;
  db::CellLibrary lib;
  db::CellDef* top = nullptr;

  Fixture() {
    tech::TechnologyBuilder b;
    b.set_name("test");
    plane = b.add_plane("metal1").value();
    metal1 = b.add_type("metal1", "metal1,m1").value();
    auto built = b.finalize();
    REQUIRE(built.ok());
    tech = built.value();
    styles.colors.entries.resize(256);
    styles.colors.entries[1] = {255, 0, 0, ""};
    styles.table.layout_count = 1;
    styles.table.styles.resize(display::kFixedStyleCount + 2);
    auto& s = styles.table.styles[display::kFixedStyleCount];
    s.color = 1;
    s.mask = 127;
    s.long_name = "metal1";
    styles.table.styles[display::kFixedStyleCount + 1] = s;
    styles.types.styles_of_type.resize(tech->type_count());
    styles.types.styles_of_type[metal1].push_back(display::kFixedStyleCount);
    top = lib.create("top", tech->plane_count()).value();
    db::PaintRow row{};
    row.fill(metal1);
    REQUIRE(top->plane(plane).paint(db::Rect{0, 0, 40, 30}, row).ok());
    top->set_bboxes({0, 0, 40, 30}, {0, 0, 40, 30});
  }

  view::WindowManager windows;

  /// A headless window: the default frame (view::kNullScreen) with its chrome.
  [[nodiscard]] view::LayoutWindow& window() {
    auto opened = windows.open_frame(top);
    REQUIRE(opened.ok());
    return *opened.value();
  }

  [[nodiscard]] display::WindowSources sources(bool compat) const {
    return display::WindowSources{tech.get(), &styles, &fonts, compat};
  }
};

std::string save(const std::string& name, const std::string& text) {
  const char* env = std::getenv("HEFESTO_EXPORT_SVG_OUT");  // NOLINT(concurrency-mt-unsafe): no setenv in the tests
  const std::filesystem::path dir = env != nullptr && *env != '\0' ? std::filesystem::path{env} : HEFESTO_EXPORT_SVG_DIR;
  std::filesystem::create_directories(dir);
  std::ofstream(dir / (name + ".svg"), std::ios::binary) << text;
  return text;
}

bool contains(const std::string& s, const std::string& what) { return s.find(what) != std::string::npos; }

}  // namespace

TEST_CASE("A headless window exports at its screen area's size in both magic-compat settings", kTag) {
  Fixture f;
  const view::LayoutWindow& window = f.window();
  // The 512 x 484 frame less the border, caption and scroll bars.
  CHECK(window.mapping().screen == view::ScreenRect{11, 11, 507, 479});
  for (const bool compat : {true, false}) {
    std::ostringstream out;
    REQUIRE(display::export_window_svg(window, f.sources(compat), out).ok());
    const std::string svg = save(compat ? "window_on" : "window_off", out.str());
    CHECK(contains(svg, R"(width="497" height="469" viewBox="0 0 497 469")"));
    CHECK(contains(svg, R"(<path fill="#ff0000")"));
  }
}

TEST_CASE("The window export follows the window's see state", kTag) {
  Fixture f;
  view::LayoutWindow& window = f.window();
  tech::TypeMask none;
  window.set_visible_types(none);
  std::ostringstream out;
  REQUIRE(display::export_window_svg(window, f.sources(false), out).ok());
  const std::string svg = save("window_hidden", out.str());
  CHECK_FALSE(contains(svg, "#ff0000"));
}

TEST_CASE("The window export shows the window's visible area only", kTag) {
  Fixture f;
  view::LayoutWindow& window = f.window();
  window.move_to(db::Rect{1000, 1000, 1040, 1030});  // nothing painted there
  const display::SceneOptions options = display::window_scene_options(window, false);
  CHECK(db::touch(options.area, db::Rect{1000, 1000, 1040, 1030}));
  CHECK_FALSE(db::touch(options.area, db::Rect{0, 0, 40, 30}));
  std::ostringstream out;
  REQUIRE(display::export_window_svg(window, f.sources(false), out).ok());
  CHECK_FALSE(contains(save("window_moved", out.str()), "#ff0000"));
}

TEST_CASE("The window export of an empty window writes nothing", kTag) {
  Fixture f;
  const view::LayoutWindow empty(1, nullptr);
  std::ostringstream out;
  const auto status = display::export_window_svg(empty, f.sources(true), out);
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "DISPLAY-EXPORT-004");
  CHECK(out.str().empty());
  const view::LayoutWindow& window = f.window();
  CHECK(display::export_window_svg(window, display::WindowSources{}, out).error().code == "DISPLAY-EXPORT-004");
}

TEST_CASE("A crafted label extent does not overflow the window's scene area", kTag) {
  Fixture f;
  view::LayoutWindow& window = f.window();
  window.include_label_extent(view::ScreenRect{-2147483647 - 1, -2147483647 - 1, 2147483647, 2147483647});
  const display::SceneOptions options = display::window_scene_options(window, true);
  CHECK(options.label_extent > 0);
  std::ostringstream out;
  CHECK(display::export_window_svg(window, f.sources(true), out).ok());
}

TEST_CASE("The scene gives a font label's rotation, font name and text box to the export",
          "[cap:hefesto-rendering][req:View export to SVG and PNG]") {
  // Q-MISC-110 (a): build_scene fills the SceneLabel fields the SVG text
  // uses; the window export then writes the label's integer angle and font.
  Fixture f;
  auto font = std::make_shared<display::OutlineFont>();
  font->name = "Tiny";
  font->extents = db::Rect{0, 0, 4, 8};
  display::GlyphOutline& bar = font->glyphs[static_cast<std::size_t>('I' - 32)];
  bar.advance = db::Point{4, 0};
  bar.bbox = db::Rect{0, 0, 4, 8};
  bar.contours = {{{1, 0}, {3, 0}, {3, 8}, {1, 8}}};
  f.fonts.fonts.push_back(font);
  db::Label label;
  label.text = "I";
  label.rect = db::Rect{10, 2, 10, 2};
  label.justification = 2;  // GEO_NORTHEAST
  label.font = 0;
  label.size = 64;
  label.rotation = 90;
  f.top->labels().push_back(label);
  const auto scene = display::build_scene(*f.top, *f.tech, f.styles, f.fonts, display::SceneOptions{});
  REQUIRE(scene.ok());
  REQUIRE(scene.value().labels.size() == 1);
  const display::SceneLabel& out = scene.value().labels[0];
  CHECK(out.font_label);
  CHECK(out.rotation == 90);
  CHECK(out.font_name == "Tiny");
  CHECK(out.text_box == db::Rect{0, 0, 32, 64});  // 4 x 8 units in 1/8 units, north-east of the point
  CHECK(out.text_box == display::font_label_geometry(label, *font).text_box);
  view::LayoutWindow& window = f.window();
  std::ostringstream svg;
  REQUIRE(display::export_window_svg(window, f.sources(false), svg).ok());
  CHECK(contains(save("window_font_label", svg.str()), R"(font-family="Tiny, Helvetica, Arial, sans-serif")"));
  CHECK(contains(svg.str(), R"(transform="rotate(-90 )"));
}

TEST_CASE("Null-display styles need a styletype", kTag) {
  Fixture f;  // the test technology names no styletype: nothing to look for
  hefesto::platform::MemoryFileSystem fs;
  CHECK_FALSE(display::null_display_styles(fs, *f.tech, {"/sys"}, true).has_value());
}
