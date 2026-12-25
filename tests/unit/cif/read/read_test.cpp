// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// cif::read_text over the read engine (capability cif-format-io "cif read,
// write and flat options", "Read diagnostics", "Calls and
// transformations", "Label user extensions"): the adapter from
// CifReadTarget to mask::ReadEngine.
// Owner: CIF.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "../cif_fixture.hpp"
#include "hefesto/cif/read/read.hpp"
#include "hefesto/pdk/sha256.hpp"

namespace {

using namespace cif_test;  // NOLINT(google-build-using-namespace): the fixture's aliases

cmd::CommandResult read(Fixture& f, const std::string& text) {
  cif::CifReadOptions options;
  options.settings = f.ed.mask.cif;
  options.warnings = f.ed.mask.warnings;
  options.files = &f.fs;
  return cif::read_text(f.ed, text, options);
}

std::vector<std::string> texts(const cmd::CommandResult& r) {
  std::vector<std::string> out;
  for (const auto& d : r.diagnostics) {
    out.push_back(d.text);
  }
  return out;
}

bool has(const std::vector<std::string>& lines, const std::string& text) {
  for (const std::string& l : lines) {
    if (l == text) {
      return true;
    }
  }
  return false;
}

}  // namespace

TEST_CASE("a read without an input style fails", "[cap:cif-format-io][req:cif read, write and flat options]") {
  Fixture f;
  f.ed.mask.input_styles = mask::InputStyleSet{};
  const cmd::CommandResult r = read(f, "E\n");
  CHECK_FALSE(r.ok());
  CHECK(texts(r) == std::vector<std::string>{"Don't know how to read CIF:  nothing in tech file."});
}

TEST_CASE("a CIF read reports the fraction of the text parsed",
          "[cap:mask-hierarchical-generation][req:Progress reporting and interruptibility]") {
  Fixture f;
  f.ed.edit_cell = &f.cell("top");
  std::vector<double> fractions;
  hefesto::mask::Progress progress;
  progress.report = [&fractions](double fraction) { fractions.push_back(fraction); };
  cif::CifReadOptions options;
  options.settings = f.ed.mask.cif;
  options.warnings = f.ed.mask.warnings;
  options.files = &f.fs;
  const cmd::CommandResult r =
      cif::read_text(f.ed, "DS 1 1 1;\n9 leaf;\nL CMF;\nB 40 20 20 10;\nDF;\nC 1;\nE\n", options, &progress);
  REQUIRE(r.ok());
  REQUIRE(fractions.size() >= 3);
  CHECK(std::is_sorted(fractions.begin(), fractions.end()));
  CHECK(fractions.front() >= 0.0);
  CHECK(fractions.back() < 1.0);
}

TEST_CASE("definitions, calls with ids and top-level geometry", "[cap:cif-format-io][req:Calls and transformations]") {
  Fixture f;
  db::CellDef& top = f.cell("top");
  f.ed.edit_cell = &top;
  const cmd::CommandResult r =
      read(f, "DS 1 1 1;\n9 leaf;\nL CMF;\nB 40 20 20 10;\nDF;\n91 u1;\nC 1 R 0 1 T 100 0;\nL CMS;\nB 20 20 10 10;\nE\n");
  REQUIRE(r.ok());
  CHECK(texts(r).front() == "Warning: CIF reading is not undoable!  I hope that's OK.");
  const db::CellDef* leaf = f.ed.cells.find("leaf");
  REQUIRE(leaf != nullptr);
  CHECK(leaf->bbox() == db::Rect{0, 0, 4, 2});
  CHECK(leaf->flags().modified);
  REQUIRE(top.uses().size() == 1);
  const db::CellUse& use = *top.uses().front();
  CHECK(use.id == "u1");
  CHECK(use.transform == db::Transform{0, -1, 10, 1, 0, 0});
  // The top-level box went into the edit cell.
  CHECK(top.bbox().x0 == 0);
  CHECK(top.flags().modified);
  CHECK(f.ed.drc.pending.contains(*leaf));
}

TEST_CASE("labels keep the parser's type and stickiness", "[cap:cif-format-io][req:Label user extensions]") {
  Fixture f;
  db::CellDef& top = f.cell("top");
  f.ed.edit_cell = &top;
  REQUIRE(read(f, "DS 1 1 1;\n9 labs;\nL CMF;\nB 40 20 20 10;\n94 out 20 10 CMF;\n94 free 0 0;\nDF;\nE\n").ok());
  const db::CellDef* labs = f.ed.cells.find("labs");
  REQUIRE(labs != nullptr);
  REQUIRE(labs->labels().size() == 2);
  CHECK(labs->labels()[0].text == "out");
  CHECK(labs->labels()[0].type == f.type("metal1"));
  CHECK(labs->labels()[0].rect == db::Rect{2, 1, 2, 1});
  CHECK(labs->labels()[1].text == "free");
}

TEST_CASE("the engine's grid messages carry the CIF line prefix of the DF that paints them", "[cap:cif-format-io][req:Read diagnostics]") {
  Fixture f;
  db::CellDef& top = f.cell("top");
  f.ed.edit_cell = &top;
  const cmd::CommandResult r = read(f, "DS 1 1 1;\n9 odd;\nL CMF;\n\nB 40 20 25 10;\nDF;\nE\n");
  REQUIRE(r.ok());
  const std::vector<std::string> lines = texts(r);
  for (const std::string& l : lines) {
    UNSCOPED_INFO(l);
  }
  CHECK(has(lines, "Warning at line 6 of CIF file: Input off lambda grid by 1/2; grid redefined."));
  for (const std::string& l : lines) {
    CHECK_FALSE(l.starts_with("Input off lambda grid"));
  }
}

TEST_CASE("a forward call reports the cell as used but not defined", "[cap:cif-format-io][req:Read diagnostics]") {
  Fixture f;
  db::CellDef& top = f.cell("top");
  f.ed.edit_cell = &top;
  const cmd::CommandResult r = read(f, "C 7;\nE\n");
  REQUIRE(r.ok());
  for (const std::string& l : texts(r)) {
    UNSCOPED_INFO(l);
  }
  CHECK(has(texts(r), "Error at line 3 of CIF file: cell 7 was used but not defined."));
  const db::CellDef* seven = f.ed.cells.find("7");
  REQUIRE(seven != nullptr);
  CHECK_FALSE(seven->flags().available);
}

TEST_CASE("cif drccheck no leaves the read cells unmarked", "[cap:cif-format-io][req:cif drccheck option]") {
  Fixture f;
  db::CellDef& top = f.cell("top");
  f.ed.edit_cell = &top;
  f.ed.mask.cif.drccheck = false;
  REQUIRE(read(f, "DS 1 1 1;\n9 leaf;\nL CMF;\nB 40 20 20 10;\nDF;\nE\n").ok());
  const db::CellDef* leaf = f.ed.cells.find("leaf");
  REQUIRE(leaf != nullptr);
  CHECK_FALSE(f.ed.drc.pending.contains(*leaf));
}

namespace {

struct TileText {
  db::Rect area;
  bool split = false;

  friend bool operator==(const TileText&, const TileText&) = default;
};

// The tiles of `type` in `def` in enumeration order (split tiles by bounding
// box), so a test sees the fragmentation, not only the covered area.
std::vector<TileText> tiles_of(const Fixture& f, const db::CellDef& def, std::string_view type_name) {
  const tech::TileType t = f.type(type_name);
  tech::TypeMask m;
  m.set(t);
  std::vector<TileText> out;
  def.plane(*f.ed.technology->home_plane(t)).enumerate(db::whole_plane(), m, [&](const db::TileView& v) {
    out.push_back(TileText{v.area, v.split});
    return true;
  });
  return out;
}

bool any_ends_with(const std::vector<std::string>& lines, std::string_view tail) {
  return std::any_of(lines.begin(), lines.end(), [&](const std::string& l) { return l.ends_with(tail); });
}

}  // namespace

TEST_CASE("a 95 label reports the first corner off the grid in xbot, ybot, xtop, ytop order",
          "[cap:cif-format-io][req:Label user extensions]") {
  // MASK-CF-011: the corners (279.5, 279.5)-(320.5, 320.5) are 559 and 641
  // once the units are halved; Magic converts xbot first (559 % 20 = 19).
  Fixture f;
  db::CellDef& top = f.cell("top");
  f.ed.edit_cell = &top;
  const cmd::CommandResult r = read(f, "DS 1 1 1;\n9 labs;\nL CMF;\nB 400 400 200 200;\n95 e 41 41 300 300;\nDF;\nE\n");
  REQUIRE(r.ok());
  const std::vector<std::string> lines = texts(r);
  for (const std::string& l : lines) {
    UNSCOPED_INFO(l);
  }
  CHECK(any_ends_with(lines, "Input off lambda grid by 19/20; snapped to grid."));
  CHECK_FALSE(any_ends_with(lines, "Input off lambda grid by 1/20; snapped to grid."));
  const db::CellDef* labs = f.ed.cells.find("labs");
  REQUIRE(labs != nullptr);
  REQUIRE(labs->labels().size() == 1);
  CHECK(labs->labels()[0].rect == db::Rect{28, 28, 32, 32});
}

TEST_CASE("a label read on space is moved to the material under it with DBAdjustLabels' message",
          "[cap:mask-input-styles][req:Label placement semantics during read]") {
  Fixture f;
  db::CellDef& top = f.cell("top");
  f.ed.edit_cell = &top;
  const cmd::CommandResult r = read(f, "DS 1 1 1;\n9 labs;\nL CMF;\nB 400 400 200 200;\n94 c 50 50 CZZ;\nDF;\nE\n");
  REQUIRE(r.ok());
  CHECK(has(texts(r), "Moving label \"c\" from space to metal1 in cell labs."));
  const db::CellDef* labs = f.ed.cells.find("labs");
  REQUIRE(labs != nullptr);
  REQUIRE(labs->labels().size() == 1);
  CHECK(labs->labels()[0].type == f.type("metal1"));
}

TEST_CASE("a read triangle keeps the fragmentation of the tile structure it is painted into",
          "[cap:mask-input-styles][req:Painting rule results]") {
  // MASK-CF-009: the L-shape splits the space at y = 200 read units, so the
  // triangle is painted over two tiles (DBNMPaintPlane); cifPaintCurrentFunc
  // paints the pieces into the cell without DBMergeNMTiles.
  Fixture f;
  db::CellDef& top = f.cell("top");
  f.ed.edit_cell = &top;
  REQUIRE(read(f, "DS 1 1 1;\n9 polys;\nL CMF;\nP 0 0 400 0 400 200 0 200;\n"
                  "P 1000 0 1400 0 1400 200 1200 200 1200 400 1000 400;\nP 2000 0 2400 0 2000 400;\nDF;\nC 1;\nE\n")
              .ok());
  const db::CellDef* polys = f.ed.cells.find("polys");
  REQUIRE(polys != nullptr);
  const std::vector<TileText> tiles = tiles_of(f, *polys, "metal1");
  const auto contains = [&](const TileText& t) { return std::find(tiles.begin(), tiles.end(), t) != tiles.end(); };
  CHECK(contains(TileText{{200, 20, 220, 40}, true}));
  CHECK(contains(TileText{{200, 0, 220, 20}, false}));
  CHECK(contains(TileText{{220, 0, 240, 20}, true}));
  CHECK_FALSE(contains(TileText{{200, 0, 240, 40}, true}));
}

TEST_CASE("a polygon that closes to fewer than four edges is a CIF read error",
          "[cap:cif-format-io][req:Polygon command]") {
  Fixture f;
  db::CellDef& top = f.cell("top");
  f.ed.edit_cell = &top;
  const cmd::CommandResult r = read(f, "DS 1 1 1;\n9 p;\nL CMF;\nP 0 0 100 0;\nB 40 20 20 10;\nDF;\nE\n");
  REQUIRE(r.ok());
  const std::vector<std::string> lines = texts(r);
  for (const std::string& l : lines) {
    UNSCOPED_INFO(l);
  }
  CHECK(any_ends_with(lines, " of CIF file: polygon with fewer than 4 points."));
  const db::CellDef* p = f.ed.cells.find("p");
  REQUIRE(p != nullptr);
  CHECK(p->bbox() == db::Rect{0, 0, 4, 2});  // the read goes on
}

TEST_CASE("a CIF read resets the shared grid-message flag and sets it when it warns",
          "[cap:mask-input-styles][req:Conversion of read units to internal units]") {
  // Magic's cifSeenSnapWarning: CIFReadFile clears it, and a later GDS read
  // gives no grid message once a CIF read gave one.
  Fixture f;
  db::CellDef& top = f.cell("top");
  f.ed.edit_cell = &top;
  f.ed.mask.snap_warned = true;
  const cmd::CommandResult r = read(f, "DS 1 1 1;\n9 odd;\nL CMF;\nB 40 20 25 10;\nDF;\nE\n");
  REQUIRE(r.ok());
  CHECK(any_ends_with(texts(r), "Input off lambda grid by 1/2; grid redefined."));
  CHECK(f.ed.mask.snap_warned);
  REQUIRE(read(f, "DS 2 1 1;\n9 even;\nL CMF;\nB 40 20 20 10;\nDF;\nE\n").ok());
  CHECK_FALSE(f.ed.mask.snap_warned);
}

TEST_CASE("a read without rescaling allowed snaps off-grid input",
          "[cap:cif-format-io][req:cif limit and rescale options]") {
  Fixture f;
  db::CellDef& top = f.cell("top");
  f.ed.edit_cell = &top;
  cif::CifReadOptions options;
  options.settings = f.ed.mask.cif;
  options.warnings = f.ed.mask.warnings;
  options.files = &f.fs;
  options.rescale_allowed = false;
  const cmd::CommandResult r = cif::read_text(f.ed, "DS 1 1 1;\n9 odd;\nL CMF;\nB 40 20 25 10;\nDF;\nE\n", options);
  REQUIRE(r.ok());
  CHECK(any_ends_with(texts(r), "Input off lambda grid by 1/2; snapped to grid."));
}

// The stitch budget of read triangles and the merge that keeps the tile
// with more side neighbours (security.md M5-S10) leave ordinary
// non-Manhattan input as before: a 45-degree triangle beside a nearly
// parallel one 3 internal units off (a chain of pieces, as in
// gf180mcu_fd_io's POWER_RAIL_COR_1) and a 45-degree wire read into the
// tiles they read into before the fix (count and SHA-256 of the tile list).
TEST_CASE("nearly parallel 45-degree polygons and a 45-degree wire read as before the stitch budget",
          "[cap:mask-input-styles][req:Polygon to region conversion]") {
  Fixture f;
  db::CellDef& top = f.cell("top");
  f.ed.edit_cell = &top;
  REQUIRE(read(f, "DS 1 1 1;\n9 diag;\nL CMF;\nP 0 0 4000 0 0 4000;\nP 30 4000 4030 0 4030 4000;\n"
                  "W 200 6000 0 9000 3000 12000 0;\nDF;\nC 1;\nE\n")
              .ok());
  const db::CellDef* diag = f.ed.cells.find("diag");
  REQUIRE(diag != nullptr);
  const std::vector<TileText> tiles = tiles_of(f, *diag, "metal1");
  hefesto::pdk::Sha256 digest;
  std::size_t split = 0;
  for (const TileText& t : tiles) {
    split += t.split ? 1 : 0;
    digest.update(std::to_string(t.area.x0) + " " + std::to_string(t.area.y0) + " " + std::to_string(t.area.x1) +
                  " " + std::to_string(t.area.y1) + (t.split ? " 1\n" : " 0\n"));
  }
  // Captured with the step budget off and TiJoinY's order unchanged.
  CHECK(tiles.size() == 605);
  CHECK(split == 327);
  CHECK(digest.finish_hex() == "5bef829ef86d168b9fb21ce90f352abf48cf1fd20258627db3cfea41d4524eea");
}

// Regression (fuzz_cif_reader timeout on PR #215, CI run 51685648031,
// security.md M5-S11): a one-byte mutation of the M5-S10 seed turned one
// triangle into a path whose diagonal splits about once per unit. Its
// decomposition spent the whole fixed work budget (2^24 visits then) and
// split off thousands of triangles for the read to paint and its mask
// rules to copy. With the fixed part at 2^22 the path stops sooner, is
// still reported as non-Manhattan, and the triangle painter's per-thread
// scratch leaves no state behind: a second read of the same text gives
// the same tiles.
TEST_CASE("security fix M5-S11: a degenerate triangle reads in bounded work",
          "[cap:mask-input-styles][req:Polygon to region conversion]") {
  const std::string text =
      "DS 1 1 1;\n9 degen;\nL CMF;\nP 2009750 885030 20009379 50270 2027990 885030;\n"
      "P 0 0 4000 0 0 4000;\nP 30 4000 4030 0 4030 4000;\nDF;\nC 1;\nE\n";
  std::vector<std::vector<TileText>> reads;
  for (int i = 0; i < 2; ++i) {
    Fixture f;
    db::CellDef& top = f.cell("top");
    f.ed.edit_cell = &top;
    const auto start = std::chrono::steady_clock::now();
    const cmd::CommandResult r = read(f, text);
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    REQUIRE(r.ok());
    CHECK(any_ends_with(texts(r), "non-manhattan polygon."));
    CHECK(elapsed.count() < 10.0);  // the CI fuzz job's -timeout
    const db::CellDef* degen = f.ed.cells.find("degen");
    REQUIRE(degen != nullptr);
    reads.push_back(tiles_of(f, *degen, "metal1"));
  }
  REQUIRE(reads[0].size() == reads[1].size());
  CHECK_FALSE(reads[0].empty());
  for (std::size_t i = 0; i < reads[0].size(); ++i) {
    CHECK(reads[0][i].area == reads[1][i].area);
    CHECK(reads[0][i].split == reads[1][i].split);
  }
}
