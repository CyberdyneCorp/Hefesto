// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The pure parts of the sky130 tiled fill (m13-tapeout-fill tasks.md 5.1,
// 5.2): the tile loop and its clamps, the origin warning, the box texts,
// the x/28 remap, the obstructed elements, the structure spans, the tile
// store's spill.
//
// Owner: SKYFILL.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <string>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/sky130/tile_store.hpp"
#include "hefesto/tapeout/fill/sky130/tiled.hpp"

namespace fill = hefesto::tapeout::fill;
using hefesto::db::Rect;

#define TILED "[cap:tapeout-fill-and-density][req:sky130 tiled fill generation]"

namespace {

void record(std::string& s, unsigned char type, unsigned char data, const std::string& payload) {
  const std::size_t length = payload.size() + 4;
  s += static_cast<char>(length >> 8U);
  s += static_cast<char>(length & 0xFFU);
  s += static_cast<char>(type);
  s += static_cast<char>(data);
  s += payload;
}

std::string i2(int v) {
  return {static_cast<char>((v >> 8) & 0xFF), static_cast<char>(v & 0xFF)};
}

std::string i4(std::int32_t v) {
  const auto u = static_cast<std::uint32_t>(v);
  return {static_cast<char>(u >> 24U), static_cast<char>((u >> 16U) & 0xFFU), static_cast<char>((u >> 8U) & 0xFFU),
          static_cast<char>(u & 0xFFU)};
}

// UNITS 0.001 user unit and 1e-9 m per database unit (GDS reals).
std::string units() {
  const std::string user{"\x3E\x41\x89\x37\x4B\xC6\xA7\xF0", 8};
  const std::string meters{"\x39\x44\xB8\x2F\xA0\x9B\x5A\x54", 8};
  return user + meters;
}

void boundary(std::string& s, int layer, int datatype, const Rect& r) {
  record(s, 0x08, 0x00, "");
  record(s, 0x0D, 0x02, i2(layer));
  record(s, 0x0E, 0x02, i2(datatype));
  record(s, 0x10, 0x03,
         i4(r.x0) + i4(r.y0) + i4(r.x1) + i4(r.y0) + i4(r.x1) + i4(r.y1) + i4(r.x0) + i4(r.y1) + i4(r.x0) + i4(r.y0));
  record(s, 0x11, 0x00, "");
}

// A library with one structure `name` holding the given boundaries.
std::string library(const std::string& name, const std::vector<std::pair<std::pair<int, int>, Rect>>& shapes) {
  std::string s;
  record(s, 0x00, 0x02, i2(600));
  record(s, 0x01, 0x02, std::string(24, '\0'));
  record(s, 0x02, 0x06, "LIB\0");
  record(s, 0x03, 0x05, units());
  record(s, 0x05, 0x02, std::string(24, '\0'));
  record(s, 0x06, 0x06, name.size() % 2 == 0 ? name : name + std::string(1, '\0'));
  for (const auto& [pair, r] : shapes) {
    boundary(s, pair.first, pair.second, r);
  }
  record(s, 0x07, 0x00, "");
  record(s, 0x04, 0x00, "");
  return s;
}

}  // namespace

TEST_CASE("Tile count and names", TILED) {
  // FIXED_BBOX 0 0 2920 um 3520 um with 700 um tiles: 5 x 6 tiles, y outer, x inner.
  const auto tiles = fill::tile_grid(Rect{0, 0, 2920, 3520}, 700, fill::Clamp::reference);
  REQUIRE(tiles.size() == 30);
  CHECK(tiles.front().x == 0);
  CHECK(tiles.front().y == 0);
  CHECK(tiles[1].x == 1);
  CHECK(tiles[1].y == 0);
  CHECK(tiles.back().x == 4);
  CHECK(tiles.back().y == 5);
  CHECK(fill::layout_stem("chip.gds") == "chip");
  CHECK(fill::layout_stem("dir/chip.gds.gz") == "chip");
  CHECK(fill::tile_axis_count(0, 700) == 0);
  CHECK(fill::tile_axis_count(700, 700) == 1);
  CHECK(fill::tile_axis_count(701, 700) == 2);
}

TEST_CASE("Last tile clipped", TILED) {
  const auto tiles = fill::tile_grid(Rect{0, 0, 2920, 3520}, 700, fill::Clamp::reference);
  const fill::Tile& last_column = tiles[4];
  CHECK(last_column.x == 4);
  CHECK(last_column.comment == Rect{2800, 0, 2920, 700});
  CHECK(last_column.fixed_bbox == Rect{2800, 0, 3500, 700});  // FIXED_BBOX is not clipped
}

TEST_CASE("The reference clamp off the origin, with TAPEOUT-FILLGEN-004", TILED) {
  // TAPEOUT-FILL-02: origin (100, 100) um; the clamp compares the edge with the width (Q-TAPEOUT-4).
  const Rect extent{100, 100, 3020, 3620};
  const auto reference = fill::tile_grid(extent, 700, fill::Clamp::reference);
  CHECK(reference[4].comment == Rect{2900, 100, 2920, 800});  // 20 um wide, as generate_fill.py leaves it
  const auto clamped = fill::tile_grid(extent, 700, fill::Clamp::extent);
  CHECK(clamped[4].comment == Rect{2900, 100, 3020, 800});
  const auto warning = fill::origin_warning(extent, fill::Clamp::reference);
  REQUIRE(warning.has_value());
  CHECK(warning->code == fill::codes::kOffOriginClamp);
  CHECK_FALSE(fill::origin_warning(extent, fill::Clamp::extent).has_value());
  CHECK_FALSE(fill::origin_warning(Rect{0, 0, 10, 10}, fill::Clamp::reference).has_value());
}

TEST_CASE("Box sizes are written as the reference writes them", TILED) {
  CHECK(fill::um_text(700'000) == "700um");
  CHECK(fill::um_text(1'600) == "1.6um");
  CHECK(fill::um_text(20'000) == "20um");
  CHECK(fill::um_text(1'250) == "1.25um");
}

TEST_CASE("sky130 fill remapped to x/28, in the tile stream",
          "[cap:tapeout-fill-and-density][req:Fill recipe registry]") {
  std::string stream = library("t", {{{68, 99}, Rect{0, 0, 10, 10}}, {{69, 99}, Rect{0, 0, 10, 10}},
                                     {{68, 20}, Rect{0, 0, 10, 10}}});
  const std::vector<fill::GdsRemap> table{{{68, 99}, {36, 28}}, {{69, 99}, {41, 28}}};
  CHECK(fill::remap_gds_layers(stream, table) == 2);
  const std::string expected = library("t", {{{36, 28}, Rect{0, 0, 10, 10}}, {{41, 28}, Rect{0, 0, 10, 10}},
                                             {{68, 20}, Rect{0, 0, 10, 10}}});
  CHECK(stream == expected);
}

TEST_CASE("Obstructed fill elements leave the tile stream",
          "[cap:tapeout-fill-and-density][req:Fill blockage and protected regions]") {
  // Database unit 1 nm: the obstruction (in nm) removes the element it overlaps, touching is not overlap.
  std::string stream = library("t", {{{68, 99}, Rect{0, 0, 1000, 1000}}, {{68, 99}, Rect{2000, 0, 3000, 1000}},
                                     {{68, 99}, Rect{1000, 1000, 2000, 2000}}});
  CHECK(fill::drop_obstructed(stream, {Rect{1900, 0, 2500, 500}}) == 1);
  CHECK(stream == library("t", {{{68, 99}, Rect{0, 0, 1000, 1000}}, {{68, 99}, Rect{1000, 1000, 2000, 2000}}}));
  CHECK(fill::drop_obstructed(stream, {Rect{2000, 2000, 3000, 3000}}) == 0);
  CHECK(fill::drop_obstructed(stream, {}) == 0);
}

TEST_CASE("Structure spans of the assembled output", TILED) {
  const std::string stream = library("chip_fill_pattern_0_0", {{{68, 99}, Rect{0, 0, 10, 10}}});
  const auto spans = fill::structure_spans(stream);
  REQUIRE(spans.size() == 1);
  CHECK(spans.front().name == "chip_fill_pattern_0_0");
  // After STRNAME, through the ENDSTR record.
  CHECK(stream.substr(spans.front().start, 4) == std::string{"\x00\x04\x08\x00", 4});
  CHECK(stream.substr(spans.front().end - 4, 4) == std::string{"\x00\x04\x07\x00", 4});
}

TEST_CASE("Tile streams spill to the project cache past the threshold",
          "[cap:tapeout-fill-and-density][req:In-process execution on every platform]") {
  hefesto::platform::MemoryFileSystem base;
  const hefesto::platform::Path cache{"/p/.hefesto/cache/tapeout-fill"};
  {
    fill::TileStore store(base, cache, 10);
    REQUIRE(store.write_atomic(cache / "a.gds", "12345678").ok());  // in memory
    CHECK(store.memory_bytes() == 8);
    CHECK_FALSE(base.exists(cache / "a.gds"));
    REQUIRE(store.write_atomic(cache / "b.gds", "abcdefgh").ok());  // past 10 bytes: spilled
    CHECK(base.exists(cache / "b.gds"));
    CHECK(store.spilled() == std::vector<hefesto::platform::Path>{cache / "b.gds"});
    CHECK(store.read(cache / "a.gds").value() == "12345678");
    CHECK(store.read(cache / "b.gds").value() == "abcdefgh");
    REQUIRE(store.write_atomic("/p/out.gds", "x").ok());  // outside the folder: the base file system
    CHECK(base.exists("/p/out.gds"));
  }
  // The store removes what it spilled.
  CHECK_FALSE(base.exists(cache / "b.gds"));
}

// Q-TAPEOUT-316: each worker is a private session holding the whole layout,
// so a run starts at most 8, never more than the tiles, at least one.
TEST_CASE("Worker sessions are capped at 8 and at the tiles",
          "[cap:tapeout-fill-and-density][req:In-process execution on every platform]") {
  CHECK(fill::kMaxFillWorkers == 8);
  CHECK(fill::fill_worker_count(64, 30, 4) == 8);
  CHECK(fill::fill_worker_count(0, 30, 128) == 8);
  CHECK(fill::fill_worker_count(64, 4, 128) == 4);
  CHECK(fill::fill_worker_count(3, 30, 128) == 3);
  CHECK(fill::fill_worker_count(0, 30, 0) == 1);
  CHECK(fill::fill_worker_count(64, 0, 128) == 1);
  CHECK(fill::fill_worker_count(1, 1, 1) == 1);
}
