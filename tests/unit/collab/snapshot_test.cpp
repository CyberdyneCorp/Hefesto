// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The snapshot reader, the common grid, the in-memory writer path and the
// reading limits (capability hefesto-collaboration-and-diff "Structural
// layout diff" sides and units, "Diff and merge input limits";
// openspec/changes/m10-diff-collab tasks 3.1-3.4).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "collab_fixture.hpp"
#include "hefesto/cell/mag_io.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/snapshot/cell_text.hpp"
#include "hefesto/collab/snapshot/grid.hpp"
#include "hefesto/collab/snapshot/snapshot.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace collab = hefesto::collab;
namespace fs = std::filesystem;
using collab::Box;
using collab::test::mag;

#define SNAP_TAGS "[cap:hefesto-collaboration-and-diff][req:Structural layout diff]"
#define LIMIT_TAGS "[cap:hefesto-collaboration-and-diff][req:Diff and merge input limits]"

namespace {

collab::SnapshotRead read(const std::string& text, bool compat = true, collab::Limits limits = {}) {
  collab::ReadOptions options;
  options.cell = "c";
  options.magic_compat = compat;
  options.limits = limits;
  return collab::read_snapshot(text, options);
}

bool has(const collab::SnapshotRead& r, std::string_view code, std::string_view text = {}) {
  for (const auto& d : r.diagnostics) {
    if (d.code == code && d.text.find(text) != std::string::npos) {
      return true;
    }
  }
  return false;
}

std::vector<fs::path> cell_golden_inputs() {
  std::vector<fs::path> out;
  for (const auto& e : fs::recursive_directory_iterator(fs::path{HEFESTO_SOURCE_DIR} / "tests/golden/CELL/cases")) {
    if (e.path().extension() == ".mag" && e.path().parent_path().filename() == "input") {
      out.push_back(e.path());
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}

}  // namespace

TEST_CASE("the reader keeps every record the diff compares", SNAP_TAGS) {
  const std::string text = mag(
      "<< metal1 >>\nrect 0 0 4 4\nrect 4 0 8 4\n# note\ntri 0 4 4 8 se\n"
      "use inv *inv_0 ../lib\narray 0 1 10 0 0 0\ntimestamp 5\ntransform 1 0 20 0 1 0\nbox 0 0 8 12\n"
      "use inv\ntransform 1 0 0 0 1 0\nbox 0 0 8 12\n"
      "<< labels >>\nrlabel metal1 s 0 0 4 4 0 VDD  \nport 1 nsew power bidirectional\n"
      "flabel metal1 0 0 0 0 3 FreeSans 64 0 8 0 out\n"
      "<< elements >>\ntext t1 red 1 2 \"hi\"\n"
      "<< properties >>\nstring FIXED_BBOX 0 0 60 20\nstring note keep  \n",
      "tech tiny\nmagscale 2 4\ntimestamp 7\n");
  const auto r = read(text);
  CHECK(r.diagnostics.empty());
  const auto& s = r.snapshot;
  CHECK(s.tech == "tiny");
  CHECK(s.grid == collab::Grid{1, 2});
  CHECK(s.has_magscale);
  CHECK(s.timestamp == 7);
  REQUIRE(s.paint.contains("metal1"));
  CHECK(s.paint.at("metal1").rects == std::vector<Box>{{0, 0, 8, 4}});  // canonical
  REQUIRE(s.paint.at("metal1").tris.size() == 1);
  CHECK(s.paint.at("metal1").tris[0].corner == collab::Corner::se);
  REQUIRE(s.uses.size() == 2);
  CHECK(s.uses[0].locked);
  CHECK(s.uses[0].id == "inv_0");
  CHECK(s.uses[0].path == "../lib");
  CHECK(s.uses[0].array[2] == 10);
  CHECK(s.uses[1].id == "inv_1");  // "Instance identifiers on read"
  REQUIRE(s.labels.size() == 2);
  CHECK(s.labels[0].text == "VDD  ");
  CHECK(s.labels[0].sticky);
  CHECK(s.labels[0].is_port);
  CHECK(s.labels[1].font == "FreeSans");
  CHECK(s.labels[1].text == "out");
  CHECK(s.elements.at("t1").rest == "\"hi\"");
  CHECK(s.properties.at("FIXED_BBOX").numbers == std::vector<std::int64_t>{0, 0, 60, 20});
  CHECK(s.properties.at("note").value == "keep  ");
  CHECK_FALSE(s.partial);
}

TEST_CASE("format errors give a partial read with cell-file-format's messages", SNAP_TAGS) {
  const auto bad_first = read("MAGIC\n<< end >>\n");
  CHECK(bad_first.snapshot.partial);
  CHECK(has(bad_first, collab::codes::kSnapFormat, "First line in file must be \"magic\"; instead saw: MAGIC"));
  const auto bad_body = read(mag("<< metal1 >>\nrect 0 0 4 4\nfoo 1 2 3\n<< metal2 >>\nrect 0 0 1 1\n"));
  CHECK(bad_body.snapshot.partial);
  CHECK(has(bad_body, collab::codes::kSnapFormat, "Expected \"use\" line but saw: foo 1 2 3"));
  CHECK(has(bad_body, collab::codes::kSnapFormat, "File c contained format error"));
  CHECK(bad_body.snapshot.paint.contains("metal1"));
  CHECK_FALSE(bad_body.snapshot.paint.contains("metal2"));
  const auto bad_label = read(mag("<< labels >>\nrlabel metal1 x\n<< metal1 >>\nrect 0 0 1 1\n"));
  CHECK_FALSE(bad_label.snapshot.partial);
  CHECK(has(bad_label, collab::codes::kSnapRecord, "Skipping bad \"rlabel\" line: rlabel metal1 x"));
  const auto no_end = read("magic\ntech tiny\n<< metal1 >>\nrect 0 0 1 1\n");
  CHECK(no_end.snapshot.partial);
  const auto bad_transform = read(mag("use inv inv_0\ntransform 2 0 0 0 1 0\nbox 0 0 1 1\n"));
  CHECK(has(bad_transform, collab::codes::kSnapFormat, "Malformed or illegal \"transform\" line"));
}

TEST_CASE("rect records follow Magic's scanner with magic-compat ON only", SNAP_TAGS) {
  const std::string text = mag("<< metal1 >>\nrect  1 2 3 4\n");
  const auto on = read(text, true);
  CHECK(on.snapshot.paint.at("metal1").rects == std::vector<Box>{{0, 1, 2, 3}});
  const auto off = read(text, false);
  CHECK(off.snapshot.paint.at("metal1").rects == std::vector<Box>{{1, 2, 3, 4}});
  const auto short_off = read(mag("<< metal1 >>\nrect 1 2 3\n"), false);
  CHECK(short_off.snapshot.partial);
}

TEST_CASE("every CELL golden input reads and compares equal to itself",
          SNAP_TAGS "[golden:CELL]") {
  const auto files = cell_golden_inputs();
  REQUIRE(files.size() >= 40);
  for (const fs::path& file : files) {
    INFO(file.string());
    const std::string text = collab::test::slurp(file);
    for (const bool compat : {true, false}) {
      collab::DiffOptions options;
      options.magic_compat = compat;
      const auto r = collab::test::diff_texts(text, text, options);
      CHECK_FALSE(r.has_layout_differences());
      CHECK(collab::to_text(r).empty());
    }
  }
}

TEST_CASE("the common grid of two sides", SNAP_TAGS) {
  const std::vector<collab::Grid> grids{{1, 2}, {1, 1}, {3, 4}};
  const auto g = collab::common_grid(grids);
  REQUIRE(g.ok());
  CHECK(g.value() == collab::Grid{1, 4});
  auto s = read(mag("<< metal1 >>\nrect 0 0 2 2\n<< labels >>\nrlabel metal1 0 0 1 1 0 A\n",
                    "tech tiny\nmagscale 1 2\n"))
               .snapshot;
  REQUIRE(collab::rescale(s, g.value()).ok());
  CHECK(s.paint.at("metal1").rects == std::vector<Box>{{0, 0, 4, 4}});
  CHECK(s.labels[0].rect == std::array<std::int64_t, 4>{0, 0, 2, 2});
}

TEST_CASE("a grid overflow is COLLAB-SNAP-003", SNAP_TAGS) {
  auto s = read(mag("<< metal1 >>\nrect 0 0 4611686018427387904 4611686018427387904\n")).snapshot;
  const auto done = collab::rescale(s, collab::Grid{1, 4});
  REQUIRE_FALSE(done.ok());
  CHECK(done.error().code == collab::codes::kSnapOverflow);
  CHECK(s.paint.at("metal1").rects[0].r == 4611686018427387904);  // unchanged
  const std::vector<collab::Grid> huge{{1, 4611686018427387903}, {1, 4611686018427387902}};
  CHECK_FALSE(collab::common_grid(huge).ok());
  // Through the engine: no cells, the diagnostic in the report.
  const auto r = collab::test::diff_texts(mag("<< metal1 >>\nrect 0 0 4611686018427387904 4611686018427387904\n"),
                                          mag("", "tech tiny\nmagscale 1 4\n"));
  CHECK(r.cells.empty());
  CHECK(collab::test::has_code(r, collab::codes::kSnapOverflow));
}

TEST_CASE("the rectangle limit", LIMIT_TAGS) {
  CHECK(collab::Limits{}.rects_per_cell == 4194304);
  CHECK(collab::Limits{}.changes_per_category == 1048576);
  CHECK(collab::Limits{}.regions == 1048576);
  CHECK(collab::Limits{}.hier_cells == 65536);
  CHECK(collab::Limits{}.sidecar_bytes == 16777216);
  CHECK(collab::Limits{}.git_output_bytes == 268435456);
  CHECK(collab::Limits{}.git_seconds == 30);
  for (const bool compat : {true, false}) {
    collab::Limits limits;
    limits.rects_per_cell = 2;
    const auto r = read(mag("<< metal1 >>\nrect 0 0 1 1\nrect 2 0 3 1\nrect 4 0 5 1\n<< metal2 >>\nrect 0 0 1 1\n"),
                        compat, limits);
    CHECK(r.snapshot.truncated);
    CHECK(r.snapshot.paint.at("metal1").rects.size() == 2);
    CHECK_FALSE(r.snapshot.paint.contains("metal2"));
    CHECK(has(r, collab::codes::kLimitRects, "limit COLLAB-LIMIT-001, rectangles per side per cell, 2"));
  }
}

TEST_CASE("a loaded cell written by write_cell_text equals its file", SNAP_TAGS "[golden:CELL]") {
  // The tiny-technology CELL golden inputs, read by Hefesto's reader: the
  // in-memory text equals what `save` writes, and equals the file itself
  // when the file is in the writer's form (some inputs are deliberately
  // not: CELL-RD-11 names an alias section).
  std::size_t compared = 0;
  std::size_t identical = 0;
  for (const fs::path& file : cell_golden_inputs()) {
    const std::string text = collab::test::slurp(file);
    if (text.find("\ntech tiny\n") == std::string::npos) {
      continue;
    }
    INFO(file.string());
    collab::test::Session s;
    s.write("/w/" + file.filename().string(), text);
    REQUIRE(s.run("load /w/" + file.filename().string()).ok());
    auto* def = s.editor.cells.find(file.stem().string());
    REQUIRE(def != nullptr);
    s.editor.edit_cell = def;
    const std::string memory = collab::write_cell_text(s.editor, *def);
    const auto save = s.run("save /w/saved_" + file.stem().string());
    if (!save.ok()) {
      continue;  // an input `save` refuses (CELL-RD-05)
    }
    const auto saved = s.files().read("/w/saved_" + file.stem().string() + ".mag");
    REQUIRE(saved.ok());
    CHECK(memory == saved.value());
    if (memory == text) {
      ++identical;
    }
    ++compared;
  }
  CHECK(compared > 0);
  CHECK(identical > 0);
}
