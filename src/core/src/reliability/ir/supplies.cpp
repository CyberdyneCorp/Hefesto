// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The supplies of an IR run (reliability/ir/supplies.hpp).
//
// Owner: IR.

#include "reliability/ir/supplies.hpp"

#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace hefesto::reliability::supplies {

diag::Outcome<Prepared> prepare(const IrOptions& o, editor::EditorState& editor, platform::FileSystem& files) {
  auto cell = session::open_cell(editor, files, o.cell);
  if (!cell.ok()) {
    return cell.error();
  }
  auto setup = session::read_setup(files, o.project, cell.value().name, o.limits);
  if (!setup.ok()) {
    return setup.error();
  }
  const std::vector<SupplyRequest> from_setup =
      setup.value().setup ? session::setup_requests(*setup.value().setup, editor, cell.value().um_per_unit)
                          : std::vector<SupplyRequest>{};
  auto supplies = resolve_supplies(cell_ports(*cell.value().def), from_setup, o.nets, o.nets_given);
  if (!supplies.ok()) {
    return supplies.error();
  }
  return Prepared{std::move(cell).value(), std::move(setup).value(), std::move(supplies).value()};
}

RectUm to_um(const db::Rect& r, double scale) {
  return RectUm{r.x0 * scale, r.y0 * scale, r.x1 * scale, r.y1 * scale};
}

}  // namespace hefesto::reliability::supplies
