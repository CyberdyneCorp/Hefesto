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
      {"install", "add|remove|list|check ...", stub("install")},
      {"design", "new <dir> [-name <n>] [-verilog <file>]... [-clock-port <port>] [-clock-period <ns>] [-yaml]",
       flow_config_handler("design")},
      {"config", "get|set <key> [<value>] [-design <dir> | -config <file>] [-version <v>]",
       flow_config_handler("config")},
      {"macro", "add <block> [<instance> <x> <y> <orientation>] [-design <dir> | -config <file>]",
       flow_config_handler("macro")},
      {"run", "<design dir> [-tag <tag>] [-flow <name>] [-from <step>] [-to <step>] [-skip <step>]... [-only <step>] "
              "[-j <n>] [-pdk <variant>] [-scl <library>]",
       stub("run")},
      {"resume", "<run dir> [-from <step>]", stub("resume")},
      {"cancel", "<run dir>", stub("cancel")},
      {"status", "<run dir>", stub("status")},
      {"runs", "<design dir>", stub("runs")},
      {"keep", "<run dir>", stub("keep")},
      {"label", "<run dir> <label>", stub("label")},
      {"delete", "<run dir>", stub("delete")},
      {"cleanup", "<design dir> <days>", stub("cleanup")},
      {"results", "<run dir>", stub("results")},
      {"report", "<run dir> <report>", stub("report")},
      {"compare", "<run dir> <run dir>...", stub("compare")},
      {"open", "<run dir>", stub("open")},
  };
}

}  // namespace hefesto::digital::detail
