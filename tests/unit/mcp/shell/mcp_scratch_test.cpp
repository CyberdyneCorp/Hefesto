// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The scratch review (board AgentMCP.dc.html pin 10; capability
// agent-mcp-server "Scratch-session isolation"; Q-AGENT-20; design D15).
// Owner: SHELL (openspec/changes/m11-agent-mcp-server task 17.4).

#include <catch2/catch_test_macros.hpp>

#include "fake_ports.hpp"
#include "hefesto/shell/mcp_scratch_model.hpp"

namespace {

using namespace hefesto::shell::mcp;
using hefesto::shell::mcp::test::FakeScratch;

constexpr double kMicronsPerUnit = 0.01;  // 10 nm internal unit

void two_cells(FakeScratch& s) {
  s.cells = {ScratchCell{"inv_1", ScratchChange::modified, {0, 0, 138, 272}, hefesto::db::Rect{0, 0, 138, 272}},
             ScratchCell{"strap", ScratchChange::created, {0, 0, 500, 46}, std::nullopt}};
}

}  // namespace

TEST_CASE("scratch review lists changed cells with their bounding boxes",
          "[cap:agent-mcp-server][req:Scratch-session isolation]") {
  FakeScratch port;
  two_cells(port);
  McpScratchModel m{&port, kMicronsPerUnit};
  const ScratchReviewView v = m.view();
  CHECK(v.title == "Scratch session · claude-code");
  REQUIRE(v.rows.size() == 2);
  CHECK(v.rows[0] == ScratchRow{"inv_1", "modified", "0.000 0.000 1.380 2.720 µm", true, false});
  CHECK(v.rows[1].change == "new");
  CHECK(v.apply_label == "Apply 2 cells to my layout");
  CHECK(v.can_apply);
  CHECK(v.can_discard);
  CHECK_FALSE(v.side_by_side.has_value());
}

TEST_CASE("side by side: your layout left, the scratch copy right", "[cap:agent-mcp-server][req:Scratch-session isolation]") {
  FakeScratch port;
  two_cells(port);
  McpScratchModel m{&port, kMicronsPerUnit};
  m.select(0);
  auto v = m.view();
  REQUIRE(v.side_by_side);
  CHECK(v.side_by_side->left_title == "Your layout · inv_1");
  CHECK(v.side_by_side->right_title == "Scratch · inv_1");
  CHECK(v.rows[0].selected);
  m.select(1);
  v = m.view();
  REQUIRE(v.side_by_side);
  CHECK(v.side_by_side->left_title == "Not in your layout");
  CHECK_FALSE(v.side_by_side->left_bbox.has_value());
}

TEST_CASE("Apply copies the checked cells as one undo step", "[cap:agent-mcp-server][req:Scratch-session isolation]") {
  FakeScratch port;
  two_cells(port);
  McpScratchModel m{&port, kMicronsPerUnit};
  m.set_checked(1, false);
  CHECK(m.view().apply_label == "Apply 1 cell to my layout");
  REQUIRE(m.apply().ok());
  REQUIRE(port.applied.size() == 1);
  CHECK(port.applied[0] == std::vector<std::string>{"inv_1"});
  auto v = m.view();
  CHECK(v.message == "Applied 1 cell as one undo step: MCP apply scratch (claude-code)");
  REQUIRE(v.rows.size() == 1);
  CHECK(v.rows[0].name == "strap");
  CHECK_FALSE(v.rows[0].checked);  // still unchecked after the refresh
  m.set_checked(0, true);
  REQUIRE(m.apply().ok());
  CHECK(port.applied[1].empty());  // every changed cell: the port applies all
  CHECK(m.view().empty_text == "No cells changed yet.");
}

TEST_CASE("Apply failure is shown and nothing is dropped", "[cap:agent-mcp-server][req:Scratch-session isolation]") {
  FakeScratch port;
  two_cells(port);
  port.fail = hefesto::diag::make("MCP-TOOL-003", "The cell inv_1 is open in another editor.");
  McpScratchModel m{&port, kMicronsPerUnit};
  REQUIRE_FALSE(m.apply().ok());
  CHECK(m.view().message == "■ MCP-TOOL-003 The cell inv_1 is open in another editor.");
  CHECK(m.view().rows.size() == 2);
}

TEST_CASE("Discard destroys the scratch state; the layout is untouched",
          "[cap:agent-mcp-server][req:Scratch-session isolation]") {
  FakeScratch port;
  two_cells(port);
  McpScratchModel m{&port, kMicronsPerUnit};
  m.discard();
  CHECK(port.discards == 1);
  CHECK(port.applied.empty());
  const auto v = m.view();
  CHECK(v.rows.empty());
  CHECK_FALSE(v.can_discard);
  CHECK_FALSE(v.can_apply);
  CHECK(v.empty_text == "No scratch session.");
  m.discard();  // once only
  CHECK(port.discards == 1);

  McpScratchModel none{nullptr, kMicronsPerUnit};
  CHECK(none.view().empty_text == "No scratch session.");
  CHECK(none.view().title == "Scratch session");
  CHECK(none.apply().ok());
}
