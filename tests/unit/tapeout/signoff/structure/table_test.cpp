// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The structure table (tasks.md 4.1, 4.5, Q-TAPEOUT-58, Q-TAPEOUT-63): top
// cells, closure boxes without flattening, cycles, memory independent of
// the shape count, the per-element offender lists and the caps of the GDS
// pass at and one past each limit.
//
// The structural pass reads no magic-compat setting (its behaviour is
// native, the same in both modes), so each cap test covers both modes.
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3).

#include <catch2/catch_test_macros.hpp>

#include <limits>
#include <string>
#include <vector>

#include "structure_fixture.hpp"

using namespace signoff_test;

namespace {

Bytes many_shapes(int count, int x_offset = 0) {
  GdsBuilder b;
  b.begin("top");
  for (int i = 0; i < count; ++i) {
    b.rect(68, 20, x_offset + i * 10, 0, x_offset + i * 10 + 5, 5);
  }
  b.end();
  return b.finish();
}

Bytes zero_area_boxes(int count) {
  GdsBuilder b;
  b.begin("top");
  for (int i = 0; i < count; ++i) {
    b.boundary(68, 20, {{i * 10, 0}, {i * 10, 0}, {i * 10, 5}, {i * 10, 0}});
  }
  b.end();
  return b.finish();
}

Bytes structures(int count) {
  GdsBuilder b;
  for (int i = 0; i < count; ++i) {
    b.begin("s" + std::to_string(i)).end();
  }
  return b.finish();
}

std::string scan_code(Bytes bytes, const st::ScanLimits& limits) {
  st::TableOptions options;
  options.limits = limits;
  auto table = table_of(std::move(bytes), options);
  return table.ok() ? std::string{} : table.error().code;
}

}  // namespace

TEST_CASE("top cells are the defined structures no other structure references",
          "[cap:tapeout-signoff-checklist][req:Top-cell rules]") {
  GdsBuilder b;
  b.begin("a").sref("a", 0, 0).end();  // a self-reference does not make a cell a child
  b.begin("b").sref("c", 0, 0).sref("missing", 0, 0).end();
  b.begin("c").rect(1, 0, 0, 0, 1, 1).end();
  const st::StructureTable t = must_table(b.finish());
  std::vector<std::string> tops;
  for (const std::uint32_t i : t.tops) {
    tops.push_back(t.structures[i].name);
  }
  CHECK(tops == std::vector<std::string>{"a", "b"});
  CHECK(t.structures[*t.find("missing")].definitions == 0);
}

TEST_CASE("closure boxes follow transforms and lattices once per structure, without flattening",
          "[cap:tapeout-signoff-checklist][req:Sign-off run isolation and execution]") {
  GdsBuilder b;
  b.begin("unit").rect(1, 0, 0, 0, 10, 20).end();
  b.begin("mid").sref("unit", 100, 0, 180.0).sref("unit", 0, 0, 0.0, true).end();
  b.begin("top").aref("mid", 1000, 1000, {0, 0}, {200, 0}, {0, 300}).end();
  const st::StructureTable t = must_table(b.finish());
  // unit turned 180 at (100,0): 90..100 x -20..0; reflected at (0,0): 0..10 x -20..0
  CHECK(t.structures[*t.find("mid")].box == st::Box{0, -20, 100, 0});
  CHECK(t.structures[*t.find("top")].box == st::Box{0, -20, 999 * 200 + 100, 999 * 300});
}

TEST_CASE("a reference cycle is recorded and left out of the closure",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  GdsBuilder b;
  b.begin("a").rect(1, 0, 0, 0, 1, 1).sref("b", 10, 0).end();
  b.begin("b").rect(1, 0, 0, 0, 1, 1).sref("a", 10, 0).end();
  const st::StructureTable t = must_table(b.finish());
  CHECK(t.tops.empty());
  CHECK(t.cycles.size() == 1);
  CHECK(t.structures[*t.find("a")].box == st::Box{0, 0, 11, 1});
}

TEST_CASE("a deep hierarchy closes without recursion",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  GdsBuilder b;
  constexpr int kDepth = 20000;
  for (int i = 0; i < kDepth; ++i) {
    b.begin("c" + std::to_string(i)).sref("c" + std::to_string(i + 1), 1, 0).end();
  }
  b.begin("c" + std::to_string(kDepth)).rect(1, 0, 0, 0, 1, 1).end();
  const st::StructureTable t = must_table(b.finish());
  REQUIRE(t.tops.size() == 1);
  CHECK(t.structures[t.tops.front()].box == st::Box{kDepth, 0, kDepth + 1, 1});
}

TEST_CASE("the table's memory does not grow with the number of shapes",
          "[cap:tapeout-signoff-checklist][req:Sign-off run isolation and execution]") {
  const st::StructureTable few = must_table(many_shapes(10));
  const st::StructureTable many = must_table(many_shapes(100'000));
  CHECK(many.footprint() == few.footprint());
  CHECK(many.structures.front().local_box == st::Box{0, 0, 999'995, 5});
}

TEST_CASE("content hashes are independent of element order and equal for equal content",
          "[cap:tapeout-signoff-checklist][req:Cell-name legality and uniqueness]") {
  GdsBuilder b;
  b.begin("x").rect(1, 0, 0, 0, 1, 1).rect(2, 0, 0, 0, 1, 1).end();
  b.begin("y").rect(2, 0, 0, 0, 1, 1).rect(1, 0, 0, 0, 1, 1).end();
  b.begin("z").rect(2, 0, 0, 0, 1, 1).rect(1, 0, 0, 0, 2, 1).end();
  const st::StructureTable t = must_table(b.finish());
  CHECK(t.structures[*t.find("x")].content_hash == t.structures[*t.find("y")].content_hash);
  CHECK(t.structures[*t.find("x")].content_hash != t.structures[*t.find("z")].content_hash);
}

TEST_CASE("zero-area elements and degenerate paths are listed with structure, layer and coordinates",
          "[cap:tapeout-signoff-checklist][req:Zero-area and off-grid geometry]") {
  GdsBuilder b;
  b.begin("cell")
      .boundary(68, 20, {{0, 0}, {10, 0}, {20, 0}, {0, 0}})  // collinear: zero area
      .box(68, 0, 5, 5, 5, 15)                                // zero width
      .path(67, 20, 100, {{30, 30}, {30, 30}})                // two equal points
      .rect(68, 20, 0, 0, 10, 10)                             // fine
      .path(67, 20, 100, {{0, 0}, {10, 0}})                   // fine
      .end();
  const st::StructureTable t = must_table(b.finish());
  REQUIRE(t.zero_area.total == 3);
  CHECK(t.zero_area.listed[0] == st::Offender{0, {68, 20}, {0, 0}, st::OffenderKind::zero_area_boundary});
  CHECK(t.zero_area.listed[1] == st::Offender{0, {68, 0}, {5, 5}, st::OffenderKind::zero_area_box});
  CHECK(t.zero_area.listed[2] == st::Offender{0, {67, 20}, {30, 30}, st::OffenderKind::degenerate_path});
}

TEST_CASE("off-grid vertices are listed against the grid in database units",
          "[cap:tapeout-signoff-checklist][req:Zero-area and off-grid geometry]") {
  GdsBuilder b;
  b.begin("cell").rect(68, 20, 0, 0, 10, 10).rect(68, 20, 0, 0, 12, 10).path(67, 20, 10, {{3, 5}, {20, 5}}).end();
  SECTION("5 nm grid, 1 nm database unit") {
    const st::StructureTable t = must_table(b.finish());
    CHECK(t.off_grid.total == 3);  // (12,0), (12,10), (3,5)
    CHECK(t.off_grid.listed[0].at == st::Point{12, 0});
    CHECK(t.off_grid.listed[2].kind == st::OffenderKind::off_grid);
  }
  SECTION("no grid") {
    st::TableOptions options;
    options.grid_nm = 0.0;
    CHECK(must_table(b.finish(), options).off_grid.total == 0);
  }
  SECTION("a 0.5 nm database unit makes the grid 10 units") {
    GdsBuilder half(5e-4, 5e-10);
    half.begin("cell").rect(68, 20, 0, 0, 10, 10).rect(68, 20, 0, 0, 15, 10).end();
    CHECK(must_table(half.finish()).off_grid.total == 2);
  }
}

TEST_CASE("the offender lists hold 100 000 entries and count the rest",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  SECTION("at the cap") {
    const st::StructureTable t = must_table(zero_area_boxes(100'000));
    CHECK(t.zero_area.listed.size() == 100'000);
    CHECK(t.zero_area.total == 100'000);
    CHECK_FALSE(t.zero_area.capped());
  }
  SECTION("one past the cap") {
    const st::StructureTable t = must_table(zero_area_boxes(100'001));
    CHECK(t.zero_area.listed.size() == 100'000);
    CHECK(t.zero_area.total == 100'001);
    CHECK(t.zero_area.capped());
  }
}

TEST_CASE("the GDS pass caps match Q-TAPEOUT-63", "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  const st::ScanLimits limits;
  CHECK(limits.max_structures == 1'000'000);
  CHECK(limits.max_name_bytes == 65'535);
  CHECK(limits.max_offenders == 100'000);
}

TEST_CASE("the structure cap refuses one structure past it with TAPEOUT-SIGNOFF-101",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  st::ScanLimits limits;
  limits.max_structures = 50;
  CHECK(scan_code(structures(50), limits).empty());
  CHECK(scan_code(structures(51), limits) == "TAPEOUT-SIGNOFF-101");
  OasisBuilder at;
  OasisBuilder past;
  for (int i = 0; i < 51; ++i) {
    past.cell("s" + std::to_string(i));
    if (i < 50) {
      at.cell("s" + std::to_string(i));
    }
  }
  CHECK(scan_code(at.finish(), limits).empty());
  CHECK(scan_code(past.finish(), limits) == "TAPEOUT-SIGNOFF-101");
}

TEST_CASE("names only references introduce count against the structure cap",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  // Regression: each new SNAME added a table entry past the structure cap
  // (10M SREFs to 10M undefined names made 10M entries). Native: one run
  // covers both magic-compat modes.
  st::ScanLimits limits;
  limits.max_structures = 3;
  GdsBuilder at;
  at.begin("a").sref("b", 0, 0).sref("c", 0, 0).end();
  CHECK(scan_code(at.finish(), limits).empty());
  GdsBuilder past;
  past.begin("a").sref("b", 0, 0).end().begin("b").end().begin("c").sref("d", 0, 0).end();
  CHECK(scan_code(past.finish(), limits) == "TAPEOUT-SIGNOFF-101");
  OasisBuilder oasis_past(1000.0, false);
  oasis_past.cell("a").placement("b", 0, 0).placement("c", 0, 0).placement("d", 0, 0);
  CHECK(scan_code(oasis_past.finish(), limits) == "TAPEOUT-SIGNOFF-101");
}

TEST_CASE("the name cap refuses a name of 65 536 bytes with TAPEOUT-SIGNOFF-102",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  SECTION("OASIS cell names at the default cap and one past it") {
    OasisBuilder at(1000.0, false);
    at.cell(std::string(65'535, 'a'));
    CHECK(scan_code(at.finish(), st::ScanLimits{}).empty());
    OasisBuilder past(1000.0, false);
    past.cell(std::string(65'536, 'a'));
    CHECK(scan_code(past.finish(), st::ScanLimits{}) == "TAPEOUT-SIGNOFF-102");
  }
  SECTION("GDS structure and reference names against a lowered cap") {
    st::ScanLimits limits;
    limits.max_name_bytes = 4;
    GdsBuilder at;
    at.begin("abcd").sref("wxyz", 0, 0).end();
    CHECK(scan_code(at.finish(), limits).empty());
    GdsBuilder long_structure;
    long_structure.begin("abcde").end();
    CHECK(scan_code(long_structure.finish(), limits) == "TAPEOUT-SIGNOFF-102");
    GdsBuilder long_reference;
    long_reference.begin("abcd").sref("vwxyz", 0, 0).end();
    CHECK(scan_code(long_reference.finish(), limits) == "TAPEOUT-SIGNOFF-102");
  }
}

TEST_CASE("transform_box applies Manhattan transforms exactly and others outward",
          "[cap:tapeout-signoff-checklist][req:Boundary and size]") {
  const st::Box b{0, 0, 10, 20};
  CHECK(st::transform_box(b, st::Transform{false, 1.0, 90.0, {0, 0}}) == st::Box{-20, 0, 0, 10});
  CHECK(st::transform_box(b, st::Transform{true, 2.0, 0.0, {5, 5}}) == st::Box{5, -35, 25, 5});
  CHECK(st::transform_box(b, st::Transform{false, 1.0, -270.0, {0, 0}}) == st::Box{-20, 0, 0, 10});
  const st::Box turned = st::transform_box(st::Box{0, 0, 10, 0}, st::Transform{false, 1.0, 45.0, {0, 0}});
  CHECK(turned == st::Box{0, 0, 8, 8});
  // a crafted magnification saturates instead of overflowing
  const st::Box huge = st::transform_box(b, st::Transform{false, 1e300, 0.0, {0, 0}});
  CHECK(huge.x2 == std::numeric_limits<std::int64_t>::max());
}

TEST_CASE("path_box follows the path outline", "[cap:tapeout-signoff-checklist][req:Boundary and size]") {
  const std::vector<st::Point> l{{0, 0}, {100, 0}, {100, 50}};
  CHECK(st::path_box(l, st::PathShape{5, 0, 0}) == st::Box{0, -5, 105, 50});
  CHECK(st::path_box(l, st::PathShape{5, 5, 5}) == st::Box{-5, -5, 105, 55});
  CHECK(st::path_box(l, st::PathShape{5, -2, 0}) == st::Box{2, -5, 105, 50});
  const std::vector<st::Point> single{{7, 7}};
  CHECK(st::path_box(single, st::PathShape{2, 0, 0}) == st::Box{5, 5, 9, 9});
  CHECK_FALSE(st::path_box({}, st::PathShape{}));
}
