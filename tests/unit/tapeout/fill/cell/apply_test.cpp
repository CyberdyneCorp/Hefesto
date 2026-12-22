// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// apply() and clear_fill() (m13-tapeout-fill tasks.md 7.1, 7.2): the
// regeneration, the stale flag and undo of TAPEOUT-FILL-09's hand oracle,
// in both magic-compat modes (the DB recorder records property changes only
// with magic-compat OFF; apply() records HEFESTO_FILL_DIGEST itself, so
// undo restores it in both).
//
// Owner: FILLCELL.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <variant>

#include "../flow_fixture.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/tapeout/fill/cell/fill_cell.hpp"

namespace fill = hefesto::tapeout::fill;
using fill::test::FillConsole;

#define REGEN "[cap:tapeout-fill-and-density][req:Fill output and regeneration]"

namespace {

const std::string kChip =
    "magic\ntech sky130T\ntimestamp 1\n<< metal1 >>\nrect 1200 1200 1800 1800\n"
    "<< properties >>\nstring FIXED_BBOX 0 0 3000 3000\n<< end >>\n";

std::string status(FillConsole& c) {
  const auto r = c.run("fillgen status");
  REQUIRE(r.ok());
  return r.value.to_string();
}

std::string digest(FillConsole& c) {
  const hefesto::db::CellDef* chip = c.editor.cells.find("chip");
  REQUIRE(chip != nullptr);
  const auto* value = chip->properties().find(fill::kFillDigestProperty);
  if (value == nullptr) {
    return {};
  }
  const auto* text = std::get_if<std::string>(value);
  return text != nullptr ? *text : std::string{};
}

void regenerate_and_undo(bool magic_compat) {
  FillConsole c(magic_compat);
  REQUIRE(c.fs().write_atomic("/work/chip.mag", kChip).ok());
  c.script_lines({"load /work/chip"});
  CHECK(status(c) == "none");
  // fillgen run: the fill cell and its tiles, status current.
  c.script_lines({"fillgen run /work/chip.mag"});
  REQUIRE(c.editor.cells.find("chip_fill_pattern") != nullptr);
  CHECK(c.editor.cells.find("chip_fill_pattern")->uses().size() == 4);
  CHECK(status(c) == "current");
  const std::string first = digest(c);
  CHECK(first.rfind("sha256:", 0) == 0);
  // A metal1 wire: stale ("Edit after fill").
  c.script_lines({"box values 100 100 400 140", "paint metal1"});
  CHECK(status(c) == "stale");
  // Regenerate: the fill replaced in one undo step, current again.
  c.script_lines({"fillgen run /work/chip.mag"});
  CHECK(status(c) == "current");
  CHECK(digest(c) != first);
  // Undo the regeneration: the previous fill and property come back, and
  // the layout (with the wire) is stale against it.
  c.script_lines({"undo"});
  REQUIRE(c.editor.cells.find("chip_fill_pattern") != nullptr);
  CHECK(digest(c) == first);
  CHECK(status(c) == "stale");
  // Redo: current again.
  c.script_lines({"redo"});
  CHECK(status(c) == "current");
}

}  // namespace

TEST_CASE("Edit after fill, then regenerate and undo (magic-compat ON)", REGEN) { regenerate_and_undo(true); }

TEST_CASE("Edit after fill, then regenerate and undo (magic-compat OFF)", REGEN) { regenerate_and_undo(false); }

TEST_CASE("fillgen clear removes the fill in one undo step", REGEN) {
  FillConsole c;
  REQUIRE(c.fs().write_atomic("/work/chip.mag", kChip).ok());
  c.script_lines({"load /work/chip", "fillgen run /work/chip.mag"});
  CHECK(status(c) == "current");
  const auto cleared = c.run("fillgen clear");
  REQUIRE(cleared.ok());
  CHECK(cleared.value.to_string() == "none");
  CHECK(c.editor.cells.find("chip_fill_pattern") == nullptr);
  CHECK(c.editor.cells.find("chip_fill_pattern_0_0") == nullptr);
  CHECK(digest(c).empty());
  c.script_lines({"undo"});
  REQUIRE(c.editor.cells.find("chip_fill_pattern") != nullptr);
  CHECK(c.editor.cells.find("chip_fill_pattern_0_0") != nullptr);
  CHECK(status(c) == "current");
  // Nothing to clear: still none, no error.
  FillConsole empty;
  REQUIRE(empty.fs().write_atomic("/work/chip.mag", kChip).ok());
  empty.script_lines({"load /work/chip"});
  CHECK(empty.run("fillgen clear").value.to_string() == "none");
}

TEST_CASE("Fill status in a script, after fillgen run",
          "[cap:tapeout-fill-and-density][req:Fill and density commands]") {
  FillConsole c;
  REQUIRE(c.fs().write_atomic("/work/chip.mag", kChip).ok());
  c.script_lines({"load /work/chip", "fillgen run /work/chip.mag", "box values 2000 100 2400 140", "paint metal1"});
  CHECK(status(c) == "stale");
}

TEST_CASE("Stale across reopen, with the digest fillgen run stored",
          "[cap:tapeout-fill-and-density][req:Fill staleness]") {
  FillConsole c;
  REQUIRE(c.fs().write_atomic("/work/chip.mag", kChip).ok());
  // `save` with no name writes the cell's own file; `save chip` would write
  // chip.mag in the working folder, as Magic's cmdSaveCell does.
  c.script_lines({"load /work/chip", "fillgen run /work/chip.mag", "save"});
  CHECK(c.file("/work/chip.mag").find(std::string{fill::kFillDigestProperty}) != std::string::npos);
  // Reopened unchanged: current.
  c.script_lines({"flush chip"});
  CHECK(status(c) == "current");
  // Edited outside Hefesto (a metal1 rectangle added to the file), then reopened: stale.
  std::string text = c.file("/work/chip.mag");
  const std::size_t at = text.find("rect 1200 1200 1800 1800\n");
  REQUIRE(at != std::string::npos);
  text.insert(at, "rect 100 100 300 300\n");
  REQUIRE(c.fs().write_atomic("/work/chip.mag", text).ok());
  c.script_lines({"flush chip"});
  CHECK(status(c) == "stale");
}

namespace {

// A paint-flow plan whose one shape paints `type` as chip_fill.
fill::FillResult paint_plan(const std::string& type) {
  fill::FillResult result;
  result.plan.cell_name = "chip_fill";
  result.plan.recipe_id = "fillt-paint";
  result.plan.shapes.push_back(fill::FillShape{"met1fill", hefesto::db::Rect{100, 100, 200, 200}, type});
  return result;
}

}  // namespace

// Regression: a failed apply() (the recipe names a layer the technology
// lacks) rolled back the tiles but left the new fill cell behind, so the
// next run failed with "a cell named chip_fill already exists".
TEST_CASE("A failed fill apply leaves no fill cell behind", REGEN) {
  for (const bool magic_compat : {true, false}) {
    FillConsole c(magic_compat);
    REQUIRE(c.fs().write_atomic("/work/chip.mag", kChip).ok());
    c.script_lines({"load /work/chip"});
    hefesto::db::CellDef* chip = c.editor.cells.find("chip");
    REQUIRE(chip != nullptr);
    CHECK_FALSE(fill::apply(c.editor, *chip, paint_plan("nosuchlayer")).ok());
    CHECK(c.editor.cells.find("chip_fill") == nullptr);
    CHECK(chip->uses().empty());
    CHECK(digest(c).empty());
    // The next run with a layer the technology has succeeds.
    REQUIRE(fill::apply(c.editor, *chip, paint_plan("fillm1")).ok());
    REQUIRE(c.editor.cells.find("chip_fill") != nullptr);
    CHECK(chip->uses().size() == 1);
  }
}
