// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Script parity of the round-1 tools (capability agent-mcp-server "Tool
// results equal script results", Q-AGENT-16; design D9, D16 MCP-TOOL): each
// tool runs in one session and its equivalent script in a second session on
// the same fixture; the first text block equals the script's Tcl result
// byte for byte and the layouts are equal. Every case runs with magic-compat
// ON and OFF (design D5).
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server tasks.md 5-7).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstdint>
#include <functional>
#include <string>

#include "mcp_fixture.hpp"

namespace {

using hefesto::mcp::test::McpSession;
using hefesto::mcp::test::text_of;

constexpr const char* kReq = "[cap:agent-mcp-server][req:Tool results equal script results]";

struct Case {
  std::function<void(McpSession&)> setup;
  const char* tool;
  const char* arguments;
  const char* script;
};

/// Runs `c` in two sessions with magic-compat `compat` and compares.
void check_parity(const Case& c, bool compat) {
  McpSession tool_side{compat};
  McpSession script_side{compat};
  c.setup(tool_side);
  c.setup(script_side);
  const auto result = tool_side.ok_call(c.tool, c.arguments);
  const std::string expected = script_side.script(c.script);
  INFO(c.tool << " | " << c.script << " | magic-compat " << compat);
  CHECK(text_of(result) == expected);
  CHECK(tool_side.layout() == script_side.layout());
}

void cell_t(McpSession& s) {
  s.edit_new("t");
}

void painted_t(McpSession& s) {
  s.edit_new("t");
  s.ok("box values 0i 0i 200i 50i; paint metal1; box values 0i 100i 50i 300i; paint metal2");
}

void spacing_error(McpSession& s) {
  s.edit_new("t");
  s.ok("box values 0i 0i 100i 100i; paint metal1; box values 110i 0i 210i 100i; paint metal1");
}

/// drc_check's equivalent script without `region` (Q-AGENT-47): the
/// cell's bounding box grown by the DRC style's halo, then the check.
std::string drc_check_script(McpSession& s) {
  return "select top cell; box grow c " + std::to_string(s.editor().drc.rules->halo().value) +
         "i; drc check; drc catchup";
}

void with_child(McpSession& s) {
  s.edit_new("c");
  s.ok("box values 0i 0i 50i 50i; paint metal1");
  s.edit_new("t");
}

}  // namespace

TEST_CASE("Parity of the read tools with their scripts", kReq) {
  const bool compat = GENERATE(true, false);
  SECTION("session_info") {
    McpSession a{compat};
    McpSession b{compat};
    cell_t(a);
    cell_t(b);
    const std::string expected =
        b.script("cellname list self") + "\n" + b.script("tech name") + "\n" + b.script("units");
    CHECK(text_of(a.ok_call("session_info")) == expected);
  }
  SECTION("list_cells") {
    check_parity({with_child, "list_cells", "{}", "cellname list allcells"}, compat);
  }
  SECTION("cell_info children") {
    McpSession a{compat};
    with_child(a);
    a.ok("box values 0i 0i 0i 0i; getcell c");
    const auto r = a.ok_call("cell_info", R"({"cell":"t"})");
    CHECK(r.structured.at("children") == hefesto::mcp::Json::array({"c"}));
    CHECK(text_of(r).find("children c") != std::string::npos);
  }
  SECTION("list_layers") {
    check_parity({cell_t, "list_layers", "{}", "tech layers *"}, compat);
  }
  SECTION("get_selection") {
    check_parity({painted_t, "get_selection", "{}", "what -list"}, compat);
  }
  SECTION("drc_count") {
    check_parity({spacing_error, "drc_count", "{}", "drc list count total"}, compat);
  }
  SECTION("drc_why") {
    const auto setup = [](McpSession& s) {
      spacing_error(s);
      s.ok("box values 0i 0i 210i 100i; drc check; drc catchup");
    };
    McpSession a{compat};
    McpSession b{compat};
    setup(a);
    setup(b);
    const auto r = a.ok_call("drc_why", R"({"region":[0,0,2.1,1]})");
    CHECK(text_of(r) == b.script("box values 0i 0i 210i 100i; drc listall why"));
    REQUIRE(a.editor().box.has_value());
    CHECK(*a.editor().box == hefesto::db::Rect{0, 0, 210, 100});  // restored
  }
}

TEST_CASE("Parity of the edit tools with their scripts", kReq) {
  const bool compat = GENERATE(true, false);
  SECTION("open_cell") {
    check_parity({with_child, "open_cell", R"({"cell":"c"})", "load c -fail"}, compat);
  }
  SECTION("new_cell") {
    check_parity({cell_t, "new_cell", R"({"cell":"n"})", "cellname create n; load n"}, compat);
  }
  SECTION("set_box") {
    check_parity({cell_t, "set_box", R"({"rect":[0,0,1,0.5]})", "box values 0i 0i 100i 50i; box values"}, compat);
  }
  SECTION("select area") {
    check_parity({painted_t, "select", R"({"mode":"area","rect":[0,0,3,3],"layers":["metal1"]})",
                  "box values 0i 0i 300i 300i; select area metal1"},
                 compat);
  }
  SECTION("paint") {
    check_parity({cell_t, "paint", R"({"cell":"t","layer":"metal1","rects":[[0,0,2,0.5],[0,1,0.5,"300i"]]})",
                  "box values 0i 0i 200i 50i; paint metal1; box values 0i 100i 50i 300i; paint metal1"},
                 compat);
  }
  SECTION("erase") {
    check_parity({painted_t, "erase", R"({"rects":[[0.5,0,1,0.5]]})", "box values 50i 0i 100i 50i; erase *"}, compat);
  }
  SECTION("label") {
    check_parity({painted_t, "label", R"({"text":"A","rect":[0.1,0.1,0.1,0.1],"layer":"metal1","justify":"n"})",
                  "box values 10i 10i 10i 10i; label A n metal1"},
                 compat);
  }
  SECTION("port") {
    const auto setup = [](McpSession& s) {
      painted_t(s);
      s.ok("box values 10i 10i 10i 10i; label A n metal1");
    };
    check_parity({setup, "port", R"({"label":"A","index":1,"class":"input"})", "port A make 1; port A class input"},
                 compat);
  }
  SECTION("copy") {
    check_parity({painted_t, "copy", R"({"select":{"mode":"area","rect":[0,0,2,0.5]},"by":[3,0]})",
                  "box values 0i 0i 200i 50i; select area *; copy 300i 0i"},
                 compat);
  }
  SECTION("move") {
    check_parity({painted_t, "move", R"({"select":{"mode":"area","rect":[0,0,2,0.5]},"to":[1,1]})",
                  "box values 0i 0i 200i 50i; select area *; move to 100i 100i"},
                 compat);
  }
  SECTION("delete") {
    check_parity({painted_t, "delete", R"({"select":{"mode":"area","rect":[0,0,2,0.5]}})",
                  "box values 0i 0i 200i 50i; select area *; delete"},
                 compat);
  }
  SECTION("place_instance") {
    check_parity({with_child, "place_instance", R"({"child":"c","at":[1,1],"id":"u1"})",
                  "box values 100i 100i 100i 100i; getcell c; identify u1"},
                 compat);
  }
  SECTION("undo and redo") {
    const auto setup = [](McpSession& s) {
      cell_t(s);
      s.ok("box values 0i 0i 100i 100i; paint metal1");
    };
    check_parity({setup, "undo", "{}", "undo 1"}, compat);
    const auto undone = [&](McpSession& s) {
      setup(s);
      s.ok("undo 1");
    };
    check_parity({undone, "redo", R"({"steps":1})", "redo 1"}, compat);
  }
}

TEST_CASE("Parity of drc_check with drc check, catchup and listall why", kReq) {
  const bool compat = GENERATE(true, false);
  McpSession a{compat};
  McpSession b{compat};
  spacing_error(a);
  spacing_error(b);
  const auto r = a.ok_call("drc_check", "{}");
  (void)b.script(drc_check_script(b));
  const std::string count = b.script("drc list count total");
  CHECK(r.structured.at("count").get<std::int64_t>() == std::stoll(count));
  CHECK(std::stoll(count) > 0);
  CHECK(text_of(r) == b.script("drc listall why"));
}

TEST_CASE("Parity of drc_check with its script on an edge marker", kReq) {
  // Q-AGENT-47: a 0.1 µm metal1 strip on the cell's right edge has its width
  // marker outside the bounding box; the tool and its script (grown by the
  // halo) list it, and the listed areas number the count.
  const bool compat = GENERATE(true, false);
  McpSession a{compat};
  McpSession b{compat};
  for (McpSession* s : {&a, &b}) {
    s->edit_new("t");
    s->ok("box values 0i 0i 100i 100i; paint metal1; box values 200i 0i 210i 100i; paint metal1");
  }
  const auto r = a.ok_call("drc_check", "{}");
  (void)b.script(drc_check_script(b));
  const std::string count = b.script("drc list count total");
  INFO("magic-compat " << compat);
  CHECK(r.structured.at("count").get<std::int64_t>() == std::stoll(count));
  CHECK(text_of(r) == b.script("drc listall why"));
  std::int64_t listed = 0;
  for (const auto& group : r.structured.at("errors")) {
    listed += static_cast<std::int64_t>(group.at("areas").size());
  }
  CHECK(listed == std::stoll(count));
  CHECK(listed > 0);
}

TEST_CASE("DRC count parity", "[cap:agent-mcp-server][req:Tool results equal script results]") {
  McpSession a;
  McpSession b;
  // Three metal1 spacing violations: four strips 0.1 µm apart.
  for (McpSession* s : {&a, &b}) {
    s->edit_new("t");
    for (int i = 0; i < 4; ++i) {
      const int x = i * 110;
      s->ok("box values " + std::to_string(x) + "i 0i " + std::to_string(x + 100) + "i 100i; paint metal1");
    }
  }
  const auto r = a.ok_call("drc_check", R"({"cell":"t"})");
  (void)b.script(drc_check_script(b));
  CHECK(r.structured.at("count").get<std::int64_t>() == std::stoll(b.script("drc list count total")));
  CHECK(text_of(r) == b.script("drc listall why"));
}

TEST_CASE("Paint parity", "[cap:agent-mcp-server][req:Tool results equal script results]") {
  const bool compat = GENERATE(true, false);
  check_parity({cell_t, "paint", R"({"cell":"t","layer":"metal1","rects":[[0,0,2,0.5]]})",
                "box values 0um 0um 2um 0.5um; paint metal1"},
               compat);
}
