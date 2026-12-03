// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Final layout assembly (capability tapeout-shuttle-packages "Final layout
// assembly"; design D7; Q-TAPEOUT-26): user top, then seal ring (port),
// fill (port) and program identification cells, in a new cell of a scratch
// copy of the hierarchy so the user's layout is never changed. A required
// step whose port is unavailable passes when the profile's cell pattern
// matches a cell already in the hierarchy; else assembly stops unless
// `draft`, and a draft package is never ready.
//
// Owner: PACKAGE (scaffold stub by SCAFFOLD).

#pragma once

#include <string>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/ports/shuttle_ports.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tapeout::shuttle {

struct AssemblyRequest {
  ProgramProfile profile;
  std::string top;    // the user's top cell
  std::string slot;   // the chosen slot (or tiles) name
  std::string option;  // the selected identification option (e.g. "cob"), empty for none
  bool draft = false;
  ShuttlePorts ports;
};

struct AssemblyResult {
  std::string assembled_top;  // name of the assembled cell in the scratch hierarchy
  bool seal_ring_skipped = false;  // draft: the seal-ring step could not run
  bool fill_skipped = false;       // draft: the fill step could not run
  std::vector<diag::Diagnostic> warnings;
};

[[nodiscard]] diag::Outcome<AssemblyResult> assemble_top(const AssemblyRequest& request, editor::EditorState& editor);

}  // namespace hefesto::tapeout::shuttle
