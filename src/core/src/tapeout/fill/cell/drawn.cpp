// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The drawn layout fill generation reads (design D10): a regeneration must
// not see the previous fill (the metfill obstructions include the fill
// types), so when the top cell instances its fill cell, the generation runs
// on a flat copy of the top's own paint and of every other use in a scratch
// library. The user's cells are only read.
//
// Owner: FILLCELL.

#include <memory>
#include <string>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/tapeout/fill/cell/fill_cell.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::tapeout::fill {

namespace {

tech::TypeMask all_but_space() {
  tech::TypeMask paint = tech::TypeMask::all();
  paint.set(tech::kSpace, false);
  return paint;
}

bool has_fill_use(const db::CellDef& top) {
  for (const auto& use : top.uses()) {
    if (use->def != nullptr && is_fill_cell(top, *use->def)) {
      return true;
    }
  }
  return false;
}

// Every array element of `use`, flattened, into `out`.
diag::Status copy_use(db::CellLibrary& scratch, const db::CellUse& use, std::size_t index, db::CellDef& out,
                      const tech::Technology& tech, bool magic_compat) {
  db::FlattenOptions options;
  options.labels = db::FlattenLabels::none;
  options.magic_compat = magic_compat;
  diag::Outcome<db::CellDef*> flat =
      db::flatten_to_new(scratch, *use.def, "__fill_child_" + std::to_string(index) + "__", tech, options);
  if (!flat.ok()) {
    return flat.error();
  }
  const db::Rect area = flat.value()->bbox();
  for (std::int32_t y = std::min(use.array.ylo, use.array.yhi); y <= std::max(use.array.ylo, use.array.yhi); ++y) {
    for (std::int32_t x = std::min(use.array.xlo, use.array.xhi); x <= std::max(use.array.xlo, use.array.xhi); ++x) {
      if (diag::Status ok = db::copy_paint(*flat.value(), area, db::element_transform(use, x, y), out, tech,
                                           all_but_space());
          !ok.ok()) {
        return ok;
      }
    }
  }
  return diag::Done{};
}

}  // namespace

diag::Outcome<DrawnLayout> drawn_layout(const tech::Technology& tech, const db::CellDef& top, bool magic_compat) {
  DrawnLayout out;
  if (!has_fill_use(top)) {
    out.top = &top;
    return out;
  }
  out.library = std::make_unique<db::CellLibrary>();
  diag::Outcome<db::CellDef*> made = out.library->create(top.name() + "__drawn__", tech.plane_count());
  if (!made.ok()) {
    return made.error();
  }
  db::CellDef& copy = *made.value();
  copy.flags().available = true;
  if (diag::Status ok = db::copy_paint(top, db::whole_plane(), db::kIdentity, copy, tech, all_but_space()); !ok.ok()) {
    return ok.error();
  }
  std::size_t index = 0;
  for (const auto& use : top.uses()) {
    if (use->def == nullptr || is_fill_cell(top, *use->def)) {
      continue;
    }
    if (diag::Status ok = copy_use(*out.library, *use, index++, copy, tech, magic_compat); !ok.ok()) {
      return ok.error();
    }
  }
  db::recompute_bbox(copy, magic_compat);
  out.top = &copy;
  return out;
}

}  // namespace hefesto::tapeout::fill
