// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `plot` command: option dispatch (Q-MISC-51 (a)), argument checks and
// Magic's texts (plot/plotCmd.c:89-361), the plotted region and layer mask,
// `plot parameters`, and the files it writes (Q-MISC-48, Q-MISC-53,
// Q-MISC-55). Capability plot-output.
//
// Owner: PLOTCMD.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

#include "hefesto/plot/cmd/commands.hpp"
#include "plot_fixture.hpp"

namespace fs = std::filesystem;
namespace plot = hefesto::plot;
using plot::test::Session;
using plot::test::texts;

namespace {

constexpr const char* kHelp =
    "The \"plot\" commands are:\n"
    "    plot postscript file [layers]    generate PostScript file for what's\n"
    "                                     underneath the box\n"
    "    plot pnm file [width [layers]]   generate PNM file for what's\n"
    "\t\t                     underneath the box\n"
    "    plot svg file\t\t     generate SVG file for the whole window\n"
    "    plot parameters [name value]     set or print out plotting parameters\n"
    "    plot help                        print this help information";

/// A session with cell `top` (metal1 at (0,0)-(10,10)) in a window and the
/// box on it.
struct Top : Session {
  hefesto::db::CellDef* top = nullptr;
  Top() {
    top = cell_in_window("top");
    ok("box 0 0 10 10");
    ok("paint m1");
  }
};

}  // namespace

TEST_CASE("plot with no option, and plot help, print the option list",
          "[cap:plot-output][req:Plot command and plotted region]") {
  Session s;
  for (const char* line : {"plot", "plot help", "plot HE"}) {
    const auto r = s.run(line);
    INFO(line);
    CHECK(r.ok());
    CHECK(texts(r, "PLOT-CMD-003") == std::vector<std::string>{kHelp});
  }
}

TEST_CASE("an unknown plot option is reported and the option list printed",
          "[cap:plot-output][req:Plot command and plotted region]") {
  Session s;
  const auto r = s.run("plot foo");
  CHECK_FALSE(r.ok());
  CHECK(texts(r, "PLOT-CMD-003") == std::vector<std::string>{kHelp});
  CHECK(texts(r, "PLOT-CMD-001") == std::vector<std::string>{"\"foo\" isn't a valid plot option."});
  CHECK(texts(s.run("plot p"), "PLOT-CMD-001") ==
        std::vector<std::string>{"\"p\" isn't a valid plot option."});  // postscript, pnm, parameters
}

TEST_CASE("plot versatec is not an option, with magic-compat on or off",
          "[cap:plot-output][req:Plot command and plotted region]") {
  for (const bool compat : {true, false}) {
    Session s;
    s.compat(compat);
    const auto r = s.run("plot versatec");
    CHECK(texts(r, "PLOT-CMD-001") == std::vector<std::string>{"\"versatec\" isn't a valid plot option."});
    CHECK(texts(r, "PLOT-CMD-003") == std::vector<std::string>{kHelp});
  }
}

TEST_CASE("an output option needs a layout window", "[cap:plot-output][req:Plot command and plotted region]") {
  Session s;
  for (const char* line : {"plot postscript a.ps", "plot pnm a", "plot svg a", "plot postscript"}) {
    INFO(line);
    CHECK(texts(s.run(line), "PLOT-CMD-002") ==
          std::vector<std::string>{"The cursor must be over a layout window to plot."});
  }
}

TEST_CASE("plot argument errors use Magic's texts", "[cap:plot-output][req:Plot command and plotted region]") {
  Top s;
  CHECK(texts(s.run("plot postscript"), "PLOT-CMD-001") ==
        std::vector<std::string>{"Wrong number of arguments:\n"
                                 "    plot postscript file [layers]    generate PostScript file for what's\n"
                                 "                                     underneath the box"});
  CHECK(texts(s.run("plot pnm a 1 2 3"), "PLOT-CMD-001") ==
        std::vector<std::string>{"Too many arguments:\n"
                                 "    plot pnm file [width [layers]]   generate PNM file for what's\n"
                                 "\t\t                     underneath the box"});
  CHECK(texts(s.run("plot pnm"), "PLOT-CMD-001").front().starts_with("Too few arguments:\n    plot pnm"));
  CHECK(texts(s.run("plot pnm x abc"), "PLOT-CMD-001") ==
        std::vector<std::string>{"Width should be an integer number of pixels"});
  CHECK(texts(s.run("plot svg"), "PLOT-CMD-001").front().starts_with("Wrong number of arguments:\n    plot svg"));
  CHECK(texts(s.run("plot parameters a"), "PLOT-CMD-001").front().starts_with("Wrong arguments:\n    plot parameters"));
}

TEST_CASE("the plotted area is the box in the window's root cell", "[cap:plot-output][req:Plot command and plotted region]") {
  Top s;
  s.ok("box 2 3 8 9");
  plot::PlotRequest request;
  const auto region = plot::resolve_region(s.editor, request);
  REQUIRE(region.ok());
  CHECK(region.value().root == s.top);
  CHECK(region.value().area == hefesto::db::Rect{2, 3, 8, 9});
  CHECK(region.value().subcells);
  CHECK(region.value().layers.test(*s.editor.technology->find_type("m1").id));
}

TEST_CASE("Box outside the root cell", "[cap:plot-output][req:Plot command and plotted region]") {
  // The box is in another cell: the root cell's bounding box is plotted.
  Top s;
  hefesto::db::CellDef* other = s.editor.cells.create("other", s.editor.technology->plane_count()).value();
  s.editor.box_root = other;
  s.editor.box = hefesto::db::Rect{100, 100, 300, 300};
  const auto region = plot::resolve_region(s.editor, plot::PlotRequest{});
  REQUIRE(region.ok());
  CHECK(region.value().area == hefesto::db::Rect{0, 0, 10, 10});
}

TEST_CASE("a layer list replaces the plotted layers", "[cap:plot-output][req:Plot command and plotted region]") {
  Top s;
  plot::PlotRequest request;
  request.layers = "m2,labels";
  const auto region = plot::resolve_region(s.editor, request);
  REQUIRE(region.ok());
  const auto& t = *s.editor.technology;
  CHECK(region.value().layers.test(*t.find_type("m2").id));
  CHECK_FALSE(region.value().layers.test(*t.find_type("m1").id));
  CHECK(region.value().labels);
  CHECK_FALSE(region.value().subcells);

  const auto bad = s.run("plot postscript " + s.path("bad.ps") + " nosuchlayer");
  CHECK_FALSE(bad.ok());
  CHECK_FALSE(fs::exists(s.dir / "bad.ps"));
}

TEST_CASE("plot postscript writes the named file", "[cap:plot-output][req:Plot command and plotted region]") {
  Top s;
  s.ok("plot postscript " + s.path("a.ps") + " m1");
  const std::string ps = s.file("a.ps");
  CHECK(ps.starts_with("%!PS-Adobe-3.0 EPSF-3.0\n%%BoundingBox: 72 72 540 540\n"));
  CHECK(ps.ends_with("%%Trailer\nMAGICsave restore\n%%EOF\n"));
  CHECK(std::distance(fs::directory_iterator{s.dir}, fs::directory_iterator{}) == 1);
}

TEST_CASE("regression: plot pnm passes the technology to the writer and writes the image",
          "[cap:plot-output][req:Plot command and plotted region]") {
  // `plot pnm` once called write_pnm without its scene, so every plot
  // failed with PLOT-PNM-010 and wrote nothing.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    Top s;
    s.compat(compat);
    const auto r = s.run("plot pnm " + s.path("a.pnm") + " 10 m1");
    CHECK(r.ok());
    CHECK(texts(r, "PLOT-PNM-010").empty());
    CHECK(s.file("a.pnm").starts_with("P6\n10 10\n255\n"));
  }
}

TEST_CASE("Zero-width box", "[cap:plot-output][req:Plot output safety and limits]") {
  for (const bool compat : {true, false}) {
    Top s;
    s.compat(compat);
    s.ok("box 10 0 10 50");
    const auto r = s.run("plot postscript " + s.path("z.ps"));
    CHECK_FALSE(r.ok());
    CHECK(texts(r, "PLOT-PS-001") ==
          std::vector<std::string>{"Nothing to plot: the plotted area has zero width or height."});
    CHECK_FALSE(fs::exists(s.dir / "z.ps"));
    CHECK(fs::is_empty(s.dir));
  }
}

TEST_CASE("plot postscript into a missing directory reports Magic's text",
          "[cap:plot-output][req:PostScript file layout]") {
  Top s;
  const std::string name = s.path("no/such/x.ps");
  const auto r = s.run("plot postscript " + name);
  CHECK(texts(r, "PLOT-CMD-004") == std::vector<std::string>{"Couldn't write PS file \"" + name + "\"."});
}

TEST_CASE("plot postscript keeps an existing file when the plot is refused",
          "[cap:plot-output][req:Plot output safety and limits]") {
  Top s;
  {
    std::ofstream old(s.dir / "keep.ps");
    old << "old";
  }
  s.ok("box 0 0 0 0");
  CHECK_FALSE(s.run("plot postscript " + s.path("keep.ps")).ok());
  CHECK(s.file("keep.ps") == "old");
}

TEST_CASE("plot parameters lists, sets and reports through plot", "[cap:plot-output][req:Plot parameters]") {
  Session s;
  const auto listing = s.run("plot parameters");
  CHECK(listing.ok());
  REQUIRE(texts(listing, "PLOT-CMD-003").size() == 1);
  CHECK(texts(listing, "PLOT-CMD-003").front().starts_with("General plotting parameters are:\n"));
  s.ok("plot parameters ps_labelsize 9");
  CHECK(s.editor.plot.ps_label_size == 9);
  const auto rejected = s.run("plot parameters ps_labelsize 0");
  CHECK(texts(rejected, "PLOT-PARAM-002") ==
        std::vector<std::string>{"PS_labelSize must be an integer greater than zero."});
  CHECK(texts(rejected, "PLOT-CMD-003").empty());  // no listing after a bad value
  CHECK(s.editor.plot.ps_label_size == 9);
  const auto unknown = s.run("plot parameters nosuch 1");
  CHECK(texts(unknown, "PLOT-PARAM-001") == std::vector<std::string>{"\"nosuch\" isn't a valid plot parameter."});
  CHECK(texts(unknown, "PLOT-CMD-003").size() == 1);  // the listing follows
}
