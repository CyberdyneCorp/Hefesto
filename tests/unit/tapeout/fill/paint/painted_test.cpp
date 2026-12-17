// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The magic-paint-style flow (m13-tapeout-fill tasks.md 5.4) on the
// synthetic PDK of flow_fixture.hpp: the fill cell equals what `cif paint`
// paints, a regeneration does not see the previous fill, on-request layers
// warn TAPEOUT-FILLGEN-010, a "no fill over" use keeps every fill shape off
// its box.
//
// Owner: GFFILL.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <tuple>
#include <vector>

#include "../flow_fixture.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/paint/painted.hpp"
#include "hefesto/tapeout/fill/recipe/catalog.hpp"

namespace fill = hefesto::tapeout::fill;
using fill::test::FillConsole;
using hefesto::db::Rect;

#define METFILL "[cap:tapeout-fill-and-density][req:gf180mcu metfill style]"

namespace {

const std::string kChip =
    "magic\ntech sky130T\ntimestamp 1\n<< comment >>\nrect 0 0 3000 3000\n<< metal1 >>\nrect 1200 1200 1800 1800\n"
    "use blk blk_0\ntimestamp 1\ntransform 1 0 200 0 1 200\nbox 0 0 200 200\n<< end >>\n";
const std::string kBlk = "magic\ntech sky130T\ntimestamp 1\n<< diff >>\nrect 0 0 200 200\n<< end >>\n";

using Tiles = std::vector<std::tuple<int, int, int, int, int>>;

// The non-space tiles of every plane of `name`, sorted.
Tiles paint_of(FillConsole& c, const std::string& name) {
  const hefesto::db::CellDef* def = c.editor.cells.find(name);
  REQUIRE(def != nullptr);
  Tiles out;
  hefesto::tech::TypeMask paint = hefesto::tech::TypeMask::all();
  paint.set(hefesto::tech::kSpace, false);
  for (std::size_t p = hefesto::tech::kFirstUserPlane; p < def->plane_count(); ++p) {
    (void)def->plane(static_cast<hefesto::tech::PlaneId>(p))
        .enumerate(hefesto::db::whole_plane(), paint, [&](const hefesto::db::TileView& t) {
          out.emplace_back(static_cast<int>(t.type), t.area.x0, t.area.y0, t.area.x1, t.area.y1);
          return true;
        });
  }
  std::sort(out.begin(), out.end());
  return out;
}

void load_chip(FillConsole& c) {
  REQUIRE(c.fs().write_atomic("/work/chip.mag", kChip).ok());
  REQUIRE(c.fs().write_atomic("/work/blk.mag", kBlk).ok());
  c.script_lines({"load /work/chip"});
}

}  // namespace

TEST_CASE("Staggered metal fill: the fill cell is what cif paint paints", METFILL) {
  FillConsole c;
  load_chip(c);
  const auto run = c.run("fillgen run -recipe fillt-paint");
  INFO(FillConsole::first_error(run));
  REQUIRE(run.ok());
  const Tiles generated = paint_of(c, "chip_fill");
  REQUIRE_FALSE(generated.empty());
  // The reference, in a session without the fill: cif ostyle metfill; the box over the chip; cif paint.
  FillConsole ref;
  load_chip(ref);
  ref.script_lines({"cif ostyle metfill", "box values 0 0 3000 3000", "cif paint met1fill fillm1 ref_fill"});
  CHECK(paint_of(ref, "ref_fill") == generated);
  // cif paint over the filled chip sees the fill (metfill obstructs fillm1) and paints nothing new.
  c.script_lines({"cif ostyle metfill", "box values 0 0 3000 3000", "cif paint met1fill fillm1 again_fill"});
  CHECK(paint_of(c, "again_fill").empty());
  // Regenerating gives the same fill: the previous fill (fillm1 obstructs metfill) is not read.
  c.script_lines({"fillgen run -recipe fillt-paint"});
  CHECK(paint_of(c, "chip_fill") == generated);
}

TEST_CASE("difffill and polyfill only on request, with TAPEOUT-FILLGEN-010",
          "[cap:tapeout-fill-and-density][req:Fill recipe registry]") {
  FillConsole c;
  load_chip(c);
  auto catalog = fill::load_catalog(
      fill::CatalogSources{&c.fs(), "sky130T", std::nullopt, hefesto::platform::Path{"/pdk/sky130T"}}, fill::Limits{});
  REQUIRE(catalog.ok());
  fill::Recipe recipe = *fill::find_recipe(catalog.value(), "fillt-paint");
  fill::FillRequest request;
  request.session = &c.editor;
  request.top = c.editor.cells.find("chip");
  request.recipe = &recipe;
  auto plain = fill::generate_painted(request);
  REQUIRE(plain.ok());
  CHECK(plain.value().notes.empty());
  recipe.options.layers = {"difffill"};
  auto asked = fill::generate_painted(request);
  REQUIRE(asked.ok());
  REQUIRE(asked.value().notes.size() == 1);
  CHECK(asked.value().notes.front().code == fill::codes::kGfDiffPolyFill);
  // The synthetic style has no difffill layer: it is skipped, as a metal stack's defines skip one.
  CHECK(asked.value().plan.shapes.size() == plain.value().plan.shapes.size());
}

TEST_CASE("No painted fill over a \"no fill over\" use",
          "[cap:tapeout-fill-and-density][req:Fill blockage and protected regions]") {
  FillConsole c;
  load_chip(c);
  c.script_lines({"fillgen nofill add blk_0", "fillgen run -recipe fillt-paint"});
  const Rect box{200, 200, 400, 400};
  for (const auto& [type, x0, y0, x1, y1] : paint_of(c, "chip_fill")) {
    CHECK_FALSE((x0 < box.x1 && box.x0 < x1 && y0 < box.y1 && box.y0 < y1));
  }
}

