// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SNAPSHOT (openspec/changes/m10-diff-collab design D4).

#include "hefesto/collab/snapshot/cell_text.hpp"

#include <string>

#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::collab {

std::string write_cell_text(const cell::CellIoContext& ctx, const db::CellDef& def) {
  cell::CellIoContext on = ctx;
  on.magic_compat = true;
  return cell::write_mag(on, def);
}

std::string write_cell_text(editor::EditorState& editor, const db::CellDef& def) {
  platform::MemoryFileSystem fs;
  platform::FixedClock clock;
  diag::CollectingSink sink;
  const cell::CellIoContext ctx{fs,
                                clock,
                                editor.cells,
                                editor.technology.get(),
                                editor.grid,
                                editor.search_paths,
                                editor.path_variables,
                                sink,
                                editor.cell_session.file_host(),
                                editor.cell_session.stamps,
                                nullptr,
                                &editor.fonts,
                                true,
                                editor.property_compat,
                                nullptr,
                                {},
                                {},
                                {}};
  return write_cell_text(ctx, def);
}

}  // namespace hefesto::collab
