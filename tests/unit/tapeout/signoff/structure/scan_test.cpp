// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The streaming sources of the structural pass (tasks.md 4.1, Q-TAPEOUT-53,
// Q-TAPEOUT-58): GDS records plain and gzip, decoded OASIS cells, format
// detection, the strict framing, and one table for one layout in three
// containers.
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include "structure_fixture.hpp"

using namespace signoff_test;

namespace {

std::vector<std::string> events_of(Bytes bytes) {
  auto source = source_of(std::move(bytes));
  RecordingSink sink;
  check(st::scan_input(*source, st::ScanLimits{}, sink));
  return sink.events;
}

std::string error_code(Bytes bytes) {
  auto table = table_of(std::move(bytes));
  return table.ok() ? std::string{} : table.error().code;
}

std::string scan_code_with(Bytes bytes, const st::ScanLimits& limits) {
  st::TableOptions options;
  options.limits = limits;
  auto table = table_of(std::move(bytes), options);
  return table.ok() ? std::string{} : table.error().code;
}

/// The fields of a structure the three containers must agree on.
void require_same(const st::StructureTable& a, const st::StructureTable& b) {
  REQUIRE(a.units.present == b.units.present);
  REQUIRE(a.tops == b.tops);
  REQUIRE(a.structures.size() == b.structures.size());
  for (const st::StructureInfo& s : a.structures) {
    const auto other = b.find(s.name);
    REQUIRE(other);
    const st::StructureInfo& t = b.structures[*other];
    CHECK(s.definitions == t.definitions);
    CHECK(s.local_box == t.local_box);
    CHECK(s.box == t.box);
    CHECK(s.layers == t.layers);
    CHECK(s.text_layers == t.text_layers);
    CHECK(s.content_hash == t.content_hash);
    REQUIRE(s.references.size() == t.references.size());
    for (std::size_t i = 0; i < s.references.size(); ++i) {
      CHECK(a.structures[s.references[i].child].name == b.structures[t.references[i].child].name);
      CHECK(s.references[i].transform == t.references[i].transform);
      CHECK(s.references[i].lattice == t.references[i].lattice);
    }
  }
}

}  // namespace

TEST_CASE("scan_gds reports structures, elements and references in record order",
          "[cap:tapeout-signoff-checklist][req:Sign-off run isolation and execution]") {
  GdsBuilder b;
  b.begin("leaf").rect(68, 20, 0, 0, 100, 50).path(67, 20, 20, {{0, 100}, {200, 100}}, 2).text(68, 5, 1, 2, "A").end();
  b.begin("top").box(235, 4, 0, 0, 10, 10).sref("leaf", 5, 6, 90.0, true).aref("leaf", 2, 3, {0, 0}, {10, 0}, {0, 20});
  b.end();
  const std::vector<std::string> expected{
      "units 0.001000 1.000000",
      "begin leaf",
      "boundary 68/20 5",
      "path 67/20 2 hw 10 ext 10 10",
      "text 68/5 at (1,2)",
      "end",
      "begin top",
      "box 235/4 5",
      "ref leaf at (5,6) angle 90 reflect 1x1 (0,0) (0,0)",
      "ref leaf at (0,0) angle 0 2x3 (10,0) (0,20)",
      "end",
  };
  CHECK(events_of(b.finish()) == expected);
}

TEST_CASE("scan_gds reads a gzip stream to the same events as the plain stream",
          "[cap:tapeout-signoff-checklist][req:Sign-off input identity and freshness]") {
  GdsBuilder b;
  b.begin("top").rect(1, 0, 0, 0, 10, 10).end();
  const Bytes plain = b.finish();
  CHECK(events_of(gzip(plain)) == events_of(plain));
}

TEST_CASE("scan_oasis reports decoded cells with names resolved from the tables at END",
          "[cap:tapeout-signoff-checklist][req:Sign-off input identity and freshness]") {
  OasisBuilder b;  // strict: CELL records by reference number, CELLNAME table after the cells
  b.cell("leaf").rect(68, 20, 0, 0, 100, 50);
  b.cell("top").placement("leaf", 10, 20);
  const std::vector<std::string> events = events_of(b.finish());
  const std::vector<std::string> expected{
      "units 0.001000 1.000000", "begin leaf", "boundary 68/20 4", "end", "begin top",
      "ref leaf at (10,20) angle 0 1x1 (0,0) (0,0)", "end",
  };
  CHECK(events == expected);
}

TEST_CASE("scan_oasis reports a placement grid as a lattice and a list repetition per displacement",
          "[cap:tapeout-signoff-checklist][req:Sign-off input identity and freshness]") {
  oasis::Repetition grid;
  grid.type = 1;
  grid.columns = 2;
  grid.rows = 3;
  grid.column_step = {250, 0};
  grid.row_step = {0, 120};
  oasis::Repetition list;
  list.type = 4;
  list.offsets = {{7, 0}, {20, 0}};
  OasisBuilder b(1000.0, false);
  b.cell("leaf").rect(1, 0, 0, 0, 1, 1);
  b.cell("top").placement("leaf", 0, 0, grid).placement("leaf", 100, 0, list);
  const std::vector<std::string> events = events_of(b.finish());
  REQUIRE(events.size() == 10);
  CHECK(events[5] == "ref leaf at (0,0) angle 0 2x3 (250,0) (0,120)");
  CHECK(events[6] == "ref leaf at (100,0) angle 0 1x1 (0,0) (0,0)");
  CHECK(events[7].starts_with("ref leaf at (1"));
}

TEST_CASE("a large OASIS shape grid is reported by its extreme and first-step instances",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  oasis::Repetition grid;
  grid.type = 1;
  grid.columns = 1000;
  grid.rows = 1000;
  grid.column_step = {10, 0};
  grid.row_step = {0, 10};
  oasis::Element e;
  e.kind = oasis::ElementKind::rectangle;
  e.layer = 1;
  e.position = {0, 0};
  e.size = {5, 5};
  e.repetition = grid;
  OasisBuilder b(1000.0, false);
  b.cell("top").element(e);
  const Bytes bytes = b.finish();
  RecordingSink sink;
  auto source = source_of(bytes);
  check(st::scan_input(*source, st::ScanLimits{}, sink));
  // (0,0), (1,0), (999,0), (0,1), (0,999), (999,999): six instances, not a million
  CHECK(std::count(sink.events.begin(), sink.events.end(), "boundary 1/0 4") == 6);
  const st::StructureTable table = must_table(bytes);
  REQUIRE(table.structures.front().local_box);
  CHECK(*table.structures.front().local_box == st::Box{0, 0, 9995, 9995});
}

namespace {

/// A type-10 list of `count` instances: offsets (10 i, 7 i mod 50 - 20).
oasis::Repetition irregular_list(int count) {
  oasis::Repetition list;
  list.type = 10;
  for (int i = 1; i < count; ++i) {
    list.offsets.push_back({i * 10, (i * 7) % 50 - 20});
  }
  return list;
}

}  // namespace

TEST_CASE("a large OASIS list repetition is reported by its first and extreme instances",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  // Regression: a list repetition was expanded for every element, so a
  // modal list reused by many elements made elements x instances sink
  // calls and, for a placement, as many references in the table.
  oasis::Element e;
  e.kind = oasis::ElementKind::rectangle;
  e.layer = 1;
  e.position = {0, 0};
  e.size = {5, 5};
  e.repetition = irregular_list(100);
  OasisBuilder b(1000.0, false);
  b.cell("leaf").rect(2, 0, 0, 0, 5, 5);
  b.cell("top").element(e).placement("leaf", 0, 0, irregular_list(100));
  const Bytes bytes = b.finish();
  RecordingSink sink;
  auto source = source_of(bytes);
  check(st::scan_input(*source, st::ScanLimits{}, sink));
  const auto shapes = std::count(sink.events.begin(), sink.events.end(), "boundary 1/0 4");
  const auto refs = std::count_if(sink.events.begin(), sink.events.end(),
                                  [](const std::string& event) { return event.starts_with("ref leaf"); });
  CHECK(shapes >= 1);
  CHECK(shapes <= 5);
  CHECK(refs >= 1);
  CHECK(refs <= 5);
  const st::StructureTable table = must_table(bytes);
  const st::StructureInfo& top = table.structures[*table.find("top")];
  const st::Box expected{0, -20, 995, 34};  // x 0..990 + 5; y -20..29 + 5
  REQUIRE(top.local_box);
  CHECK(*top.local_box == expected);
  CHECK(top.references.size() <= 5);
  REQUIRE(top.box);
  CHECK(*top.box == expected);
}

TEST_CASE("Modal list repetition reused by many elements",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  // modal_list_reuse.oas: a 1000-instance list reused by 50 one-element
  // records; each reuse is charged (Q-TAPEOUT-95). Native: one run covers
  // both magic-compat modes.
  st::ScanLimits limits;
  CHECK(limits.max_list_instances == 1'000'000'000);
  limits.max_list_instances = 51'000;
  CHECK(scan_code_with(fixture("modal_list_reuse.oas"), limits).empty());
  limits.max_list_instances = 50'999;
  CHECK(scan_code_with(fixture("modal_list_reuse.oas"), limits) == "TAPEOUT-SIGNOFF-105");
  const st::StructureTable table = must_table(fixture("modal_list_reuse.oas"));
  REQUIRE(table.structures.front().local_box);
  CHECK(*table.structures.front().local_box == st::Box{0, 0, 9995, 5});
}

TEST_CASE("detect_format tells OASIS from GDS by the magic bytes and rewinds",
          "[cap:tapeout-signoff-checklist][req:Sign-off input identity and freshness]") {
  OasisBuilder o;
  o.cell("top");
  auto oas = source_of(o.finish());
  CHECK(st::detect_format(*oas).value() == st::InputFormat::oasis);
  CHECK(oas->position() == 0);
  GdsBuilder g;
  auto gds_source = source_of(g.finish());
  CHECK(st::detect_format(*gds_source).value() == st::InputFormat::gds);
}

TEST_CASE("the structural pass refuses a malformed GDS stream with TAPEOUT-SIGNOFF-100",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  SECTION("an element outside a structure") {
    GdsBuilder b;
    b.rect(1, 0, 0, 0, 1, 1);
    CHECK(error_code(b.finish()) == "TAPEOUT-SIGNOFF-100");
  }
  SECTION("a stream cut off before ENDLIB") {
    GdsBuilder b;
    b.begin("top").rect(1, 0, 0, 0, 1, 1).end();
    CHECK(error_code(b.unfinished()) == "TAPEOUT-SIGNOFF-100");
  }
  SECTION("a structure inside a structure") {
    GdsBuilder b;
    b.begin("a").begin("b").end().end();
    CHECK(error_code(b.finish()) == "TAPEOUT-SIGNOFF-100");
  }
  SECTION("an element without ENDEL") {
    GdsBuilder b;
    b.begin("a").raw_empty(gds::RecordType::boundary).end();
    CHECK(error_code(b.finish()) == "TAPEOUT-SIGNOFF-100");
  }
  SECTION("an empty file") {
    CHECK(error_code(Bytes{}) == "TAPEOUT-SIGNOFF-100");
  }
}

TEST_CASE("scan_gds reads records that cross its 1 MiB read blocks, and an XY of up to 8,191 points",
          "[cap:tapeout-signoff-checklist][req:Sign-off run isolation and execution]") {
  // About 2.5 MiB of records: block edges fall inside headers and payloads.
  constexpr int kRects = 40000;
  GdsBuilder b;
  b.begin("leaf");
  for (int i = 0; i < kRects; ++i) {
    b.rect(68, 20, i, 0, i + 5, 7);
  }
  // A boundary of 8,191 points (an XY record of 65,532 bytes, near the 65,535 maximum).
  std::vector<std::array<std::int32_t, 2>> ring;
  for (std::int32_t i = 0; i < 8190; ++i) {
    ring.push_back({i, i % 2});
  }
  ring.push_back(ring.front());
  b.boundary(1, 0, ring).end();
  const Bytes bytes = b.finish();
  REQUIRE(bytes.size() > (std::size_t{2} << 20));
  const std::vector<std::string> events = events_of(bytes);
  REQUIRE(events.size() == static_cast<std::size_t>(kRects) + 4);
  CHECK(events[2] == "boundary 68/20 5");
  CHECK(events[kRects + 1] == "boundary 68/20 5");
  CHECK(events[kRects + 2] == "boundary 1/0 8191");
  CHECK(events.back() == "end");
}

TEST_CASE("a GDS stream cut inside a record payload is GDS-STREAM-001, inside a header the end of the records",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  GdsBuilder b;
  b.begin("top").rect(1, 0, 0, 0, 1, 1).end();
  const Bytes whole = b.finish();
  // Cut 2 bytes into the XY payload of the rectangle (its 44-byte record ends 8 bytes before ENDLIB).
  const std::size_t xy_start = whole.size() - 4 - 4 - 4 - 44;
  Bytes cut(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(xy_start + 6));
  auto table = table_of(cut);
  REQUIRE_FALSE(table.ok());
  CHECK(table.error().code == "GDS-STREAM-001");
  CHECK(table.error().text == "Unexpected end of file inside the record at byte position " + std::to_string(xy_start) +
                                  ": expected 40 data bytes, found 2.");
  Bytes in_header(whole.begin(), whole.end() - 2);  // ENDLIB's header cut in half
  auto ended = table_of(in_header);
  REQUIRE_FALSE(ended.ok());
  CHECK(ended.error().code == "TAPEOUT-SIGNOFF-100");
  CHECK(ended.error().text == "The GDS stream is malformed at byte position " + std::to_string(in_header.size()) +
                                  ": the stream ends before ENDLIB.");
}

TEST_CASE("a corrupt OASIS file stops the pass with TAPEOUT-SIGNOFF-104",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  OasisBuilder b;
  b.cell("top").rect(1, 0, 0, 0, 1, 1);
  Bytes bytes = b.finish();
  bytes.resize(bytes.size() - 40);  // END cut off
  CHECK(error_code(bytes) == "TAPEOUT-SIGNOFF-104");
}

TEST_CASE("one layout as .gds, .gds.gz and .oas gives the same structure table",
          "[cap:tapeout-signoff-checklist][req:Sign-off input identity and freshness]") {
  const st::StructureTable gds_table = must_table(fixture("layout.gds"));
  const st::StructureTable gz_table = must_table(fixture("layout.gds.gz"));
  const st::StructureTable oas_table = must_table(fixture("layout.oas"));
  require_same(gds_table, gz_table);
  require_same(gds_table, oas_table);
  const auto chip = gds_table.find("chip");
  REQUIRE(chip);
  REQUIRE(gds_table.tops == std::vector<std::uint32_t>{*chip});
  // leaf: rect 0..100 x 0..50, flush path 0..200 x 90..110, text at (10,10);
  // chip: rect 0..1000 x 0..800, leaf turned 90 at (100,100) -> -10..100 x 100..300,
  // the 2 x 3 array from (300,300) -> 300..750 x 300..650
  CHECK(gds_table.structures[*gds_table.find("leaf")].box == st::Box{0, 0, 200, 110});
  CHECK(gds_table.structures[*chip].box == st::Box{-10, 0, 1000, 800});
}
