// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PNM writer against the Magic captures MISC-PLOT-06..10, -18 and -19
// (capability plot-output "PNM rasterisation and file format"; tasks.md
// 7.2). Each case's technology and cell are loaded with the commands its
// script runs, the region comes from plot::resolve_region and the image
// from write_pnm, byte for byte against the captured file.
//
// The captures run Magic with the null display, whose bit-plane mask is 0
// (graphics/grMain.c grBitPlaneMask, grDStyle.c:243): every display style
// Magic loads has write mask 0, so the PNM styles `default` and
// `draw <type>` take write mask 0 and pnmTile paints nothing. Every capture
// is the background only (proposed row Q-MISC-108). The cases here use the
// plot styles the technology loader computes with those masks cleared, as
// that null display gives them; the images then check the header, the size,
// the strips, the background, the downsampling and the antialiasing sums of
// a uniform strip (255 exactly) against Magic.
//
// Owner: PNM.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/plot/cmd/commands.hpp"
#include "hefesto/plot/pnm/pnm.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/ui/line.hpp"
#include "hefesto/view/window.hpp"

namespace plot = hefesto::plot;

#define PNM_REQ "[cap:plot-output][req:PNM rasterisation and file format]"

namespace {

std::string read_file(const std::filesystem::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::ostringstream s;
  s << in.rdbuf();
  return s.str();
}

std::filesystem::path case_dir(std::string_view id) {
  return std::filesystem::path{HEFESTO_SOURCE_DIR} / "tests/golden/MISC/cases" / std::string{id};
}

/// A session that ran the setup lines of a MISC-PLOT case script.
struct CaseSession {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, false, true}};
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  std::unique_ptr<hefesto::cmd::Dispatcher> dispatcher;
  std::filesystem::path input;

  CaseSession(std::string_view id, std::string_view tech) : input(case_dir(id) / "input") {
    REQUIRE(hefesto::cmd::register_all_commands(registry));
    dispatcher = std::make_unique<hefesto::cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    ok("addpath " + input.string());
    ok("tech load " + (input / std::string{tech}).string() + " -noprompt");
    ok("load top");
    ensure_window();
  }

  /// A layout window on `top` when `load` opened none (headless).
  void ensure_window() {
    if (editor.windows.size() != 0) {
      return;
    }
    hefesto::db::CellDef* top = editor.cells.find("top");
    REQUIRE(top != nullptr);
    REQUIRE(editor.windows.open(top, hefesto::view::ScreenRect{0, 0, 511, 483}).ok());
  }

  void ok(const std::string& line) {
    for (const auto& r : hefesto::ui::run_command_line(*dispatcher, line, hefesto::cmd::Origin::script)) {
      INFO(line << " -> " << (r.diagnostics.empty() ? std::string{} : r.diagnostics.back().text));
      REQUIRE(r.ok());
    }
  }

  /// write_pnm of the box area as `plot pnm <file> <width> [layers]` plots it.
  std::string plot(int width, const std::string& layers = {}) {
    plot::PlotRequest request;
    request.format = plot::Format::pnm;
    request.layers = layers;
    request.pnm_width = width;
    auto region = plot::resolve_region(editor, request);
    REQUIRE(region.ok());
    plot::PnmScene scene;
    scene.technology = editor.technology.get();
    scene.styles.files = &services.view().files;
    scene.styles.search_dirs = {input};
    plot::PlotContext context;
    context.sink = &sink;
    std::ostringstream out;
    // Magic's null display: every display-derived write mask is 0 (Q-MISC-108).
    plot::PlotTech null_display = editor.technology->plot();
    for (plot::PnmPaint& paint : null_display.pnm_paint) {
      paint.wmask = 0;
    }
    const auto info = plot::write_pnm(region.value(), null_display, editor.plot, context, width, out, scene);
    REQUIRE(info.ok());
    return out.str();
  }

  hefesto::diag::CollectingSink sink;
};

/// The first differing byte and the number of differing bytes.
std::pair<std::size_t, std::size_t> compare(const std::string& a, const std::string& b) {
  std::size_t first = 0;
  std::size_t differing = 0;
  for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
    if (a[i] != b[i]) {
      first = differing == 0 ? i : first;
      ++differing;
    }
  }
  return {first, differing};
}

void check_image(const std::string& actual, std::string_view id, std::string_view file) {
  const std::string expected = read_file(case_dir(id) / "expected" / std::string{file});
  REQUIRE_FALSE(expected.empty());
  // Binary text is not printed: the header, the size and the first
  // differing byte describe a mismatch.
  const auto [first, differing] = compare(actual, expected);
  INFO(id << " " << file << ": header " << actual.substr(0, actual.find('\n', 3)) << ", " << actual.size()
          << " bytes (expected " << expected.size() << "), " << differing << " differing, first at " << first);
  CHECK(actual.size() == expected.size());
  CHECK(differing == 0);
}

}  // namespace

TEST_CASE("PNM writer matches MISC-PLOT-06 (pnm default style, one layer)", PNM_REQ) {
  CaseSession s("MISC-PLOT-06", "plottest");
  s.ok("box 0 0 100 100");
  check_image(s.plot(100, "m1"), "MISC-PLOT-06", "out.pnm");
}

TEST_CASE("PNM writer matches MISC-PLOT-07 (antialiasing, scale below and above 1)", PNM_REQ) {
  CaseSession s("MISC-PLOT-07", "plottest");
  s.ok("box 0 0 100 100");
  check_image(s.plot(50), "MISC-PLOT-07", "out50.pnm");
  check_image(s.plot(33), "MISC-PLOT-07", "out33.pnm");
  check_image(s.plot(1000), "MISC-PLOT-07", "out1000.pnm");
}

TEST_CASE("PNM writer matches MISC-PLOT-08 (forced downsampling and strips)", PNM_REQ) {
  CaseSession s("MISC-PLOT-08", "plottest");
  s.ok("box 0 0 600 2000");
  s.ok("plot parameters pnmmaxmem 64");
  check_image(s.plot(60), "MISC-PLOT-08", "big.pnm");
}

TEST_CASE("PNM writer matches MISC-PLOT-09 (draw and map blending)", PNM_REQ) {
  CaseSession s("MISC-PLOT-09", "plotmap");
  s.ok("box 0 0 100 60");
  check_image(s.plot(100), "MISC-PLOT-09", "blend.pnm");
}

TEST_CASE("PNM writer matches MISC-PLOT-10 (split tiles)", PNM_REQ) {
  CaseSession s("MISC-PLOT-10", "plottest");
  s.ok("box 0 0 60 20");
  check_image(s.plot(60), "MISC-PLOT-10", "split.pnm");
}

TEST_CASE("PNM writer matches MISC-PLOT-18 (image of the extension cases)", PNM_REQ) {
  CaseSession s("MISC-PLOT-18", "plottest");
  s.ok("box 0 0 100 100");
  const std::string image = s.plot(100);
  check_image(image, "MISC-PLOT-18", "out.pnm");
  check_image(image, "MISC-PLOT-18", "out2");
  check_image(image, "MISC-PLOT-18", "sub.d__out3");
}

TEST_CASE("PNM writer matches MISC-PLOT-19 (background and downsampling parameters)", PNM_REQ) {
  CaseSession s("MISC-PLOT-19", "plottest");
  s.ok("box 0 0 100 100");
  s.ok("plot parameters pnmbackground 0");
  check_image(s.plot(50), "MISC-PLOT-19", "bg.pnm");
  s.ok("plot parameters pnmdownsample 1");
  check_image(s.plot(50), "MISC-PLOT-19", "ds.pnm");
}
