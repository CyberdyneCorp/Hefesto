// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// drc_check's default region (capability agent-mcp-server "Tool catalogue";
// Q-AGENT-47 option 1, the same in both magic-compat settings): without
// `region` the tool checks and lists the cell's bounding box grown by the DRC
// style's halo, so a marker of a shape on the cell's edge, which lies outside
// the bounding box, is listed as well as counted. An explicit `region` is
// used as given and paging is unchanged.
// Owner: DRCHALO (openspec/changes/m11-agent-mcp-server round 3, task 7.1).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstdint>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "../parity/mcp_fixture.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/drc/types.hpp"

namespace {

using hefesto::db::Rect;
using hefesto::mcp::Json;
using hefesto::mcp::test::McpSession;

constexpr const char* kReq = "[cap:agent-mcp-server][req:Tool catalogue]";

/// A clean 1 x 1 µm metal1 square and, 1 µm to its right, a 0.1 µm metal1
/// strip on the cell's right edge (metal1 width 0.14 µm): the strip's width
/// marker reaches 0.04 µm beyond the bounding box (0,0)-(210,100).
void edge_strip(McpSession& s) {
  s.edit_new("t");
  s.ok("box values 0i 0i 100i 100i; paint metal1; box values 200i 0i 210i 100i; paint metal1");
}

/// The four coordinates of a `drc listall why` area text.
std::vector<std::int64_t> coords(const std::string& area) {
  std::istringstream in{area};
  std::vector<std::int64_t> out;
  for (std::int64_t v = 0; in >> v;) {
    out.push_back(v);
  }
  return out;
}

/// Whether a listed area of `r` reaches beyond x = `x1`.
bool lists_beyond_right(const hefesto::mcp::tools::ToolResult& r, std::int64_t x1) {
  for (const Json& group : r.structured.at("errors")) {
    for (const Json& area : group.at("areas")) {
      const auto c = coords(area.get<std::string>());
      if (c.size() == 4 && c[2] > x1) {
        return true;
      }
    }
  }
  return false;
}

std::int64_t listed(const hefesto::mcp::tools::ToolResult& r) {
  std::int64_t n = 0;
  for (const Json& group : r.structured.at("errors")) {
    n += static_cast<std::int64_t>(group.at("areas").size());
  }
  return n;
}

/// The why groups of drc_check read one per page, following nextCursor.
Json pages_of_one(McpSession& s) {
  Json groups = Json::array();
  std::string cursor;
  do {
    const std::string args = cursor.empty() ? R"({"limit":1})" : R"({"limit":1,"cursor":")" + cursor + R"("})";
    const Json page = s.ok_call("drc_check", args).structured;
    CHECK(page.at("errors").size() == 1);
    groups.push_back(page.at("errors").at(0));
    cursor = page.value("nextCursor", std::string{});
  } while (!cursor.empty() && groups.size() < 10);
  return groups;
}

std::int32_t halo(McpSession& s) {
  return s.editor().drc.rules->halo().value;
}

}  // namespace

TEST_CASE("drc_check without region lists the edge marker outside the bounding box", kReq) {
  // Regression (Q-AGENT-47): the default region was the bounding box, so
  // the strip's width marker was counted but not listed.
  const bool compat = GENERATE(true, false);
  McpSession s{compat};
  edge_strip(s);
  const auto r = s.ok_call("drc_check", "{}");
  INFO("magic-compat " << compat);
  CHECK(halo(s) > 0);
  CHECK(lists_beyond_right(r, 210));
  CHECK(s.editor().box == std::optional{hefesto::db::expand(Rect{0, 0, 210, 100}, halo(s))});
}

TEST_CASE("drc_check without region lists every error it counts", kReq) {
  const bool compat = GENERATE(true, false);
  McpSession s{compat};
  edge_strip(s);
  // A spacing error inside the cell besides the edge marker.
  s.ok("box values 0i 200i 100i 300i; paint metal1; box values 110i 200i 210i 300i; paint metal1");
  const auto r = s.ok_call("drc_check", "{}");
  const std::int64_t count = r.structured.at("count").get<std::int64_t>();
  CHECK(count > 0);
  CHECK(listed(r) == count);
}

TEST_CASE("drc_check with an explicit region checks that region only", kReq) {
  const bool compat = GENERATE(true, false);
  McpSession s{compat};
  edge_strip(s);
  const auto r = s.ok_call("drc_check", R"({"region":[0,0,2.1,1]})");
  CHECK(s.editor().box == std::optional{Rect{0, 0, 210, 100}});  // not grown by the halo
  const auto grown = s.ok_call("drc_check", "{}");
  CHECK(r.structured.at("count") == grown.structured.at("count"));
}

TEST_CASE("drc_check pages the why groups of the grown default region", kReq) {
  const bool compat = GENERATE(true, false);
  McpSession s{compat};
  edge_strip(s);
  s.ok("box values 0i 200i 100i 300i; paint metal1; box values 110i 200i 210i 300i; paint metal1");
  const Json all = s.ok_call("drc_check", "{}").structured;
  CHECK_FALSE(all.contains("nextCursor"));
  CHECK(all.at("errors").size() == 2);
  CHECK(pages_of_one(s) == all.at("errors"));
}
