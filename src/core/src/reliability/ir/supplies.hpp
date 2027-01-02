// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The cell, setup file and supplies of an IR run, resolved the same way for
// a run (run.cpp) and for a co-simulation preparation (cosim.cpp), so both
// analyse the same networks. Internal to the reliability area.
//
// Owner: IR.

#pragma once

#include <vector>

#include "hefesto/reliability/ir/ir.hpp"
#include "hefesto/reliability/ir/supply.hpp"
#include "reliability/cmd/session.hpp"

namespace hefesto::reliability::supplies {

struct Prepared {
  session::CellContext cell;
  session::SetupData setup;
  std::vector<Supply> supplies;
};

[[nodiscard]] diag::Outcome<Prepared> prepare(const IrOptions& options, editor::EditorState& editor,
                                              platform::FileSystem& files);

/// `r` (internal units) in µm.
[[nodiscard]] RectUm to_um(const db::Rect& r, double um_per_unit);

}  // namespace hefesto::reliability::supplies
