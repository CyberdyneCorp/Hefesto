// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop approval flow end to end with the round-1 tool registry: a
// call through the registry with the desktop approver (the card answered
// inside the pumped wait, as on the UI thread), the approval audit
// decorator over a real AuditLog, and the MCP Activity panel reading the
// audit file it wrote (capability agent-mcp-server "Desktop approval and
// activity" scenarios "User denies a paint", "Unattended card", "Approve
// without asking"; "Edits are named undo steps" scenario "One call, one
// step" on the desktop).
// Owner: SHELL (openspec/changes/m11-agent-mcp-server tasks 17.3, 17.4).

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <memory>
#include <string>

#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/safety/audit_log.hpp"
#include "hefesto/mcp/server/call_control.hpp"
#include "hefesto/shell/mcp_activity_model.hpp"
#include "hefesto/shell/mcp_approval_model.hpp"
#include "hefesto/shell/mcp_desktop_approver.hpp"
#include "parity/mcp_fixture.hpp"

namespace {

using namespace hefesto::shell::mcp;
using hefesto::mcp::test::has_code;
using hefesto::mcp::test::McpSession;
namespace codes = hefesto::mcp::codes;
namespace tools = hefesto::mcp::tools;
using namespace std::chrono_literals;

constexpr std::string_view kThreeRects = R"({"layer":"metal1","rects":[[0,0,1,1],[2,0,3,1],[4,0,5,1]]})";

/// A desktop session: the tool session, the approval card and the audit log
/// of project /work, with the card answered by `answer` inside the wait.
struct Desktop {
  McpSession s;
  McpApprovalModel model;
  hefesto::mcp::FakeClock clock;
  std::unique_ptr<hefesto::mcp::safety::AuditLog> audit;
  std::optional<ApprovalChoice> answer;
  int frames = 0;
  McpConnectionApprover approver{model, clock, "c1", [this] {
                                   ++frames;
                                   if (answer && model.view(clock.now())) (void)model.choose(*answer, clock.now());
                                   clock.advance(1s);  // an unanswered card counts down
                                 }};
  std::unique_ptr<McpApprovalAuditSink> sink;

  Desktop() {
    hefesto::mcp::safety::AuditOptions options;
    options.project = "/work";
    options.session_id = "s1";
    options.transport = "desktop";
    options.now = [] { return std::chrono::system_clock::time_point{} + std::chrono::hours{24 * 20'000}; };
    auto opened = hefesto::mcp::safety::AuditLog::open(s.files(), options);
    REQUIRE(opened.ok());
    audit = std::move(opened.value());
    sink = std::make_unique<McpApprovalAuditSink>(*audit, approver);
    s.edit_new("t");
  }

  hefesto::diag::Outcome<tools::ToolResult> call(std::string_view tool, std::string_view arguments) {
    tools::CallContext ctx = s.context(tools::Grant{{tools::ToolClass::read, tools::ToolClass::edit}, {}});
    ctx.client = "claude-code";
    ctx.session_id = "s1";
    ctx.approver = &approver;
    ctx.audit = sink.get();
    auto args = hefesto::mcp::parse_json(arguments);
    REQUIRE(args.ok());
    return s.tools().call(tool, args.value(), ctx);
  }

  McpActivityModel activity() {
    McpActivityModel m;
    m.set_records(load_activity(s.files(), "/work"));
    return m;
  }
};

}  // namespace

TEST_CASE("User denies a paint: MCP-TOOL-005, layout unchanged, listed as denied",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  Desktop d;
  d.answer = ApprovalChoice::deny;
  const auto r = d.call("paint", kThreeRects);
  REQUIRE(r.ok());
  CHECK(r.value().is_error);
  CHECK(has_code(r.value(), codes::kDenied));
  CHECK(d.s.layout() == "cell t\n");
  CHECK(d.frames >= 1);  // the card was drawn while the call waited

  const McpActivityModel activity = d.activity();
  const auto rows = activity.rows();
  REQUIRE(rows.size() == 1);
  CHECK(rows[0].tool == "paint");
  CHECK(rows[0].client == "claude-code");
  CHECK(rows[0].cls == "edit");
  CHECK(rows[0].approval == "denied");
  CHECK(rows[0].outcome.find("denied MCP-TOOL-005") != std::string::npos);
  CHECK(rows[0].kind == hefesto::shell::StatusKind::warning);
}

TEST_CASE("Unattended card on the desktop: the call answers MCP-TOOL-006 and nothing ran",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  Desktop d;  // nobody answers; each pumped frame moves the UI clock 1 s
  const auto r = d.call("paint", kThreeRects);
  REQUIRE(r.ok());
  CHECK(r.value().is_error);
  CHECK(has_code(r.value(), codes::kApprovalTimeout));
  CHECK(d.frames >= 120);
  CHECK_FALSE(d.model.view(d.clock.now()).has_value());  // the card closed
  CHECK(d.s.layout() == "cell t\n");
  CHECK(d.activity().rows().at(0).approval == "timed out");
}

TEST_CASE("One call, one step on the desktop: Undo once removes the three rectangles",
          "[cap:agent-mcp-server][req:Edits are named undo steps]") {
  Desktop d;
  d.answer = ApprovalChoice::allow_once;
  const auto r = d.call("paint", kThreeRects);
  REQUIRE(r.ok());
  REQUIRE_FALSE(r.value().is_error);
  CHECK(d.s.layout() != "cell t\n");
  auto& undo = d.s.editor().undo;
  CHECK(undo.step_label(undo.step_count() - 1) == "MCP paint (claude-code)");
  d.s.ok("undo");  // the user's Undo
  CHECK(d.s.layout() == "cell t\n");

  const McpActivityModel activity = d.activity();
  const auto rows = activity.rows();
  REQUIRE(rows.size() == 1);
  CHECK(rows[0].approval == "allowed once");
  const auto detail = activity.detail(rows[0].record);
  REQUIRE(detail);
  bool step = false;
  for (const auto& [label, value] : detail->fields) step = step || (label == "Undo step" && value == "MCP paint (claude-code)");
  CHECK(step);
  CHECK(detail->cells_changed == std::vector<std::string>{"t"});
  CHECK(detail->arguments.find("layer: \"metal1\"") != std::string::npos);
}

TEST_CASE("Approve without asking on the desktop: no card, listed as without asking",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  Desktop d;
  d.model.set_approve_without_asking(true);
  const auto r = d.call("paint", kThreeRects);
  REQUIRE(r.ok());
  CHECK_FALSE(r.value().is_error);
  CHECK(d.frames == 0);  // no card, no wait
  const auto read = d.call("list_cells", "{}");
  REQUIRE(read.ok());
  const auto rows = d.activity().rows();
  REQUIRE(rows.size() == 2);
  CHECK(rows[0].tool == "list_cells");  // newest first
  CHECK(rows[0].approval == "not asked");
  CHECK(rows[1].approval == "without asking");
}
