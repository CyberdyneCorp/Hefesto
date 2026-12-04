// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Block update (openspec/changes/m10-digital-flow tasks.md 4.9;
// Q-DIGITAL-15; unit replay of DF-IMP-13).
//
// Owner: IMPORT (core workstream).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <string>

#include "block_fixture.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/digital/block/properties.hpp"
#include "hefesto/digital/block/update/update.hpp"

namespace db = hefesto::db;
namespace digital = hefesto::digital;
namespace fs = std::filesystem;
using hefesto::digital::test::BlockSession;
using hefesto::digital::test::read_file;
using hefesto::digital::test::write_file;

#define UPDATE "[cap:digital-flow-block-import][req:Block update]"

namespace {

std::string stale_of(const db::CellDef& parent) {
  const db::PropertyValue* value = parent.properties().find("HEFESTO_BLOCK_STALE");
  const std::string* text = value != nullptr ? std::get_if<std::string>(value) : nullptr;
  return text != nullptr ? *text : std::string{};
}

// Drops pin `b` from the run's LEF (the "new run").
void remove_pin_b(const fs::path& final_dir) {
  const fs::path lef = final_dir / "lef" / "spm.lef";
  std::string text = read_file(lef);
  const auto begin = text.find("  PIN b\n");
  const auto end = text.find("  END b\n") + 8;
  text.erase(begin, end - begin);
  write_file(lef, text);
}

}  // namespace

TEST_CASE("pin diff lists added, removed, renamed by position and moved pins", UPDATE) {
  auto before = digital::scan_lef("MACRO m\n PIN a\n PORT\n LAYER metal1 ;\n RECT 0 0 1 1 ;\n END\n END a\n"
                                  " PIN b\n END b\n PIN c\n END c\nEND m\n", {});
  auto after = digital::scan_lef("MACRO m\n PIN a\n PORT\n LAYER metal1 ;\n RECT 0 0 2 2 ;\n END\n END a\n"
                                 " PIN b2\n END b2\n PIN d\n END d\n PIN e\n END e\nEND m\n", {});
  REQUIRE(before.ok());
  REQUIRE(after.ok());
  const digital::PinDiff diff = digital::diff_pins(before.value().macros.front(), after.value().macros.front());
  CHECK(diff.moved == std::vector<std::string>{"a"});
  CHECK(diff.renamed == std::vector<std::pair<std::string, std::string>>{{"b", "b2"}, {"c", "d"}});
  CHECK(diff.added == std::vector<std::string>{"e"});
  CHECK(diff.removed.empty());
  CHECK(diff.changes_connections());
}

TEST_CASE("Pin removed by an update (DF-IMP-13)", UPDATE) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  db::CellDef* spm = s.editor().cells.find("spm");
  auto top = s.editor().cells.create("top", s.editor().technology->plane_count());
  REQUIRE(top.ok());
  top.value()->flags().available = true;
  for (const auto& [id, x] : {std::pair{"u_spm", 0}, std::pair{"u_spm_1", 20000}}) {
    db::PlaceOptions options;
    options.id = id;
    options.transform = db::Transform{1, 0, x, 0, 1, 0};
    REQUIRE(db::place(*top.value(), *spm, options).ok());
  }
  s.editor().undo.close_step();  // the placements are their own step
  remove_pin_b(s.fixture("spm_final"));
  auto plan = digital::plan_update(s.editor(), "spm");
  REQUIRE(plan.ok());
  CHECK(plan.value().pins.removed == std::vector<std::string>{"b"});  // listed for confirmation
  CHECK(plan.value().views_changed == std::vector<std::string>{"lef"});
  REQUIRE(digital::commit_update(s.editor(), plan.value()).ok());
  CHECK(db::find_use(*top.value(), "u_spm")->transform == db::Transform{1, 0, 0, 0, 1, 0});
  CHECK(db::find_use(*top.value(), "u_spm_1")->transform == db::Transform{1, 0, 20000, 0, 1, 0});
  auto stale = digital::decode_stale(stale_of(*top.value()));
  REQUIRE(stale.ok());
  CHECK(stale.value() == digital::StaleInstances{"u_spm", "u_spm_1"});  // both carry the warning
  CHECK(read_file(s.project / "blocks" / "spm" / "lef" / "spm.lef").find("PIN b\n") == std::string::npos);
  CHECK(fs::exists(s.project / "blocks" / ".spm.undo"));
  // The update is one undoable operation.
  REQUIRE(s.session.run("undo").ok());
  CHECK(stale_of(*top.value()).empty());
  CHECK(read_file(s.project / "blocks" / "spm" / "lef" / "spm.lef").find("PIN b\n") != std::string::npos);
}

TEST_CASE("a failed stopping check leaves the block unchanged", UPDATE) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  const std::string before = read_file(s.project / "blocks" / "spm" / "block.json");
  const fs::path lef = s.fixture("spm_final") / "lef" / "spm.lef";
  std::string text = read_file(lef);
  for (std::size_t at = text.find("spm"); at != std::string::npos; at = text.find("spm", at + 5)) {
    text.replace(at, 3, "other");
  }
  write_file(lef, text);
  auto plan = digital::plan_update(s.editor(), "spm");
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == "DIGITAL-BLOCK-014");
  CHECK(plan.error().text.find("DIGITAL-BLOCK-005") != std::string::npos);
  CHECK(read_file(s.project / "blocks" / "spm" / "block.json") == before);
}

TEST_CASE("an unreachable source stops the update", UPDATE) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  fs::remove_all(s.fixture("spm_final"));
  auto plan = digital::plan_update(s.editor(), "spm");
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == "DIGITAL-BLOCK-014");
  CHECK(plan.error().text.find("not reachable") != std::string::npos);
}

namespace {

void remove_pin(const fs::path& final_dir, const std::string& pin) {
  const fs::path lef = final_dir / "lef" / "spm.lef";
  std::string text = read_file(lef);
  const auto begin = text.find("  PIN " + pin + "\n");
  const auto end = text.find("  END " + pin + "\n");
  REQUIRE(begin != std::string::npos);
  text.erase(begin, end + pin.size() + 7 - begin);
  write_file(lef, text);
}

void update(BlockSession& s) {
  auto plan = digital::plan_update(s.editor(), "spm");
  REQUIRE(plan.ok());
  REQUIRE(digital::commit_update(s.editor(), plan.value()).ok());
  s.editor().undo.close_step();
}

}  // namespace

// Regression: the update's undo folder holds only the version the latest
// update replaced (Q-DIGITAL-47); undoing an earlier update swapped that
// folder in anyway and restored the newest version instead of the oldest.
TEST_CASE("undoing an update whose kept version was replaced changes nothing", UPDATE) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  const fs::path stored_lef = s.project / "blocks" / "spm" / "lef" / "spm.lef";
  remove_pin(s.fixture("spm_final"), "b");
  update(s);  // v0 -> v1 (no pin b)
  remove_pin(s.fixture("spm_final"), "y");
  update(s);  // v1 -> v2 (no pin y)
  REQUIRE(read_file(stored_lef).find("PIN y\n") == std::string::npos);
  REQUIRE(s.session.run("undo").ok());  // back to v1
  CHECK(read_file(stored_lef).find("PIN y\n") != std::string::npos);
  CHECK(read_file(stored_lef).find("PIN b\n") == std::string::npos);
  (void)s.session.run("undo");  // v0 is gone: the block stays v1
  CHECK(read_file(stored_lef).find("PIN y\n") != std::string::npos);
  CHECK(read_file(stored_lef).find("PIN b\n") == std::string::npos);
  const auto& notes = s.store().find("spm")->notes;
  CHECK(std::any_of(notes.begin(), notes.end(), [](const auto& d) { return d.code == "DIGITAL-BLOCK-014"; }));
}

// Regression: an update of a block imported from loose files rebuilt every
// source path from the first file's folder, so files from other folders
// were missed or replaced by same-named files (proposed Q-DIGITAL-55).
TEST_CASE("a block imported from loose files is not updated", UPDATE) {
  BlockSession s;
  const fs::path src = s.fixture("spm_final");
  digital::ImportSource source;
  source.kind = digital::ImportKind::files;
  source.files = {src / "gds" / "spm.gds", src / "lef" / "spm.lef"};
  auto planned = digital::plan_import(source, s.view(), s.store().limits());
  REQUIRE(planned.ok());
  REQUIRE(digital::commit_import(s.editor(), planned.value()).ok());
  auto plan = digital::plan_update(s.editor(), "spm");
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == "DIGITAL-BLOCK-014");
  CHECK(plan.error().text.find("loose files") != std::string::npos);
}

// Regression (Q-DIGITAL-46): a malformed HEFESTO_BLOCK_STALE value was
// silently replaced; it is now reported with DIGITAL-BLOCK-002.
TEST_CASE("a malformed HEFESTO_BLOCK_STALE value is reported by the update", UPDATE) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  db::CellDef* spm = s.editor().cells.find("spm");
  auto top = s.editor().cells.create("top", s.editor().technology->plane_count());
  REQUIRE(top.ok());
  top.value()->flags().available = true;
  db::PlaceOptions options;
  options.id = "u_spm";
  REQUIRE(db::place(*top.value(), *spm, options).ok());
  db::set_property(*top.value(), "HEFESTO_BLOCK_STALE", db::PropertyValue{std::string{"{unbalanced"}});
  s.editor().undo.close_step();
  remove_pin(s.fixture("spm_final"), "b");
  auto plan = digital::plan_update(s.editor(), "spm");
  REQUIRE(plan.ok());
  auto committed = digital::commit_update(s.editor(), plan.value());
  REQUIRE(committed.ok());
  const auto& notes = committed.value();
  CHECK(std::any_of(notes.begin(), notes.end(), [](const auto& d) {
    return d.code == "DIGITAL-BLOCK-002" && d.text.find("HEFESTO_BLOCK_STALE") != std::string::npos;
  }));
  CHECK(stale_of(*top.value()) == "u_spm");
}
