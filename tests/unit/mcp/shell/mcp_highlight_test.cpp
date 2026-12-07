// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The canvas highlight of touched regions (board AgentMCP.dc.html pin 11;
// capability agent-mcp-server "Desktop approval and activity": the region
// an edit touched is highlighted for 2 s).
// Owner: SHELL (openspec/changes/m11-agent-mcp-server task 17.3).

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>

#include "hefesto/mcp/json/json.hpp"
#include "hefesto/shell/mcp_highlight.hpp"

namespace {

using namespace hefesto::shell::mcp;
using namespace std::chrono_literals;

hefesto::mcp::Json args(std::string_view text) {
  auto parsed = hefesto::mcp::parse_json(text);
  REQUIRE(parsed.ok());
  return parsed.value();
}

}  // namespace

TEST_CASE("touched regions from rects, rect and region in internal units",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  const auto r = touched_regions(args(R"({"rects":[[0,0,0.1,0.46],[1,1,0.5,0.5],["1um",0,1,1]],"region":[0,0,2,2]})"), 100.0);
  REQUIRE(r.size() == 3);  // the unit-string rectangle is left to the tool
  CHECK(r[0] == hefesto::db::Rect{0, 0, 10, 46});
  CHECK(r[1] == hefesto::db::Rect{50, 50, 100, 100});  // corners normalized
  CHECK(r[2] == hefesto::db::Rect{0, 0, 200, 200});
  CHECK(touched_regions(args(R"({"cell":"t"})"), 100.0).empty());
  CHECK(touched_regions(args("[1]"), 100.0).empty());
  CHECK(touched_regions(args(R"({"rect":[0,0,1e12,1]})"), 100.0).empty());  // beyond the coordinate range
}

TEST_CASE("many rectangles highlight their bounding box", "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  std::string text = R"({"rects":[)";
  for (int i = 0; i < 300; ++i) text += (i == 0 ? "" : ",") + std::string{"["} + std::to_string(i) + ",0," + std::to_string(i + 1) + ",1]";
  const auto r = touched_regions(args(text + "]}"), 1.0);
  REQUIRE(r.size() == 1);
  CHECK(r[0] == hefesto::db::Rect{0, 0, 300, 1});
}

TEST_CASE("the highlight lasts 2 s on the caller's clock", "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  McpHighlight h;
  const McpHighlight::time_point t0{};
  CHECK_FALSE(h.active(t0));
  h.add({hefesto::db::Rect{0, 0, 10, 10}}, t0);
  hefesto::render::Camera camera;
  CHECK(h.active(t0 + 1999ms));
  CHECK(h.pixels(camera, 1.0, t0 + 1s).size() == 1);
  CHECK(h.pixels(camera, 1.0, t0 + 2s).empty());
  CHECK_FALSE(h.active(t0 + 2s));
  for (int i = 0; i < 400; ++i) h.add({hefesto::db::Rect{i, 0, i + 1, 1}}, t0);
  CHECK(h.pixels(camera, 1.0, t0).size() == kMaxHighlightRegions);
}
