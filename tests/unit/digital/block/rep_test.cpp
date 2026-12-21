// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The abstract and full representations, shared subcells and PDK checks
// (openspec/changes/m10-digital-flow tasks.md 4.4, 4.7; Q-DIGITAL-16, -17;
// unit replays of DF-IMP-07 and DF-IMP-18). The representations do not
// depend on the magic-compat setting (design D5).
//
// Owner: IMPORT (core workstream).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "block_fixture.hpp"
#include "hefesto/cell/mag_io.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/digital/block/properties.hpp"
#include "hefesto/digital/block/rep/rep.hpp"
#include "hefesto/digital/place/place.hpp"

namespace db = hefesto::db;
namespace digital = hefesto::digital;
using hefesto::digital::test::BlockSession;
using hefesto::digital::test::read_file;
using hefesto::digital::test::write_file;

#define REPS "[cap:digital-flow-block-import][req:Abstract and full representations]"
#define SHARED "[cap:digital-flow-block-import][req:Block cell names and shared subcells]"

namespace {

std::string property_text(const db::CellDef& def, std::string_view name) {
  const db::PropertyValue* value = def.properties().find(name);
  const std::string* text = value != nullptr ? std::get_if<std::string>(value) : nullptr;
  return text != nullptr ? *text : std::string{};
}

std::vector<std::string> label_texts(const db::CellDef& def) {
  std::vector<std::string> out;
  for (const auto& label : def.labels()) {
    out.push_back(label.text);
  }
  std::sort(out.begin(), out.end());
  return out;
}

// What both modes must agree on: box, labels, uses and block properties.
std::string summary(const db::CellDef& def) {
  std::string out = std::to_string(def.bbox().x0) + "," + std::to_string(def.bbox().y0) + "," +
                    std::to_string(def.bbox().x1) + "," + std::to_string(def.bbox().y1) + ";";
  for (const std::string& t : label_texts(def)) {
    out += t + " ";
  }
  out += ";uses " + std::to_string(def.uses().size()) + ";" + property_text(def, "HEFESTO_BLOCK") + ";" +
         property_text(def, "LEFview");
  return out;
}

bool notes_have(const digital::BlockRecord& record, std::string_view code) {
  return std::any_of(record.notes.begin(), record.notes.end(), [&](const auto& d) { return d.code == code; });
}

std::string rect_text(const db::Rect& r) {
  return std::to_string(r.x0) + " " + std::to_string(r.y0) + " " + std::to_string(r.x1) + " " + std::to_string(r.y1);
}

// Everything a full read puts in the block's top cell, in the cell's own
// orders: every plane's tiles, labels, uses (with the child's instance
// order), linked use ids, properties, flags, timestamp and boxes.
std::string cell_state(const db::CellDef& def) {
  std::string out;
  for (std::size_t p = 0; p < def.plane_count(); ++p) {
    out += "plane " + std::to_string(p) + ":";
    (void)def.plane(static_cast<hefesto::tech::PlaneId>(p))
        .enumerate(db::whole_plane(), hefesto::tech::TypeMask::all(), [&](const db::TileView& t) {
          out += " " + std::to_string(t.type) + "@" + rect_text(t.area);
          return true;
        });
    out += "\n";
  }
  for (const db::Label& label : def.labels()) {
    out += "label " + label.text + " " + std::to_string(label.type) + " " + rect_text(label.rect) + "\n";
  }
  for (const auto& use : def.uses()) {
    const auto& parents = use->def->instances();
    const auto at = std::find(parents.begin(), parents.end(), use.get()) - parents.begin();
    out += "use " + use->id + " " + use->def->name() + " " + rect_text(use->bbox) + " " +
           std::to_string(use->transform.a) + " " + std::to_string(use->transform.c) + " " +
           std::to_string(use->transform.f) + " at " + std::to_string(at) + "\n";
  }
  for (const std::string& id : def.linked_use_ids()) {
    out += "id " + id + "\n";
  }
  def.properties().for_each([&](std::string_view name, const db::PropertyValue& value) {
    out += "property " + std::string{name} + " " + db::property_text(value) + "\n";
  });
  const db::CellFlags& f = def.flags();
  out += "flags " + std::to_string(f.available) + std::to_string(f.modified) + std::to_string(f.no_edit) +
         std::to_string(f.vendor_gds) + std::to_string(f.fixed_bbox) + " stamp " + std::to_string(def.timestamp()) +
         " bbox " + rect_text(def.bbox()) + " " + rect_text(def.extended_bbox()) + "\n";
  return out;
}

std::size_t reads_of(const digital::BlockStore& store, std::string_view suffix) {
  const auto& read = store.files_read();
  return static_cast<std::size_t>(std::count_if(read.begin(), read.end(), [&](const auto& path) {
    return path.generic_string().ends_with(suffix);
  }));
}

}  // namespace

TEST_CASE("the full representation is the read-only GDS annotated with the LEF (DF-IMP-07)", REPS) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  const db::CellDef* spm = s.editor().cells.find("spm");
  REQUIRE(spm != nullptr);
  CHECK(spm->flags().available);
  CHECK(spm->flags().no_edit);
  CHECK(property_text(*spm, "HEFESTO_BLOCK") == "spm");
  CHECK(property_text(*spm, "LEFview") == "TRUE");  // extraction stays abstract
  CHECK(spm->properties().find("GDS_FILE") != nullptr);
  CHECK(spm->properties().find("GDS_START") != nullptr);
  CHECK(spm->uses().size() == 1);
  const db::CellDef* cell_a = s.editor().cells.find("cell_a");
  REQUIRE(cell_a != nullptr);
  CHECK(cell_a->flags().no_edit);  // subcells are read-only too
  const auto labels = label_texts(*spm);
  CHECK(std::find(labels.begin(), labels.end(), "a") != labels.end());
  CHECK(std::find(labels.begin(), labels.end(), "stray") != labels.end());
}

// Regression: the readers queue the cells they create for DRC; a loaded
// block (top and subcells) must leave the queue (task 4.6, "Read-only block
// cells": block cells are not queued for DRC).
TEST_CASE("a loaded block is not queued for DRC",
          "[cap:digital-flow-block-import][req:Read-only block cells]") {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  const db::CellDef* spm = s.editor().cells.find("spm");
  const db::CellDef* cell_a = s.editor().cells.find("cell_a");
  REQUIRE(spm != nullptr);
  REQUIRE(cell_a != nullptr);
  CHECK_FALSE(s.editor().drc.pending.contains(*spm));
  CHECK_FALSE(s.editor().drc.pending.contains(*cell_a));
  REQUIRE(s.session.run("block representation spm abstract").ok());
  CHECK_FALSE(s.editor().drc.pending.contains(*spm));
}

TEST_CASE("Switching to abstract keeps placement", REPS) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  db::CellDef* spm = s.editor().cells.find("spm");
  auto top = s.editor().cells.create("top", s.editor().technology->plane_count());
  REQUIRE(top.ok());
  top.value()->flags().available = true;
  db::PlaceOptions options;
  options.id = "u_spm";
  options.transform = db::Transform{0, 1, 1000, -1, 0, 2000};
  auto use = db::place(*top.value(), *spm, options);
  REQUIRE(use.ok());
  s.editor().undo.close_step();  // the placement is its own step
  // The switch is one command (one undo step), as from the console.
  REQUIRE(s.session.run("block representation spm abstract").ok());
  CHECK(s.store().find("spm")->active == digital::Representation::abstract);
  db::CellUse* placed = db::find_use(*top.value(), "u_spm");
  REQUIRE(placed != nullptr);
  CHECK(placed->transform == db::Transform{0, 1, 1000, -1, 0, 2000});
  CHECK(spm->uses().empty());  // only LEF pin and obstruction geometry
  CHECK(spm->properties().find("GDS_FILE") == nullptr);
  CHECK(property_text(*spm, "HEFESTO_BLOCK") == "spm");
  CHECK(read_file(s.project / "blocks" / "spm" / "block.json").find("\"representation\": \"abstract\"") !=
        std::string::npos);
  // One undo restores the full representation.
  REQUIRE(s.session.run("undo").ok());
  CHECK(s.store().find("spm")->active == digital::Representation::full);
  CHECK(spm->uses().size() == 1);
  CHECK(db::find_use(*top.value(), "u_spm")->transform == db::Transform{0, 1, 1000, -1, 0, 2000});
  REQUIRE(s.session.run("redo").ok());
  CHECK(s.store().find("spm")->active == digital::Representation::abstract);
}

// Regression (design D18, perf.yml digital-bench rep-to-full): switching
// back to full read the GDS view again, the same work as the import, so the
// "abstract -> full <= the import time" row compared two equal costs and
// missed on runner noise. The full representation's contents are held while
// the block is abstract and come back without a read, identical to the cell
// the read built.
TEST_CASE("Switching back to full restores the held cell", REPS) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  auto top = s.editor().cells.create("top", s.editor().technology->plane_count());
  REQUIRE(top.ok());
  top.value()->flags().available = true;
  db::PlaceOptions options;
  options.id = "u_spm";
  REQUIRE(db::place(*top.value(), *s.editor().cells.find("spm"), options).ok());
  const db::CellDef* spm = s.editor().cells.find("spm");
  const std::string built = cell_state(*spm);
  const std::size_t gds_reads = reads_of(s.store(), "spm.gds");
  const std::size_t lef_reads = reads_of(s.store(), "spm.lef");
  REQUIRE(digital::set_representation(s.editor(), "spm", digital::Representation::abstract).ok());
  CHECK(cell_state(*spm) != built);
  CHECK(reads_of(s.store(), "spm.lef") == lef_reads + 1);  // the abstract is the LEF view
  REQUIRE(digital::set_representation(s.editor(), "spm", digital::Representation::full).ok());
  CHECK(cell_state(*spm) == built);
  CHECK(reads_of(s.store(), "spm.gds") == gds_reads);  // held, not read again
  CHECK(reads_of(s.store(), "spm.lef") == lef_reads + 1);
  CHECK(s.store().find("spm")->held_full == nullptr);
  CHECK(db::find_use(*top.value(), "u_spm")->bbox == spm->bbox());
  // Undo and redo of the switches go through the hold too.
  REQUIRE(s.session.run("block representation spm abstract").ok());
  REQUIRE(s.session.run("undo").ok());
  CHECK(cell_state(*spm) == built);
  CHECK(reads_of(s.store(), "spm.gds") == gds_reads);
}

TEST_CASE("a held full representation is not used once a subcell it places is gone", REPS) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  db::CellDef* spm = s.editor().cells.find("spm");
  const std::string built = cell_state(*spm);
  const std::size_t gds_reads = reads_of(s.store(), "spm.gds");
  REQUIRE(digital::set_representation(s.editor(), "spm", digital::Representation::abstract).ok());
  db::CellDef* cell_a = s.editor().cells.find("cell_a");
  REQUIRE(cell_a != nullptr);
  REQUIRE(cell_a->instances().empty());
  REQUIRE(s.editor().cells.remove(*cell_a).ok());
  REQUIRE(digital::set_representation(s.editor(), "spm", digital::Representation::full).ok());
  CHECK(reads_of(s.store(), "spm.gds") == gds_reads + 1);  // read again, which loads cell_a again
  REQUIRE(s.editor().cells.find("cell_a") != nullptr);
  CHECK(spm->uses().size() == 1);
  CHECK(cell_state(*spm).find("use cell_a_0 cell_a") != std::string::npos);
  CHECK(s.store().find("spm")->held_full == nullptr);
}

TEST_CASE("a held full representation is not used for other views of the block", REPS) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  REQUIRE(digital::set_representation(s.editor(), "spm", digital::Representation::abstract).ok());
  digital::BlockRecord* record = s.store().find("spm");
  REQUIRE(record->held_full != nullptr);
  const std::size_t gds_reads = reads_of(s.store(), "spm.gds");
  // An update writes new hashes into the manifest: the held cell is stale.
  record->manifest->views.at("gds").files.front().sha256 = std::string(64, '0');
  REQUIRE(digital::set_representation(s.editor(), "spm", digital::Representation::full).ok());
  CHECK(reads_of(s.store(), "spm.gds") == gds_reads + 1);
  CHECK(record->held_full == nullptr);
}

TEST_CASE("representations are the same with magic-compat ON and OFF", REPS) {
  std::vector<std::string> results;
  for (const bool compat : {true, false}) {
    BlockSession s{compat};
    REQUIRE(s.import_final("spm_final").ok());
    std::string full = summary(*s.editor().cells.find("spm"));
    REQUIRE(digital::set_representation(s.editor(), "spm", digital::Representation::abstract).ok());
    results.push_back(full + "|" + summary(*s.editor().cells.find("spm")));
  }
  CHECK(results[0] == results[1]);
}

TEST_CASE("Shared standard cells", SHARED) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  REQUIRE(s.import_final("ctrl_final").ok());
  const digital::BlockRecord* ctrl = s.store().find("ctrl");
  REQUIRE(ctrl != nullptr);
  CHECK(ctrl->active == digital::Representation::full);
  CHECK(ctrl->notes.empty());  // no diagnostic
  const db::CellDef* cell_a = s.editor().cells.find("cell_a");
  REQUIRE(cell_a != nullptr);
  CHECK(cell_a->instances().size() == 2);  // one cell serves both blocks
}

TEST_CASE("Differing subcell (DF-IMP-18)", SHARED) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  REQUIRE(s.import_final("ctrl_clash").ok());
  const digital::BlockRecord* ctrl = s.store().find("ctrl");
  REQUIRE(ctrl != nullptr);
  CHECK(ctrl->active == digital::Representation::abstract);
  REQUIRE(notes_have(*ctrl, "DIGITAL-BLOCK-016"));
  const auto& note = *std::find_if(ctrl->notes.begin(), ctrl->notes.end(),
                                   [](const auto& d) { return d.code == "DIGITAL-BLOCK-016"; });
  CHECK(note.text.find("ctrl") != std::string::npos);
  CHECK(note.text.find("cell_a") != std::string::npos);
  CHECK(note.text.find("blocks/spm/gds/spm.gds") != std::string::npos);
  CHECK(note.text.find("blocks/ctrl/gds/ctrl.gds") != std::string::npos);
  CHECK(s.store().find("spm")->active == digital::Representation::full);  // the first block keeps its cells
}

TEST_CASE("Block for another PDK", SHARED) {
  auto refused = digital::check_pdk({"gf180mcuD", "1", {}}, "sky130A", "1");
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "DIGITAL-BLOCK-017");
  auto none = digital::check_pdk({"sky130A", "1", {}}, "minimum", "");
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().code == "DIGITAL-BLOCK-017");
  auto version = digital::check_pdk({"sky130A", "0.9", {}}, "sky130A", "1.0.471");
  REQUIRE(version.ok());
  REQUIRE(version.value().size() == 1);
  CHECK(version.value().front().code == "DIGITAL-BLOCK-017");
  CHECK(version.value().front().severity == hefesto::diag::Severity::warning);

  // A stored block whose manifest names another PDK is not loaded.
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  const auto manifest_path = s.project / "blocks" / "spm" / "block.json";
  std::string text = read_file(manifest_path);
  text.replace(text.find("\"sky130A\""), 9, "\"gf180mcuD\"");
  write_file(manifest_path, text);
  BlockSession reopened;
  hefesto::digital::test::copy_tree(s.project / "blocks", reopened.project / "blocks");
  REQUIRE(digital::open_project_blocks(reopened.editor(), reopened.project).empty());
  auto loaded = reopened.store().load(reopened.editor(), "spm");
  REQUIRE_FALSE(loaded.ok());
  CHECK(loaded.error().code == "DIGITAL-BLOCK-017");
}

namespace {

// A session over a copy of `from`'s blocks, with an editable cell `top` as
// the edit cell.
void reopen_with_top(BlockSession& from, BlockSession& to) {
  hefesto::digital::test::copy_tree(from.project / "blocks", to.project / "blocks");
  REQUIRE(digital::open_project_blocks(to.editor(), to.project).empty());
  auto top = to.editor().cells.create("top", to.editor().technology->plane_count());
  REQUIRE(top.ok());
  top.value()->flags().available = true;
  to.editor().edit_cell = top.value();
  to.editor().edit_root = top.value();
}

void replace_in(const std::filesystem::path& path, const std::string& from, const std::string& to) {
  std::string text = read_file(path);
  const auto at = text.find(from);
  REQUIRE(at != std::string::npos);
  write_file(path, text.replace(at, from.size(), to));
}

bool has_code(const hefesto::cmd::CommandResult& r, std::string_view code, hefesto::diag::Severity severity) {
  return std::any_of(r.diagnostics.begin(), r.diagnostics.end(),
                     [&](const auto& d) { return d.code == code && d.severity == severity; });
}

}  // namespace

// Regression: `block place` dropped the load's status and reported "no block
// named" (DIGITAL-BLOCK-013) instead of the PDK refusal, also over a
// placeholder cell of the block's name.
TEST_CASE("placing a block for another PDK is refused with DIGITAL-BLOCK-017", SHARED) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  replace_in(s.project / "blocks" / "spm" / "block.json", "\"sky130A\"", "\"gf180mcuD\"");
  for (const bool placeholder : {false, true}) {
    BlockSession reopened;
    reopen_with_top(s, reopened);
    if (placeholder) {
      REQUIRE(reopened.editor().cells.create("spm", reopened.editor().technology->plane_count()).ok());
    }
    const auto r = reopened.session.run("block place spm 0 0");
    REQUIRE_FALSE(r.ok());
    CHECK(hefesto::digital::test::first_error_code(r) == "DIGITAL-BLOCK-017");
  }
}

// Regression: the load notes were dropped when a block was loaded through
// the H1 lookup or by `block place`, so the Q-DIGITAL-17 version warning
// never showed on load and placement.
TEST_CASE("the PDK version warning is shown on load and on placement", SHARED) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  replace_in(s.project / "blocks" / "spm" / "block.json", "\"1.0.471\"", "\"0.9\"");
  {
    BlockSession reopened;
    reopen_with_top(s, reopened);
    const auto loaded = reopened.session.run("load spm");
    CHECK(has_code(loaded, "DIGITAL-BLOCK-017", hefesto::diag::Severity::warning));
  }
  BlockSession reopened;
  reopen_with_top(s, reopened);
  const auto placed = reopened.session.run("block place spm 0 0");
  REQUIRE(placed.ok());
  CHECK(has_code(placed, "DIGITAL-BLOCK-017", hefesto::diag::Severity::warning));
}

// Regression (Q-DIGITAL-43): the GDS read of the full representation took
// magic-compat from the session, so a PATH of negative width (dropped with
// magic-compat ON, Q-MASK-115) was painted in an OFF session.
TEST_CASE("the full representation reads the GDS with magic-compat ON in both modes", REPS) {
  std::vector<std::string> results;
  for (const bool compat : {true, false}) {
    BlockSession s{compat};
    REQUIRE(s.import_final("pth_final").ok());
    REQUIRE(s.store().find("pth")->active == digital::Representation::full);
    results.push_back(summary(*s.editor().cells.find("pth")));
    CHECK(s.editor().drc.compat_settings().magic_compat == compat);  // the session setting is restored
  }
  CHECK(results[0] == results[1]);
  CHECK(results[0].starts_with("0,0,10000,8000;"));  // the path is not painted
}

// Regression: a rebuild that failed left the block's cell editable, and one
// that failed after the cell was cleared also lost HEFESTO_BLOCK, so the
// empty cell would be saved as spm.mag.
TEST_CASE("a failed rebuild leaves the block cell read-only and never saved", REPS) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  REQUIRE(s.session.run("block representation spm abstract").ok());
  db::CellDef* spm = s.editor().cells.find("spm");
  const std::string abstract = summary(*spm);
  const auto block = s.project / "blocks" / "spm";
  std::filesystem::remove(block / "gds" / "spm.gds");
  REQUIRE_FALSE(s.session.run("block representation spm full").ok());
  CHECK(spm->flags().no_edit);
  CHECK(hefesto::cell::is_block_cell(*spm));
  CHECK(summary(*spm) == abstract);  // the missing view is found before the cell is cleared
  CHECK(s.store().find("spm")->active == digital::Representation::abstract);
  // A LEF view without the block's MACRO fails after the cell was cleared.
  write_file(block / "lef" / "spm.lef", "VERSION 5.7 ;\nEND LIBRARY\n");
  REQUIRE_FALSE(s.session.run("block representation spm abstract").ok());
  CHECK(spm->flags().no_edit);
  CHECK(hefesto::cell::is_block_cell(*spm));
  CHECK(property_text(*spm, "HEFESTO_BLOCK") == "spm");
}

// Regression: detaching a full block copied the uses of its subcells,
// read-only GDS cells that are never saved, so the saved copy referenced
// cells that do not exist after reopening.
TEST_CASE("detaching a full block flattens its subcells into the copy",
          "[cap:digital-flow-block-import][req:Read-only block cells]") {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  REQUIRE(s.session.run("block detach spm spm_edit").ok());
  db::CellDef* copy = s.editor().cells.find("spm_edit");
  REQUIRE(copy != nullptr);
  CHECK(copy->uses().empty());
  CHECK_FALSE(copy->flags().no_edit);
  // cell_a (1 µm of metal1 at (5, 5) µm; 10 nm units) is painted into the copy.
  const auto metal1 = s.editor().technology->find_type("metal1");
  REQUIRE(metal1.ok());
  hefesto::tech::TypeMask mask;
  mask.set(*metal1.id);
  std::int64_t area = 0;
  const db::Rect cell_a{500, 500, 600, 600};
  copy->plane(*s.editor().technology->home_plane(*metal1.id)).enumerate(cell_a, mask, [&](const db::TileView& t) {
    const std::int64_t w = std::min(t.area.x1, cell_a.x1) - std::max(t.area.x0, cell_a.x0);
    const std::int64_t h = std::min(t.area.y1, cell_a.y1) - std::max(t.area.y0, cell_a.y0);
    area += w > 0 && h > 0 ? w * h : 0;
    return true;
  });
  CHECK(area == 100 * 100);
  // The saved copy names no subcell.
  copy->flags().modified = true;
  const auto saved = s.scratch.dir / "spm_edit.mag";
  s.editor().edit_cell = copy;
  s.editor().edit_root = copy;
  REQUIRE(s.session.run("save " + saved.generic_string()).ok());
  const std::string text = read_file(saved);
  CHECK(text.find("\nuse ") == std::string::npos);
  CHECK(text.find("<< metal1 >>") != std::string::npos);
}

// Regression: set_block_halo changed the manifest in memory before writing
// it, so a failed write left memory and disk disagreeing.
TEST_CASE("a halo whose manifest cannot be written is not set",
          "[cap:digital-flow-mixed-signal][req:Placement halo and keep-out]") {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  REQUIRE(digital::set_block_halo(s.editor(), "spm", "2").ok());
  CHECK(digital::block_halo(s.editor(), "spm") == "2");
  // A folder in place of block.json makes the atomic write fail.
  const auto manifest = s.project / "blocks" / "spm" / "block.json";
  const std::string text = read_file(manifest);
  std::filesystem::remove(manifest);
  std::filesystem::create_directories(manifest / "x");
  CHECK_FALSE(digital::set_block_halo(s.editor(), "spm", "5").ok());
  CHECK(digital::block_halo(s.editor(), "spm") == "2");
  CHECK(text.find("\"halo\": \"2\"") != std::string::npos);
}

// Round 3 (tasks.md 4.8, the 4.6 open item): the subcells of a full block
// carry HEFESTO_BLOCK_OF, so hook H3's refusal names the block instead of
// the generic read-only text.
TEST_CASE("Paint into a subcell of a full block names the block",
          "[cap:digital-flow-block-import][req:Read-only block cells]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    BlockSession s{compat};
    REQUIRE(s.import_final("spm_final").ok());
    db::CellDef* cell_a = s.editor().cells.find("cell_a");
    REQUIRE(cell_a != nullptr);
    CHECK(property_text(*cell_a, "HEFESTO_BLOCK_OF") == "spm");
    CHECK(property_text(*s.editor().cells.find("spm"), "HEFESTO_BLOCK_OF").empty());
    auto& e = s.editor();
    REQUIRE(e.windows.open_frame(cell_a).ok());
    e.edit_cell = cell_a;
    e.edit_root = cell_a;
    e.box = db::Rect{0, 0, 10, 10};
    e.box_root = cell_a;
    const auto r = s.session.run("paint metal1");
    REQUIRE_FALSE(r.ok());
    REQUIRE_FALSE(r.diagnostics.empty());
    CHECK(r.diagnostics.back().code == "DIGITAL-BLOCK-008");
    CHECK(r.diagnostics.back().text ==
          "cell_a is a read-only cell of imported block spm; use \"block detach spm <new name>\" for an editable copy.");
  }
}

// Round 3 (tasks.md 12.1; Q-DIGITAL-97..99): `block extraction`.
TEST_CASE("Transistor-level extraction uses the full representation", REPS) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  const db::CellDef* spm = s.editor().cells.find("spm");
  REQUIRE(spm != nullptr);
  auto r = s.session.run("block extraction spm");
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "abstract");
  // Shown abstract first: transistor switches it to the full representation.
  REQUIRE(s.session.run("block representation spm abstract").ok());
  CHECK(property_text(*spm, "LEFview") == "TRUE");
  r = s.session.run("block extraction spm transistor");
  INFO((r.diagnostics.empty() ? std::string{} : r.diagnostics.back().text));
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "transistor");
  CHECK(s.store().find("spm")->active == digital::Representation::full);
  CHECK(spm->properties().find("LEFview") == nullptr);  // extracted from its full contents
  CHECK(spm->flags().no_edit);
  CHECK(read_file(s.project / "blocks" / "spm" / "block.json").find("\"extraction\": \"transistor\"") !=
        std::string::npos);
  // The abstract representation always extracts as an abstract black box.
  REQUIRE(s.session.run("block representation spm abstract").ok());
  CHECK(property_text(*spm, "LEFview") == "TRUE");
  REQUIRE(s.session.run("block representation spm full").ok());
  CHECK(spm->properties().find("LEFview") == nullptr);
  // Back to abstract extraction: LEFview returns with the full representation kept.
  REQUIRE(s.session.run("block extraction spm abstract").ok());
  CHECK(property_text(*spm, "LEFview") == "TRUE");
  CHECK(s.store().find("spm")->active == digital::Representation::full);
  CHECK(read_file(s.project / "blocks" / "spm" / "block.json").find("extraction") == std::string::npos);
  CHECK_FALSE(s.session.run("block extraction spm gate").ok());
  CHECK_FALSE(s.session.run("block extraction nosuch transistor").ok());
}

TEST_CASE("Transistor-level extraction is refused without a GDS view", REPS) {
  BlockSession s;
  const auto source = s.fixture("spm_final");
  std::filesystem::remove_all(source / "gds");
  std::filesystem::remove_all(source / "klayout_gds");
  REQUIRE(s.import_final("spm_final").ok());
  const auto r = s.session.run("block extraction spm transistor");
  REQUIRE_FALSE(r.ok());
  REQUIRE_FALSE(r.diagnostics.empty());
  CHECK(r.diagnostics.back().code == "DIGITAL-BLOCK-004");
  CHECK(r.diagnostics.back().severity == hefesto::diag::Severity::error);
  CHECK(r.diagnostics.back().text.find("no GDS view") != std::string::npos);
  CHECK(read_file(s.project / "blocks" / "spm" / "block.json").find("extraction") == std::string::npos);
  const db::CellDef* spm = s.editor().cells.find("spm");
  REQUIRE(spm != nullptr);
  CHECK(property_text(*spm, "LEFview") == "TRUE");
}
