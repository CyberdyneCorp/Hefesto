// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "Overlay input caps" (E1-E5, approved under the standing crafted-input
// limit rule of 2026-11-25 with the recommended values, both magic-compat
// modes): crafted inputs generated here (never committed) must end in a
// cut or empty scene with a notice, never a crash or a hang.
//
// Owner: OVERLAY (round 7).

#include <catch2/catch_test_macros.hpp>

#include <limits>
#include <string>
#include <vector>

#include "hefesto/view3d/overlay/capacitance.hpp"
#include "hefesto/view3d/overlay/field.hpp"
#include "hefesto/view3d/overlay/resistance.hpp"
#include "overlay_fixture.hpp"

namespace ov = hefesto::view3d::overlay;
namespace ef = hefesto::extflat;
namespace db = hefesto::db;
using ov::test::OverlaySession;

namespace {

constexpr const char* kTags = "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]";

ov::CapacitanceData wire_data(OverlaySession& o, bool compat) {
  o.load_wire();
  o.s.file("wire.ext", ov::test::nl_res01("expected/collected/input/wire.ext"));
  ov::CapacitanceOptions options;
  options.magic_compat = compat;
  auto data = ov::read_capacitance(o.ctx, "wire", options);
  REQUIRE(data.ok());
  return data.value();
}

}  // namespace

TEST_CASE("Overlay input caps: the approved default values", kTags) {
  CHECK(ov::kMaxDatasetValues == (std::size_t{1} << 22));  // E3
  CHECK(ov::kMaxResRecords == (std::size_t{1} << 22));     // E2
  const ov::GeometryLimits e4;
  CHECK(e4.max_prisms == (std::size_t{1} << 20));
  CHECK(e4.max_edges == (std::size_t{1} << 20));
  CHECK(e4.max_tile_visits == (std::uint64_t{1} << 24));
  const ov::ResistanceOptions e2;
  CHECK(e2.limits.max_file_bytes == (std::uint64_t{1} << 28));  // 256 MiB (round 7 review)
  CHECK(e2.max_records == ov::kMaxResRecords);
  CHECK(e2.max_tokens == (std::uint64_t{1} << 25));
  CHECK(e2.limits.max_line_bytes == (std::size_t{16} << 20));
  const ov::CapacitanceOptions e1;
  CHECK(e1.limits.max_file_bytes == ef::ReadLimits{}.max_file_bytes);
  CHECK(e1.max_values == ov::kMaxDatasetValues);
}

TEST_CASE("Overlay input caps: dataset values past the cap are dropped with a notice (E3)", kTags) {
  ov::Dataset d;
  d.unit = "fF";
  CHECK(ov::add_value(d, "a", 1.0, 2));
  CHECK(ov::add_value(d, "b", 2.0, 2));
  CHECK_FALSE(ov::add_value(d, "c", 3.0, 2));
  CHECK(d.values.size() == 2);
  CHECK(d.truncated);
  CHECK(ov::make_legend(d, ov::heat_map(), 5).notice == "Only the first 2 values are shown.");

  ov::FieldSet set;
  set.quantity = ov::FieldQuantity::ir_drop;
  for (int i = 0; i < 10; ++i) {
    set.samples.push_back({db::Rect{i, 0, i + 1, 1}, std::nullopt, "n" + std::to_string(i), 1.0 * i});
  }
  const ov::Dataset cut = ov::field_dataset(set, 4);
  CHECK(cut.values.size() == 4);
  CHECK(cut.truncated);
}

TEST_CASE("Overlay input caps: .ext read limits fail the read with VIEW3D-OVERLAY-001 (E1)", kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    o.s.file("wire.ext", ov::test::nl_res01("expected/collected/input/wire.ext"));
    ov::CapacitanceOptions options;
    options.magic_compat = compat;
    options.limits.max_file_bytes = 64;
    const auto small = ov::read_capacitance(o.ctx, "wire", options);
    REQUIRE_FALSE(small.ok());
    CHECK(small.error().code == "VIEW3D-OVERLAY-001");
    CHECK(small.error().text.find("wire.ext") != std::string::npos);

    // A crafted node line longer than the line cap.
    o.s.file("huge.ext", "timestamp 100\nversion 8.3\ntech restest\nnode \"" + std::string(4096, 'x') +
                             "\" 0 1 0 0 metal1\n");
    ov::CapacitanceOptions lines;
    lines.magic_compat = compat;
    lines.limits.max_line_bytes = 1024;
    const auto long_line = ov::read_capacitance(o.ctx, "huge", lines);
    REQUIRE_FALSE(long_line.ok());
    CHECK(long_line.error().code == "VIEW3D-OVERLAY-001");

    // Nodes past E3 are dropped, the read still succeeds.
    ov::CapacitanceOptions few;
    few.magic_compat = compat;
    few.max_values = 3;
    (void)o.sink.take();
    const auto cut = ov::read_capacitance(o.ctx, "wire", few);
    REQUIRE(cut.ok());
    CHECK(cut.value().nodes.size() == 3);
    CHECK(cut.value().truncated);
    bool reported = false;
    for (const auto& d : o.sink.snapshot()) {
      reported = reported || d.code == "VIEW3D-OVERLAY-003";
    }
    CHECK(reported);
    const ov::OverlayScene scene = ov::capacitance_scene(OverlaySession::mesh(), o.s.editor,
                                                         OverlaySession::window("wire"), cut.value());
    CHECK(scene.truncated);
    CHECK(scene.notice.find("Only the first") != std::string::npos);
  }
}

TEST_CASE("Overlay input caps: prisms, tile visits and edges are cut with a notice (E4)", kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    const ov::CapacitanceData data = wire_data(o, compat);
    const auto window = OverlaySession::window("wire");
    ov::GeometryOptions few_prisms;
    few_prisms.magic_compat = compat;
    few_prisms.limits.max_prisms = 2;
    const ov::OverlayScene p = ov::capacitance_scene(OverlaySession::mesh(), o.s.editor, window, data, few_prisms);
    CHECK(p.prisms.size() == 2);
    CHECK(p.truncated);
    CHECK(p.notice.find("size limit") != std::string::npos);

    ov::GeometryOptions few_visits;
    few_visits.magic_compat = compat;
    few_visits.limits.max_tile_visits = 3;
    const ov::OverlayScene v = ov::capacitance_scene(OverlaySession::mesh(), o.s.editor, window, data, few_visits);
    CHECK(v.truncated);
    CHECK(v.prisms.size() <= 3);

    ov::ResistanceNetwork net;
    for (int i = 0; i < 5; ++i) {
      net.nodes.push_back(ov::ResNode{"n" + std::to_string(i), db::Point{i, 0}, "0", 0.0});
    }
    for (int i = 0; i < 4; ++i) {
      net.edges.push_back(ov::ResEdge{"n" + std::to_string(i), "n" + std::to_string(i + 1), 1.0 + i});
    }
    ov::GeometryOptions few_edges;
    few_edges.limits.max_edges = 2;
    const ov::OverlayScene e = ov::resistance_scene(OverlaySession::mesh(), o.s.editor, window, net, nullptr,
                                                    few_edges);
    CHECK(e.edges.size() == 2);
    CHECK(e.truncated);
  }
}

TEST_CASE("Overlay input caps: crafted .res.ext input (E2)", kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    ov::ResistanceOptions options;
    options.magic_compat = compat;

    // A line longer than the line cap.
    o.s.file("long.res.ext", "scale 1 1 1\nrnode \"" + std::string(8192, 'n') + "\" 0 1 0 0 0\n");
    options.limits.max_line_bytes = 1024;
    const auto long_line = ov::read_resistance(o.ctx, "long", options);
    REQUIRE_FALSE(long_line.ok());
    CHECK(long_line.error().code == "VIEW3D-OVERLAY-002");
    CHECK(long_line.error().text.find("long.res.ext") != std::string::npos);

    // A file larger than the file cap.
    options.limits = ef::ReadLimits{};
    options.limits.max_file_bytes = 16;
    o.s.file("big.res.ext", "scale 1 1 1\nresist \"a\" \"b\" 1\n");
    REQUIRE_FALSE(ov::read_resistance(o.ctx, "big", options).ok());

    // More records than the record cap.
    options.limits = ef::ReadLimits{};
    options.max_records = 10;
    std::string many = "scale 1 1 1\n";
    for (int i = 0; i < 100; ++i) {
      many += "resist \"a" + std::to_string(i) + "\" \"b\" 1\n";
    }
    o.s.file("many.res.ext", many);
    const auto rejected = ov::read_resistance(o.ctx, "many", options);
    REQUIRE_FALSE(rejected.ok());  // E2: the load fails with a notice naming the file
    CHECK(rejected.error().code == "VIEW3D-OVERLAY-002");
    CHECK(rejected.error().text.find("many.res.ext") != std::string::npos);
    CHECK(rejected.error().text.find("more than 10 records") != std::string::npos);
    // The record-level entry point (the fuzz target's) cuts instead.
    std::vector<ef::OverlayRecord> records(100);
    for (auto& r : records) {
      r.tokens = {"resist", "a", "b", "1"};
    }
    const ov::ResistanceNetwork cut = ov::parse_resistance(records, 10);
    CHECK(cut.edges.size() == 10);
    CHECK(cut.truncated);

    // Malformed records: skipped and counted, no crash.
    o.s.file("bad.res.ext",
             "scale x 1 1\nrnode \"a\" 0 1\nrnode \"b\" 0 nan 1 2 0\nrnode \"c\" 0 1 99999999999 0 0\n"
             "resist \"a\" \"b\"\nresist \"a\" \"b\" inf\nresist \"a\" \"b\" 1e999\nresist\nrnode\n"
             "rnode \"ok\" 0 1 1 2 0\nresist \"ok\" \"ok\" 5\n");
    options.max_records = ov::kMaxResRecords;
    (void)o.sink.take();
    const auto bad = ov::read_resistance(o.ctx, "bad", options);
    REQUIRE(bad.ok());
    CHECK(bad.value().nodes.size() == 1);
    CHECK(bad.value().edges.size() == 1);
    CHECK(bad.value().malformed == 9);
    bool reported = false;
    for (const auto& d : o.sink.snapshot()) {
      reported = reported || d.code == "VIEW3D-OVERLAY-004";
    }
    CHECK(reported);
    const ov::OverlayScene scene = ov::resistance_scene(OverlaySession::mesh(), o.s.editor,
                                                        OverlaySession::window("wire"), bad.value());
    CHECK(scene.edges.size() == 1);
    CHECK(scene.notice.find("9 malformed") != std::string::npos);
  }
}

// Regression (round 7 review): the record cap was checked only after the
// reader had tokenized the whole file into memory (a 1 GiB file of short
// lines took tens of GB). extflat::read_res_overlay now counts records and
// tokens as it parses and stops at the first record or token past a cap
// (comment lines are not tokens): the over-long line at the end is never
// reached, and a file with few records but too many tokens is refused too.
TEST_CASE("Overlay input caps: .res.ext caps stop the reader at the first record or token past a cap (E2)",
          kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    ov::ResistanceOptions options;
    options.magic_compat = compat;
    options.max_records = 3;
    options.limits.max_line_bytes = 64;
    o.s.file("lines.res.ext", "x\nx\n# a comment\n\nx\nx\nx\n" + std::string(200, 'y') + "\n");
    const auto lines = ov::read_resistance(o.ctx, "lines", options);
    REQUIRE_FALSE(lines.ok());
    CHECK(lines.error().code == "VIEW3D-OVERLAY-002");
    CHECK(lines.error().text.find("more than 3 records") != std::string::npos);

    options.max_records = ov::kMaxResRecords;
    options.limits = ov::res_read_limits();
    options.max_tokens = 10;
    o.s.file("tokens.res.ext", "resist a b 1\nresist " + std::string(40, ' ') + "a b c d e f g h\n");
    const auto tokens = ov::read_resistance(o.ctx, "tokens", options);
    REQUIRE_FALSE(tokens.ok());
    CHECK(tokens.error().text.find("more than 10 tokens") != std::string::npos);

    // At the caps exactly: read (comments and blank lines are neither
    // records nor tokens: 2 records of 4 tokens each).
    options.max_records = 2;
    options.max_tokens = 8;
    o.s.file("exact.res.ext", "# c\n\nresist a b 1\n  resist \"a\" c 2\n");
    const auto exact = ov::read_resistance(o.ctx, "exact", options);
    if (!exact.ok()) {
      FAIL(exact.error().text);
    }
    CHECK(exact.value().edges.size() == 2);
    // One token under: refused.
    options.max_tokens = 7;
    const auto under = ov::read_resistance(o.ctx, "exact", options);
    REQUIRE_FALSE(under.ok());
    CHECK(under.error().text.find("more than 7 tokens") != std::string::npos);
  }
}

TEST_CASE("Overlay input caps: non-finite and degenerate field values", kTags) {
  OverlaySession o(true);
  o.load_wire();
  ov::FieldSet set;
  set.quantity = ov::FieldQuantity::em_density;
  const double nan = std::numeric_limits<double>::quiet_NaN();
  set.samples = {{db::Rect{0, 0, 4, 4}, std::nullopt, "a", nan},
                 {db::Rect{0, 0, 0, 4}, std::nullopt, "empty", 1.0},  // zero area: no prism
                 {db::Rect{4, 0, 8, 4}, std::nullopt, "b", 2.0}};
  const ov::OverlayScene scene = ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"),
                                                 set);
  REQUIRE(scene.prisms.size() == 2);
  CHECK(scene.prisms[0].rgb == ov::kNoDataColor);
  CHECK(scene.dataset.min == 1.0);
  CHECK(scene.dataset.max == 2.0);
}
