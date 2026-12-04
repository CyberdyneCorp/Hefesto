// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Read-only block cells (digital-flow-block-import "Read-only block
// cells"; tasks.md 4.6; golden DF-IMP-09): edits refused with the block
// named (hook H3, DIGITAL-BLOCK-008), no DRC queueing when loaded, and
// detach to an editable copy that leaves the block unchanged, undone as one
// step.
// Owner: PLACE.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/db/property.hpp"
#include "hefesto/digital/block/attach/attach.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/drc/engine/marking.hpp"
#include "place/place_fixture.hpp"

namespace db = hefesto::db;
namespace digital = hefesto::digital;
using digital::test::PlaceSession;

namespace {

/// `spm` (full representation as far as edits go: read-only with paint and ports).
db::CellDef* spm_block(PlaceSession& s, const std::string& name) {
  db::CellDef* spm = s.block(name, db::Rect{0, 0, 1000, 1000}, digital::test::spm_ports());
  s.place(*s.top, *spm, db::kIdentity, "u_" + name);
  return spm;
}

std::vector<db::Rect> metal_tiles(PlaceSession& s, const db::CellDef& def) {
  std::vector<db::Rect> out;
  for (const char* layer : {"metal1", "metal2"}) {
    const auto plane = s.editor.technology->home_plane(s.type(layer));
    hefesto::tech::TypeMask m;
    m.set(s.type(layer));
    def.plane(*plane).enumerate(db::whole_plane(), m, [&](const db::TileView& t) {
      out.push_back(t.area);
      return true;
    });
  }
  return out;
}

}  // namespace

TEST_CASE("Paint into a block cell",
          "[cap:digital-flow-block-import][req:Read-only block cells][golden:DF-IMP-09]") {
  PlaceSession s;
  db::CellDef* spm = spm_block(s, "ro_spm");
  const auto before = metal_tiles(s, *spm);
  s.editor.edit_cell = spm;
  s.editor.edit_root = spm;
  s.editor.box = db::Rect{200, 200, 400, 400};
  s.editor.box_root = spm;
  const auto r = s.run("paint metal1");
  REQUIRE_FALSE(r.ok());
  CHECK(digital::test::first_error_code(r) == digital::codes::kBlockEdit);
  CHECK(r.diagnostics.back().text.starts_with("ro_spm is a read-only imported block"));
  CHECK(metal_tiles(s, *spm) == before);
}

TEST_CASE("Block cells are not queued for DRC", "[cap:digital-flow-block-import][req:Read-only block cells]") {
  PlaceSession s;
  db::CellDef* spm = spm_block(s, "ro_drc");
  s.editor.drc.pending.clear();
  // As the LEF reader leaves a cell it creates: queued with check paint.
  hefesto::drc::check_this(s.editor, *spm, spm->bbox());
  REQUIRE(s.editor.drc.pending.contains(*spm));
  digital::unqueue_block_cells(s.editor, *spm);
  CHECK_FALSE(s.editor.drc.pending.contains(*spm));
  CHECK(s.editor.drc.pending.contains(*s.top));  // the parent's interactions are still checked
  bool painted = false;
  hefesto::tech::TypeMask check;
  check.set(hefesto::tech::kCheckPaint);
  spm->plane(hefesto::tech::kPlaneDrcCheck).enumerate(db::whole_plane(), check, [&](const db::TileView&) {
    painted = true;
    return false;
  });
  CHECK_FALSE(painted);
}

TEST_CASE("Detach a block", "[cap:digital-flow-block-import][req:Read-only block cells][golden:DF-IMP-09]") {
  PlaceSession s;
  db::CellDef* spm = spm_block(s, "ro_det");
  const auto tiles = metal_tiles(s, *spm);
  const auto labels = spm->labels();
  REQUIRE(digital::detach(s.editor, "ro_det", "ro_det_edit").ok());
  db::CellDef* copy = s.editor.cells.find("ro_det_edit");
  REQUIRE(copy != nullptr);
  CHECK_FALSE(copy->flags().no_edit);
  CHECK(metal_tiles(s, *copy) == tiles);
  CHECK(copy->labels() == labels);
  CHECK(copy->properties().find(digital::kBlockProperty) == nullptr);
  CHECK(copy->properties().find(digital::kLefViewProperty) == nullptr);
  CHECK(copy->properties().find("FIXED_BBOX") != nullptr);
  CHECK(copy->flags().fixed_bbox);
  // The block stays read-only and unchanged.
  CHECK(spm->flags().no_edit);
  CHECK(metal_tiles(s, *spm) == tiles);
  CHECK(spm->properties().find(digital::kBlockProperty) != nullptr);
  // The copy can be edited.
  s.editor.edit_cell = copy;
  s.editor.edit_root = copy;
  s.editor.box = db::Rect{200, 200, 400, 400};
  s.editor.box_root = copy;
  CHECK(s.run("paint metal1").ok());
}

TEST_CASE("Detach is undone as one step and refuses a taken name",
          "[cap:digital-flow-block-import][req:Read-only block cells]") {
  PlaceSession s;
  (void)spm_block(s, "ro_undo");
  (void)s.editor.undo.close_step("before");
  REQUIRE(digital::detach(s.editor, "ro_undo", "ro_undo_edit").ok());
  (void)s.editor.undo.close_step("block detach");
  REQUIRE(s.editor.cells.find("ro_undo_edit") != nullptr);
  REQUIRE(s.run("undo").ok());
  CHECK(s.editor.cells.find("ro_undo_edit") == nullptr);
  REQUIRE(s.run("redo").ok());
  CHECK(s.editor.cells.find("ro_undo_edit") != nullptr);
  const auto taken = digital::detach(s.editor, "ro_undo", "top");
  REQUIRE_FALSE(taken.ok());
  CHECK(taken.error().code == digital::codes::kBadName);
  CHECK_FALSE(digital::detach(s.editor, "top", "x").ok());  // not a block
}
