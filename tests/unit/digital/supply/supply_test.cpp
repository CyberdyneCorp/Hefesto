// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Supply hookup (digital-flow-mixed-signal "Supply hookup"; tasks.md 5.3;
// golden DF-MS-03): supply maps in HEFESTO_BLOCK_SUPPLY through the
// Q-DIGITAL-15 codec (defaults by name, only non-default entries stored,
// rename/delete, stale entries dropped at load), and the supply check
// (DIGITAL-PLACE-004 unconnected, -005 wrong net, -006 short).
// Owner: PLACE.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

#include "hefesto/db/property.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/supply/supply.hpp"
#include "place/place_fixture.hpp"

namespace db = hefesto::db;
namespace digital = hefesto::digital;
using digital::test::PlaceSession;

namespace {

/// `top` with instance `id` of block `name` (spm ports) at (5000, 5000):
/// VPWR at (5000..5100, 5900..6000), VGND at (5000..5100, 5000..5100).
db::CellUse* supply_instance(PlaceSession& s, const std::string& name, const std::string& id = "u_spm") {
  db::CellDef* block = s.block(name, db::Rect{0, 0, 1000, 1000}, digital::test::spm_ports());
  return s.place(*s.top, *block, db::translation(5000, 5000), id);
}

std::string supply_property(const db::CellDef& def) {
  const db::PropertyValue* v = def.properties().find(digital::kSupplyProperty);
  return v == nullptr ? std::string{} : db::property_text(*v);
}

}  // namespace

TEST_CASE("Supply pins default to the parent net of their name",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  PlaceSession s;
  (void)supply_instance(s, "sup_a");
  const digital::SupplyMap map = digital::effective_supply_map(*s.top, "u_spm");
  CHECK(map == digital::SupplyMap{{"VGND", "VGND"}, {"VPWR", "VPWR"}});
  const digital::BlockSupplyPins pins = digital::block_supply_pins(*s.top->uses().front()->def);
  CHECK(pins.power == std::vector<std::string>{"VPWR"});
  CHECK(pins.ground == std::vector<std::string>{"VGND"});
}

TEST_CASE("block supply map stores only the entries that differ from the default",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  PlaceSession s;
  (void)supply_instance(s, "sup_b");
  auto r = s.run("block supply map u_spm VPWR vccd1 VGND VGND");
  INFO(digital::test::texts(r));
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "VGND VGND VPWR vccd1");
  CHECK(supply_property(*s.top) == "{u_spm {VPWR vccd1}}");
  r = s.run("block supply map u_spm VPWR VPWR");
  REQUIRE(r.ok());
  CHECK(s.top->properties().find(digital::kSupplyProperty) == nullptr);
  CHECK_FALSE(s.run("block supply map u_spm nosuch x").ok());
  CHECK_FALSE(s.run("block supply map u_none VPWR x").ok());
}

TEST_CASE("A supply map edit is undone with its command", "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  // Native: undoable with magic-compat ON too, where Magic undoes no property.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    PlaceSession s{compat};
    (void)supply_instance(s, "sup_c");
    s.settle();
    REQUIRE(s.run("block supply map u_spm VPWR vdda1").ok());
    REQUIRE_FALSE(supply_property(*s.top).empty());
    REQUIRE(s.run("undo").ok());
    CHECK(supply_property(*s.top).empty());
    REQUIRE(s.run("redo").ok());
    CHECK(supply_property(*s.top) == "{u_spm {VPWR vdda1}}");
  }
}

TEST_CASE("Supply pin on the wrong net",
          "[cap:digital-flow-mixed-signal][req:Supply hookup][golden:DF-MS-03]") {
  PlaceSession s;
  (void)supply_instance(s, "sup_d");
  REQUIRE(s.run("block supply map u_spm VPWR vccd1 VGND vssd1").ok());
  // Metal from VPWR to a parent rail labelled vdda1; a separate vssd1 rail on VGND.
  s.paint(*s.top, "metal1", db::Rect{5000, 5950, 5100, 7000});
  s.paint(*s.top, "metal1", db::Rect{4000, 7000, 8000, 7100});
  s.label(*s.top, "vdda1", "metal1", db::Rect{4000, 7000, 4100, 7100});
  s.paint(*s.top, "metal1", db::Rect{4000, 5000, 5050, 5050});
  s.label(*s.top, "vssd1", "metal1", db::Rect{4000, 5000, 4010, 5050});
  const auto report = digital::supply_check(s.editor, *s.top);
  REQUIRE(report.ok());
  REQUIRE(report.value().findings.size() == 1);
  const auto& d = report.value().findings[0];
  CHECK(d.code == digital::codes::kSupplyWrongNet);
  CHECK(d.text == "u_spm/VPWR is connected to vdda1 instead of vccd1.");
}

TEST_CASE("Unconnected and shorted supply pins are reported",
          "[cap:digital-flow-mixed-signal][req:Supply hookup][golden:DF-MS-03]") {
  PlaceSession s;
  (void)supply_instance(s, "sup_e");
  auto report = digital::supply_check(s.editor, *s.top);
  REQUIRE(report.ok());
  REQUIRE(report.value().findings.size() == 2);
  CHECK(report.value().findings[0].code == digital::codes::kSupplyUnconnected);
  CHECK(report.value().findings[0].text.starts_with("u_spm/VPWR is not connected"));
  CHECK(report.value().findings[1].text.starts_with("u_spm/VGND is not connected"));
  // One metal1 strip touching both pins shorts VPWR and VGND.
  s.paint(*s.top, "metal1", db::Rect{4900, 5000, 5010, 6000});
  report = digital::supply_check(s.editor, *s.top);
  REQUIRE(report.ok());
  REQUIRE(report.value().findings.size() == 1);
  CHECK(report.value().findings[0].code == digital::codes::kSupplyShort);
  CHECK(report.value().findings[0].text == "u_spm/VPWR (VPWR) is shorted to u_spm/VGND.");
}

TEST_CASE("block supply check answers the findings as a Tcl list",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  PlaceSession s;
  (void)supply_instance(s, "sup_f");
  const auto r = s.run("block supply check");
  REQUIRE(r.ok());
  CHECK(r.value.to_string().starts_with("{DIGITAL-PLACE-004 {u_spm/VPWR is not connected"));
}

TEST_CASE("Supply map survives reopening", "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  std::string saved;
  {
    PlaceSession s;
    (void)supply_instance(s, "sup_g");
    s.top->set_file_path("/work/top");
    REQUIRE(s.run("block supply map u_spm VPWR vdda1").ok());
    s.editor.search_paths.path = {"/work"};
    const auto r = s.run("save");
    INFO(digital::test::texts(r));
    REQUIRE(r.ok());
    auto text = s.services.view().files.read("/work/top.mag");
    REQUIRE(text.ok());
    saved = text.value();
    CHECK(saved.find("HEFESTO_BLOCK_SUPPLY") != std::string::npos);
  }
  PlaceSession again;
  again.block("sup_g", db::Rect{0, 0, 1000, 1000}, digital::test::spm_ports());
  REQUIRE(again.services.view().files.create_directories("/work").ok());
  REQUIRE(again.services.view().files.write_atomic("/work/reopened.mag", saved).ok());
  again.editor.search_paths.path = {"/work"};
  const auto r = again.run("load reopened");
  INFO(digital::test::texts(r));
  REQUIRE(r.ok());
  db::CellDef* top = again.editor.cells.find("reopened");
  REQUIRE(top != nullptr);
  CHECK(digital::effective_supply_map(*top, "u_spm").at("VPWR") == "vdda1");
}

TEST_CASE("Renaming or deleting an instance updates the supply map",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  PlaceSession s;
  (void)supply_instance(s, "sup_h");
  REQUIRE(s.run("block supply map u_spm VPWR vdda1").ok());
  db::CellUse* use = db::find_use(*s.top, "u_spm");
  REQUIRE(use != nullptr);
  use->id = "u_core";  // as `identify` leaves it; the command then calls the hook
  REQUIRE(digital::rename_supply_instance(s.editor, *s.top, "u_spm", "u_core").ok());
  CHECK(supply_property(*s.top) == "{u_core {VPWR vdda1}}");
  REQUIRE(digital::drop_supply_instance(s.editor, *s.top, "u_core").ok());
  CHECK(supply_property(*s.top).empty());
}

TEST_CASE("Entries of missing instances are dropped at load with a note",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  PlaceSession s;
  (void)supply_instance(s, "sup_i");
  db::set_property(*s.top, digital::kSupplyProperty,
                   db::PropertyValue{std::string{"{u_gone {VPWR x}} {u_spm {VPWR vdda1}}"}});
  CHECK(digital::read_supply_maps(*s.top) == digital::SupplyMaps{{"u_spm", {{"VPWR", "vdda1"}}}});
  const auto note = digital::prune_supply_maps(*s.top);
  REQUIRE(note);
  CHECK(note->severity == hefesto::diag::Severity::info);
  CHECK(note->text.find("u_gone") != std::string::npos);
  CHECK(supply_property(*s.top) == "{u_spm {VPWR vdda1}}");
  CHECK_FALSE(digital::prune_supply_maps(*s.top));
}

// --- hook H6 (round 3, tasks.md 5.3): the commands that rename and delete
// instances carry the supply map with them, in their own undo step. Native:
// undone with magic-compat ON (where Magic undoes no property) and OFF.

TEST_CASE("identify moves the supply map entry and undo restores it",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    PlaceSession s{compat};
    (void)supply_instance(s, "sup_ren");
    REQUIRE(s.run("block supply map u_spm VPWR vdda1").ok());
    REQUIRE(s.run("select cell u_spm").ok());
    s.settle();
    const auto renamed = s.run("identify u_core");
    INFO(digital::test::texts(renamed));
    REQUIRE(renamed.ok());
    CHECK(supply_property(*s.top) == "{u_core {VPWR vdda1}}");
    CHECK(digital::effective_supply_map(*s.top, "u_core").at("VPWR") == "vdda1");
    REQUIRE(s.run("undo").ok());
    CHECK(db::find_use(*s.top, "u_spm") != nullptr);
    CHECK(supply_property(*s.top) == "{u_spm {VPWR vdda1}}");
    REQUIRE(s.run("redo").ok());
    CHECK(db::find_use(*s.top, "u_core") != nullptr);
    CHECK(supply_property(*s.top) == "{u_core {VPWR vdda1}}");
  }
}

TEST_CASE("delete drops the supply map entry and undo restores it",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    PlaceSession s{compat};
    (void)supply_instance(s, "sup_del");
    REQUIRE(s.run("block supply map u_spm VPWR vdda1").ok());
    REQUIRE(s.run("select cell u_spm").ok());
    s.settle();
    const auto deleted = s.run("delete");
    INFO(digital::test::texts(deleted));
    REQUIRE(deleted.ok());
    REQUIRE(db::find_use(*s.top, "u_spm") == nullptr);
    CHECK(supply_property(*s.top).empty());
    REQUIRE(s.run("undo").ok());
    CHECK(db::find_use(*s.top, "u_spm") != nullptr);
    CHECK(supply_property(*s.top) == "{u_spm {VPWR vdda1}}");
    REQUIRE(s.run("redo").ok());
    CHECK(supply_property(*s.top).empty());
  }
}

TEST_CASE("an instance without a supply map entry changes no property",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  PlaceSession s;
  (void)supply_instance(s, "sup_none");
  (void)supply_instance(s, "sup_other", "u_other");
  REQUIRE(s.run("block supply map u_other VPWR vdda1").ok());
  REQUIRE(s.run("select cell u_spm").ok());
  REQUIRE(s.run("identify u_core").ok());
  REQUIRE(s.run("select cell u_core").ok());
  REQUIRE(s.run("delete").ok());
  CHECK(supply_property(*s.top) == "{u_other {VPWR vdda1}}");
}

TEST_CASE("Supply map entries of missing instances are dropped when the cell loads",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    std::string saved;
    {
      PlaceSession s{compat};
      (void)supply_instance(s, "sup_load");
      s.top->set_file_path("/work/top");
      REQUIRE(s.run("block supply map u_spm VPWR vdda1").ok());
      s.editor.search_paths.path = {"/work"};
      REQUIRE(s.run("save").ok());
      auto text = s.services.view().files.read("/work/top.mag");
      REQUIRE(text.ok());
      saved = text.value();
    }
    // The file as another tool left it: an entry for an instance it no longer has.
    const std::string_view kept = "{u_spm {VPWR vdda1}}";
    const auto at = saved.find(kept);
    REQUIRE(at != std::string::npos);
    saved.replace(at, kept.size(), "{u_gone {VPWR x}} {u_spm {VPWR vdda1}}");
    PlaceSession again{compat};
    again.block("sup_load", db::Rect{0, 0, 1000, 1000}, digital::test::spm_ports());
    REQUIRE(again.services.view().files.create_directories("/work").ok());
    REQUIRE(again.services.view().files.write_atomic("/work/stale.mag", saved).ok());
    again.editor.search_paths.path = {"/work"};
    const auto r = again.run("load stale");
    INFO(digital::test::texts(r));
    REQUIRE(r.ok());
    db::CellDef* top = again.editor.cells.find("stale");
    REQUIRE(top != nullptr);
    CHECK(supply_property(*top) == "{u_spm {VPWR vdda1}}");  // pruned at load, before any read of the map
    CHECK_FALSE(top->flags().modified);
    // The information note names the dropped instance (H6 read observer).
    const auto note = std::find_if(r.diagnostics.begin(), r.diagnostics.end(),
                                   [](const auto& d) { return d.code == "DIGITAL-PLACE-007"; });
    REQUIRE(note != r.diagnostics.end());
    CHECK(note->severity == hefesto::diag::Severity::info);
    CHECK(note->text.find("u_gone") != std::string::npos);
  }
}
