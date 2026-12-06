// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli --flow-results <run dir> [--json]` (capability
// digital-flow-results; tasks.md 11.9; design D4 "CMD"). Prints the run
// summary and sign-off table (text, or the JSON of results_json) on `out`;
// the diagnostics of unreadable or malformed run files go to `sink` as
// warnings. Exit 0 when the run directory was read, 1 when it is not a
// readable directory. Never starts a process.
//
// Owner: RESULTS (handler in src/core/src/digital/cmd/flow_results_cmds.cpp).

#pragma once

#include <ostream>
#include <string>

#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::results {

struct CliFlowResultsOptions {
  std::string run_dir;
  bool json = false;

  friend bool operator==(const CliFlowResultsOptions&, const CliFlowResultsOptions&) = default;
};

}  // namespace hefesto::digital::results

namespace hefesto::digital {

[[nodiscard]] int run_cli_flow_results(const results::CliFlowResultsOptions& options, platform::FileSystem& files,
                                       std::ostream& out, diag::DiagnosticSink& sink);

}  // namespace hefesto::digital
