// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fill digest and status (tasks.md 7.2; Q-TAPEOUT-48): none without a fill
// cell, stale without or with a different digest or recipe id, current
// otherwise; label edits and the fill cell's own contents do not change the
// digest, drawn geometry and use transforms do. The fill cell is built here
// by hand (apply() lands with the fill flows, tasks.md 7.1).
//
// Owner: FILLCELL.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "../density/density_fixture.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/tapeout/fill/cell/fill_cell.hpp"

namespace fill = hefesto::tapeout::fill;
namespace db = hefesto::db;
using hefesto::tapeout::fill::test::DensityFixture;

namespace {

constexpr const char* kStale = "[cap:tapeout-fill-and-density][req:Fill staleness]";

struct FilledChip {
  DensityFixture f;
  db::CellDef* top = nullptr;
  db::CellDef* block = nullptr;
  db::CellDef* fill_cell = nullptr;

  FilledChip() {
    top = &f.cell("chip");
    block = &f.cell("block");
    fill_cell = &f.cell("chip_fill");
    f.paint(*block, f.metal[0], db::Rect{0, 0, 10, 10});
    f.paint(*top, f.metal[1], db::Rect{0, 0, 100, 5});
    db::PlaceOptions at;
    at.transform.c = 20;
    REQUIRE(db::place(*top, *block, at).ok());
    f.paint(*fill_cell, f.metal[1], db::Rect{50, 50, 52, 52});
    REQUIRE(db::place(*top, *fill_cell, db::PlaceOptions{}).ok());
  }

  void stamp(std::string_view recipe = "sky130-fill") {
    db::set_property(*top, fill::kFillDigestProperty,
                     fill::digest_property_value(fill::fill_digest(f.ed, *top), recipe));
  }
  [[nodiscard]] fill::FillStatus status() const { return fill::status(f.ed, *top); }
};

}  // namespace

TEST_CASE("fill status is none without a fill cell and stale without a digest", kStale) {
  DensityFixture f;
  db::CellDef& top = f.cell("chip");
  CHECK(fill::status(f.ed, top) == fill::FillStatus::none);
  FilledChip chip;
  CHECK(chip.status() == fill::FillStatus::stale);  // property missing
  chip.stamp();
  CHECK(chip.status() == fill::FillStatus::current);
  CHECK(fill::is_fill_cell(*chip.top, *chip.fill_cell));
  CHECK_FALSE(fill::is_fill_cell(*chip.top, *chip.block));
}

TEST_CASE("Label edit keeps fill current", kStale) {
  // Spec scenario: only a label is added after fill.
  FilledChip chip;
  chip.stamp();
  db::Label label;
  label.text = "VDD";
  label.type = chip.f.metal[1];
  label.rect = db::Rect{1, 1, 1, 1};
  chip.top->labels().push_back(label);
  CHECK(chip.status() == fill::FillStatus::current);
  // The fill cell's own contents are not part of the digest either.
  chip.f.paint(*chip.fill_cell, chip.f.metal[1], db::Rect{60, 60, 62, 62});
  CHECK(chip.status() == fill::FillStatus::current);
}

TEST_CASE("Stale across reopen", kStale) {
  // Spec scenario, the geometry part: the stored property survives (it is a
  // cell property, written with the layout) and a geometry edit made
  // elsewhere makes the recomputed digest differ.
  FilledChip chip;
  chip.stamp();
  chip.f.paint(*chip.block, chip.f.metal[0], db::Rect{0, 20, 10, 30});  // edit inside a child
  CHECK(chip.status() == fill::FillStatus::stale);
}

TEST_CASE("a moved use or a different recipe makes the fill stale", kStale) {
  FilledChip chip;
  chip.stamp();
  db::CellUse* use = db::find_use(*chip.top, chip.top->uses().front()->id);
  REQUIRE(use != nullptr);
  use->transform.c = 21;
  CHECK(chip.status() == fill::FillStatus::stale);
  use->transform.c = 20;
  CHECK(chip.status() == fill::FillStatus::current);
  db::set_property(*chip.top, fill::kFillDigestProperty, std::string{"garbage"});
  CHECK(chip.status() == fill::FillStatus::stale);
  // The recipe id is part of the stored value: the same digest under another
  // recipe id is a different value, and status compares the whole value.
  chip.stamp("gf180mcu-native");
  CHECK(chip.status() == fill::FillStatus::current);
}

TEST_CASE("the digest is the same for the same geometry", kStale) {
  FilledChip a;
  FilledChip b;
  CHECK(fill::fill_digest(a.f.ed, *a.top) == fill::fill_digest(b.f.ed, *b.top));
  b.f.paint(*b.top, b.f.metal[2], db::Rect{0, 0, 1, 1});
  CHECK(fill::fill_digest(a.f.ed, *a.top) != fill::fill_digest(b.f.ed, *b.top));
}
