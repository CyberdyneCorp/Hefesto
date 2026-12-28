// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// EM runs (capability reliability-em-check; design D4, D9): the area
// contract of the EM workstream (round 2). Declared by the scaffold;
// answers CORE-NOTIMPL-017 until the workstream lands it.
//
// Owner: EM.

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/reliability/common.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::reliability {

struct EmOptions {
  std::string cell;  // empty: the edit cell
  std::vector<std::string> nets;
  bool supplies = true;
  std::optional<double> temp_c;
  double warn_ratio = 0.8;
};

/// `emcheck`: runs and stores an EM run; returns its run id.
[[nodiscard]] diag::Outcome<std::string> run_emcheck(const EmOptions& options, editor::EditorState& editor,
                                                     CancelToken cancel);

}  // namespace hefesto::reliability
