// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run tools of round 1 (capability agent-mcp-server "Cancellation, time
// limits and progress", "Tool catalogue", "MCP input limits"; design D7, D9):
// drc_check paging, progress and cancellation; extract on sky130A when the
// pinned PDK is present.
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server tasks.md 7.1-7.2).

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <string>
#include <vector>

#include "../parity/mcp_fixture.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/server/call_control.hpp"
#include "hefesto/ui/state.hpp"

namespace {

using hefesto::mcp::test::has_code;
using hefesto::mcp::test::McpSession;
using hefesto::mcp::test::text_of;
namespace codes = hefesto::mcp::codes;
namespace mcp = hefesto::mcp;

void spacing_errors(McpSession& s, int strips) {
  s.edit_new("t");
  for (int i = 0; i < strips; ++i) {
    const int x = i * 110;
    s.ok("box values " + std::to_string(x) + "i 0i " + std::to_string(x + 100) + "i 100i; paint metal1");
  }
}

/// A progress sink that records reports and cancels the call at the first.
class CancellingSink final : public mcp::ProgressSink {
 public:
  explicit CancellingSink(mcp::CancelSignal& signal) : signal_(signal) {}
  void report(double progress, std::optional<double>, std::string message) override {
    reports.emplace_back(std::to_string(progress) + " " + message);
    signal_.request(mcp::StopReason::cancelled);
  }
  std::vector<std::string> reports;

 private:
  mcp::CancelSignal& signal_;
};

}  // namespace

TEST_CASE("drc_check reports the count and pages the why groups", "[cap:agent-mcp-server][req:MCP input limits]") {
  McpSession s;
  spacing_errors(s, 2);
  s.ok("box values 0i 0i 500i 500i; paint metal2; box values 0i 600i 10i 610i; paint metal2");  // m2 width error
  const auto all = s.ok_call("drc_check", "{}");
  REQUIRE(all.structured.at("errors").size() == 2);
  const auto first = s.ok_call("drc_check", R"({"limit":1})");
  REQUIRE(first.structured.at("errors").size() == 1);
  const std::string cursor = first.structured.at("nextCursor").get<std::string>();
  const auto second = s.ok_call("drc_check", R"({"limit":1,"cursor":")" + cursor + R"("})");
  REQUIRE(second.structured.at("errors").size() == 1);
  CHECK(second.structured.at("errors").at(0) != first.structured.at("errors").at(0));
  CHECK_FALSE(second.structured.contains("nextCursor"));
}

TEST_CASE("drc_why pages the why groups as drc_check does", "[cap:agent-mcp-server][req:MCP input limits]") {
  // Regression: drc_why returned every why group with every area, so a
  // cell with many errors gave an unbounded result.
  McpSession s;
  spacing_errors(s, 2);
  s.ok("box values 0i 0i 500i 500i; paint metal2; box values 0i 600i 10i 610i; paint metal2");
  (void)s.ok_call("drc_check", "{}");
  const std::string region = R"("region":[-1,-1,7,7])";
  const auto all = s.ok_call("drc_why", "{" + region + "}");
  REQUIRE(all.structured.at("errors").size() == 2);
  CHECK_FALSE(all.structured.contains("nextCursor"));
  const auto first = s.ok_call("drc_why", "{" + region + R"(,"limit":1})");
  REQUIRE(first.structured.at("errors").size() == 1);
  CHECK(first.structured.at("errors").at(0) == all.structured.at("errors").at(0));
  const std::string cursor = first.structured.at("nextCursor").get<std::string>();
  const auto second = s.ok_call("drc_why", "{" + region + R"(,"limit":1,"cursor":")" + cursor + R"("})");
  REQUIRE(second.structured.at("errors").size() == 1);
  CHECK(second.structured.at("errors").at(0) == all.structured.at("errors").at(1));
  CHECK_FALSE(second.structured.contains("nextCursor"));
}

TEST_CASE("Cancelled DRC leaves no trace: drc_check stops between its commands", "[cap:agent-mcp-server][req:Cancellation, time limits and progress]") {
  McpSession s;
  spacing_errors(s, 4);
  const std::string before = s.layout();
  const auto position = s.editor().undo.position();
  mcp::CancelSignal signal{&hefesto::ui::state(s.editor()).interrupt_pending};
  CancellingSink sink{signal};
  auto ctx = s.context();
  ctx.cancel = &signal;
  ctx.progress = &sink;
  auto args = mcp::parse_json("{}");
  REQUIRE(args.ok());
  const auto r = s.tools().call("drc_check", args.value(), ctx);
  REQUIRE(r.ok());
  CHECK(r.value().is_error);
  CHECK(has_code(r.value(), codes::kCancelled));
  CHECK(sink.reports.size() == 1);
  CHECK(s.layout() == before);
  // The call's step was undone (TOOLS root's rollback keeps it as a redo
  // step until UndoLog can discard it: open item).
  CHECK(s.editor().undo.position() == position);
  // The session answers the next request normally.
  hefesto::ui::state(s.editor()).interrupt_pending = false;
  const auto next = s.ok_call("drc_count");
  CHECK(next.structured.contains("count"));
}

TEST_CASE("drc_check reports progress through the call's sink",
          "[cap:agent-mcp-server][req:Cancellation, time limits and progress]") {
  struct Recorder final : mcp::ProgressSink {
    std::vector<double> values;
    void report(double progress, std::optional<double>, std::string) override { values.push_back(progress); }
  };
  McpSession s;
  spacing_errors(s, 2);
  Recorder recorder;
  auto ctx = s.context();
  ctx.progress = &recorder;
  auto args = mcp::parse_json("{}");
  REQUIRE(args.ok());
  const auto r = s.tools().call("drc_check", args.value(), ctx);
  REQUIRE(r.ok());
  CHECK_FALSE(r.value().is_error);
  CHECK(recorder.values == std::vector<double>{1, 2, 3});
}

TEST_CASE("drc_check needs the cell open in the window", "[cap:agent-mcp-server][req:Errors and diagnostic codes]") {
  McpSession s;
  spacing_errors(s, 2);
  const auto r = s.call("drc_check", R"({"cell":"other"})");
  REQUIRE(r.ok());
  CHECK(r.value().is_error);
  CHECK(has_code(r.value(), codes::kNoSuchCell));
}

TEST_CASE("extract without a netlist runs extract all", "[cap:agent-mcp-server][req:Tool catalogue]") {
  McpSession s;
  spacing_errors(s, 1);
  const auto r = s.call("extract", R"({"netlist":"none"})");
  REQUIRE(r.ok());
  // The test technology has an empty extract section; the call either
  // extracts or reports extract's own failure as a tool error.
  if (!r.value().is_error) {
    CHECK_FALSE(r.value().structured.contains("netlist_path"));
  } else {
    CHECK(has_code(r.value(), codes::kCommandFailed));
  }
}
