// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The read tools of round 1 (capability agent-mcp-server "Tool catalogue",
// "Tool classes and allowlist", "Argument units and coordinates"; design
// D9): listing by grant, the descriptors, tech_rules on the test
// technology, query_region against the cell's records, paging.
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server tasks.md 5.1-5.3).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include "../parity/mcp_fixture.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/tools/catalogue/catalogue.hpp"
#include "hefesto/mcp/tools/catalogue/support.hpp"
#include "hefesto/mcp/tools/read/region.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace {

using hefesto::mcp::Json;
using hefesto::mcp::test::McpSession;
using hefesto::mcp::test::text_of;
namespace tools = hefesto::mcp::tools;
namespace codes = hefesto::mcp::codes;

std::vector<std::string> listed_names(McpSession& s, const tools::Grant& grant) {
  std::vector<std::string> names;
  for (const tools::ToolDescriptor* d : s.tools().listed(s.commands(), grant)) {
    names.push_back(d->name);
  }
  return names;
}

bool contains(const std::vector<std::string>& v, const std::string& x) {
  return std::ranges::find(v, x) != v.end();
}

}  // namespace

TEST_CASE("Tool list of a read grant", "[cap:agent-mcp-server][req:Tool catalogue]") {
  McpSession s;
  const auto names = listed_names(s, tools::Grant::read_only());
  for (const char* tool : {"session_info", "list_cells", "cell_info", "query_region", "tech_rules", "hierarchy",
                           "list_layers", "list_labels", "get_selection", "drc_why", "drc_count"}) {
    INFO(tool);
    CHECK(contains(names, tool));
    const tools::ToolDescriptor* d = s.tools().find(tool);
    REQUIRE(d != nullptr);
    CHECK(tools::Registry::describe(*d).at("annotations").at("readOnlyHint") == true);
  }
  CHECK_FALSE(contains(names, "paint"));
  CHECK_FALSE(contains(names, "drc_check"));
}

TEST_CASE("Every catalogue spec is accepted by the registry",
          "[cap:agent-mcp-server][req:Tool registry shared with the layout agent]") {
  namespace catalogue = hefesto::mcp::catalogue;
  for (const auto& specs : {catalogue::read_specs(), catalogue::edit_specs(), catalogue::run_specs()}) {
    for (const catalogue::ToolSpec& spec : specs) {
      tools::Registry registry;
      const auto added =
          registry.add(hefesto::mcp::support::descriptor(spec), [](tools::CallContext&, const Json&) {
            return tools::ToolResult::ok("");
          });
      INFO(spec.name << ": " << (added.ok() ? std::string{} : added.error().code + " " + added.error().text));
      CHECK(added.ok());
    }
  }
}

TEST_CASE("Every round-1 tool registers and passes the schema self-check",
          "[cap:agent-mcp-server][req:Tool registry shared with the layout agent]") {
  McpSession s;
  CHECK(s.tools().self_check().ok());
  std::vector<std::string> all;
  for (const tools::ToolDescriptor* d : s.tools().all()) {
    all.push_back(d->name);
  }
  CHECK(all.size() == 36);  // with the round-3 run and image tools (tasks 13.1-13.5)
  for (const char* tool : {"open_cell", "edit_cell", "new_cell", "set_box", "select", "paint", "erase", "label", "port",
                           "copy", "move", "delete", "place_instance", "undo", "redo", "save_cell", "drc_check",
                           "extract"}) {
    INFO(tool);
    CHECK(contains(all, tool));
  }
  // Script paths are absent.
  for (const char* tool : {"eval", "tech_load"}) {
    CHECK_FALSE(contains(all, tool));
  }
  // Every class is listed with an all grant, and every command is registered.
  CHECK(listed_names(s, tools::Grant::all()).size() == 36);
}

TEST_CASE("tech_rules gives the rule table of the loaded style in exact microns",
          "[cap:agent-mcp-server][req:Tool catalogue][cap:agent-architecture][req:Grounding context]") {
  McpSession s;
  const auto r = s.ok_call("tech_rules");
  const std::string text = text_of(r);
  CHECK(text.starts_with("kind\tlayer\tother\tvalue_um\twhy\n"));
  CHECK(text.find("width\tmetal1\t\t0.14\tMetal1 width < 0.14um (m1.1)\n") != std::string::npos);
  CHECK(text.find("spacing\tmetal1\tmetal1\t0.14\tMetal1 spacing < 0.14um (m1.2)\n") != std::string::npos);
  CHECK(text.find("width\tmetal2\t\t0.2\t") != std::string::npos);
  const Json& rules = r.structured.at("rules");
  REQUIRE(rules.is_array());
  const auto m2 = std::ranges::find_if(rules, [](const Json& row) {
    return row.at("kind") == "width" && row.at("layer") == "metal2";
  });
  REQUIRE(m2 != rules.end());
  CHECK(m2->at("value") == "0.2");
  CHECK(m2->at("unit") == "um");
  CHECK(m2->at("value_iu") == 20);

  const auto only_m2 = s.ok_call("tech_rules", R"({"layers":["metal2"]})");
  CHECK(text_of(only_m2).find("metal1") == std::string::npos);
  const auto bad = s.call("tech_rules", R"({"layers":["nosuch"]})");
  REQUIRE(bad.ok());
  CHECK(bad.value().is_error);
  CHECK(hefesto::mcp::test::has_code(bad.value(), codes::kUnknownLayer));
}

TEST_CASE("query_region lists paint clipped to the region, labels and instances",
          "[cap:agent-mcp-server][req:Tool catalogue]") {
  McpSession s;
  s.edit_new("c");
  s.ok("box values 0i 0i 10i 10i; paint metal1");
  s.edit_new("t");
  s.ok("box values 0i 0i 200i 50i; paint metal1; box values 0i 100i 50i 300i; paint metal2");
  s.ok("box values 10i 10i 10i 10i; label A n metal1; box values 500i 500i 500i 500i; getcell c; identify u1");
  const auto all = s.ok_call("query_region", R"({"cell":"t"})");
  CHECK(text_of(all) ==
        "paint\tmetal1\t0\t0\t2\t0.5\n"
        "paint\tmetal2\t0\t1\t0.5\t3\n"
        "label\tA\t0.1\t0.1\t0.1\t0.1\n"
        "instance\tu1\t5\t5\t5.1\t5.1\n");
  const auto clipped = s.ok_call("query_region", R"({"cell":"t","region":[1,0,3,3],"include":["paint"]})");
  CHECK(text_of(clipped) == "paint\tmetal1\t1\t0\t2\t0.5\n");
  const auto m2 = s.ok_call("query_region", R"({"cell":"t","layers":["m2"],"include":["paint"]})");
  CHECK(text_of(m2) == "paint\tmetal2\t0\t1\t0.5\t3\n");

  // Paging: one item per page, continued with the cursor.
  const auto first = s.ok_call("query_region", R"({"cell":"t","limit":1})");
  CHECK(text_of(first) == "paint\tmetal1\t0\t0\t2\t0.5\n");
  const std::string cursor = first.structured.at("nextCursor").get<std::string>();
  const auto second = s.ok_call("query_region", R"({"cell":"t","limit":1,"cursor":")" + cursor + R"("})");
  CHECK(text_of(second) == "paint\tmetal2\t0\t1\t0.5\t3\n");
  // A cursor of another listing is refused.
  const auto cells = s.ok_call("list_cells", R"({"limit":1})");
  const std::string other = cells.structured.at("nextCursor").get<std::string>();
  const auto wrong = s.call("query_region", R"({"cell":"t","cursor":")" + other + R"("})");
  REQUIRE(wrong.ok());
  CHECK(wrong.value().is_error);
}

// Regression (D20 query-region-1m): query_region collected every item of
// the cell before cutting the page; it now stops one item past the page,
// with the same items and cursors as the whole listing.
TEST_CASE("query_region stops one item past the page", "[cap:agent-mcp-server][req:Tool catalogue]") {
  McpSession s;
  s.edit_new("t");
  for (int i = 0; i < 6; ++i) {
    const std::string x = std::to_string(i * 20);
    s.ok("box values " + x + "i 0i " + std::to_string(i * 20 + 10) + "i 10i; paint metal1");
  }
  s.ok("box values 5i 5i 5i 5i; label A n metal1");
  const hefesto::db::CellDef& def = *s.editor().cells.find("t");
  hefesto::mcp::read::RegionQuery q;
  q.region = def.bbox();
  const auto whole = hefesto::mcp::read::query(def, *s.editor().technology, q);
  REQUIRE(whole.size() == 7);
  for (std::size_t cap = 0; cap <= whole.size() + 1; ++cap) {
    q.max_items = cap;
    const auto cut = hefesto::mcp::read::query(def, *s.editor().technology, q);
    REQUIRE(cut.size() == std::min(cap, whole.size()));
    for (std::size_t i = 0; i < cut.size(); ++i) {
      CHECK(cut[i].kind == whole[i].kind);
      CHECK(cut[i].name == whole[i].name);
      CHECK(cut[i].rect == whole[i].rect);
    }
  }
  // Paged two at a time: every item once, the last page without a cursor.
  std::string paged;
  std::string cursor;
  int pages = 0;
  for (;; ++pages) {
    const std::string args = cursor.empty() ? R"({"cell":"t","limit":2})"
                                            : R"({"cell":"t","limit":2,"cursor":")" + cursor + R"("})";
    const auto page = s.ok_call("query_region", args);
    paged += text_of(page);
    if (!page.structured.contains("nextCursor")) {
      break;
    }
    cursor = page.structured.at("nextCursor").get<std::string>();
  }
  CHECK(pages == 3);
  CHECK(paged == text_of(s.ok_call("query_region", R"({"cell":"t"})")));
}

TEST_CASE("list_labels and cell_info: script text, structured microns",
          "[cap:agent-mcp-server][req:Argument units and coordinates]") {
  McpSession s;
  s.edit_new("t");
  s.ok("box values 0i 0i 200i 50i; paint metal1; box values 10i 10i 10i 10i; label A n metal1; port A make 3");
  const auto labels = s.ok_call("list_labels", R"({"cell":"t"})");
  CHECK(text_of(labels) == "{A metal1 {}}");  // the label part of `what -list`
  CHECK(labels.structured.at("labels").at(0).at("rect") == Json::array({"0.1", "0.1", "0.1", "0.1"}));
  CHECK(labels.structured.at("labels").at(0).at("index") == 3);
  const auto info = s.ok_call("cell_info", R"({"cell":"t"})");
  CHECK(info.structured.at("bbox") == Json::array({"0", "0", "2", "0.5"}));
  CHECK(info.structured.at("ports").at(0).at("name") == "A");
  // `select top cell; box values` and the port enumeration (Q-AGENT-44).
  CHECK(text_of(info) == "bbox {0 0 200 50} ports A children {}");
  const auto missing = s.call("cell_info", R"({"cell":"nosuch"})");
  REQUIRE(missing.ok());
  CHECK(missing.value().is_error);
  CHECK(hefesto::mcp::test::has_code(missing.value(), codes::kNoSuchCell));
}

TEST_CASE("hierarchy follows cellname list children to the depth", "[cap:agent-mcp-server][req:Tool catalogue]") {
  McpSession s;
  s.edit_new("leaf");
  s.edit_new("mid");
  s.ok("box values 0i 0i 0i 0i; getcell leaf");
  s.edit_new("top");
  s.ok("box values 0i 0i 0i 0i; getcell mid");
  CHECK(text_of(s.ok_call("hierarchy", R"({"cell":"top"})")) == "top {mid leaf}");
  CHECK(text_of(s.ok_call("hierarchy", R"({"cell":"top","depth":1})")) == "top mid");
}

TEST_CASE("Read tools need an open cell where the command does", "[cap:agent-mcp-server][req:Errors and diagnostic codes]") {
  McpSession s;
  const auto r = s.call("drc_count", R"({"cell":"x"})");
  REQUIRE(r.ok());
  CHECK(r.value().is_error);
  CHECK(hefesto::mcp::test::has_code(r.value(), codes::kNoSuchCell));
}
