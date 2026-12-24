// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// collect_obstructions() (m13-tapeout-fill tasks.md 7.3; Q-TAPEOUT-312):
// the seal ring band, the "no fill over" uses and the reserved regions.
//
// Owner: FILLCELL.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include "../flow_fixture.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/tapeout/fill/obstruct/obstruct.hpp"

namespace fill = hefesto::tapeout::fill;
using hefesto::db::Rect;

#define BLOCKAGE "[cap:tapeout-fill-and-density][req:Fill blockage and protected regions]"

TEST_CASE("Seal ring band", BLOCKAGE) {
  // Outer (0, 0, 100, 100), inner (6, 6, 94, 94): four rectangles, the chip inside left free.
  const auto band = fill::ring_band(Rect{0, 0, 100, 100}, Rect{6, 6, 94, 94});
  REQUIRE(band.size() == 4);
  CHECK(band[0] == Rect{0, 0, 100, 6});
  CHECK(band[1] == Rect{0, 94, 100, 100});
  CHECK(band[2] == Rect{0, 6, 6, 94});
  CHECK(band[3] == Rect{94, 6, 100, 94});
  for (const Rect& r : band) {
    CHECK_FALSE((r.x0 < 94 && 6 < r.x1 && r.y0 < 94 && 6 < r.y1));  // nothing over the inner rectangle
  }
  CHECK(fill::ring_band(Rect{0, 0, 10, 10}, Rect{0, 0, 10, 10}).empty());
}

TEST_CASE("No-fill uses and reserved regions obstruct every layer", BLOCKAGE) {
  fill::test::FillConsole c;
  REQUIRE(c.fs().write_atomic("/work/blk.mag", "magic\ntech sky130T\ntimestamp 1\n<< diff >>\nrect 0 0 200 200\n"
                                                "<< end >>\n")
              .ok());
  REQUIRE(c.fs().write_atomic("/work/chip.mag", "magic\ntech sky130T\ntimestamp 1\nuse blk blk_0\ntimestamp 1\n"
                                                 "transform 1 0 200 0 1 200\nbox 0 0 200 200\n<< end >>\n")
              .ok());
  c.script_lines({"load /work/chip", "fillgen nofill add blk_0"});
  fill::FillRequest request;
  request.session = &c.editor;
  request.top = c.editor.cells.find("chip");
  request.reserved = {Rect{1000, 1000, 1100, 1100}};
  const auto found = fill::collect_obstructions(request);
  REQUIRE(found.ok());
  CHECK(found.value().all_layers == std::vector<Rect>{Rect{200, 200, 400, 400}, Rect{1000, 1000, 1100, 1100}});
  CHECK(found.value().per_layer.empty());
}
