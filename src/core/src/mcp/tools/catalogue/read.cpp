// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `read` class of the tool catalogue (design D9). Each description names
// the equivalent script whose Tcl result the first text block equals
// (Q-AGENT-16); each output schema describes the structured content exactly.
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include <string>
#include <utility>
#include <vector>

#include "hefesto/mcp/tools/catalogue/catalogue.hpp"

namespace hefesto::mcp::catalogue {

namespace {

using schema::arr;
using schema::obj;
using schema::str;

constexpr std::size_t kMaxItems = 100'000;
constexpr std::size_t kMaxText = 4'096;

std::string names_out() {
  return arr(schema::name(), kMaxItems);
}

std::string page_out(std::string_view list_member, std::string_view list_schema) {
  return std::string{"\""} + std::string{list_member} + "\":" + std::string{list_schema} + R"(,"nextCursor":)" +
         schema::cursor_out();
}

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
              schema::output(R"("cell":)" + str(kMaxText) + R"(,"technology":)" + str(kMaxText) + R"(,"units":)" +
                             str(kMaxText) + R"(,"box":)" + schema::rect_out()),
              {"cellname", "tech", "units"});
}

ToolSpec list_cells() {
  return spec("list_cells", "List cells",
              "Every cell of the session, one page at a time (1,000 by default, `limit` up to 10,000, continue with "
              "`cursor`). Text: the page of `cellname list allcells` as one Tcl list.",
              schema::input(schema::paging_properties()),
              schema::output(page_out("cells", arr(schema::name(), kMaxPage))), {"cellname"});
}

std::string port_out() {
  return obj(R"("name":)" + schema::name() + R"(,"index":{"type":"integer"},"layer":)" + schema::name() +
             R"(,"rect":)" + schema::rect_out());
}

std::string property_out() {
  return obj(R"("name":)" + schema::name() + R"(,"value":)" + str(kMaxOutputText));
}

ToolSpec cell_info() {
  return spec("cell_info", "Cell information",
              "Bounding box (µm), ports, labels, properties and child cells of `cell`. Text: a Tcl list `bbox {x1 y1 "
              "x2 y2} ports {...} children {...}` as its script prints it: the bbox of `box values` (internal units), "
              "one port name per index, and `cellname list children <cell>`.",
              schema::input(R"("cell":)" + schema::name(), R"(["cell"])"),
              schema::output(R"("cell":)" + schema::name() + R"(,"bbox":)" + schema::rect_out() + R"(,"children":)" +
                             names_out() + R"(,"ports":)" + arr(port_out(), kMaxItems) +
                             R"(,"labels":{"type":"integer"},"properties":)" + arr(property_out(), kMaxItems) +
                             R"(,"modified":{"type":"boolean"})"),
              {"cellname"});
}

ToolSpec hierarchy() {
  const std::string edge =
      obj(R"("parent":)" + schema::name() + R"(,"child":)" + schema::name() + R"(,"depth":{"type":"integer"})");
  return spec("hierarchy", "Cell hierarchy",
              "The child cells of `cell` to `depth` levels (default 8, at most 32; 10,000 cells at most), from "
              "`cellname list children` applied recursively. Text: a nested Tcl list {cell {child {grandchild ...}} "
              "...}; structured: the parent-child edges in walk order.",
              schema::input(R"("cell":)" + schema::name() + R"(,"depth":{"type":"integer","minimum":1,"maximum":32})",
                            R"(["cell"])"),
              schema::output(R"("cell":)" + schema::name() + R"(,"edges":)" + arr(edge, kMaxPage)), {"cellname"});
}

ToolSpec list_layers() {
  const std::string layer = obj(R"("name":)" + schema::name() + R"(,"aliases":)" + arr(schema::name(), 256) +
                                R"(,"plane":)" + schema::name() + R"(,"contact":{"type":"boolean"})");
  return spec("list_layers", "List layers",
              "The layers of the technology with their aliases, plane and whether each is a contact, paged. Text: "
              "the result of `tech layers *`.",
              schema::input(schema::paging_properties()), schema::output(page_out("layers", arr(layer, kMaxPage))),
              {"tech"});
}

ToolSpec tech_rules() {
  const std::string row =
      obj(R"("kind":)" + str(32) + R"(,"layer":)" + schema::name() + R"(,"other":)" + str(kMaxText) + R"(,"value":)" +
          str(64) + R"(,"unit":{"type":"string","enum":["um","um2","i","i2"]},"value_iu":{"type":"integer"},"why":)" +
          str(kMaxText));
  return spec("tech_rules", "Design rules",
              "The compiled rule table of the loaded DRC style: minimum width, spacing, enclosure and area per layer "
              "in exact µm (µm² for areas) with the rule's why-text, and every other rule by its kind. `layers` "
              "restricts the table. Text: the table as TSV (kind, layer, other, value_um, why).",
              schema::input(R"("layers":)" + schema::layers()),
              schema::output(R"("style":)" + schema::name() + R"(,"rules":)" + arr(row, kMaxItems)), {"drc"});
}

std::string item_out() {
  return obj(R"("kind":{"type":"string","enum":["paint","label","instance"]},"name":)" + str(kMaxText) +
             R"(,"rect":)" + schema::rect_out());
}

ToolSpec query_region() {
  return spec("query_region", "Query a region",
              "The paint tiles (per type), labels and instances of `cell` that intersect `region` (default: the "
              "cell's bounding box), paged; paint is clipped to the region. `include` picks paint, labels and "
              "instances (default all). Text: TSV lines `kind\\tname\\tx1\\ty1\\tx2\\ty2` in µm.",
              schema::input(R"("cell":)" + schema::name() + R"(,"region":)" + schema::rect() + R"(,"layers":)" +
                                schema::layers() +
                                R"(,"include":{"type":"array","maxItems":3,"items":{"type":"string",)"
                                R"("enum":["paint","labels","instances"]}},)" +
                                schema::paging_properties(),
                            R"(["cell"])"),
              schema::output(page_out("items", arr(item_out(), kMaxPage))), {"cellname"});
}

ToolSpec list_labels() {
  const std::string label = obj(R"("text":)" + str(kMaxText) + R"(,"layer":)" + schema::name() + R"(,"rect":)" +
                                schema::rect_out() + R"(,"port":{"type":"boolean"},"index":{"type":"integer"})");
  return spec("list_labels", "List labels",
              "The labels of `cell` (optionally touching `region`), paged, with their rectangles in µm. Text: the "
              "label part of `what -list`, one {text layer {}} element per label.",
              schema::input(R"("cell":)" + schema::name() + R"(,"region":)" + schema::rect() + "," +
                                schema::paging_properties(),
                            R"(["cell"])"),
              schema::output(page_out("labels", arr(label, kMaxPage))), {"cellname"});
}

ToolSpec get_selection() {
  return spec("get_selection", "Get the selection",
              "The selection: paint, labels and instances. Text: the result of `what -list`.", schema::input(""),
              schema::output(R"("selection":)" + arr(str(kMaxOutputText), 3)), {"what"});
}

std::string why_out() {
  return obj(R"("why":)" + str(kMaxText) + R"(,"areas":)" + arr(str(256), kMaxItems));
}

ToolSpec drc_why() {
  return spec("drc_why", "Why DRC errors",
              "The DRC errors in `region` of the cell shown in the layout window and their why-texts, paged by "
              "why-text group; the box is restored afterwards. Text: the page of the result of `box values "
              "<region>; drc listall why`.",
              schema::input(R"("cell":)" + schema::name() + R"(,"region":)" + schema::rect() + "," +
                                schema::paging_properties(),
                            R"(["region"])"),
              schema::output(R"("errors":)" + arr(why_out(), kMaxPage) + R"(,"nextCursor":)" + schema::cursor_out()),
              {"box", "drc"});
}

ToolSpec drc_count() {
  return spec("drc_count", "Count DRC errors",
              "The number of DRC error tiles of the cell shown in the layout window. Text: the result of "
              "`drc list count total`.",
              schema::input(R"("cell":)" + schema::name()), schema::output(R"("count":{"type":"integer"})"), {"drc"});
}

}  // namespace

std::string why_groups_schema() {
  return why_out();
}

std::vector<ToolSpec> read_specs() {
  return {session_info(), list_cells(),  cell_info(),     hierarchy(), list_layers(), tech_rules(),
          query_region(), list_labels(), get_selection(), drc_why(),   drc_count()};
}

}  // namespace hefesto::mcp::catalogue
