// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PNM writer (capability plot-output "PNM rasterisation and file
// format", "Platform mechanism of plot output", "Plot output safety and
// limits", "Technology plot section structure"; openspec/changes/
// m10-plot-route tasks.md 7.1, 7.2): plot::write_pnm on hand-built cells and
// the strip plan of plot/pnm/raster.hpp. The message texts are Magic
// 8.3.694's (plot/plotPNM.c).
//
// Owner: PNM.

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
#include <algorithm>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/plot/pnm/pnm.hpp"
#include "hefesto/tech/loader.hpp"
#include "hefesto/tech/technology.hpp"
#include "plot/pnm/raster.hpp"

namespace db = hefesto::db;
namespace diag = hefesto::diag;
namespace plot = hefesto::plot;
namespace pnm = hefesto::plot::pnm_detail;
namespace tech = hefesto::tech;

#define PNM_REQ "[cap:plot-output][req:PNM rasterisation and file format]"
#define SAFETY_REQ "[cap:plot-output][req:Plot output safety and limits]"
#define PLATFORM_REQ "[cap:plot-output][req:Platform mechanism of plot output]"
#define SECTION_REQ "[cap:plot-output][req:Technology plot section structure]"

namespace {

constexpr std::string_view kHead = R"(tech
    format 35
    pnmtest
end
planes
    active,a
    metal1,m1
    metal2,m2
end
types
    active  polysilicon,poly
    metal1  metal1,m1
    metal2  metal2,m2
    metal1  m2contact,m2c
end
contact
    m2c  metal1 metal2
end
styles
    styletype mos
    poly 1
    metal1 20
    metal2 21
    m2c 20
    m2c 21
    m2c 32
end
compose
end
connect
end
cifoutput
end
cifinput
end
drc
end
extract
end
)";

std::shared_ptr<const tech::Technology> load(std::string_view plot_section) {
  std::string text{kHead};
  text += plot_section;
  hefesto::platform::MemoryFileSystem fs;
  diag::CollectingSink sink;
  auto loaded = tech::load_technology_text(text, "/t/pnm.tech", fs, tech::LoadOptions{}, sink);
  REQUIRE(loaded.ok());
  return loaded.value();
}

tech::TileType type_of(const tech::Technology& t, std::string_view name) {
  const auto found = t.find_type(name);
  REQUIRE(found.ok());
  return *found.id;
}

constexpr plot::Rgb kMetal1{10, 20, 30};
constexpr plot::Rgb kPoly{200, 100, 50};
constexpr plot::Rgb kContact{60, 160, 90};

/// PlotTech with explicit colours for poly, metal1 and m2contact.
plot::PlotTech colours(const tech::Technology& t) {
  plot::PlotTech p;
  p.has_section = true;
  p.pnm_paint.resize(t.user_type_end());
  p.pnm_paint[type_of(t, "metal1")] = plot::PnmPaint{1, kMetal1};
  p.pnm_paint[type_of(t, "poly")] = plot::PnmPaint{1, kPoly};
  p.pnm_paint[type_of(t, "m2contact")] = plot::PnmPaint{1, kContact};
  return p;
}

struct Fixture {
  explicit Fixture(std::shared_ptr<const tech::Technology> technology = load(""))
      : t(std::move(technology)), cell("top", t->plane_count()) {}

  std::shared_ptr<const tech::Technology> t;
  db::CellDef cell;
  plot::Params params;
  plot::PlotContext context;
  diag::CollectingSink sink;
  bool null_display = false;  // PnmScene::null_display (Q-MISC-108)

  void paint(const db::Rect& r, std::string_view type) {
    REQUIRE(db::paint(cell, *t, r, type_of(*t, type)).ok());
    db::recompute_bbox(cell);
  }

  [[nodiscard]] plot::Region region(const db::Rect& area) const {
    plot::Region r;
    r.root = &cell;
    r.area = area;
    for (std::size_t type = 1; type < t->type_count(); ++type) {
      r.layers.set(static_cast<tech::TileType>(type));
    }
    return r;
  }

  diag::Outcome<plot::PnmInfo> write(const db::Rect& area, int width, std::ostream& out,
                                     const plot::PlotTech* tech_override = nullptr) {
    plot::PnmScene scene;
    scene.technology = t.get();
    scene.null_display = null_display;
    context.sink = &sink;
    const plot::PlotTech paint = tech_override != nullptr ? *tech_override : colours(*t);
    return plot::write_pnm(region(area), paint, params, context, width, out, scene);
  }

  [[nodiscard]] std::vector<std::string> texts(std::string_view code) const {
    std::vector<std::string> out;
    for (const diag::Diagnostic& d : sink.snapshot()) {
      if (d.code == code) {
        out.push_back(d.text);
      }
    }
    return out;
  }
};

/// The P6 image: width, height and pixels (top row first).
struct Image {
  int width = 0;
  int height = 0;
  std::string pixels;

  [[nodiscard]] plot::Rgb at(int x, int y) const {
    const auto i = static_cast<std::size_t>(3 * (y * width + x));
    return plot::Rgb{static_cast<std::uint8_t>(pixels[i]), static_cast<std::uint8_t>(pixels[i + 1]),
                     static_cast<std::uint8_t>(pixels[i + 2])};
  }
};

Image parse(const std::string& file) {
  std::istringstream in(file);
  std::string magic;
  int maxval = 0;
  Image image;
  in >> magic >> image.width >> image.height >> maxval;
  REQUIRE(magic == "P6");
  REQUIRE(maxval == 255);
  in.get();
  image.pixels.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  REQUIRE(image.pixels.size() == static_cast<std::size_t>(3 * image.width * image.height));
  return image;
}

bool same(plot::Rgb a, plot::Rgb b) {
  return a.r == b.r && a.g == b.g && a.b == b.b;
}

constexpr plot::Rgb kWhite{255, 255, 255};

}  // namespace

// ----------------------------------------------------------------- 7.1

TEST_CASE("the committed Lanczos table against this platform's sin", PNM_REQ) {
  // Q-MISC-54: the table comes from the capture image's glibc; this platform
  // may differ in the last bit. Report, do not fail.
  const auto table = pnm::lanczos_table();
  CHECK(table[0] == 1.0F);
  int differ = 0;
  float worst = 0.0F;
  for (int i = 0; i <= pnm::kKernelSize; ++i) {
    const float mine = pnm::lanczos_kernel_platform(i, pnm::kKernelSize);
    const float diff = std::fabs(mine - table[static_cast<std::size_t>(i)]);
    if (diff != 0.0F) {
      ++differ;
      worst = std::max(worst, diff);
    }
    CHECK(diff <= 1e-6F);  // a last-bit difference at most, never another value
  }
  WARN("Lanczos entries differing from this platform's sin: " << differ << " of 1025 (largest " << worst << ")");
  CHECK(table[pnm::kKernelSize] < 1e-6F);  // sinc(1) = 0
}

// ----------------------------------------------------------------- 7.2

TEST_CASE("one pixel per unit", PNM_REQ) {
  Fixture f;
  f.paint({0, 0, 10, 10}, "metal1");
  f.paint({90, 90, 100, 100}, "metal1");
  std::ostringstream out;
  const auto info = f.write({0, 0, 100, 100}, 100, out);
  REQUIRE(info.ok());
  CHECK(info.value().written);
  CHECK(out.str().starts_with("P6\n100 100\n255\n"));
  const Image image = parse(out.str());
  CHECK(same(image.at(0, 0), kWhite));
  CHECK(same(image.at(99, 0), kMetal1));  // blended over white: the colour itself
  CHECK(same(image.at(0, 99), kMetal1));
  CHECK(same(image.at(50, 50), kWhite));
  CHECK(f.texts("PLOT-PNM-008") == std::vector<std::string>{"PNM image dimensions: 100 x 100"});
}

TEST_CASE("antialiasing triggered by fractional scale", PNM_REQ) {
  const pnm::Scale s = pnm::pnm_scale(100, 50);
  CHECK(s.scale == 2.0F);
  CHECK(s.over_2 == 1);
  CHECK(pnm::pnm_scale(100, 100).over_2 == 0);  // 1/scale = 1 is an integer
  CHECK(pnm::pnm_scale(100, 33).over_2 == 2);   // scale > 2
  Fixture f;
  f.paint({0, 0, 100, 100}, "metal1");
  std::ostringstream out;
  const auto info = f.write({0, 0, 100, 100}, 50, out);
  REQUIRE(info.ok());
  CHECK(info.value().width == 50);
  const Image image = parse(out.str());
  CHECK(image.width == 50);
  CHECK(same(image.at(25, 25), kMetal1));  // inside the paint the kernel averages one colour
}

TEST_CASE("an area with no plotted paint writes nothing", PNM_REQ) {
  Fixture f;
  f.paint({0, 0, 10, 10}, "metal1");
  std::ostringstream out;
  const auto info = f.write({50, 50, 100, 100}, 100, out);
  REQUIRE(info.ok());
  CHECK_FALSE(info.value().written);
  CHECK(out.str().empty());
  CHECK(f.texts("PLOT-PNM-006") == std::vector<std::string>{"Empty region, no plot"});
}

TEST_CASE("a width of zero or less is refused", PNM_REQ) {
  Fixture f;
  f.paint({0, 0, 10, 10}, "metal1");
  std::ostringstream out;
  const auto info = f.write({0, 0, 10, 10}, 0, out);
  REQUIRE_FALSE(info.ok());
  CHECK(info.error().code == "PLOT-PNM-004");
  CHECK(info.error().text == "PNM module given negative pixel width; cannot plot");
  CHECK(out.str().empty());
}

TEST_CASE("a plot section whose files failed to load refuses PNM plots", PNM_REQ) {
  Fixture f;
  f.paint({0, 0, 10, 10}, "metal1");
  plot::PlotTech failed = colours(*f.t);
  failed.init_failed = true;
  std::ostringstream out;
  const auto info = f.write({0, 0, 10, 10}, 10, out, &failed);
  REQUIRE_FALSE(info.ok());
  CHECK(info.error().code == "PLOT-PNM-005");
  CHECK(info.error().text == "PNM module initialization had failed; cannot plot");
}

TEST_CASE("labels and subcells are not drawn; the bounding box is clipped to the area", PNM_REQ) {
  Fixture f;
  f.paint({0, 0, 40, 10}, "metal1");
  std::ostringstream out;
  const auto info = f.write({0, 0, 20, 10}, 20, out);
  REQUIRE(info.ok());
  CHECK(info.value().width == 20);
  CHECK(info.value().height == 10);
}

TEST_CASE("each tile blends into the strip, contacts once", PNM_REQ) {
  Fixture f;
  f.paint({0, 0, 10, 10}, "m2contact");  // images on metal1 and metal2
  f.paint({20, 0, 30, 10}, "metal1");
  f.paint({20, 0, 30, 10}, "poly");
  std::ostringstream out;
  REQUIRE(f.write({0, 0, 30, 10}, 30, out).ok());
  const Image image = parse(out.str());
  // Blended once over white, a colour is unchanged; twice it would not be.
  CHECK(same(image.at(5, 5), kContact));
  // poly (active plane) then metal1: blend(blend(white, poly), metal1).
  const plot::Rgb under{kPoly};
  const auto channel = [](std::uint8_t put, std::uint8_t have) {
    const int v = put - 127 + have / 2;
    return static_cast<std::uint8_t>(v < 0 ? 0 : v);
  };
  const plot::Rgb both{channel(kMetal1.r, under.r), channel(kMetal1.g, under.g), channel(kMetal1.b, under.b)};
  CHECK(same(image.at(25, 5), both));
}

TEST_CASE("split tiles fill the pixels of Magic's triangle rule", PNM_REQ) {
  Fixture f;
  // The lower-left triangle of (0,0)-(10,10).
  REQUIRE(db::paint_triangle(f.cell, *f.t, {0, 0, 10, 10}, db::Diagonal::nw_se, false, type_of(*f.t, "metal1")).ok());
  db::recompute_bbox(f.cell);
  std::ostringstream out;
  REQUIRE(f.write({0, 0, 10, 10}, 10, out).ok());
  const Image image = parse(out.str());
  REQUIRE(image.width == 10);
  REQUIRE(image.height == 10);
  // Output row j shows raster row 9 - j; Magic fills x <= 10 - y there
  // (one pixel past the diagonal), so row j has min(j + 2, 10) pixels.
  for (int j = 0; j < 10; ++j) {
    for (int x = 0; x < 10; ++x) {
      INFO("row " << j << " column " << x);
      CHECK(same(image.at(x, j), x < std::min(j + 2, 10) ? kMetal1 : kWhite));
    }
  }
}

TEST_CASE("the image is written top row first in P6 format", PNM_REQ) {
  Fixture f;
  f.paint({0, 5, 10, 10}, "metal1");  // the upper half
  f.paint({0, 0, 1, 1}, "poly");      // the lower-left unit (the paint box is 10 x 10)
  std::ostringstream out;
  REQUIRE(f.write({0, 0, 10, 10}, 10, out).ok());
  REQUIRE(out.str().starts_with("P6\n10 10\n255\n"));
  const Image image = parse(out.str());
  CHECK(same(image.at(0, 0), kMetal1));
  CHECK(same(image.at(0, 9), kPoly));
  CHECK(same(image.at(5, 9), kWhite));
}

TEST_CASE("forced downsampling prints Magic's three lines", PNM_REQ) {
  Fixture f;
  f.paint({0, 0, 600, 2000}, "metal1");
  f.params.pnm_maxmem = 64;
  std::ostringstream out;
  const auto info = f.write({0, 0, 600, 2000}, 60, out);
  REQUIRE(info.ok());
  CHECK(info.value().downsample > 0);
  const std::vector<std::string> lines = f.texts("PLOT-PNM-007");
  REQUIRE(lines.size() == 3);
  CHECK(lines[0] == std::to_string(info.value().downsample) + "X downsampling forced by memory size requirements.");
  CHECK(lines[1].starts_with("Current: 64 KB; Required for non-downsampled image: "));
  CHECK(lines[2] == "Use \"plot parameter pnmmaxmem\" to increase allocation.");
  // Q-MISC-47 (replicate): (int)(1023 + need / 1024) / 4^pnmdownsample.
  const pnm::Plan plan = pnm::make_plan({0, 0, 600, 2000}, 60, 64, 0);
  CHECK(lines[1].ends_with(": " + std::to_string(plan.required_kb) + " KB"));
}

TEST_CASE("progress is reported every 10 strips", PNM_REQ) {
  Fixture f;
  f.paint({0, 0, 400, 400}, "metal1");
  f.params.pnm_maxmem = 1;  // a few rows per strip
  std::vector<std::string> progress;
  f.context.progress = [&progress](const std::string& line) { progress.push_back(line); };
  std::ostringstream out;
  REQUIRE(f.write({0, 0, 400, 400}, 400, out).ok());
  const pnm::Plan plan = pnm::make_plan({0, 0, 400, 400}, 400, 1, 0);
  const auto strips = (plan.im_y + plan.y_pixels - 1) / plan.y_pixels;
  REQUIRE(strips >= 10);
  CHECK(progress.size() == static_cast<std::size_t>(strips / 10));
  CHECK(progress.front().ends_with("% done"));
}

// ------------------------------------------------------- safety and limits

TEST_CASE("an interrupted PNM plot reports Magic's message and is not written", SAFETY_REQ) {
  Fixture f;
  f.paint({0, 0, 100, 100}, "metal1");
  std::atomic<bool> cancel{true};
  f.context.cancel = &cancel;
  std::ostringstream out;
  const auto info = f.write({0, 0, 100, 100}, 100, out);
  REQUIRE(info.ok());
  CHECK(info.value().interrupted);
  CHECK_FALSE(info.value().written);
  CHECK(f.texts("PLOT-PNM-009") == std::vector<std::string>{" *** interrupted ***"});
}

TEST_CASE("an image wider than 65535 pixels is refused", SAFETY_REQ) {
  Fixture f;
  f.paint({0, 0, 100, 100}, "metal1");
  std::ostringstream out;
  const auto info = f.write({0, 0, 100, 100}, 70000, out);
  REQUIRE_FALSE(info.ok());
  CHECK(info.error().code == "PLOT-PNM-003");
  CHECK(out.str().empty());
}

TEST_CASE("downsampling stops at 2^15", SAFETY_REQ) {
  // Q-MISC-49: Magic shifts by 2k with no bound.
  const pnm::Plan plan = pnm::make_plan({0, 0, 1000000000, 10}, 1, 1, 0);
  CHECK(plan.error == pnm::PlanError::downsample_cap);
  CHECK(pnm::make_plan({0, 0, 100, 100}, 100, 1024, 16).error == pnm::PlanError::downsample_cap);
  Fixture f;
  f.paint({0, 0, 100, 100}, "metal1");
  f.params.pnm_downsample = 16;
  std::ostringstream out;
  const auto info = f.write({0, 0, 100, 100}, 100, out);
  REQUIRE_FALSE(info.ok());
  CHECK(info.error().code == "PLOT-PNM-002");
  CHECK(out.str().empty());
}

TEST_CASE("regression: a strip smaller than the antialiasing halo still advances", SAFETY_REQ) {
  // Q-MISC-49: pnmmaxmem 1 KB and scale_over_2 = 40. Magic's row count per
  // strip is negative here and its strip loop never ends.
  const pnm::Plan plan = pnm::make_plan({0, 0, 160000, 800}, 2000, 1, 0);
  REQUIRE(plan.error == pnm::PlanError::none);
  CHECK(plan.s.over_2 == 40);
  CHECK(plan.y_pixels >= 1);
  CHECK(plan.tile_ydelta >= 1);
  CHECK(plan.tile_ysize >= 2 * plan.s.over_2 + 1);
  Fixture f;
  f.paint({0, 0, 160000, 800}, "metal1");
  f.params.pnm_maxmem = 1;
  std::ostringstream out;
  const auto info = f.write({0, 0, 160000, 800}, 2000, out);
  REQUIRE(info.ok());
  CHECK(info.value().written);
  CHECK(info.value().width == 2000);
  CHECK(info.value().height == 10);
}

TEST_CASE("regression: a zoomed-in plot with tiny memory keeps a strip of at least one unit", SAFETY_REQ) {
  // scale 0.5: one output row is half a unit; Q-MISC-49's minimum strip.
  const pnm::Plan plan = pnm::make_plan({0, 0, 30000, 100}, 60000, 1, 0);
  REQUIRE(plan.error == pnm::PlanError::none);
  CHECK(plan.tile_ydelta >= 1);
  CHECK(plan.tile_ysize >= 2 * plan.s.over_2 + 1);
}

TEST_CASE("memory sizes are 64-bit", SAFETY_REQ) {
  // pnmmaxmem 4 GiB: Magic's int `PlotPNMmaxmem * 1024` overflows.
  const pnm::Plan plan = pnm::make_plan({0, 0, 1000, 1000}, 1000, 4194304, 0);
  REQUIRE(plan.error == pnm::PlanError::none);
  CHECK(plan.downsample == 0);
  CHECK(plan.tile_ysize == 1000);  // the whole plot in one strip
}

// --------------------------------------------- no plot section, defaults

TEST_CASE("regression: plot pnm with no plot section warns and plots the default colours", SECTION_REQ) {
  // MISC-PLOT-11: Magic 8.3.694 ended this run with SIGSEGV (exit 139);
  // Hefesto writes the image in both magic-compat settings (Q-MISC-105).
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    Fixture f;
    f.context.magic_compat = compat;
    f.paint({0, 0, 10, 10}, "metal1");
    const plot::PlotTech none;  // the technology has no plot section
    REQUIRE_FALSE(none.has_section);
    std::ostringstream out;
    const auto info = f.write({0, 0, 10, 10}, 10, out, &none);
    REQUIRE(info.ok());
    CHECK(info.value().written);
    CHECK(f.texts("PLOT-PNM-001") == std::vector<std::string>{"Warning:  No plot section in techfile, using defaults."});
    // The same image as a plot section with `style pnm` and `default`.
    Fixture g(load("plot\n    style pnm\n        default\nend\n"));
    g.paint({0, 0, 10, 10}, "metal1");
    std::ostringstream expected;
    REQUIRE(g.write({0, 0, 10, 10}, 10, expected, &g.t->plot()).ok());
    CHECK(out.str() == expected.str());
  }
}

TEST_CASE("default PNM colours come from the bundled 7bit display files", PLATFORM_REQ) {
  // The iPad scenario: no display style set and no Magic installation.
  Fixture f;
  f.paint({0, 0, 10, 10}, "metal1");
  const plot::PlotTech none;
  std::ostringstream out;
  REQUIRE(f.write({0, 0, 10, 10}, 10, out, &none).ok());
  const Image image = parse(out.str());
  CHECK_FALSE(same(image.at(5, 5), kWhite));  // metal1 has a 7bit display style
}

// ------------------------------------------ null display (Q-MISC-108)

TEST_CASE("headless magic-compat ON: display-derived PNM colours paint nothing", PLATFORM_REQ) {
  // Magic's null display (-dnull) has bit-plane mask 0, so every display
  // style's write mask is 0 and a `default` plot is the background only,
  // as every MISC-PLOT PNM capture is.
  Fixture f(load("plot\n    style pnm\n        default\nend\n"));
  f.null_display = true;
  f.context.magic_compat = true;
  f.paint({0, 0, 10, 10}, "metal1");
  std::ostringstream out;
  REQUIRE(f.write({0, 0, 10, 10}, 10, out, &f.t->plot()).ok());
  const Image image = parse(out.str());
  CHECK(image.width == 10);
  CHECK(same(image.at(5, 5), kWhite));
}

TEST_CASE("headless magic-compat OFF: display-derived PNM colours paint the 7bit colours", PLATFORM_REQ) {
  Fixture f(load("plot\n    style pnm\n        default\nend\n"));
  f.null_display = true;
  f.context.magic_compat = false;
  f.paint({0, 0, 10, 10}, "metal1");
  std::ostringstream out;
  REQUIRE(f.write({0, 0, 10, 10}, 10, out, &f.t->plot()).ok());
  CHECK_FALSE(same(parse(out.str()).at(5, 5), kWhite));
}

TEST_CASE("headless magic-compat ON: masks from a dstyle file still paint", PLATFORM_REQ) {
  Fixture f;
  f.null_display = true;
  plot::PlotTech p = colours(*f.t);
  p.pnm_paint[type_of(*f.t, "metal1")].null_display_wmask = 1;  // `draw metal1 <style>` after `dstyle`
  f.paint({0, 0, 10, 10}, "metal1");
  f.paint({20, 0, 30, 10}, "poly");
  std::ostringstream out;
  REQUIRE(f.write({0, 0, 30, 10}, 30, out, &p).ok());
  const Image image = parse(out.str());
  CHECK(same(image.at(5, 5), kMetal1));
  CHECK(same(image.at(25, 5), kWhite));  // poly's mask came from a display style
}

// ------------------------- the DRC and hint planes (Q-MISC-136, -137)

namespace {

/// A `checkpaint` area in the cell's DRC check plane (what drc::check_this
/// leaves after an edit: the changed area grown by the DRC halo).
void mark_check(Fixture& f, const db::Rect& r) {
  const db::PaintRow row = db::paint_row(*f.t, tech::kPlaneDrcCheck, tech::kCheckPaint);
  REQUIRE(f.cell.plane(tech::kPlaneDrcCheck).paint(r, row).ok());
}

}  // namespace

TEST_CASE("regression: magic-compat ON sizes a PNM plot over the DRC check area too", PNM_REQ) {
  // Q-MISC-136 (MISC-PLOT-21): Magic's pnmBBOX runs DBTreeSrTiles from
  // PL_PAINTBASE, so a pending `checkpaint` area (an m1 edit grown by the
  // DRC halo) enters the bounding box: 140 x 50 units at 100 pixels give
  // 100 x 35 (scale 1.4), where the paint alone gives 100 x 10. The check
  // area is never drawn (checkpaint has no write mask).
  Fixture f;
  f.context.magic_compat = true;
  f.paint({0, 0, 100, 10}, "metal1");
  mark_check(f, {-20, -20, 120, 30});
  std::ostringstream out;
  const auto info = f.write({-50, -50, 150, 60}, 100, out);
  REQUIRE(info.ok());
  CHECK(info.value().width == 100);
  CHECK(info.value().height == 35);
  CHECK(out.str().starts_with("P6\n100 35\n255\n"));
  const Image image = parse(out.str());
  CHECK(same(image.at(50, 3), kWhite));    // the check area above the paint: background
  CHECK(same(image.at(50, 18), kMetal1));  // the m1 bar: y 0..10 is rows 14..21
  CHECK(same(image.at(50, 30), kWhite));
}

TEST_CASE("magic-compat OFF sizes a PNM plot over the plotted paint only", PNM_REQ) {
  // Q-MISC-137: the DRC check plane is the checker's bookkeeping, not part
  // of the layout, so it neither sizes nor enters the image.
  Fixture f;
  f.context.magic_compat = false;
  f.paint({0, 0, 100, 10}, "metal1");
  mark_check(f, {-20, -20, 120, 30});
  std::ostringstream out;
  const auto info = f.write({-50, -50, 150, 60}, 100, out);
  REQUIRE(info.ok());
  CHECK(info.value().height == 10);
  CHECK(out.str().starts_with("P6\n100 10\n255\n"));
}

TEST_CASE("regression: DRC error tiles are plotted and size a PNM plot in both settings", PNM_REQ) {
  // DBTreeSrUniqueTiles from PL_PAINTBASE paints error_p on its home plane
  // with its PNM colour (error_waffle's in a `default` style).
  constexpr plot::Rgb kError{240, 10, 10};
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    Fixture f;
    f.context.magic_compat = compat;
    plot::PlotTech p = colours(*f.t);
    p.pnm_paint[tech::kErrorP] = plot::PnmPaint{1, kError};
    f.paint({0, 0, 10, 10}, "metal1");
    const db::PaintRow row = db::paint_row(*f.t, tech::kPlaneDrcError, tech::kErrorP);
    REQUIRE(f.cell.plane(tech::kPlaneDrcError).paint({10, 0, 20, 10}, row).ok());
    std::ostringstream out;
    const auto info = f.write({-50, -50, 100, 100}, 20, out, &p);
    REQUIRE(info.ok());
    CHECK(info.value().height == 10);
    const Image image = parse(out.str());
    CHECK(same(image.at(5, 5), kMetal1));
    CHECK(same(image.at(15, 5), kError));
  }
}
