// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `flow` subcommands (digital-flow-run "Flow commands",
// digital-flow-results; Q-DIGITAL-11). Scaffold: every subcommand answers
// CORE-NOTIMPL-012 until rounds 2 and 3 (tasks.md 9.10, 11.9).
//
// Owner: CONFIG, RUN, RESULTS (later rounds).

#include "digital/cmd/subcommands.hpp"

namespace hefesto::digital::detail {

std::vector<Subcommand> flow_subcommand_table() {
  const auto stub = [](std::string_view name) { return not_implemented_handler("flow", std::string{name}); };
  return {
      {"install", "add|remove|list|check ...", flow_run_handler("install")},
      {"design", "new <dir> [-name <n>] [-verilog <file>]... [-clock-port <port>] [-clock-period <ns>] [-yaml]",
       flow_config_handler("design")},
      {"config", "get|set <key> [<value>] [-design <dir> | -config <file>] [-version <v>]",
       flow_config_handler("config")},
      {"macro", "add <block> [<instance> <x> <y> <orientation>] [-design <dir> | -config <file>]",
       flow_config_handler("macro")},
      {"run", "<design dir> [-tag <tag>] [-flow <name>] [-from <step>] [-to <step>] [-skip <step>]... [-only <step>] "
              "[-j <n>] [-pdk <variant>] [-scl <library>]",
       flow_run_handler("run")},
      {"resume", "<run dir> [-from <step>]", flow_run_handler("resume")},
      {"cancel", "<run dir>", flow_run_handler("cancel")},
      {"status", "<run dir>", flow_run_handler("status")},
      {"runs", "<design dir>", flow_run_handler("runs")},
      {"keep", "<run dir>", flow_run_handler("keep")},
      {"label", "<run dir> <label>", flow_run_handler("label")},
      {"delete", "<run dir>", flow_run_handler("delete")},
      {"cleanup", "<design dir> <days>", flow_run_handler("cleanup")},
      {"results", "<run dir> [-json]", flow_results_handler("results")},
      {"report", "<run dir> <report>", flow_results_handler("report")},
      {"compare", "<run dir> <run dir>... [-baseline <n>]", flow_results_handler("compare")},
      {"open", "<run dir>", flow_results_handler("open")},
  };
}

}  // namespace hefesto::digital::detail
