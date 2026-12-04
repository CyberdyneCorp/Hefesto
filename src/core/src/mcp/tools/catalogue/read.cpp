// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `read` class of the tool catalogue (design D9). Each description names
// the equivalent script whose Tcl result the first text block equals
// (Q-AGENT-16).
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include <string>
#include <vector>

#include "hefesto/mcp/tools/catalogue/catalogue.hpp"

namespace hefesto::mcp::catalogue {

namespace {

const std::string kRectOut = R"({"type":"array","maxItems":4,"items":{"type":"string"}})";
const std::string kStrings = R"({"type":"array","maxItems":100000,"items":{"type":"string"}})";
const std::string kPageOut = R"("nextCursor":{"type":"string"})";

ToolSpec spec(std::string name, std::string title, std::string description, std::string input, std::string output,
              std::vector<std::string> commands) {
  ToolSpec s;
  s.name = std::move(name);
  s.title = std::move(title);
  s.description = std::move(description);
  s.cls = "read";
  s.input_schema = std::move(input);
  s.output_schema = std::move(output);
  s.commands = std::move(commands);
  s.idempotent = true;
  return s;
}

ToolSpec session_info() {
  return spec("session_info", "Session information",
              "The edit cell, the technology and the display units. Text: the results of `cellname list self`, "
              "`tech name` and `units`, joined by newlines.",
              schema::input(""),
              schema::output(R"("cell":{"type":"string"},"technology":{"type":"string"},"units":{"type":"string"},)"
                             R"("box":)" + kRectOut),
              {"cellname", "tech", "units"});
}

ToolSpec list_cells() {
  return spec("list_cells", "List cells",
              "Every cell of the session, one page at a time (1,000 by default, `limit` up to 10,000, continue with "
              "`cursor`). Text: the page of `cellname list allcells` as one Tcl list.",
              schema::input(schema::paging_properties()),
              schema::output(R"("cells":)" + kStrings + "," + kPageOut), {"cellname"});
}

ToolSpec cell_info() {
  return spec("cell_info", "Cell information",
              "Bounding box (µm), ports and child cells of `cell`. Text: a Tcl dict with the keys bbox, ports and "
              "children; children is the result of `cellname list children <cell>`.",
              schema::input(R"("cell":)" + schema::name(), R"(["cell"])"),
              schema::output(R"("cell":{"type":"string"},"bbox":)" + kRectOut + R"(,"children":)" + kStrings +
                             R"(,"ports":{"type":"array","maxItems":100000,"items":{"type":"object"}},)"
                             R"("labels":{"type":"integer"})"),
              {"cellname"});
}

ToolSpec hierarchy() {
  return spec("hierarchy", "Cell hierarchy",
              "The child cells of `cell` to `depth` levels (default 8, at most 32), from `cellname list children` "
              "applied recursively. Text: a nested Tcl list {cell {child {grandchild ...}} ...}.",
              schema::input(R"("cell":)" + schema::name() + R"(,"depth":{"type":"integer","minimum":1,"maximum":32})",
                            R"(["cell"])"),
              schema::output(R"("tree":{"type":"object"})"), {"cellname"});
}

ToolSpec list_layers() {
  return spec("list_layers", "List layers",
              "The layers of the technology with their aliases, plane and whether each is a contact, paged. Text: "
              "the result of `tech layers *`.",
              schema::input(schema::paging_properties()),
              schema::output(R"("layers":{"type":"array","maxItems":10000,"items":{"type":"object"}},)" + kPageOut),
              {"tech"});
}

ToolSpec tech_rules() {
  return spec("tech_rules", "Design rules",
              "The compiled rule table of the loaded DRC style: minimum width, spacing, enclosure and area per layer "
              "in exact µm (µm² for areas) with the rule's why-text, and every other rule by its kind. `layers` "
              "restricts the table. Text: the table as TSV (kind, layer, other, value_um, why).",
              schema::input(R"("layers":)" + schema::layers()),
              schema::output(R"("style":{"type":"string"},)"
                             R"("rules":{"type":"array","maxItems":100000,"items":{"type":"object"}})"),
              {"drc"});
}

ToolSpec query_region() {
  return spec("query_region", "Query a region",
              "The paint tiles (per type), labels and instances of `cell` that intersect `region` (default: the "
              "cell's bounding box), paged. `include` picks paint, labels and instances (default all). Text: TSV "
              "lines `kind\\tname\\tx1\\ty1\\tx2\\ty2` in µm, as the saved .mag records inside the region.",
              schema::input(R"("cell":)" + schema::name() + R"(,"region":)" + schema::rect() + R"(,"layers":)" +
                                schema::layers() +
                                R"(,"include":{"type":"array","maxItems":3,"items":{"type":"string",)"
                                R"("enum":["paint","labels","instances"]}},)" +
                                schema::paging_properties(),
                            R"(["cell"])"),
              schema::output(R"("items":{"type":"array","maxItems":10000,"items":{"type":"object"}},)" + kPageOut),
              {"cellname"});
}

ToolSpec list_labels() {
  return spec("list_labels", "List labels",
              "The labels of `cell` (optionally inside `region`), paged. Text: one Tcl list element {text layer "
              "{x1 y1 x2 y2}} per label, coordinates in µm.",
              schema::input(R"("cell":)" + schema::name() + R"(,"region":)" + schema::rect() + "," +
                                schema::paging_properties(),
                            R"(["cell"])"),
              schema::output(R"("labels":{"type":"array","maxItems":10000,"items":{"type":"object"}},)" + kPageOut),
              {"cellname"});
}

ToolSpec get_selection() {
  return spec("get_selection", "Get the selection", "The selection. Text: the result of `what -list`.",
              schema::input(""), schema::output(R"("selection":{"type":"array","maxItems":3})"), {"what"});
}

ToolSpec drc_why() {
  return spec("drc_why", "Why DRC errors",
              "The DRC errors in `region` of the cell shown in the layout window and their why-texts; the box is "
              "restored afterwards. Text: the result of `box values <region>; drc listall why`.",
              schema::input(R"("cell":)" + schema::name() + R"(,"region":)" + schema::rect(), R"(["region"])"),
              schema::output(R"("errors":{"type":"array","maxItems":100000,"items":{"type":"object"}})"),
              {"box", "drc"});
}

ToolSpec drc_count() {
  return spec("drc_count", "Count DRC errors",
              "The number of DRC error tiles of the cell shown in the layout window. Text: the result of "
              "`drc list count total`.",
              schema::input(R"("cell":)" + schema::name()), schema::output(R"("count":{"type":"integer"})"),
              {"drc"});
}

}  // namespace

std::vector<ToolSpec> read_specs() {
  return {session_info(), list_cells(),    cell_info(),     hierarchy(), list_layers(), tech_rules(),
          query_region(), list_labels(),   get_selection(), drc_why(),   drc_count()};
}

}  // namespace hefesto::mcp::catalogue
