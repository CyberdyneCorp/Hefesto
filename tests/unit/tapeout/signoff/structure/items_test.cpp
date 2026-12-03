// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The structural items on the structure table (tasks.md 4.2-4.5): top
// cell, top name, units and origin, boundary and size, cell names,
// zero-area and off-grid geometry, record-based fill and seal ring
// presence, with the spec's message texts word for word. The items read no
// magic-compat setting (native), so one run covers both modes.
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/tapeout/signoff/structure/items.hpp"
#include "hefesto/tapeout/signoff/structure/messages.hpp"
#include "structure_fixture.hpp"

using namespace signoff_test;
namespace so = hefesto::tapeout::signoff;
namespace msg = hefesto::tapeout::signoff::structure::messages;

namespace {

so::ChecklistProfile profile(std::string family = "sky130") {
  so::ChecklistProfile p;
  p.id = "test";
  p.version = 1;
  p.pdk.family = std::move(family);
  return p;
}

so::ChecklistProfile tiny_tapeout(std::string top) {
  so::ChecklistProfile p = profile();
  p.id = "tt-sky130";
  p.top.literal = std::move(top);
  p.slots.push_back(so::Slot{"1x1", 161.0, 111.52, ""});
  p.layers.boundary = "prBoundary.boundary";
  p.requirements.origin_zero = true;
  p.requirements.dbu_0_001 = true;
  return p;
}

so::ChecklistProfile waferspace() {
  so::ChecklistProfile p = profile("gf180mcu");
  p.id = "waferspace-gf180mcu";
  p.requirements.seal_ring = true;
  return p;
}

st::StructureInputs stem(std::string name) {
  st::StructureInputs inputs;
  inputs.file_stem = std::move(name);
  return inputs;
}

std::vector<std::string> texts(const so::ItemResult& r) {
  std::vector<std::string> out;
  for (const so::Message& m : r.messages) {
    out.push_back(m.text);
  }
  return out;
}

st::StructureTable table_for(Bytes bytes, const so::ChecklistProfile& p, const st::StructureInputs& inputs = {}) {
  return must_table(std::move(bytes), st::table_options_for(p, inputs));
}

}  // namespace

TEST_CASE("Stop on missing top cell: item 1 lists both top-level structures",
          "[cap:tapeout-signoff-checklist][req:Top-cell rules]") {
  const so::ItemResult r = st::check_top_cell(must_table(fixture("two_tops.gds")), profile());
  CHECK(r.id == "top-cell");
  CHECK(r.result == so::Result::fail);
  CHECK(texts(r) == std::vector<std::string>{"Found 2 top-level structures: alpha beta"});
  CHECK(r.messages[0].code == "TAPEOUT-SIGNOFF-110");
}

TEST_CASE("a library without structures fails item 1", "[cap:tapeout-signoff-checklist][req:Top-cell rules]") {
  const so::ItemResult r = st::check_top_cell(must_table(fixture("no_structures.gds")), profile());
  CHECK(r.result == so::Result::fail);
  CHECK(texts(r) == std::vector<std::string>{"No top-level structure found"});
}

TEST_CASE("a single top cell passes item 1 and notes undefined references",
          "[cap:tapeout-signoff-checklist][req:Top-cell rules]") {
  GdsBuilder b;
  b.begin("top").sref("ghost", 0, 0).end();
  const so::ItemResult r = st::check_top_cell(must_table(b.finish()), profile());
  CHECK(r.result == so::Result::pass);
  CHECK(texts(r) == std::vector<std::string>{"Structure ghost is referenced but not defined"});
}

TEST_CASE("Wrong top name for Tiny Tapeout", "[cap:tapeout-signoff-checklist][req:Top-cell rules]") {
  const so::ItemResult r =
      st::check_top_name(must_table(fixture("counter.gds")), tiny_tapeout("tt_um_alice_counter"), stem("counter"));
  CHECK(r.result == so::Result::fail);
  CHECK(texts(r) == std::vector<std::string>{"expected tt_um_alice_counter, got counter"});
  CHECK(r.messages[0].code == "TAPEOUT-SIGNOFF-111");
}

TEST_CASE("top name by pattern and by file stem", "[cap:tapeout-signoff-checklist][req:Top-cell rules]") {
  GdsBuilder b;
  b.begin("tt_um_bob_x").rect(1, 0, 0, 0, 10, 10).end();
  const st::StructureTable t = must_table(b.finish());
  so::ChecklistProfile p = profile();
  p.top.pattern = "tt_um_*";
  p.top.equals_file_stem = true;
  CHECK(st::check_top_name(t, p, stem("tt_um_bob_x")).result == so::Result::pass);
  const so::ItemResult wrong_stem = st::check_top_name(t, p, stem("other"));
  CHECK(wrong_stem.result == so::Result::fail);
  CHECK(texts(wrong_stem) == std::vector<std::string>{"expected other, got tt_um_bob_x"});
  p.top.pattern = "tt_um_alice_*";
  p.top.equals_file_stem = false;
  CHECK(texts(st::check_top_name(t, p, {})) == std::vector<std::string>{"expected tt_um_alice_*, got tt_um_bob_x"});
  CHECK(st::check_top_name(t, profile(), {}).result == so::Result::not_applicable);
}

TEST_CASE("glob_match and file_stem", "[cap:tapeout-signoff-checklist][req:Top-cell rules]") {
  CHECK(st::glob_match("tt_um_*", "tt_um_x"));
  CHECK(st::glob_match("a*b?c", "aXXbYc"));
  CHECK_FALSE(st::glob_match("tt_um_*", "tt_us_x"));
  CHECK(st::glob_match("*", ""));
  CHECK(st::file_stem("/proj/gds/tt_um_x.gds.gz") == "tt_um_x");
  CHECK(st::file_stem("chip.oas") == "chip");
  CHECK(st::file_stem("noext") == "noext");
}

TEST_CASE("database unit and origin when the profile requires them",
          "[cap:tapeout-signoff-checklist][req:Top-cell rules]") {
  so::ChecklistProfile p = tiny_tapeout("top");
  SECTION("0.001 um, origin (0, 0)") {
    GdsBuilder b;
    b.begin("top").rect(1, 0, 0, 0, 10, 10).end();
    CHECK(st::check_units_origin(must_table(b.finish()), p).result == so::Result::pass);
  }
  SECTION("another database unit") {
    GdsBuilder b(1e-2, 1e-8);
    b.begin("top").rect(1, 0, 0, 0, 10, 10).end();
    const so::ItemResult r = st::check_units_origin(must_table(b.finish()), p);
    CHECK(r.result == so::Result::fail);
    CHECK(texts(r) ==
          std::vector<std::string>{"Database unit is 0.01 user units (1e-08 m), expected 0.001 user units (1e-09 m)"});
  }
  SECTION("lower-left corner away from the origin") {
    GdsBuilder b;
    b.begin("top").rect(1, 0, -1500, 2000, 10, 10000).end();
    const so::ItemResult r = st::check_units_origin(must_table(b.finish()), p);
    CHECK(texts(r) ==
          std::vector<std::string>{"Top cell lower-left corner is at (-1.500, 2.000), expected (0.000, 0.000)"});
  }
  SECTION("not required") {
    GdsBuilder b;
    b.begin("top").rect(1, 0, 5, 5, 10, 10).end();
    CHECK(st::check_units_origin(must_table(b.finish()), profile()).result == so::Result::not_applicable);
  }
}

TEST_CASE("Shape outside tile", "[cap:tapeout-signoff-checklist][req:Boundary and size]") {
  // die 161.00 x 111.52 um; a metal shape reaching x = 161.20 um
  GdsBuilder b;
  b.begin("tt_um_x").rect(235, 4, 0, 0, 161'000, 111'520).rect(68, 20, 160'000, 0, 161'200, 1000).end();
  const so::ChecklistProfile p = tiny_tapeout("tt_um_x");
  const so::ItemResult r = st::check_boundary(table_for(b.finish(), p), p, {});
  CHECK(r.result == so::Result::fail);
  CHECK(texts(r) == std::vector<std::string>{"Shapes outside project area"});
  CHECK(r.messages[0].code == "TAPEOUT-SIGNOFF-115");
}

TEST_CASE("boundary inside the die area, exact boundary, missing boundary rectangle",
          "[cap:tapeout-signoff-checklist][req:Boundary and size]") {
  const so::ChecklistProfile p = tiny_tapeout("tt_um_x");
  SECTION("inside but smaller") {
    GdsBuilder b;
    b.begin("tt_um_x").rect(235, 4, 0, 0, 161'000, 111'000).end();
    const so::ItemResult r = st::check_boundary(table_for(b.finish(), p), p, {});
    CHECK(texts(r) == std::vector<std::string>{"Boundary layer doesn't cover project area",
                                               "No rectangle on prBoundary.boundary in tt_um_x equals the project area"});
  }
  SECTION("exact") {
    GdsBuilder b;
    b.begin("tt_um_x").rect(235, 4, 0, 0, 161'000, 111'520).rect(68, 20, 10, 10, 20, 20).end();
    CHECK(st::check_boundary(table_for(b.finish(), p), p, {}).result == so::Result::pass);
  }
  SECTION("the box is right but drawn on another layer") {
    GdsBuilder b;
    b.begin("tt_um_x").rect(68, 20, 0, 0, 161'000, 111'520).end();
    const so::ItemResult r = st::check_boundary(table_for(b.finish(), p), p, {});
    CHECK(texts(r) ==
          std::vector<std::string>{"No rectangle on prBoundary.boundary in tt_um_x equals the project area"});
  }
  SECTION("no die area") {
    GdsBuilder b;
    b.begin("x").rect(68, 20, 0, 0, 1, 1).end();
    CHECK(st::check_boundary(must_table(b.finish()), profile(), {}).result == so::Result::not_applicable);
  }
}

TEST_CASE("the wafer.space slot gives the die area of the boundary item",
          "[cap:tapeout-signoff-checklist][req:Boundary and size]") {
  so::ChecklistProfile p = waferspace();
  p.slots = {so::Slot{"1x1", 0, 0, "waferspace"}, so::Slot{"0p5x1", 0, 0, "waferspace"}};
  GdsBuilder b;
  b.begin("chip").rect(0, 0, 0, 0, 1'936'000, 5'122'000).end();
  const st::StructureTable t = must_table(b.finish());
  st::StructureInputs half;
  half.slot = "0p5x1";
  CHECK(st::check_boundary(t, p, half).result == so::Result::pass);
  st::StructureInputs full;
  full.slot = "1x1";
  CHECK(texts(st::check_boundary(t, p, full)) ==
        std::vector<std::string>{"Boundary layer doesn't cover project area"});
  st::StructureInputs unknown;
  unknown.slot = "2x2";
  CHECK(st::check_boundary(t, p, unknown).messages[0].code == "TAPEOUT-SIGNOFF-118");
}

TEST_CASE("Slash in subcell name", "[cap:tapeout-signoff-checklist][req:Cell-name legality and uniqueness]") {
  const so::ItemResult r = st::check_cell_names(must_table(fixture("slash.gds")), profile(), {});
  CHECK(r.result == so::Result::fail);
  CHECK(texts(r) == std::vector<std::string>{"Cell name top/inv contains invalid character '/'"});
}

TEST_CASE("illegal characters, the classic length limit and duplicate STRNAME",
          "[cap:tapeout-signoff-checklist][req:Cell-name legality and uniqueness]") {
  GdsBuilder b;
  b.begin("a#b").end();
  b.begin(std::string(33, 'n')).end();
  b.begin(std::string(32, 'm')).end();
  b.begin("dup").end();
  b.begin("dup").end();
  so::ChecklistProfile p = profile();
  p.cell_names = so::CellNameRules{32, std::nullopt};
  const so::ItemResult r = st::check_cell_names(must_table(b.finish()), p, {});
  CHECK(texts(r) == std::vector<std::string>{"Cell name a#b contains invalid character '#'",
                                             "Cell name " + std::string(33, 'n') + " is longer than 32 characters",
                                             "Cell name dup is defined 2 times"});
  p.cell_names.reset();
  CHECK(st::check_cell_names(must_table(b.finish()), p, {}).messages.size() == 2);
}

TEST_CASE("names that differ only in case warn when their content differs",
          "[cap:tapeout-signoff-checklist][req:Cell-name legality and uniqueness]") {
  GdsBuilder b;
  b.begin("INV").rect(1, 0, 0, 0, 1, 1).end();
  b.begin("inv").rect(1, 0, 0, 0, 2, 1).end();
  b.begin("BUF").rect(1, 0, 0, 0, 1, 1).end();
  b.begin("buf").rect(1, 0, 0, 0, 1, 1).end();
  const so::ItemResult r = st::check_cell_names(must_table(b.finish()), profile(), {});
  CHECK(r.result == so::Result::warning);
  CHECK(texts(r) == std::vector<std::string>{"Cell names INV and inv differ only in case and have different content"});
}

TEST_CASE("Prefix rule", "[cap:tapeout-signoff-checklist][req:Cell-name legality and uniqueness]") {
  GdsBuilder b;
  b.begin("adder").rect(1, 0, 0, 0, 1, 1).end();
  b.begin("tt_um_bob_x_mux").rect(1, 0, 0, 0, 1, 1).end();
  b.begin("sky130_fd_sc_hd__inv_1").rect(1, 0, 0, 0, 1, 1).end();
  b.begin("tt_um_bob_x").sref("adder", 0, 0).sref("tt_um_bob_x_mux", 0, 0).sref("sky130_fd_sc_hd__inv_1", 0, 0);
  b.end();
  so::ChecklistProfile p = profile();
  p.cell_names = so::CellNameRules{std::nullopt, std::string("top")};
  st::StructureInputs inputs;
  inputs.pdk_libraries = {"sky130_fd_pr", "sky130_fd_sc_hd"};
  const so::ItemResult r = st::check_cell_names(must_table(b.finish()), p, inputs);
  CHECK(r.result == so::Result::warning);
  CHECK(texts(r) ==
        std::vector<std::string>{"adder does not start with tt_um_bob_x_; rename it to tt_um_bob_x_adder"});
  CHECK(r.messages[0].code == "TAPEOUT-SIGNOFF-124");
}

TEST_CASE("PDK library cells of IHP are exempt by their family namespace",
          "[cap:tapeout-signoff-checklist][req:Cell-name legality and uniqueness]") {
  GdsBuilder b;
  b.begin("sg13g2_inv_1").end();
  b.begin("top").sref("sg13g2_inv_1", 0, 0).end();
  so::ChecklistProfile p = profile("ihp-sg13g2");
  p.cell_names = so::CellNameRules{std::nullopt, std::string("top")};
  st::StructureInputs inputs;
  inputs.pdk_libraries = {"sg13g2_stdcell"};
  CHECK(st::check_cell_names(must_table(b.finish()), p, inputs).result == so::Result::pass);
}

TEST_CASE("Degenerate path in vendor GDS", "[cap:tapeout-signoff-checklist][req:Zero-area and off-grid geometry]") {
  const so::ItemResult r = st::check_zero_area(must_table(fixture("vendor_path.gds")), profile());
  CHECK(r.result == so::Result::fail);
  CHECK(texts(r) == std::vector<std::string>{"Zero-length PATH in vendor_inv on 68/20 at (0.500, 0.500)"});
  CHECK(r.messages[0].code == "TAPEOUT-SIGNOFF-131");
  REQUIRE(r.markers.size() == 1);
  CHECK(r.markers[0].cell == "vendor_inv");
  CHECK(r.markers[0].layer == so::LayerPair{68, 20});
  CHECK(r.markers[0].geometry.points == std::vector<so::Point>{{500, 500}});
}

TEST_CASE("Degenerate path seen on records", "[cap:tapeout-signoff-checklist][req:Sign-off run isolation and execution]") {
  // the GDS reader drops a two-point path with equal points on import; the
  // structural pass reads the records and still reports it
  GdsBuilder b;
  b.begin("top").path(67, 20, 140, {{1000, 1000}, {1000, 1000}}).rect(68, 20, 0, 0, 10, 10).end();
  const so::ItemResult r = st::check_zero_area(must_table(b.finish()), profile());
  CHECK(r.result == so::Result::fail);
  CHECK(texts(r) == std::vector<std::string>{"Zero-length PATH in top on 67/20 at (1.000, 1.000)"});
}

TEST_CASE("zero-area boundary and box messages", "[cap:tapeout-signoff-checklist][req:Zero-area and off-grid geometry]") {
  GdsBuilder b;
  b.begin("c").box(68, 0, 5, 5, 5, 15).boundary(68, 20, {{0, 0}, {10, 0}, {0, 0}}).end();
  const so::ItemResult r = st::check_zero_area(must_table(b.finish()), profile());
  CHECK(texts(r) == std::vector<std::string>{"Zero-area BOX in c on 68/0 at (0.005, 0.005)",
                                             "Zero-area BOUNDARY in c on 68/20 at (0.000, 0.000)"});
  CHECK(r.messages[0].code == "TAPEOUT-SIGNOFF-130");
}

TEST_CASE("off-grid vertices against the profile grid or the built-in 5 nm",
          "[cap:tapeout-signoff-checklist][req:Zero-area and off-grid geometry]") {
  GdsBuilder b;
  b.begin("c").rect(68, 20, 0, 0, 12, 10).end();
  const Bytes bytes = b.finish();
  const so::ChecklistProfile sky = profile();
  const so::ItemResult r = st::check_off_grid(table_for(bytes, sky), sky);
  CHECK(r.result == so::Result::fail);
  CHECK(texts(r) == std::vector<std::string>{"Off-grid vertex in c on 68/20 at (0.012, 0.000) (grid 5 nm)",
                                             "Off-grid vertex in c on 68/20 at (0.012, 0.010) (grid 5 nm)"});
  so::ChecklistProfile two = profile();
  two.manufacturing_grid_nm = 2;
  CHECK(st::check_off_grid(table_for(bytes, two), two).result == so::Result::pass);
  const so::ChecklistProfile other = profile("unknown");
  CHECK(st::check_off_grid(table_for(bytes, other), other).result == so::Result::not_run);
  CHECK(st::builtin_grid_nm("sg13cmos5l") == 5.0);
}

TEST_CASE("Text off grid", "[cap:tapeout-signoff-checklist][req:Zero-area and off-grid geometry]") {
  // Q-TAPEOUT-87: text positions and reference origins are not vertices.
  GdsBuilder b;
  b.begin("leaf").rect(68, 20, 0, 0, 10, 10).end();
  b.begin("c").rect(68, 20, 0, 0, 10, 10).text(68, 5, 3, 0, "A").sref("leaf", 3, 0).end();
  const so::ChecklistProfile sky = profile();
  CHECK(st::check_off_grid(table_for(b.finish(), sky), sky).result == so::Result::pass);
}

TEST_CASE("an item lists 100 000 offenders and counts the rest",
          "[cap:tapeout-signoff-checklist][req:Zero-area and off-grid geometry]") {
  GdsBuilder b;
  b.begin("c");
  for (int i = 0; i < 100'001; ++i) {
    b.boundary(68, 20, {{i * 10, 0}, {i * 10, 0}, {i * 10, 5}, {i * 10, 0}});
  }
  b.end();
  const so::ItemResult r = st::check_zero_area(must_table(b.finish()), profile());
  CHECK(r.markers.size() == 100'000);
  CHECK(r.unlisted_markers == 1);
  CHECK(r.messages.back().code == "TAPEOUT-SIGNOFF-103");
  CHECK(r.messages.back().text == "1 more offenders not listed (100000 listed)");
}

TEST_CASE("Seal ring by marker layer", "[cap:tapeout-signoff-checklist][req:Density, fill and seal ring items]") {
  const so::ItemResult r = st::check_seal_ring_presence(must_table(fixture("sealring_marker.gds")), waferspace());
  CHECK(r.result == so::Result::pass);
  CHECK(texts(r) == std::vector<std::string>{"Seal ring found: shapes on marker layer 167/5 in guard"});
}

TEST_CASE("wafer.space without seal ring", "[cap:tapeout-signoff-checklist][req:Density, fill and seal ring items]") {
  const so::ItemResult r = st::check_seal_ring_presence(must_table(fixture("counter.gds")), waferspace());
  CHECK(r.result == so::Result::fail);
  CHECK(texts(r) == std::vector<std::string>{"The program requires a seal ring, but none was found in counter"});
  CHECK(r.messages[0].code == "TAPEOUT-SIGNOFF-142");
}

TEST_CASE("seal ring by recipe top cell or profile cell list",
          "[cap:tapeout-signoff-checklist][req:Results from other capabilities]") {
  so::ChecklistProfile p = profile();
  p.requirements.seal_ring = true;
  for (const std::string cell : {"advSeal_6um_gen", "sealring_complete", "my_ring"}) {
    GdsBuilder b;
    b.begin(cell).rect(1, 0, 0, 0, 1, 1).end();
    b.begin("chip").sref(cell, 0, 0).end();
    p.seal_ring = so::SealRingSpec{std::nullopt, {"my_ring"}};
    const so::ItemResult r = st::check_seal_ring_presence(must_table(b.finish()), p);
    CHECK(r.result == so::Result::pass);
    CHECK(texts(r) == std::vector<std::string>{"Seal ring found: an instance of " + cell});
  }
  // 167/5 counts on gf180mcu only
  GdsBuilder marker;
  marker.begin("chip").rect(167, 5, 0, 0, 1, 1).end();
  CHECK(st::check_seal_ring_presence(must_table(marker.finish()), p).result == so::Result::fail);
  CHECK(st::check_seal_ring_presence(must_table(fixture("counter.gds")), profile()).result ==
        so::Result::not_applicable);
}

TEST_CASE("Seal ring cell below the top", "[cap:tapeout-signoff-checklist][req:Results from other capabilities]") {
  // Q-TAPEOUT-90: seal ring and fill cells count only as direct children of the top.
  so::ChecklistProfile p = profile();
  p.requirements.seal_ring = true;
  GdsBuilder b;
  b.begin("sealring_complete").rect(1, 0, 0, 0, 1, 1).end();
  b.begin("wrapper").sref("sealring_complete", 0, 0).end();
  b.begin("chip").sref("wrapper", 0, 0).end();
  CHECK(st::check_seal_ring_presence(must_table(b.finish()), p).result == so::Result::fail);
}

TEST_CASE("record-based fill presence, with freshness a warning",
          "[cap:tapeout-signoff-checklist][req:Density, fill and seal ring items]") {
  so::ChecklistProfile p = profile();
  p.requirements.fill = true;
  GdsBuilder with_fill;
  with_fill.begin("chip_fill_pattern").rect(1, 0, 0, 0, 1, 1).end();
  with_fill.begin("chip").sref("chip_fill_pattern", 0, 0).end();
  const so::ItemResult r = st::check_fill_presence(must_table(with_fill.finish()), p);
  CHECK(r.result == so::Result::warning);
  CHECK(texts(r) == std::vector<std::string>{"Fill cell chip_fill_pattern is placed in the top cell",
                                             "Fill freshness is unknown: no fill provider in this build"});
  GdsBuilder without;
  without.begin("chip").rect(1, 0, 0, 0, 1, 1).end();
  const so::ItemResult missing = st::check_fill_presence(must_table(without.finish()), p);
  CHECK(missing.result == so::Result::fail);
  CHECK(texts(missing) ==
        std::vector<std::string>{"The program requires fill, but neither chip_fill_pattern nor chip_fill is placed in chip"});
  CHECK(st::check_fill_presence(must_table(fixture("counter.gds")), profile()).result == so::Result::not_applicable);
}

TEST_CASE("the spec's message texts word for word",
          "[cap:tapeout-signoff-checklist][req:Cell-name legality and uniqueness]") {
  CHECK(msg::wrong_top_name("tt_um_alice_counter", "counter") == "expected tt_um_alice_counter, got counter");
  CHECK(msg::invalid_character("top/inv", '/') == "Cell name top/inv contains invalid character '/'");
  CHECK(msg::kShapesOutside == "Shapes outside project area");
  CHECK(msg::kBoundaryNotCovering == "Boundary layer doesn't cover project area");
  CHECK(msg::missing_prefix("adder", "tt_um_bob_x_").starts_with("adder does not start with tt_um_bob_x_"));
}

namespace {

st::StructureTable capped_table(Bytes bytes, std::size_t max_listed) {
  st::TableOptions options;
  options.limits.max_offenders = max_listed;
  return must_table(std::move(bytes), options);
}

}  // namespace

TEST_CASE("item messages past the offender cap are counted, not listed",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  // Regression: notes on undefined structures and cycles, cell-name errors
  // and prefix warnings had no cap, so results.json could pass its own
  // 256 MiB read cap. The structural pass is native: one run covers both
  // magic-compat modes.
  SECTION("undefined structures on the top-cell item") {
    GdsBuilder b;
    b.begin("chip");
    for (int i = 0; i < 6; ++i) {
      b.sref("missing" + std::to_string(i), 0, 0);
    }
    b.end();
    const so::ItemResult r = st::check_top_cell(capped_table(b.finish(), 4), profile());
    CHECK(r.result == so::Result::pass);
    REQUIRE(r.messages.size() == 5);
    CHECK(r.messages[3].code == "TAPEOUT-SIGNOFF-107");
    CHECK(r.messages[4].code == "TAPEOUT-SIGNOFF-103");
    CHECK(r.messages[4].text == "2 more messages not listed (4 listed)");
  }
  SECTION("cell-name errors and warnings keep the item's result") {
    so::ChecklistProfile p = profile();
    p.cell_names = so::CellNameRules{32, std::string{"top"}};
    GdsBuilder b;
    for (int i = 0; i < 6; ++i) {
      b.begin("bad/" + std::to_string(i)).end();
    }
    b.begin("chip");
    for (int i = 0; i < 6; ++i) {
      b.sref("bad/" + std::to_string(i), 0, 0);
    }
    b.end();
    const so::ItemResult r = st::check_cell_names(capped_table(b.finish(), 4), p, {});
    CHECK(r.result == so::Result::fail);
    REQUIRE(r.messages.size() == 5);
    CHECK(r.messages.back().text == "8 more messages not listed (4 listed)");  // 6 errors + 6 prefix warnings
  }
  SECTION("several top cells are named up to the cap") {
    GdsBuilder b;
    for (int i = 0; i < 6; ++i) {
      b.begin("t" + std::to_string(i)).end();
    }
    const so::ItemResult r = st::check_top_cell(capped_table(b.finish(), 4), profile());
    CHECK(r.result == so::Result::fail);
    CHECK(texts(r) == std::vector<std::string>{"Found 6 top-level structures: t0 t1 t2 t3 and 2 more"});
  }
  SECTION("an offender list keeps its own count note") {
    GdsBuilder b;
    b.begin("c");
    for (int i = 0; i < 6; ++i) {
      b.boundary(68, 20, {{i * 10, 0}, {i * 10, 0}, {i * 10, 5}, {i * 10, 0}});
    }
    b.end();
    const so::ItemResult r = st::check_zero_area(capped_table(b.finish(), 4), profile());
    REQUIRE(r.messages.size() == 5);
    CHECK(r.messages.back().text == "2 more offenders not listed (4 listed)");
    CHECK(r.unlisted_markers == 2);
  }
}

TEST_CASE("not-run and not-applicable structural items carry a diagnostic code",
          "[cap:tapeout-signoff-checklist][req:Sign-off reports]") {
  // Regression: these reasons had an empty code, printed as "- `` reason"
  // in results.md and ": reason" in results.xml.
  GdsBuilder two;
  two.begin("a").end().begin("b").end();
  const st::StructureTable tops = must_table(two.finish());
  const so::ItemResult name = st::check_top_name(tops, tiny_tapeout("a"), stem("a"));
  CHECK(name.result == so::Result::not_run);
  REQUIRE(name.messages.size() == 1);
  CHECK(name.messages[0].code == "TAPEOUT-SIGNOFF-109");
  CHECK(name.messages[0].text == "not run: top-cell failed");
  const so::ChecklistProfile other = profile("unknown-family");
  const so::ItemResult grid = st::check_off_grid(table_for(fixture("counter.gds"), other), other);
  CHECK(grid.result == so::Result::not_run);
  REQUIRE(grid.messages.size() == 1);
  CHECK(grid.messages[0].code == "TAPEOUT-SIGNOFF-133");
  const so::ItemResult none = st::check_top_name(tops, profile(), stem("a"));
  CHECK(none.result == so::Result::not_applicable);
  REQUIRE(none.messages.size() == 1);
  CHECK(none.messages[0].code == "TAPEOUT-SIGNOFF-108");
}

TEST_CASE("the gf180mcu reference's seal ring top cell is recognised on any PDK",
          "[cap:tapeout-signoff-checklist][req:Results from other capabilities]") {
  // tapeout-seal-ring "Seal ring recognition" names the gf180mcu
  // reference's top cell next to advSeal_6um_gen and sealring_complete.
  so::ChecklistProfile p = profile();
  p.requirements.seal_ring = true;
  GdsBuilder b;
  b.begin("sealring").rect(1, 0, 0, 0, 1, 1).end();
  b.begin("chip").sref("sealring", 0, 0).end();
  const so::ItemResult r = st::check_seal_ring_presence(must_table(b.finish()), p);
  CHECK(r.result == so::Result::pass);
  CHECK(texts(r) == std::vector<std::string>{"Seal ring found: an instance of sealring"});
}
