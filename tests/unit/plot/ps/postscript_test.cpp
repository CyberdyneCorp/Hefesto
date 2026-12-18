// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PostScript writer (capability plot-output "PostScript file layout",
// "PostScript paint output", "PostScript cell outlines", "PostScript
// labels", "PostScript label margins", "Plot behaviour with magic-compat
// off", "Plot output safety and limits", "Platform mechanism of plot
// output"): the spec scenarios through `plot postscript`, the D5 branch
// points plot::ps::emit_outline_rect (Q-MISC-41) and plot::ps::label_overhang
// (Q-MISC-43) in both modes, text escaping (Q-MISC-42), the undefined
// colour check (Q-MISC-50 (3)), the embedded prologue, GrClipTriangle, and
// the proposed rows Q-MISC-100..103.
//
// Owner: PS.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "hefesto/db/hierarchy.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/pdk/sha256.hpp"
#include "hefesto/plot/ps/postscript.hpp"
#include "plot/ps/writer.hpp"
#include "plot_fixture.hpp"

namespace db = hefesto::db;
namespace plot = hefesto::plot;
namespace ps = hefesto::plot::ps;
using plot::test::body;
using plot::test::lines;
using plot::test::Session;

namespace {

/// The SHA-256 of assets/plot/magicps.pro, Magic 8.3.694's magic/magicps.pro
/// at fc5daa9e (recorded in docs/contributing/plot-assets.md).
constexpr const char* kPrologueSha256 = "fff0911bd8f60188036ff1ba19051ced9ba188e1278b1e035d49787fe00372e8";

/// A one-style technology plot section: metal1 in colour 10 with `fill`.
std::string one_style(const std::string& fill, const std::string& layers = "m1") {
  return "plot\n    style postscript\n\t 7 18181818 30303030 60606060 C0C0C0C0 81818181 03030303 06060606 "
         "0C0C0C0C\n\t10   0   0   0 255\n\t" +
         layers + " 10 " + fill + "\nend\n";
}

bool contains(const std::vector<std::string>& v, const std::string& line) {
  return std::find(v.begin(), v.end(), line) != v.end();
}

/// `top` with an unexpanded instance `inv_0` of `inv` (metal1 (0,0)-(30,60))
/// at `offset_x`.
struct WithInstance : Session {
  explicit WithInstance(int offset_x, const std::string& id = "inv_0")
      : Session(plot::test::plot_tech(one_style("S"))) {
    db::CellDef* inv = editor.cells.create("inv", editor.technology->plane_count()).value();
    inv->flags().available = true;
    editor.edit_cell = inv;
    ok("snap internal");
    ok("box 0 0 30 60");
    ok("paint m1");
    db::recompute_bbox(*inv);
    db::CellDef* top = editor.cells.create("top", editor.technology->plane_count()).value();
    top->flags().available = true;
    db::PlaceOptions place;
    place.id = id;
    place.transform = db::translation(offset_x, 0);
    REQUIRE(db::place(*top, *inv, place).ok());
    db::recompute_bbox(*top);
    editor.edit_cell = top;
    REQUIRE(editor.windows.open(top, hefesto::view::ScreenRect{0, 0, 511, 483}).ok());
  }
};

}  // namespace

TEST_CASE("Header of a 10 x 10 plot", "[cap:plot-output][req:PostScript file layout]") {
  Session s;
  s.cell_in_window("top");
  s.ok("box 0 0 10 10");
  s.ok("paint m1");
  s.ok("plot postscript " + s.path("a.ps") + " m1");
  const auto all = lines(s.file("a.ps"));
  REQUIRE(all.size() > 10);
  CHECK(all[1] == "%%BoundingBox: 72 72 540 540");
  CHECK(all[2] == "%%DocumentNeededResources: font /Helvetica font /HelveticaBold");
  CHECK(contains(all, "/f1 { 0.256 /Helvetica sf } def"));
  CHECK(contains(all, "/f2 { 0.256 /HelveticaBold sf } def"));
  CHECK(contains(all, "/f3 { 0.171 /Helvetica sf } def"));
  CHECK(contains(all, "72 72 translate"));
  CHECK(contains(all, "46.800 46.800 scale"));
  CHECK(contains(all, "0 0 10 10 gsave rectclip"));
}

TEST_CASE("No labels gives zero margins", "[cap:plot-output][req:PostScript label margins]") {
  Session s;
  s.cell_in_window("top");
  s.ok("box 0 0 10 10");
  s.ok("paint m1");
  s.ok("box 5 5 5 5");
  s.ok("label vdd north m1");
  s.ok("box 0 0 10 10");
  s.ok("plot postscript " + s.path("n.ps") + " m1");
  const auto all = lines(s.file("n.ps"));
  CHECK(contains(all, "72 72 translate"));
  CHECK_FALSE(contains(all, "f1 0 setgray"));
}

TEST_CASE("Prologue embedded", "[cap:plot-output][req:Platform mechanism of plot output]") {
  hefesto::pdk::Sha256 sha;
  sha.update(ps::prologue());
  CHECK(sha.finish_hex() == kPrologueSha256);
  CHECK(ps::prologue() == plot::test::read_file(std::string{HEFESTO_SOURCE_DIR} + "/assets/plot/magicps.pro"));
  // The prologue Magic copied into the MISC-PLOT-01 capture is the same text.
  const std::string capture = plot::test::read_file(std::string{HEFESTO_SOURCE_DIR} +
                                                    "/tests/golden/MISC/cases/MISC-PLOT-01/expected/a.ps");
  CHECK(capture.find(std::string{ps::prologue()}) != std::string::npos);
}

TEST_CASE("Single solid square with boundary (verify against Magic)", "[cap:plot-output][req:PostScript paint output]") {
  Session s{plot::test::plot_tech(one_style("S"))};
  s.cell_in_window("top");
  s.ok("box 0 0 10 10");
  s.ok("paint m1");
  s.ok("plot postscript " + s.path("sq.ps"));
  CHECK(body(s.file("sq.ps")) ==
        std::vector<std::string>{"col10", "l1", "10 0 0 hl", "10 0 0 vl", "10 0 10 hl", "0 0 10 10 ms", "10 10 0 vl"});
}

TEST_CASE("Box partially left of the area is dropped", "[cap:plot-output][req:PostScript paint output]") {
  Session s{plot::test::plot_tech(one_style("X", "pc"))};
  s.cell_in_window("top");
  s.ok("box -2 0 4 4");
  s.ok("paint pc");
  s.ok("box 0 0 10 10");
  s.ok("plot postscript " + s.path("x.ps"));
  const auto b = body(s.file("x.ps"));
  CHECK(std::none_of(b.begin(), b.end(), [](const std::string& l) { return l.ends_with(" mx"); }));
}

TEST_CASE("an X tile across the left edge is written with magic-compat off",
          "[cap:plot-output][req:Plot behaviour with magic-compat off]") {
  Session s{plot::test::plot_tech(one_style("X", "pc"))};
  s.compat(false);
  s.cell_in_window("top");
  s.ok("box -2 0 4 4");
  s.ok("paint pc");
  s.ok("box 0 0 10 10");
  s.ok("plot postscript " + s.path("x.ps"));
  CHECK(contains(body(s.file("x.ps")), "-2 0 6 4 mx"));
}

TEST_CASE("Cell outline text", "[cap:plot-output][req:PostScript cell outlines]") {
  WithInstance s{0};
  s.ok("box 0 0 100 100");
  s.ok("plot postscript " + s.path("c.ps"));
  const auto b = body(s.file("c.ps"));
  CHECK(contains(b, "l3"));
  CHECK(contains(b, "0 0 30 60 mr"));
  CHECK(contains(b, "f2 (inv) 5 15 40 lb"));
  CHECK(contains(b, "f3 (inv_0) 5 15 20 lb"));
}

TEST_CASE("Cell outline across the left edge with magic-compat off",
          "[cap:plot-output][req:Plot behaviour with magic-compat off]") {
  WithInstance s{-10};
  s.compat(false);
  s.ok("box 0 0 100 100");
  s.ok("plot postscript " + s.path("c.ps"));
  CHECK(contains(body(s.file("c.ps")), "-10 0 30 60 mr"));
}

TEST_CASE("Cell outline across the left edge with magic-compat on",
          "[cap:plot-output][req:Plot behaviour with magic-compat off]") {
  WithInstance s{-10};
  s.ok("box 0 0 100 100");
  s.ok("plot postscript " + s.path("c.ps"));
  const auto b = body(s.file("c.ps"));
  CHECK(std::none_of(b.begin(), b.end(), [](const std::string& l) { return l.ends_with(" mr"); }));
}

TEST_CASE("North-justified point label", "[cap:plot-output][req:PostScript labels]") {
  Session s;
  s.cell_in_window("top");
  s.ok("box 0 0 10 10");
  s.ok("paint m1");
  s.ok("box 5 5 5 5");
  s.ok("label vdd north m1");
  s.ok("box 0 0 10 10");
  s.ok("plot postscript " + s.path("l.ps") + " m1,labels");
  const auto all = lines(s.file("l.ps"));
  CHECK(contains(all, "1 5 5 pl"));
  CHECK(contains(all, "(vdd) 1 5 6 lb"));
  const auto grestore = std::find(all.begin(), all.end(), "grestore");
  REQUIRE(grestore != all.end());
  CHECK(*(grestore + 1) == "f1 0 setgray");
}

TEST_CASE("Parenthesis in a label", "[cap:plot-output][req:PostScript labels]") {
  for (const bool compat : {true, false}) {
    Session s;
    s.compat(compat);
    s.cell_in_window("top");
    s.ok("box 0 0 10 10");
    s.ok("paint m1");
    s.ok("box 5 5 5 5");
    s.ok("label a(1) north m1");
    s.ok("box 0 0 10 10");
    s.ok("plot postscript " + s.path("p.ps") + " m1,labels");
    CHECK(contains(lines(s.file("p.ps")), "(a\\(1\\)) 1 5 6 lb"));
  }
  CHECK(plot::escape_ps_text("a\\b(c)") == "a\\\\b\\(c\\)");
}

TEST_CASE("A label just left of the area is written with a negative anchor",
          "[cap:plot-output][req:PostScript labels]") {
  // The label lines are formatted with std::to_chars (the plot-bench
  // instruction gate): signs and spacing must stay those of `<<`.
  Session s;
  s.cell_in_window("top");
  s.ok("box 0 0 10 10");
  s.ok("paint m1");
  s.ok("box 0 5 0 5");
  s.ok("label w west m1");
  s.ok("box 0 0 10 10");
  s.ok("plot postscript " + s.path("w.ps") + " m1,labels");
  const auto all = lines(s.file("w.ps"));
  CHECK(contains(all, "1 0 5 pl"));
  CHECK(contains(all, "(w) 7 -1 5 lb"));
}

TEST_CASE("Margins away from the origin with magic-compat off",
          "[cap:plot-output][req:Plot behaviour with magic-compat off]") {
  const db::Rect near{0, 0, 100, 100};
  const db::Rect far{1000, 1000, 1100, 1100};
  const ps::LabelAnchor anchor{50, 50, 5};
  ps::Margins a;
  ps::Margins b;
  ps::label_overhang(anchor, 3, near, 4.68F, 1, 12, false, a);
  ps::label_overhang(anchor, 3, far, 4.68F, 1, 12, false, b);
  CHECK(a.nx == b.nx);
  CHECK(a.ny == b.ny);
  CHECK(a.px == b.px);
  CHECK(a.py == b.py);
}

TEST_CASE("Margins away from the origin with magic-compat on",
          "[cap:plot-output][req:Plot behaviour with magic-compat off]") {
  const db::Rect far{1000, 1000, 1100, 1100};
  const ps::LabelAnchor anchor{50, 50, 5};
  ps::Margins m;
  const float s0 = 4.68F;
  ps::label_overhang(anchor, 3, far, s0, 1, 12, true, m);
  // llx = trunc((1000 − 50)/s0) plus half the text width (3 × trunc(12 × 0.7) / 2).
  CHECK(m.nx == static_cast<int>(static_cast<float>(1000 - 50) / s0) + 3 * 8 / 2);
  CHECK(m.ny == static_cast<int>(static_cast<float>(1000 - 50) / s0) + 16 / 2);
  ps::Margins near;
  ps::label_overhang(anchor, 3, db::Rect{0, 0, 100, 100}, s0, 1, 12, true, near);
  CHECK(near.nx != m.nx);
}

TEST_CASE("a style naming an undefined colour is reported once and skipped",
          "[cap:plot-output][req:Plot output safety and limits]") {
  for (const bool compat : {true, false}) {
    Session s{plot::test::plot_tech("plot\n    style postscript\n\tm1 99 S\n\tm2 10 S\n\t10 0 0 0 255\nend\n")};
    s.compat(compat);
    s.cell_in_window("top");
    s.ok("box 0 0 10 10");
    s.ok("paint m1");
    const auto r = s.run("plot postscript " + s.path("u.ps"));
    CHECK(r.ok());
    CHECK(plot::test::texts(r, "PLOT-PS-002") ==
          std::vector<std::string>{"PostScript plot style uses undefined colour 99; the style is skipped."});
    const auto b = body(s.file("u.ps"));
    CHECK_FALSE(contains(b, "col99"));
    CHECK(contains(b, "col10"));
  }
}

TEST_CASE("a technology without a plot section plots without crashing",
          "[cap:plot-output][req:Plot output safety and limits]") {
  // MISC-PLOT-11: Magic 8.3.694 exits with signal 11 here (its PostScript
  // fonts are unset until a plot section is read); fixed in both modes.
  for (const bool compat : {true, false}) {
    Session s{hefesto::tech::builtin_technology()};
    s.compat(compat);
    s.cell_in_window("top");
    s.ok("box 0 0 100 100");
    s.ok("plot postscript " + s.path("x.ps"));
    const std::string out = s.file("x.ps");
    CHECK(out.find("%%DocumentNeededResources: font /Helvetica font /HelveticaBold\n") != std::string::npos);
    CHECK(out.ends_with("%%EOF\n"));
  }
}

TEST_CASE("GrClipTriangle clips a split tile to the area", "[cap:plot-output][req:PostScript paint output]") {
  // The lower-left triangle (TT_DIRECTION, left side) of (0,0)-(10,10).
  const db::TriangleSide sw{db::Diagonal::nw_se, false};
  const ps::Polygon whole = ps::clip_triangle(db::Rect{0, 0, 10, 10}, db::Rect{0, 0, 20, 20}, sw);
  REQUIRE(whole.count == 3);
  CHECK(whole.points[0] == db::Point{0, 10});
  CHECK(whole.points[1] == db::Point{0, 0});
  CHECK(whole.points[2] == db::Point{10, 0});
  // Clipped at x = 5: a quadrangle.
  const ps::Polygon cut = ps::clip_triangle(db::Rect{0, 0, 10, 10}, db::Rect{0, 0, 5, 20}, sw);
  REQUIRE(cut.count == 4);
  CHECK(cut.points[2] == db::Point{5, 0});
  CHECK(cut.points[3] == db::Point{5, 5});
  // Entirely outside: nothing.
  CHECK(ps::clip_triangle(db::Rect{0, 0, 10, 10}, db::Rect{8, 8, 20, 20}, sw).count == 0);
}

TEST_CASE("font names are compared with Magic's pattern match with magic-compat on",
          "[cap:plot-output][req:PostScript file layout]") {
  CHECK(ps::fonts_match("/Helvetica*", "/HelveticaBold", true));
  CHECK(ps::fonts_match("/Helvetica", "/Helvetica", true));
  CHECK_FALSE(ps::fonts_match("/Times", "/Helvetica", true));
}

TEST_CASE("font names are compared as plain text with magic-compat off",
          "[cap:plot-output][req:Plot behaviour with magic-compat off]") {
  CHECK_FALSE(ps::fonts_match("/Helvetica*", "/HelveticaBold", false));
  CHECK(ps::fonts_match("/Helvetica", "/Helvetica", false));
}

TEST_CASE("line ends swap through a float with magic-compat on", "[cap:plot-output][req:PostScript paint output]") {
  int x1 = 0;
  int y1 = 16777217;  // 2^24 + 1: not a float
  int x2 = 0;
  int y2 = 0;
  ps::swap_line_ends(x1, y1, x2, y2, true);
  CHECK(y1 == 0);
  CHECK(y2 == 16777217);
  int a1 = 0;
  int b1 = 0;
  int a2 = 0;
  int b2 = 16777217;
  ps::swap_line_ends(a1, b1, a2, b2, true);
  CHECK(b1 == 16777216);  // rounded to the float grid, as Magic's `float tmp`
}

TEST_CASE("line ends near the int limit swap without overflow with magic-compat on",
          "[cap:plot-output][req:PostScript paint output]") {
  // 2^31 - 12 rounds to the float 2^31, past INT_MAX: converting it back
  // was undefined (UBSan float-cast-overflow); it now saturates.
  int x1 = 2147483636;
  int y1 = 0;
  int x2 = 0;
  int y2 = 2147483636;
  ps::swap_line_ends(x1, y1, x2, y2, true);
  CHECK(y1 == std::numeric_limits<int>::max());
  CHECK(y2 == 0);
  CHECK(x1 == 0);
  CHECK(x2 == 2147483636);
}

TEST_CASE("line ends swap exactly with magic-compat off", "[cap:plot-output][req:Plot behaviour with magic-compat off]") {
  int x1 = 0;
  int y1 = 0;
  int x2 = 0;
  int y2 = 16777217;
  ps::swap_line_ends(x1, y1, x2, y2, false);
  CHECK(y1 == 16777217);
}

TEST_CASE("instance ids are cut at 99 characters with magic-compat on", "[cap:plot-output][req:PostScript cell outlines]") {
  const std::string id(120, 'i');
  WithInstance s{0, id};
  s.ok("box 0 0 100 100");
  s.ok("plot postscript " + s.path("c.ps"));
  CHECK(contains(body(s.file("c.ps")), "f3 (" + std::string(99, 'i') + ") 5 15 20 lb"));
}

TEST_CASE("instance ids are written whole with magic-compat off",
          "[cap:plot-output][req:Plot behaviour with magic-compat off]") {
  const std::string id(120, 'i');
  WithInstance s{0, id};
  s.compat(false);
  s.ok("box 0 0 100 100");
  s.ok("plot postscript " + s.path("c.ps"));
  CHECK(contains(body(s.file("c.ps")), "f3 (" + id + ") 5 15 20 lb"));
}
