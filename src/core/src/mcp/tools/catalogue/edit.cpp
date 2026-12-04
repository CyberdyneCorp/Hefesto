// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `edit` class of the tool catalogue (design D9). Each call is one undo
// step `MCP <tool> (<client>)` (Q-AGENT-18). Tools that edit a cell take an
// optional `cell` that must name the edit cell (MCP-TOOL-010 otherwise; call
// edit_cell first), so a tool never changes the edit cell behind the agent.
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include <string>
#include <vector>

#include "hefesto/mcp/tools/catalogue/catalogue.hpp"

namespace hefesto::mcp::catalogue {

namespace {

const std::string kCell = R"("cell":)" + schema::name();

// The command word listed for `load`. The registry refuses the word `load`
// in a descriptor (it takes it for Tcl's library `load`; open item for the
// TOOLS root), so the tools that run Magic's `load` list `save`, registered
// by the same cell command set, in its place.
constexpr const char* kLoadProxy = "save";

ToolSpec spec(std::string name, std::string title, std::string description, std::string input,
              std::vector<std::string> commands, bool destructive = false) {
  ToolSpec s;
  s.name = std::move(name);
  s.title = std::move(title);
  s.description = std::move(description);
  s.cls = "edit";
  s.input_schema = std::move(input);
  s.output_schema = schema::output("");
  s.commands = std::move(commands);
  s.destructive = destructive;
  return s;
}

/// The selection argument of copy, move and delete.
std::string selection() {
  return R"({"type":"object","properties":{"mode":{"type":"string","enum":["area","cell","current"]},"rect":)" +
         schema::rect() + R"(,"layers":)" + schema::layers() + R"(,"instance":)" + schema::name() +
         R"(},"required":["mode"],"additionalProperties":false})";
}

ToolSpec open_cell() {
  return spec("open_cell", "Open a cell",
              "Loads `cell` into the layout window and makes it the edit cell; fails when no file of that name is on "
              "the search path. Script: `load <cell> -fail`.",
              schema::input(kCell, R"(["cell"])"), {kLoadProxy});
}

ToolSpec edit_cell() {
  return spec("edit_cell", "Edit a cell or instance",
              "Makes `instance` (an instance path of the window's root) the edit cell (`edit <instance>`), or loads "
              "`cell` for editing (`load <cell> -fail`). Exactly one of the two.",
              schema::input(kCell + R"(,"instance":)" + schema::name()), {"edit", kLoadProxy});
}

ToolSpec new_cell() {
  return spec("new_cell", "Create a cell",
              "Creates the empty cell `cell` and loads it for editing. Script: `cellname create <cell>; load <cell>`.",
              schema::input(kCell, R"(["cell"])"), {"cellname", kLoadProxy});
}

ToolSpec set_box() {
  return spec("set_box", "Set the box", "Sets the box to `rect` (µm). Script: `box values <rect>; box values`.",
              schema::input(R"("rect":)" + schema::rect(), R"(["rect"])"), {"box"});
}

ToolSpec select() {
  return spec("select", "Select",
              "`area`: selects the `layers` (default all) under `rect` (`box values <rect>; select area <layers>`); "
              "`cell`: selects the instance `instance` (`select cell <instance>`); `clear`: `select clear`.",
              schema::input(R"("mode":{"type":"string","enum":["area","cell","clear"]},"rect":)" + schema::rect() +
                                R"(,"layers":)" + schema::layers() + R"(,"instance":)" + schema::name(),
                            R"(["mode"])"),
              {"box", "select"});
}

std::string rects() {
  return R"({"type":"array","minItems":1,"maxItems":)" + std::to_string(kMaxRects) + R"(,"items":)" + schema::rect() +
         "}";
}

ToolSpec paint() {
  return spec("paint", "Paint",
              "Paints `layer` over each rectangle of `rects` (µm, at most 10,000) in the edit cell. Script: per "
              "rectangle `box values <r>; paint <layer>`; text: the last `paint` result.",
              schema::input(kCell + R"(,"layer":)" + schema::name() + R"(,"rects":)" + rects(),
                            R"(["layer","rects"])"),
              {"box", "paint"});
}

ToolSpec erase() {
  return spec("erase", "Erase",
              "Erases `layers` (default all) under each rectangle of `rects` (µm, at most 10,000) in the edit cell. "
              "Script: per rectangle `box values <r>; erase <layers>`.",
              schema::input(kCell + R"(,"layers":)" + schema::layers() + R"(,"rects":)" + rects(), R"(["rects"])"),
              {"box", "erase"}, true);
}

ToolSpec label() {
  return spec("label", "Place a label",
              "Places the label `text` on `rect` (µm) in the edit cell, attached to `layer`. With `font`, `size`, "
              "`rotate` or `offset` the long form is used: `label <text> <font> <size> <rotate> <dx> <dy> <justify> "
              "<layer>`; else `label <text> <justify> <layer>`. Script: `box values <rect>; label ...`.",
              schema::input(kCell + R"(,"text":{"type":"string","maxLength":4096},"rect":)" +
                                schema::rect() + R"(,"layer":)" + schema::name() +
                                R"(,"justify":{"type":"string","enum":["center","n","ne","e","se","s","sw","w","nw",)"
                                R"("north","northeast","east","southeast","south","southwest","west","northwest"]},)"
                                R"("font":{"type":"string","maxLength":256},"size":)" +
                                schema::length() + R"(,"rotate":{"type":"integer","minimum":-360,"maximum":360},)"
                                R"("offset":)" + schema::point(),
                            R"(["text","rect"])"),
              {"box", "label"});
}

ToolSpec port() {
  return spec("port", "Make a port",
              "Makes the label `label` of the edit cell a port: `port <label> make [<index>] [<direction>]`, then "
              "`port <label> class <class>` and `port <label> use <use>` when given.",
              schema::input(kCell + R"(,"label":)" + schema::name() +
                                R"(,"index":{"type":"integer","minimum":0,"maximum":2147483647},)"
                                R"("direction":{"type":"array","maxItems":4,"items":{"type":"string",)"
                                R"("enum":["n","s","e","w","north","south","east","west","center"]}},)"
                                R"("class":{"type":"string","enum":["default","input","output","tristate",)"
                                R"("bidirectional","inout","feedthrough","feedthru"]},)"
                                R"("use":{"type":"string","enum":["default","analog","signal","digital",)"
                                R"("power","ground","clock"]})",
                            R"(["label"])"),
              {"port"});
}

ToolSpec copy_or_move(const std::string& name, const std::string& title) {
  return spec(name, title,
              "Selects `select` (area of layers under a rectangle, an instance, or the current selection), then " +
                  name + "s it by `by` [dx, dy] or `to` [x, y] (µm). Script: `select ...; " + name +
                  " <dx> <dy>` or `" + name + " to <x> <y>`.",
              schema::input(kCell + R"(,"select":)" + selection() + R"(,"by":)" + schema::point() + R"(,"to":)" +
                                schema::point(),
                            R"(["select"])"),
              {"box", "select", name});
}

ToolSpec delete_tool() {
  return spec("delete", "Delete",
              "Selects `select` (as copy) and deletes the selection. Script: `select ...; delete`.",
              schema::input(kCell + R"(,"select":)" + selection(), R"(["select"])"), {"box", "select", "delete"},
              true);
}

ToolSpec place_instance() {
  return spec("place_instance", "Place an instance",
              "Places an instance of `child` in the edit cell with its lower left at `at` (µm) and `orientation`, "
              "named `id` when given. Script: `box values <at> <at>; getcell <child> <orientation>; identify <id>`.",
              schema::input(kCell + R"(,"child":)" + schema::name() + R"(,"at":)" + schema::point() +
                                R"(,"orientation":{"type":"string","enum":["0","90","180","270","h","v","90h",)"
                                R"("90v","180h","180v","270h","270v"]},"id":)" + schema::name(),
                            R"(["child","at"])"),
              {"box", "getcell", "identify"});
}

ToolSpec undo_redo(const std::string& name) {
  return spec(name, name == "undo" ? "Undo" : "Redo",
              "Steps the session's undo log " + std::string{name == "undo" ? "back" : "forward"} +
                  " by `steps` (default 1, at most 100); each MCP call is one step. Script: `" + name + " <steps>`.",
              schema::input(R"("steps":{"type":"integer","minimum":1,"maximum":100})"), {name});
}

ToolSpec save_cell() {
  return spec("save_cell", "Save a cell",
              "Writes the edit cell to `path` (project-relative; default `<cell>.mag`). An existing file is "
              "replaced only with `overwrite` true (MCP-TOOL-007 otherwise). Script: `save <path>`.",
              schema::input(kCell + R"(,"path":{"type":"string","maxLength":4096},)"
                                    R"("overwrite":{"type":"boolean"})"),
              {"save"}, true);
}

}  // namespace

std::vector<ToolSpec> edit_specs() {
  return {open_cell(),
          edit_cell(),
          new_cell(),
          set_box(),
          select(),
          paint(),
          erase(),
          label(),
          port(),
          copy_or_move("copy", "Copy"),
          copy_or_move("move", "Move"),
          delete_tool(),
          place_instance(),
          undo_redo("undo"),
          undo_redo("redo"),
          save_cell()};
}

}  // namespace hefesto::mcp::catalogue
