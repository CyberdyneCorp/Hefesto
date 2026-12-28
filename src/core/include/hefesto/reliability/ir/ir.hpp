// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// IR runs (capability reliability-ir-drop; design D4, D8): the area contract
// of the IR workstream (round 2). Declared by the scaffold; answers
// CORE-NOTIMPL-016 until the workstream lands it.
//
// Owner: IR.

#pragma once

#include <cstdint>

#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/reliability/common.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::reliability {

enum class LoadSource : std::uint8_t { sim, cosim, estimate, table };

struct SupplyOption {
  std::string net;
  std::optional<double> volts;
  std::optional<bool> power;  // nullopt: from the port's `use`
};

struct IrOptions {
  std::string cell;  // empty: the edit cell
  std::vector<SupplyOption> nets;
  LoadSource source = LoadSource::sim;
  std::string job;
  bool dynamic = false;
};

/// `irdrop`: runs and stores an IR-drop run; returns its run id.
[[nodiscard]] diag::Outcome<std::string> run_irdrop(const IrOptions& options, editor::EditorState& editor,
                                                    CancelToken cancel);

}  // namespace hefesto::reliability
