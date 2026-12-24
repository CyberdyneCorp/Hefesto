// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `sealring wrap` and `sealring find` on the synthetic sky130A PDK
// (sealring_fixture.hpp) and, when the pinned `ihp` set is present, on
// ihp-sg13g2: placement at the recipe's inner offset, the sealed extent,
// TAPEOUT-SEALRING-021 (Q-TAPEOUT-39), one undo step that leaves the files
// in place ("Undo a wrap"), recognition of a ring (Q-TAPEOUT-42) and no
// recognition without one.
// Owner: WRAP.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>
#include <string_view>

#include "hefesto/cmd/value.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/tapeout/sealring/place/place.hpp"
#include "ihp/ihp_fixture.hpp"
#include "sealring_fixture.hpp"

namespace sr = hefesto::tapeout::sealring;
namespace place = hefesto::tapeout::sealring::place;
namespace test = hefesto::tapeout::sealring::test;
namespace db = hefesto::db;

namespace {

// A top cell `chip` whose boundary is 0 0 w h µm (FIXED_BBOX; the property
// command reads it in lambda).
void make_chip(test::Console& c, std::int64_t w_um, std::int64_t h_um) {
  const double per_lambda = place::nm_per_unit(c.editor) * static_cast<double>(c.editor.grid.internal) /
                            static_cast<double>(c.editor.grid.lambda);
  const auto units = [&](std::int64_t um) {
    return std::to_string(static_cast<std::int64_t>(static_cast<double>(um) * 1000.0 / per_lambda));
  };
  REQUIRE(c.run("load chip").ok());
  REQUIRE(c.run("property FIXED_BBOX \"0 0 " + units(w_um) + " " + units(h_um) + "\"").ok());
}

const db::CellUse* use_of(const db::CellDef& parent, std::string_view child) {
  for (const auto& use : parent.uses()) {
    if (use->def != nullptr && use->def->name() == child) {
      return use.get();
    }
  }
  return nullptr;
}

namespace platform_files {

// A captured golden output copied into the console's file system.
void copy_golden(test::Console& c, std::string_view case_id, std::string_view file, const std::string& to) {
  const auto text = test::golden_expected(case_id, file);
  REQUIRE(text.has_value());
  REQUIRE(c.fs().create_directories(std::filesystem::path{to}.parent_path()).ok());
  REQUIRE(c.fs().write_atomic(to, *text).ok());
}

}  // namespace platform_files

db::Coord nm_units(const test::Console& c, double nm) {
  return static_cast<db::Coord>(nm / place::nm_per_unit(c.editor));
}

}  // namespace

TEST_CASE("Wrap chip", "[cap:tapeout-seal-ring][req:sky130 seal ring placement][req:Wrap chip for every recipe]") {
  test::Console c;
  make_chip(c, 1000, 1000);
  const auto r = c.run("sealring wrap");
  INFO(test::first_code(r) << ": " << test::first_text(r));
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "chip_sealed");
  const db::CellDef* sealed = c.editor.cells.find("chip_sealed");
  REQUIRE(sealed != nullptr);
  const db::CellUse* ring = use_of(*sealed, "advSeal_6um_gen");
  const db::CellUse* chip = use_of(*sealed, "chip");
  REQUIRE(ring != nullptr);
  REQUIRE(chip != nullptr);
  CHECK(ring->transform == db::kIdentity);
  CHECK(chip->transform == db::translation(nm_units(c, 6000), nm_units(c, 6000)));
  const auto found = place::find_seal_ring(c.editor, *sealed);
  REQUIRE(found.has_value());
  CHECK(found->recipe == "sky130A");
  CHECK(found->outer == db::Rect{0, 0, nm_units(c, 1'012'000), nm_units(c, 1'012'000)});
  CHECK(found->inner == db::Rect{nm_units(c, 6000), nm_units(c, 6000), nm_units(c, 1'006'000), nm_units(c, 1'006'000)});
  CHECK(c.exists("advSeal_6um_gen.gds"));
}

TEST_CASE("Ring from the reference script", "[cap:tapeout-seal-ring][req:Seal ring recognition]") {
  // The abstract view open_pdks sky130_gen_sealring.py wrote for 1000 x 1000
  // µm (TAPEOUT-SEAL-01's captured output), placed in a top cell.
  test::Console c;
  platform_files::copy_golden(c, "TAPEOUT-SEAL-01", "out__advSeal_6um_gen.mag", "/ref/advSeal_6um_gen.mag");
  platform_files::copy_golden(c, "TAPEOUT-SEAL-01", "out__seal_ring_corner_abstract.mag",
                              "/ref/seal_ring_corner_abstract.mag");
  REQUIRE(c.run("load top").ok());
  const auto placed = c.run("getcell /ref/advSeal_6um_gen child 0 0 parent 0 0");
  INFO(test::first_code(placed) << ": " << test::first_text(placed));
  REQUIRE(placed.ok());
  const auto found = place::find_seal_ring(c.editor, *c.editor.cells.find("top"));
  REQUIRE(found.has_value());
  CHECK(found->recipe == "sky130A");
  CHECK(found->outer == db::Rect{0, 0, nm_units(c, 1'012'000), nm_units(c, 1'012'000)});
  CHECK(found->inner == db::Rect{nm_units(c, 6000), nm_units(c, 6000), nm_units(c, 1'006'000), nm_units(c, 1'006'000)});
}

TEST_CASE("sealring find on Hefesto's own ring", "[cap:tapeout-seal-ring][req:Seal ring recognition]") {
  // `sealring find` returns {recipe instance {outer} {inner}} in µm.
  test::Console c;
  make_chip(c, 1000, 1000);
  REQUIRE(c.run("sealring wrap").ok());
  const auto r = c.run("sealring find chip_sealed");
  REQUIRE(r.ok());
  const std::string text = r.value.to_string();
  INFO(text);
  CHECK(text.starts_with("sky130A "));
  CHECK(text.ends_with(" {0.000 0.000 1012.000 1012.000} {6.000 6.000 1006.000 1006.000}"));
}

TEST_CASE("no ring is found in a cell without one", "[cap:tapeout-seal-ring][req:Seal ring recognition]") {
  test::Console c;
  make_chip(c, 1000, 1000);
  const auto r = c.run("sealring find");
  REQUIRE(r.ok());
  CHECK(r.value.to_string().empty());
  CHECK_FALSE(place::find_seal_ring(c.editor, *c.editor.cells.find("chip")).has_value());
  CHECK(test::first_code(c.run("sealring find nosuchcell")) == "TAPEOUT-SEALRING-001");
}

TEST_CASE("gf180mcu ring read from GDS", "[cap:tapeout-seal-ring][req:Seal ring recognition]") {
  // Q-TAPEOUT-198 (a), both modes: the gf180mcuD technology keeps no 167/5
  // shapes, so the ring is the `sealring` cell the reference script writes.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    test::Console c{"gf180mcuD", false};
    c.compat(compat);
    REQUIRE(c.run("load sealring").ok());
    REQUIRE(c.run("property FIXED_BBOX \"0 0 1000 1000\"").ok());
    REQUIRE(c.run("load chip_top").ok());
    REQUIRE(c.run("getcell sealring child 0 0 parent 0 0").ok());
    const auto found = place::find_seal_ring(c.editor, *c.editor.cells.find("chip_top"));
    REQUIRE(found.has_value());
    CHECK(found->recipe == "gf180mcuD");
    CHECK(found->outer == db::Rect{0, 0, 1000, 1000});
    CHECK_FALSE(place::find_seal_ring(c.editor, *c.editor.cells.find("sealring")).has_value());
  }
}

TEST_CASE("an existing <top>_sealed needs -force, in both modes", "[cap:tapeout-seal-ring][req:Wrap chip for every recipe]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    test::Console c;
    c.compat(compat);
    make_chip(c, 1000, 1000);
    REQUIRE(c.run("sealring wrap").ok());
    REQUIRE(c.run("load chip").ok());
    const auto again = c.run("sealring wrap");
    CHECK(test::first_code(again) == "TAPEOUT-SEALRING-021");
    CHECK(test::first_text(again).find("chip_sealed") != std::string::npos);
    const auto forced = c.run("sealring wrap -force");
    INFO(test::first_code(forced) << ": " << test::first_text(forced));
    CHECK(forced.ok());
  }
}

TEST_CASE("Undo a wrap", "[cap:tapeout-seal-ring][req:Wrap chip for every recipe]") {
  test::Console c;
  make_chip(c, 1000, 1000);
  REQUIRE(c.run("sealring wrap").ok());
  REQUIRE(c.editor.cells.find("chip_sealed") != nullptr);
  const auto undone = c.run("undo");
  INFO(test::first_code(undone) << ": " << test::first_text(undone));
  REQUIRE(undone.ok());
  // The wrap is one undo step: after one undo `chip_sealed` and the ring
  // cells it read are gone, `chip` is kept and the files stay on disk.
  CHECK(c.editor.cells.find("chip_sealed") == nullptr);
  CHECK(c.editor.cells.find("advSeal_6um_gen") == nullptr);
  CHECK(c.editor.cells.find("seal_ring_corner_abstract") == nullptr);
  CHECK(c.editor.cells.find("chip") != nullptr);
  CHECK(c.exists("advSeal_6um_gen.gds"));
  CHECK(c.exists("advSeal_6um_gen.mag"));
  // Redo makes them again, the ring and the chip placed as before.
  REQUIRE(c.run("redo").ok());
  const db::CellDef* sealed = c.editor.cells.find("chip_sealed");
  REQUIRE(sealed != nullptr);
  CHECK(use_of(*sealed, "advSeal_6um_gen") != nullptr);
  CHECK(use_of(*sealed, "chip") != nullptr);
}

TEST_CASE("wrap refuses the program's own ring and unknown recipes", "[cap:tapeout-seal-ring][req:Seal ring command]") {
  test::Console c;
  make_chip(c, 1000, 1000);
  CHECK(test::first_code(c.run("sealring wrap gf180mcuD")) == "TAPEOUT-SEALRING-002");
  CHECK(test::first_code(c.run("sealring wrap sky130A -bogus")) == "TAPEOUT-SEALRING-001");
  const sr::ProgramSealPolicy tiny{true, "Tiny Tapeout", std::nullopt};
  CHECK(sr::check_program_policy(tiny).error().code == "TAPEOUT-SEALRING-030");
}

TEST_CASE("wrap an IHP chip at the padframe corner", "[cap:tapeout-seal-ring][req:Wrap chip for every recipe]") {
  auto c = test::ihp_console();
  if (!c) {
    SKIP("the pinned ihp-sg13g2 PDK is not in .cache/pdks (scripts/fetch_pdk.py ihp)");
  }
  make_chip(*c, 300, 400);
  const auto r = c->run("sealring wrap");
  INFO(test::first_code(r) << ": " << test::first_text(r));
  REQUIRE(r.ok());
  const db::CellDef* sealed = c->editor.cells.find("chip_sealed");
  REQUIRE(sealed != nullptr);
  const db::CellUse* chip = use_of(*sealed, "chip");
  REQUIRE(chip != nullptr);
  // Round 3 (task 6.4): the default ring is IHP's PCell, its die the padframe plus 82.2 µm, so the chip
  // sits at 41.1 µm (TAPEOUT-SEAL-17 keeps the Magic assembly's 16.1 µm through -magic).
  CHECK(chip->transform == db::translation(nm_units(*c, 41100), nm_units(*c, 41100)));
  const auto found = place::find_seal_ring(c->editor, *sealed);
  REQUIRE(found.has_value());
  CHECK(found->recipe == "ihp-sg13g2");
  CHECK(found->outer == db::Rect{0, 0, nm_units(*c, 382200), nm_units(*c, 482200)});
  CHECK(found->inner == db::Rect{nm_units(*c, 36400), nm_units(*c, 36400), nm_units(*c, 382200 - 36400),
                                 nm_units(*c, 482200 - 36400)});
}

TEST_CASE("Undo a forced wrap brings the old <top>_sealed back", "[cap:tapeout-seal-ring][req:Wrap chip for every recipe]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    test::Console c;
    c.compat(compat);
    make_chip(c, 1000, 1000);
    REQUIRE(c.run("sealring wrap").ok());
    // The user's own content in the old chip_sealed.
    REQUIRE(c.run("load chip_sealed").ok());
    REQUIRE(c.run("cellname create marker").ok());
    REQUIRE(c.run("getcell marker child 0 0 parent 0 0").ok());
    REQUIRE(use_of(*c.editor.cells.find("chip_sealed"), "marker") != nullptr);
    REQUIRE(c.run("load chip").ok());
    const auto forced = c.run("sealring wrap -force");
    INFO(test::first_code(forced) << ": " << test::first_text(forced));
    REQUIRE(forced.ok());
    const db::CellDef* fresh = c.editor.cells.find("chip_sealed");
    REQUIRE(fresh != nullptr);
    CHECK(use_of(*fresh, "marker") == nullptr);
    CHECK(use_of(*fresh, "advSeal_6um_gen") != nullptr);
    // One undo takes the forced wrap back: the old cell with the marker.
    REQUIRE(c.run("undo").ok());
    const db::CellDef* old = c.editor.cells.find("chip_sealed");
    REQUIRE(old != nullptr);
    CHECK(use_of(*old, "marker") != nullptr);
    CHECK(use_of(*old, "chip") != nullptr);
    // Redo replaces it again.
    REQUIRE(c.run("redo").ok());
    REQUIRE(c.editor.cells.find("chip_sealed") != nullptr);
    CHECK(use_of(*c.editor.cells.find("chip_sealed"), "marker") == nullptr);
  }
}

TEST_CASE("a failed forced wrap leaves the session unchanged", "[cap:tapeout-seal-ring][req:Wrap chip for every recipe]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    test::Console c;
    c.compat(compat);
    make_chip(c, 1000, 1000);
    REQUIRE(c.run("sealring wrap").ok());
    REQUIRE(c.run("load chip").ok());
    // The templates gone: the ring cannot be generated.
    const hefesto::platform::Path templates{"/pdk/sky130A/libs.tech/magic/seal_ring_generator"};
    auto listed = c.fs().list(templates);
    REQUIRE(listed.ok());
    for (const auto& file : listed.value()) {
      REQUIRE(c.fs().remove(file.is_absolute() ? file : templates / file).ok());
    }
    const std::size_t steps = c.editor.undo.step_count();
    const std::size_t position = c.editor.undo.position();
    const auto failed = c.run("sealring wrap -force");
    REQUIRE_FALSE(failed.ok());
    const db::CellDef* kept = c.editor.cells.find("chip_sealed");
    REQUIRE(kept != nullptr);
    CHECK(use_of(*kept, "advSeal_6um_gen") != nullptr);
    CHECK(use_of(*kept, "chip") != nullptr);
    // The failed wrap recorded nothing.
    CHECK(c.editor.undo.step_count() == steps);
    CHECK(c.editor.undo.position() == position);
  }
}
