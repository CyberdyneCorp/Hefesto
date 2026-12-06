// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `run` class of the tool catalogue (design D9): DRC and extraction
// (round 1); LVS, simulation, routing and block placement (round 3, task
// 13.1-13.4; `place_block` is an edit tool, listed only when `block` is
// registered, Q-AGENT-13).
// Owner: TOOLS round 1; RUN-RES round 2 (openspec/changes/m11-agent-mcp-server design D3).

#include <string>
#include <vector>

#include "hefesto/mcp/tools/catalogue/catalogue.hpp"

namespace hefesto::mcp::catalogue {

namespace {

constexpr std::size_t kMaxWords = 64;      // words of one source, analysis or measure
constexpr std::size_t kMaxWord = 256;      // bytes of one such word
constexpr std::size_t kMaxSimItems = 1'000;  // binds, sources, saved vectors
constexpr std::size_t kMaxAnalyses = 64;
constexpr std::size_t kMaxMeasures = 100;

std::string path_schema() {
  return schema::str(kMaxPathLength);
}

std::string words() {
  return R"({"type":"array","minItems":1,"maxItems":)" + std::to_string(kMaxWords) + R"(,"items":)" +
         schema::str(kMaxWord) + "}";
}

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

ToolSpec lvs() {
  ToolSpec s;
  s.name = "lvs";
  s.title = "Run LVS";
  s.description =
      "Compares the layout cell `layout_cell` (extracted as needed) with the netlist file `netlist` (its subcircuit "
      "`netlist_cell`, or the file's top), with the netgen setup file `setup` when given. Script: "
      "`lvs -layout <layout_cell> {<netlist> <netlist_cell>} [<setup>] [-blackbox] -list`; text: its Tcl result "
      "(one key/value list per compared pair). The summary is kept as hefesto://lvs/<layout_cell>.";
  s.cls = "run";
  s.input_schema = schema::input(R"("layout_cell":)" + schema::name() + R"(,"netlist":)" + path_schema() +
                                     R"(,"netlist_cell":)" + schema::name() + R"(,"setup":)" + path_schema() +
                                     R"(,"blackbox":{"type":"boolean"})",
                                 R"(["layout_cell","netlist"])");
  const std::string pair = schema::obj(R"("name":)" + schema::str(kMaxPathLength) +
                                       R"(,"match":{"type":"boolean"},"result":)" + schema::str(kMaxOutputText));
  s.output_schema = schema::output(R"("match":{"type":"boolean"},"pairs":)" + schema::arr(pair, kMaxPage));
  s.commands = {"lvs"};
  return s;
}

ToolSpec simulate() {
  ToolSpec s;
  s.name = "simulate";
  s.title = "Simulate";
  s.description =
      "Builds the testbench `testbench` (default `mcp`, replaced when it exists) around a netlist DUT (`netlist`, "
      "`subckt`) or a layout DUT (`layout_cell`, `parasitics`), binds its ports (`bind`, [port, node] pairs), adds "
      "the `sources` and `analysis` lines (each a list of words of `sim source` and `sim analysis add`), runs it "
      "and waits, then exports the vectors as CSV (`sim export <job> <testbench>.csv -format csv`) and runs each "
      "measure (`sim measure <job> <plot> <kind> <vector> <args...>`). Text: the CSV, inline up to 1 MiB; the "
      "rest by resource link (MCP-LIMIT-008). Cancellable; reports progress.";
  s.cls = "run";
  const std::string measure = schema::obj(R"("plot":)" + schema::str(kMaxWord) + R"(,"kind":)" +
                                              schema::str(kMaxWord) + R"(,"vector":)" + schema::str(kMaxWord) +
                                              R"(,"args":)" + schema::arr(schema::str(kMaxWord), kMaxWords),
                                          R"(["plot","kind","vector"])");
  const std::string bind = R"({"type":"array","minItems":2,"maxItems":2,"items":)" + schema::name() + "}";
  s.input_schema = schema::input(
      R"("testbench":)" + schema::name() + R"(,"netlist":)" + path_schema() + R"(,"subckt":)" + schema::name() +
          R"(,"layout_cell":)" + schema::name() +
          R"(,"parasitics":{"type":"string","enum":["none","c","rc"]},"pdk":)" + schema::name() + R"(,"bind":)" +
          schema::arr(bind, kMaxSimItems) + R"(,"sources":)" + schema::arr(words(), kMaxSimItems) +
          R"(,"analysis":)" + R"({"type":"array","minItems":1,"maxItems":)" + std::to_string(kMaxAnalyses) +
          R"(,"items":)" + words() + R"(},"save":)" + schema::arr(schema::str(kMaxWord), kMaxSimItems) +
          R"(,"measures":)" + schema::arr(measure, kMaxMeasures),
      R"(["analysis"])");
  const std::string measured = schema::obj(R"("kind":)" + schema::str(kMaxWord) + R"(,"vector":)" +
                                           schema::str(kMaxWord) + R"(,"value":)" + schema::str(kMaxOutputText));
  s.output_schema = schema::output(R"("job":)" + schema::str(kMaxWord) + R"(,"status":)" + schema::str(kMaxWord) +
                                   R"(,"csv_path":)" + path_schema() +
                                   R"(,"bytes":{"type":"integer"},"truncated":{"type":"boolean"},"measures":)" +
                                   schema::arr(measured, kMaxMeasures));
  s.commands = {"sim"};
  return s;
}

ToolSpec route() {
  ToolSpec s;
  s.name = "route";
  s.title = "Route a wire";
  s.description =
      "Routes one wire in the cell shown in the layout window with the maze router, from `from` (a point or a "
      "label) to `to` (a rectangle or a label), starting and ending on `start_layers` and `dest_layers` when "
      "given. Script: `iroute route -sPoint|-sLabel ... -dRect|-dLabel ... [-sLayers ...] [-dLayers ...]`; text: "
      "its result (`Route success`, ...).";
  s.cls = "run";
  const std::string from = schema::obj(R"("point":)" + schema::point() + R"(,"label":)" + schema::name());
  const std::string to = schema::obj(R"("rect":)" + schema::rect() + R"(,"label":)" + schema::name());
  s.input_schema = schema::input(R"("cell":)" + schema::name() + R"(,"from":)" + from + R"(,"to":)" + to +
                                     R"(,"start_layers":)" + schema::layers() + R"(,"dest_layers":)" +
                                     schema::layers(),
                                 R"(["from","to"])");
  s.output_schema = schema::output(R"("result":)" + schema::str(kMaxOutputText));
  s.commands = {"iroute"};
  return s;
}

ToolSpec place_block() {
  ToolSpec s;
  s.name = "place_block";
  s.title = "Place a digital block";
  s.description =
      "Places an instance of the hardened block `block` in the edit cell with its origin at `at` (µm) and "
      "`orientation` (DEF: N, S, E, W, FN, FS, FE, FW; default N), named `name` when given. Script: `block place "
      "<block> <x> <y> [<orientation>] [-name <name>]`; text: the instance name. Listed only when the digital flow's "
      "`block` command is registered.";
  s.cls = "edit";
  s.input_schema = schema::input(R"("cell":)" + schema::name() + R"(,"block":)" + schema::name() + R"(,"at":)" +
                                     schema::point() +
                                     R"(,"orientation":{"type":"string","enum":["N","S","E","W","FN","FS","FE","FW"]})"
                                     R"(,"name":)" + schema::name(),
                                 R"(["block","at"])");
  s.output_schema = schema::output(R"("instance":)" + schema::name());
  s.commands = {"block"};
  return s;
}

}  // namespace

std::vector<ToolSpec> run_specs() {
  return {drc_check(), extract(), lvs(), simulate(), route(), place_block()};
}

}  // namespace hefesto::mcp::catalogue
