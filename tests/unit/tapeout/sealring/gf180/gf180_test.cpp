// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The native gf180mcu seal ring (task 7.1; design D7): the port of the
// pinned sealring.py / draw_sealring.py against hand-derived values and the
// counts of the TAPEOUT-SEAL-08 capture (run 47626531183, ring_500x500.gds:
// 14 220 contacts, 11 680 Via1, 13 624 Via2, 11 680 Via3, 13 624 Via4, one
// merged GUARD_RING_MK polygon of 14 points), the vendor view, and the
// command's outputs.
// Owner: GF.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <span>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/db/transform.hpp"
#include "hefesto/tapeout/sealring/gf180/gf180.hpp"
#include "hefesto/tapeout/sealring/place/place.hpp"
#include "hefesto/ui/state.hpp"
#include "reference_data.hpp"
#include "sealring_fixture.hpp"

namespace sr = hefesto::tapeout::sealring;
namespace gf = hefesto::tapeout::sealring::gf180;
namespace test = hefesto::tapeout::sealring::test;
namespace db = hefesto::db;
namespace cmd = hefesto::cmd;
namespace platform = hefesto::platform;

namespace {

struct Shapes {
  std::map<std::pair<int, int>, int> count;
  std::map<std::pair<int, int>, std::vector<std::vector<db::Point>>> polygons;  // non-rectangles
  std::vector<db::Rect> contacts;
};

Shapes shapes_of(double w, double h) {
  Shapes s;
  gf::ring_shapes(w, h, [&s](gf::GdsLayer layer, std::span<const db::Point> points) {
    const std::pair<int, int> key{layer.layer, layer.datatype};
    ++s.count[key];
    if (points.size() != 4) {
      s.polygons[key].emplace_back(points.begin(), points.end());
    } else if (key == std::pair{33, 0}) {
      s.contacts.push_back(db::Rect{points[0].x, points[0].y, points[2].x, points[2].y});
    }
  });
  return s;
}

std::string gds_of(double w, double h, gf::StreamSpan* span = nullptr) {
  std::string bytes;
  auto written = gf::write_ring_gds(
      w, h, [&bytes](std::string_view chunk) -> hefesto::diag::Status {
        bytes.append(chunk);
        return hefesto::diag::Done{};
      },
      sr::CancelToken{});
  REQUIRE(written.ok());
  if (span != nullptr) {
    *span = written.value();
  }
  return bytes;
}


// The pinned gf180mcuD technology in the console, as its magicrc loads it
// (`scalegrid 1 10`, `tech load`), with magic -dnull's layout window.
void load_pinned_gf180(test::Console& c) {
  const auto variant = hefesto::test::pinned_gf180mcud();
  REQUIRE(variant.has_value());
  const platform::Path magic{"/pdk/gf180mcuD/libs.tech/magic"};
  platform::LocalFileSystem disk;
  for (const std::string_view name : {"gf180mcuD.tech", "gf180mcuD-cifout.tech", "gf180mcuD-cifin.tech",
                                      "gf180mcuD-drc.tech", "gf180mcuD-extract.tech"}) {
    auto text = disk.read(*variant / "libs.tech/magic" / std::string{name});
    REQUIRE(text.ok());
    REQUIRE(c.fs().write_atomic(magic / std::string{name}, text.value()).ok());
  }
  (void)c.editor.windows.open_frame(nullptr);
  REQUIRE(c.run("scalegrid 1 10").ok());
  REQUIRE(c.run("tech load " + (magic / "gf180mcuD.tech").string()).ok());
}

}  // namespace

TEST_CASE("via rows truncate as KLayout takes the float count", "[cap:tapeout-seal-ring][req:Native gf180mcu seal ring]") {
  // A 500 um die: the vertical edge is 500 - 2 x 16 = 468 um long.
  // Contacts (pitch 0.7 + 0.22 um, stagger 0.22 - 0.1 um): 468 / 0.92 =
  // 508.69 -> 508 rows in column 0; (468 - 6 x 0.12) / 0.92 = 507.91 -> 507
  // in column 6 (rounding would give 509 and 508).
  CHECK(gf::via_rows(468.0, 0, 0.22 - 0.1, 0.7 + 0.22) == 508);
  CHECK(gf::via_rows(468.0, 6, 0.22 - 0.1, 0.7 + 0.22) == 507);
  // Via1 (pitch 0.96, stagger 0.16): 487.5 -> 487; column 4: 486.83 -> 486.
  CHECK(gf::via_rows(468.0, 0, 0.26 - 0.1, 0.7 + 0.26) == 487);
  CHECK(gf::via_rows(468.0, 4, 0.26 - 0.1, 0.7 + 0.26) == 486);
  CHECK(gf::via_rows(0.1, 3, 0.12, 0.92) == 0);
}

TEST_CASE("the gf180mcu ring of a 500 um die matches the reference's shape counts", "[cap:tapeout-seal-ring][req:Native gf180mcu seal ring]") {
  const Shapes s = shapes_of(500.0, 500.0);
  // TAPEOUT-SEAL-08 ring_500x500.gds (capture run 47626531183).
  CHECK(s.count.at({33, 0}) == 14220);
  CHECK(s.count.at({35, 0}) == 11680);
  CHECK(s.count.at({38, 0}) == 13624);
  CHECK(s.count.at({40, 0}) == 11680);
  CHECK(s.count.at({41, 0}) == 13624);
  // Each solid layer: four edges and four corners; MetalTop (53/0) and Via5
  // (82/0) are not drawn at the default metal level Metal5.
  for (const std::pair<int, int>& layer : {std::pair{22, 0}, {31, 0}, {34, 0}, {36, 0}, {37, 0}, {42, 0}, {46, 0}, {81, 0}}) {
    INFO(layer.first << "/" << layer.second);
    CHECK(s.count.at(layer) == 8);
    CHECK(s.polygons.at(layer).size() == 4);
  }
  CHECK_FALSE(s.count.contains({53, 0}));
  CHECK_FALSE(s.count.contains({82, 0}));
  // GUARD_RING_MK: one merged polygon, the hole joined along its top edge.
  REQUIRE(s.count.at({167, 5}) == 1);
  const std::vector<db::Point> guard = s.polygons.at({167, 5}).front();
  const std::vector<db::Point> expected = {{9000, 0},        {0, 9000},       {0, 484000},     {16000, 484000},
                                           {16000, 16000},   {484000, 16000}, {484000, 484000}, {0, 484000},
                                           {0, 491000},      {9000, 500000},  {491000, 500000}, {500000, 491000},
                                           {500000, 9000},   {491000, 0}};
  CHECK(guard == expected);
}

TEST_CASE("the gf180mcu edge and corner geometry follows draw_sealring.py", "[cap:tapeout-seal-ring][req:Native gf180mcu seal ring]") {
  const Shapes s = shapes_of(500.0, 500.0);
  // The left edge is the vertical edge mirrored (M90) at (16, 16): contact
  // column 0 at local x 3.7 .. 3.92 um lands at x 12.08 .. 12.30 um, its
  // first row at y 16 um; column 1 (x 5.3 um, stagger 0.12 um) at 10.48 um,
  // y 16.12 um.
  CHECK(std::find(s.contacts.begin(), s.contacts.end(), db::Rect{12080, 16000, 12300, 16220}) != s.contacts.end());
  CHECK(std::find(s.contacts.begin(), s.contacts.end(), db::Rect{10480, 16120, 10700, 16340}) != s.contacts.end());
  // The bottom edge (R270 at (16, 16)) has the same rows across.
  CHECK(std::find(s.contacts.begin(), s.contacts.end(), db::Rect{16000, 12080, 16220, 12300}) != s.contacts.end());
  // The top-left Metal1 corner: the chamfered corner rotated R270 at (0, h).
  const auto& m1 = s.polygons.at({34, 0});
  const std::vector<db::Point> top_left = {{16000, 500000}, {16000, 485000}, {15000, 484000},
                                           {0, 484000},     {0, 491000},     {9000, 500000}};
  CHECK(std::find(m1.begin(), m1.end(), top_left) != m1.end());
}

TEST_CASE("the gf180mcu ring stream and its vendor view", "[cap:tapeout-seal-ring][req:Native gf180mcu seal ring]") {
  gf::StreamSpan span;
  const std::string bytes = gds_of(100.0, 120.0, &span);
  // HEADER, BGNLIB, LIBNAME "sealring", UNITS, BGNSTR, STRNAME "sealring".
  CHECK(span.start == 6 + 28 + 12 + 20 + 28 + 12);
  CHECK(bytes.substr(static_cast<std::size_t>(span.end) - 4, 4) == std::string{"\x00\x04\x07\x00", 4});
  CHECK(bytes.substr(bytes.size() - 4) == std::string{"\x00\x04\x04\x00", 4});
  CHECK(gds_of(100.0, 120.0) == bytes);  // deterministic
  const std::string mag = gf::ring_mag("gf180mcuD", 1765000000, 100000, 120000, "sealring.gds", span);
  CHECK(mag == "magic\ntech gf180mcuD\nmagscale 1 10\ntimestamp 1765000000\n<< properties >>\n"
               "string FIXED_BBOX 0 0 20000 24000\nstring GDS_END " +
                   std::to_string(span.end) + "\nstring GDS_FILE sealring.gds\nstring GDS_START " +
                   std::to_string(span.start) + "\n<< end >>\n");
}

TEST_CASE("wafer.space 1x1 die", "[cap:tapeout-seal-ring][req:Native gf180mcu seal ring]") {
  // A 3880 x 5070 um user project, 26 um on each side for wafer.space: the
  // die is 3932 x 5122 um and 167/5 is non-empty. Same in both modes.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    test::Console c{"gf180mcuD", false};
    c.compat(compat);
    const auto r = c.run("sealring generate gf180mcuD 3880 5070 -dir /ws");
    INFO(test::first_code(r) << ": " << test::first_text(r));
    REQUIRE(r.ok());
    CHECK(r.value == cmd::Value{"sealring"});
    const std::string mag = c.file("/ws/sealring.mag");
    CHECK(mag.find("string FIXED_BBOX 0 0 786400 1024400\n") != std::string::npos);
    const std::string gds = c.file("/ws/sealring.gds");
    // LAYER 167, DATATYPE 5 records of the merged marker.
    CHECK(gds.find(std::string{"\x00\x06\x0d\x02\x00\xa7\x00\x06\x0e\x02\x00\x05", 12}) != std::string::npos);
    CHECK_FALSE(c.exists("/ws/sealring.gds.part"));
  }
}

TEST_CASE("gf180mcu outputs need -force and an interrupt writes nothing", "[cap:tapeout-seal-ring][req:Seal ring command]") {
  test::Console c{"gf180mcuD", false};
  REQUIRE(c.run("sealring generate gf180mcuD 100 100 -outer -dir /o").ok());
  const std::string before = c.file("/o/sealring.gds");
  CHECK(test::first_code(c.run("sealring generate gf180mcuD 200 100 -outer -dir /o")) == "TAPEOUT-SEALRING-020");
  CHECK(c.file("/o/sealring.gds") == before);
  REQUIRE(c.run("sealring generate gf180mcuD 200 100 -outer -dir /o -force").ok());
  CHECK(c.file("/o/sealring.gds") != before);
  hefesto::ui::state(c.editor).interrupt_pending = true;
  CHECK(test::first_code(c.run("sealring generate gf180mcuD 300 300 -outer -dir /cancelled")) == "UI-INTERRUPT-001");
  CHECK_FALSE(c.exists("/cancelled/sealring.gds"));
  CHECK_FALSE(c.exists("/cancelled/sealring.gds.part"));
  CHECK_FALSE(c.exists("/cancelled/sealring.mag"));
}

TEST_CASE("gds write copies the gf180mcu ring's vendor GDS", "[cap:tapeout-seal-ring][req:Native gf180mcu seal ring]") {
  // Q-TAPEOUT-301 (a), both modes: the ring cell is a GDS-backed vendor view
  // with no paint; `gds write` of the pinned gf180mcuD technology copies its
  // structure body verbatim, with the 1 nm database unit of Hefesto's stream.
  if (!hefesto::test::pinned_gf180mcud()) {
    SKIP("the pinned gf180mcuD data set is not in .cache/pdks");
  }
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    test::Console c{"gf180mcuD", false};
    c.compat(compat);
    load_pinned_gf180(c);
    REQUIRE(c.run("sealring generate gf180mcuD 100 100 -outer -dir /r").ok());
    const std::string mag = c.file("/r/sealring.mag");
    CHECK(mag.find("rect ") == std::string::npos);  // no paint
    gf::StreamSpan span;
    const std::string ring = gds_of(100.0, 100.0, &span);
    REQUIRE(c.run("load /r/sealring").ok());
    const cmd::CommandResult written = c.run("gds write /r/out");
    for (const auto& d : written.diagnostics) {
      UNSCOPED_INFO(d.code << ": " << d.text);
    }
    REQUIRE(written.ok());
    const std::string out = c.file("/r/out.gds");
    const std::string body = ring.substr(static_cast<std::size_t>(span.start),
                                         static_cast<std::size_t>(span.end - span.start));
    CHECK(out.find(body) != std::string::npos);
    // UNITS (0.001, 1e-9) of Hefesto's stream appear in the written library.
    CHECK(out.find(ring.substr(46, 20)) != std::string::npos);
  }
}

TEST_CASE("Wrap a wafer.space chip", "[cap:tapeout-seal-ring][req:Wrap chip for every recipe][req:Native gf180mcu seal ring]") {
  // Round 3 (task 8.1): a 3880 x 5070 um gf180mcuD chip wrapped with the
  // native ring (26 um on each side, the wafer.space slot): the die is
  // 3932 x 5122 um and the chip sits at (26, 26) um, in both modes.
  if (!hefesto::test::pinned_gf180mcud()) {
    SKIP("the pinned gf180mcuD data set is not in .cache/pdks");
  }
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    test::Console c{"gf180mcuD", false};
    c.compat(compat);
    load_pinned_gf180(c);
    REQUIRE(c.run("load chip").ok());
    REQUIRE(c.run("box 0um 0um 3880um 5070um").ok());
    REQUIRE(c.run("paint metal1").ok());
    const cmd::CommandResult r = c.run("sealring wrap gf180mcuD");
    INFO(test::first_code(r) << ": " << test::first_text(r));
    REQUIRE(r.ok());
    const db::CellDef* sealed = c.editor.cells.find("chip_sealed");
    REQUIRE(sealed != nullptr);
    const double nm = sr::place::nm_per_unit(c.editor);
    const auto u = [nm](double v) { return static_cast<db::Coord>(v / nm); };
    bool chip_at_26 = false;
    for (const auto& use : sealed->uses()) {
      if (use->def != nullptr && use->def->name() == "chip") {
        chip_at_26 = use->transform == db::translation(u(26000), u(26000));
      }
    }
    CHECK(chip_at_26);
    const auto found = sr::place::find_seal_ring(c.editor, *sealed);
    REQUIRE(found.has_value());
    CHECK(found->recipe == "gf180mcuD");
    CHECK(found->outer == db::Rect{0, 0, u(3932000), u(5122000)});
  }
}
