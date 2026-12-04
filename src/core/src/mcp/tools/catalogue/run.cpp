// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `run` class of the tool catalogue, round 1: DRC and extraction (design
// D9). LVS, simulation, routing and block placement are round 3.
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include <string>
#include <vector>

#include "hefesto/mcp/tools/catalogue/catalogue.hpp"

namespace hefesto::mcp::catalogue {

namespace {

ToolSpec drc_check() {
  ToolSpec s;
  s.name = "drc_check";
  s.title = "Run DRC";
  s.description =
      "Checks `region` (default: the window's view) of the cell shown in the layout window and lists the errors, "
      "paged by why-text group. Script: `drc check; drc catchup; drc list count total; drc listall why`; text: the "
      "page of the `drc listall why` result. Cancellable; reports progress.";
  s.cls = "run";
  s.input_schema = schema::input(R"("cell":)" + schema::name() + R"(,"region":)" + schema::rect() + "," +
                                 schema::paging_properties());
  s.output_schema = schema::output(R"("count":{"type":"integer"},"errors":)" +
                                   schema::arr(why_groups_schema(), kMaxPage) + R"(,"nextCursor":)" +
                                   schema::cursor_out());
  s.commands = {"box", "drc"};
  s.idempotent = true;
  return s;
}

ToolSpec extract() {
  ToolSpec s;
  s.name = "extract";
  s.title = "Extract a netlist";
  s.description =
      "Extracts the cell shown in the layout window (`extract all`, writing .ext files in the project) and, with "
      "`netlist` spice (the default), writes `<cell>.spice` with `ext2spice` after the given options "
      "(`ext2spice <option> <value>` each). Text: the netlist, inline up to 1 MiB; a longer one is cut and "
      "followed by a resource link (MCP-LIMIT-008).";
  s.cls = "run";
  s.input_schema = schema::input(
      R"("cell":)" + schema::name() +
      R"(,"netlist":{"type":"string","enum":["spice","none"]},"options":{"type":"object","properties":{)"
      R"("format":{"type":"string","enum":["ngspice","spice2","spice3","hspice","cdl"]},)"
      R"("hierarchy":{"type":"boolean"},"scale":{"type":"boolean"},"lvs":{"type":"boolean"},)"
      R"("subcircuits":{"type":"boolean"},"cthresh":{"type":"number"},"rthresh":{"type":"number"}},)"
      R"("additionalProperties":false})");
  s.output_schema = schema::output(R"("netlist_path":)" + schema::str(kMaxPathLength) +
                                   R"(,"bytes":{"type":"integer"},"truncated":{"type":"boolean"})");
  s.commands = {"extract", "ext2spice"};
  return s;
}

}  // namespace

std::vector<ToolSpec> run_specs() {
  return {drc_check(), extract()};
}

}  // namespace hefesto::mcp::catalogue
