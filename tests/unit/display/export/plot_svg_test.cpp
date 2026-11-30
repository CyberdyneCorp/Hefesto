// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `plot svg` (capability plot-output "SVG plot"; openspec/changes/
// m10-plot-route task 8.3): the window's scene through the view export, the
// extension rule (Q-MISC-55), the atomic file (Q-MISC-53) and magic-compat
// ON as well (Q-MISC-52). The session is the plot command tests' fixture.

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "../../plot/cmd/plot_fixture.hpp"
#include "hefesto/display/export/export.hpp"
#include "hefesto/display/styles.hpp"

namespace fs = std::filesystem;
namespace display = hefesto::display;
namespace view = hefesto::view;
using hefesto::plot::test::Session;
using hefesto::plot::test::texts;

namespace {

constexpr auto kTag = "[cap:plot-output][req:SVG plot]";

/// Layout style 0 draws m1 solid red; no other type has a style.
display::StyleSet m1_styles(const hefesto::tech::Technology& t) {
  display::StyleSet set;
  set.colors.entries.resize(256);
  set.colors.entries[1] = {255, 0, 0, ""};
  set.table.layout_count = 1;
  set.table.styles.resize(display::kFixedStyleCount + 2);
  auto& s = set.table.styles[display::kFixedStyleCount];
  s.color = 1;
  s.mask = 127;
  s.long_name = "m1";
  set.table.styles[display::kFixedStyleCount + 1] = s;
  set.types.styles_of_type.resize(t.type_count());
  set.types.styles_of_type[*t.find_type("m1").id].push_back(display::kFixedStyleCount);
  return set;
}

/// The plot technology with style type `other` instead of `mos`.
std::shared_ptr<const hefesto::tech::Technology> other_styletype_tech() {
  std::string text =
      hefesto::plot::test::read_file(std::string{HEFESTO_SOURCE_DIR} + "/tools/golden/authoring/plottest.tech");
  const auto at = text.find("styletype mos");
  REQUIRE(at != std::string::npos);
  text.replace(at, std::string_view{"styletype mos"}.size(), "styletype other");
  hefesto::platform::MemoryFileSystem files;
  hefesto::diag::CollectingSink sink;
  auto loaded = hefesto::tech::load_technology_text(text, "/t/plottest.tech", files, hefesto::tech::LoadOptions{}, sink);
  REQUIRE(loaded.ok());
  REQUIRE(loaded.value()->styles().style_family == "other");
  return loaded.value();
}

/// Cell `top` (m1 on (0,0)-(10,10)) in a 512 x 484 host-managed window, with display styles.
struct Svg : Session {
  explicit Svg(bool compat, std::shared_ptr<const hefesto::tech::Technology> technology =
                                hefesto::plot::test::plot_tech())
      : Session(std::move(technology)) {
    this->compat(compat);
    editor.styles = m1_styles(*editor.technology);
    cell_in_window("top");
    ok("box 0 0 10 10");
    ok("paint m1");
  }

  [[nodiscard]] std::size_t entries() const {
    return static_cast<std::size_t>(std::distance(fs::directory_iterator{dir}, fs::directory_iterator{}));
  }
};

void save_for_check(const std::string& name, const std::string& text) {
  const char* env = std::getenv("HEFESTO_EXPORT_SVG_OUT");  // NOLINT(concurrency-mt-unsafe): no setenv in the tests
  const fs::path out = env != nullptr && *env != '\0' ? fs::path{env} : fs::path{HEFESTO_EXPORT_SVG_DIR};
  fs::create_directories(out);
  std::ofstream(out / (name + ".svg"), std::ios::binary) << text;
}

bool contains(const std::string& s, const std::string& what) { return s.find(what) != std::string::npos; }

}  // namespace

TEST_CASE("Extension appended", kTag) {
  for (const bool compat : {true, false}) {
    Svg s(compat);
    s.ok("plot svg " + s.path("view"));
    const std::string svg = s.file("view.svg");
    save_for_check(compat ? "plot_svg_on" : "plot_svg_off", svg);
    CHECK(contains(svg, R"(width="512" height="484" viewBox="0 0 512 484")"));
    CHECK(contains(svg, R"(<path fill="#ff0000")"));
    CHECK(s.entries() == 1);  // no temporary file left
    s.ok("plot svg " + s.path("named.svg"));
    CHECK(fs::exists(s.dir / "named.svg"));
    CHECK_FALSE(fs::exists(s.dir / "named.svg.svg"));
  }
}

TEST_CASE("SVG with magic-compat ON in a headless session", kTag) {
  // The default headless frame (view::kNullScreen) with its border, caption
  // and scroll bars: the screen area is 11 11 507 479, 497 x 469 pixels.
  Svg s(true);
  hefesto::db::CellDef* top = s.editor.windows.current()->root();
  REQUIRE(s.editor.windows.close(s.editor.windows.current()->id()).ok());
  REQUIRE(s.editor.windows.open_frame(top).ok());
  REQUIRE(s.editor.windows.current()->mapping().screen == view::ScreenRect{11, 11, 507, 479});
  s.ok("plot svg " + s.path("v"));
  const std::string svg = s.file("v.svg");
  save_for_check("plot_svg_headless", svg);
  CHECK(contains(svg, R"(width="497" height="469" viewBox="0 0 497 469")"));
}

TEST_CASE("SVG extension with a dot in the directory", kTag) {
  for (const bool compat : {true, false}) {
    Svg s(compat);
    fs::create_directories(s.dir / "dir.v2");
    s.ok("plot svg " + s.path("dir.v2/out"));
    // ON: Magic's strchr finds the directory's dot; OFF: only the last component counts.
    CHECK(fs::exists(s.dir / "dir.v2" / "out") == compat);
    CHECK(fs::exists(s.dir / "dir.v2" / "out.svg") == !compat);
  }
}

TEST_CASE("Failed SVG export leaves no file", kTag) {
  for (const bool compat : {true, false}) {
    Svg s(compat, other_styletype_tech());
    std::ofstream(s.dir / "v.svg") << "old";
    s.editor.styles.reset();  // no display styles, none bundled for `other`: the export fails
    const auto r = s.run("plot svg " + s.path("v"));
    REQUIRE_FALSE(r.ok());
    CHECK(r.diagnostics.back().code == "DISPLAY-EXPORT-004");
    CHECK(s.file("v.svg") == "old");
    CHECK(s.entries() == 1);
  }
}

TEST_CASE("SVG without display styles", kTag) {
  // No session styles: the null display's 7bit styles are read where the
  // startup looked, as plot pnm reads them.
  for (const bool compat : {true, false}) {
    Svg s(compat);
    s.editor.styles.reset();
    s.editor.style_dirs = {"/sys"};
    for (const std::string name : {"mos.7bit.dstyle", "mos.7bit.std.cmap"}) {
      const std::string text =
          hefesto::plot::test::read_file(std::string{HEFESTO_SOURCE_DIR} + "/assets/display/" + name);
      REQUIRE_FALSE(text.empty());
      REQUIRE(s.services.files().write_atomic("/sys/" + name, text).ok());
    }
    s.ok("plot svg " + s.path("v"));
    const std::string svg = s.file("v.svg");
    save_for_check(compat ? "plot_svg_7bit_on" : "plot_svg_7bit_off", svg);
    CHECK(contains(svg, "<path fill="));
  }
}

TEST_CASE("SVG without display styles or style files uses the bundled 7bit styles", kTag) {
  // Regression (task 8.3, proposed Q-MISC-120): with no session styles and
  // no mos.7bit.* file reachable, plot svg failed with DISPLAY-EXPORT-004
  // while plot pnm drew with the bundled copies; both now use them.
  for (const bool compat : {true, false}) {
    Svg s(compat);
    s.editor.styles.reset();
    REQUIRE(s.editor.style_dirs.empty());
    s.ok("plot svg " + s.path("bundled"));
    const std::string svg = s.file("bundled.svg");
    save_for_check(compat ? "plot_svg_bundled_on" : "plot_svg_bundled_off", svg);
    CHECK(contains(svg, R"(width="512" height="484" viewBox="0 0 512 484")"));
    CHECK(contains(svg, "<path fill="));  // m1 drawn in its bundled 7bit style
    CHECK(s.entries() == 1);
    // The same document as a session that loaded the bundled set itself.
    Svg t(compat);
    t.editor.styles = display::bundled_7bit_style_set(*t.editor.technology, compat);
    REQUIRE(t.editor.styles.has_value());
    t.ok("plot svg " + t.path("bundled"));
    CHECK(t.file("bundled.svg") == svg);
  }
}

TEST_CASE("SVG without display styles for a styletype with no bundled set", kTag) {
  // Only the `mos` style type is bundled: another one with no file found
  // has no styles, DISPLAY-EXPORT-004, nothing written.
  for (const bool compat : {true, false}) {
    Svg s(compat, other_styletype_tech());
    s.editor.styles.reset();
    const auto missing = s.run("plot svg " + s.path("none"));
    REQUIRE_FALSE(missing.ok());
    CHECK(missing.diagnostics.back().code == "DISPLAY-EXPORT-004");
    CHECK_FALSE(fs::exists(s.dir / "none.svg"));
  }
}

TEST_CASE("SVG file that cannot be created, magic-compat ON", kTag) {
  // Magic's Cairo surface fails silently (proposed Q-MISC-113).
  Svg s(true);
  const auto r = s.run("plot svg " + s.path("missing/v"));
  CHECK(r.ok());
  CHECK(texts(r, "PLOT-CMD-004").empty());
  CHECK(s.entries() == 0);
}

TEST_CASE("SVG file that cannot be created, magic-compat OFF", kTag) {
  Svg s(false);
  const std::string target = s.path("missing/v");
  const auto r = s.run("plot svg " + target);
  REQUIRE_FALSE(r.ok());
  CHECK(texts(r, "PLOT-CMD-004") == std::vector<std::string>{"Couldn't write SVG file \"" + target + "\"."});
  CHECK(s.entries() == 0);
}

TEST_CASE("plot svg is byte-identical across runs", kTag) {
  Svg a(false);
  Svg b(false);
  a.ok("plot svg " + a.path("v"));
  b.ok("plot svg " + b.path("v"));
  CHECK(a.file("v.svg") == b.file("v.svg"));
}
