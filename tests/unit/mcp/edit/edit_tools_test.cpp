// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The edit tools of round 1 (capability agent-mcp-server "Argument units and
// coordinates", "Edits are named undo steps", "Tool registry shared with the
// layout agent", "Tool classes and allowlist", "Errors and diagnostic
// codes"; design D9, D10).
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server tasks.md 6.1-6.4).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <chrono>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

#include "../parity/mcp_fixture.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/server/call_control.hpp"

namespace {

using hefesto::mcp::test::has_code;
using hefesto::mcp::test::McpSession;
namespace codes = hefesto::mcp::codes;
namespace tools = hefesto::mcp::tools;

std::string rects_json(int n) {
  std::string text = "[";
  for (int i = 0; i < n; ++i) {
    text += (i == 0 ? "" : ",") + std::string{"[0,0,0.1,0.1]"};
  }
  return text + "]";
}

/// A clock that jumps an hour ahead once `jumped` says so: a call's
/// deadline passes at the moment something it did becomes visible.
class JumpClock final : public hefesto::mcp::Clock {
 public:
  explicit JumpClock(std::function<bool()> jumped) : jumped_(std::move(jumped)) {}
  [[nodiscard]] time_point now() const override {
    return jumped_() ? time_point{} + std::chrono::hours(1) : time_point{};
  }

 private:
  std::function<bool()> jumped_;
};

/// tools/call of `name` whose deadline passes once `jumped` is true.
hefesto::diag::Outcome<tools::ToolResult> call_until(McpSession& s, std::string_view name, std::string_view arguments,
                                                    std::function<bool()> jumped) {
  JumpClock clock{std::move(jumped)};
  hefesto::mcp::CancelSignal cancel;
  tools::CallContext ctx = s.context();
  ctx.clock = &clock;
  ctx.cancel = &cancel;
  auto args = hefesto::mcp::parse_json(arguments);
  REQUIRE(args.ok());
  return s.tools().call(name, args.value(), ctx);
}

}  // namespace

TEST_CASE("Cancelled save_cell keeps the old file", "[cap:agent-mcp-server][req:Cancellation, time limits and progress]") {
  // Regression: a stop after `save` wrote the file dropped the set-aside
  // original and kept the new file while the call answered "its edits were
  // undone".
  const bool compat = GENERATE(true, false);
  McpSession s{compat};
  s.edit_new("inv");
  s.ok("box values 0i 0i 100i 100i; paint metal1; save inv");
  const std::string saved = s.files().read("inv.mag").value();
  s.ok("box values 200i 0i 300i 100i; paint metal1");
  auto& files = s.files();
  const auto r = call_until(s, "save_cell", R"({"cell":"inv","path":"inv.mag","overwrite":true})", [&files, saved] {
    const auto now = files.read("inv.mag");
    return now.ok() && now.value() != saved;  // the new file is written
  });
  REQUIRE(r.ok());
  CHECK(r.value().is_error);
  CHECK(has_code(r.value(), codes::kTimeLimit));
  CHECK(s.files().read("inv.mag").value() == saved);
  CHECK_FALSE(s.files().exists("inv.mag.mcp-replaced"));

  // A file that did not exist before is removed.
  const auto fresh = call_until(s, "save_cell", R"({"cell":"inv","path":"fresh.mag"})",
                                [&files] { return files.exists("fresh.mag"); });
  REQUIRE(fresh.ok());
  CHECK(has_code(fresh.value(), codes::kTimeLimit));
  CHECK_FALSE(s.files().exists("fresh.mag"));
}

TEST_CASE("undo and redo are not cancellable once started", "[cap:agent-mcp-server][req:Cancellation, time limits and progress]") {
  // Regression: a stop during `undo` left the log moved back while the
  // call answered "its edits were undone" (the rollback merged nothing).
  McpSession s;
  s.edit_new("t");
  (void)s.ok_call("paint", R"({"layer":"metal1","rects":[[0,0,1,1]]})");
  auto& undo = s.editor().undo;
  const auto before = undo.position();
  const auto r = call_until(s, "undo", "{}", [&undo, before] { return undo.position() < before; });
  REQUIRE(r.ok());
  CHECK_FALSE(r.value().is_error);
  CHECK(undo.position() == before - 1);
  CHECK(s.layout() == "cell t\n");
  (void)s.ok_call("redo");  // the undone step is still there to redo
  CHECK(s.layout().find("paint metal1") != std::string::npos);
}

TEST_CASE("Decimal read exactly: paint covers the exact rectangle", "[cap:agent-mcp-server][req:Argument units and coordinates]") {
  const bool compat = GENERATE(true, false);
  McpSession s{compat};
  s.edit_new("t");
  (void)s.ok_call("paint", R"({"layer":"metal1","rects":[[0,0,0.1,0.46]]})");
  CHECK(s.layout() == "cell t\npaint metal1 0 0 10 46\n");
}

TEST_CASE("Off-grid value refused: paint changes nothing", "[cap:agent-mcp-server][req:Argument units and coordinates]") {
  const bool compat = GENERATE(true, false);
  McpSession s{compat};
  s.edit_new("t");
  const std::string before = s.layout();
  const auto steps = s.editor().undo.step_count();
  const auto r = s.call("paint", R"({"layer":"metal1","rects":[[0,0,1,1],[0,0,0.0012,0.5]]})");
  REQUIRE(r.ok());
  CHECK(r.value().is_error);
  CHECK(has_code(r.value(), codes::kOffGrid));
  CHECK(s.layout() == before);  // the first rectangle was not painted either
  CHECK(s.editor().undo.step_count() == steps);
}

TEST_CASE("Unknown layer refused", "[cap:agent-mcp-server][req:Argument units and coordinates]") {
  McpSession s;
  s.edit_new("t");
  const auto r = s.call("paint", R"({"layer":"nosuch","rects":[[0,0,1,1]]})");
  REQUIRE(r.ok());
  CHECK(r.value().is_error);
  CHECK(has_code(r.value(), codes::kUnknownLayer));
}

TEST_CASE("Edit not granted: the paint tool leaves the layout unchanged", "[cap:agent-mcp-server][req:Tool classes and allowlist]") {
  McpSession s;
  s.edit_new("t");
  const std::string before = s.layout();
  const auto r = s.call("paint", R"({"layer":"metal1","rects":[[0,0,1,1]]})", tools::Grant::read_only());
  REQUIRE(r.ok());
  CHECK(r.value().is_error);
  CHECK(has_code(r.value(), codes::kClassNotGranted));
  CHECK(s.layout() == before);
}

TEST_CASE("One call, one step (headless)", "[cap:agent-mcp-server][req:Edits are named undo steps]") {
  McpSession s;
  s.edit_new("t");
  const auto steps = s.editor().undo.step_count();
  (void)s.ok_call("paint", R"({"layer":"metal1","rects":[[0,0,1,1],[2,0,3,1],[4,0,5,1]]})");
  REQUIRE(s.editor().undo.step_count() == steps + 1);
  CHECK(s.editor().undo.step_label(s.editor().undo.step_count() - 1) == "MCP paint (test)");
  (void)s.ok_call("undo");
  CHECK(s.layout() == "cell t\n");
  (void)s.ok_call("redo");
  CHECK(s.layout().find("paint metal1 400 0 500 100") != std::string::npos);
}

TEST_CASE("Paint and erase accept at most 10,000 rectangles", "[cap:agent-mcp-server][req:MCP input limits]") {
  McpSession s;
  s.edit_new("t");
  (void)s.ok_call("paint", R"({"layer":"metal1","rects":)" + rects_json(10'000) + "}");
  const auto r = s.call("erase", R"({"rects":)" + rects_json(10'001) + "}");
  // Refused by the input schema's maxItems before the tool runs.
  if (r.ok()) {
    CHECK(r.value().is_error);
  }
  CHECK(s.layout() == "cell t\npaint metal1 0 0 10 10\n");
}

TEST_CASE("Edit tools work on the edit cell only", "[cap:agent-mcp-server][req:Errors and diagnostic codes]") {
  McpSession s;
  s.edit_new("t");
  const auto r = s.call("paint", R"({"cell":"u","layer":"metal1","rects":[[0,0,1,1]]})");
  REQUIRE(r.ok());
  CHECK(r.value().is_error);
  CHECK(has_code(r.value(), codes::kNoSuchCell));
}

TEST_CASE("Command failure is a tool error", "[cap:agent-mcp-server][req:Errors and diagnostic codes]") {
  McpSession s;
  const auto r = s.call("open_cell", R"({"cell":"nowhere"})");
  REQUIRE(r.ok());
  CHECK(r.value().is_error);
  CHECK(has_code(r.value(), codes::kCommandFailed));
  CHECK(r.value().diagnostics.size() >= 2);  // the load diagnostic follows
}

TEST_CASE("Prompting command: save_cell without overwrite", "[cap:agent-mcp-server][req:Tool registry shared with the layout agent]") {
  const bool compat = GENERATE(true, false);
  McpSession s{compat};
  s.edit_new("inv");
  s.ok("box values 0i 0i 100i 100i; paint metal1; save inv");
  const auto saved = s.files().read("inv.mag");
  REQUIRE(saved.ok());
  s.ok("box values 200i 0i 300i 100i; paint metal1");  // modified in the session

  const auto refused = s.call("save_cell", R"({"cell":"inv","path":"inv.mag"})");
  REQUIRE(refused.ok());
  CHECK(refused.value().is_error);
  CHECK(has_code(refused.value(), codes::kPromptRefused));
  CHECK(s.files().read("inv.mag").value() == saved.value());

  (void)s.ok_call("save_cell", R"({"cell":"inv","path":"inv.mag","overwrite":true})");
  CHECK(s.files().read("inv.mag").value() != saved.value());
}

TEST_CASE("save_cell overwrite answers save's question for another file",
          "[cap:agent-mcp-server][req:Tool registry shared with the layout agent]") {
  McpSession s;
  REQUIRE(s.files().write_atomic("other.mag", "magic\ntech mcptest\ntimestamp 0\n<< end >>\n").ok());
  s.edit_new("b");
  s.ok("box values 0i 0i 50i 50i; paint metal2");
  const auto refused = s.call("save_cell", R"({"path":"other.mag"})");
  REQUIRE(refused.ok());
  CHECK(has_code(refused.value(), codes::kPromptRefused));
  const auto r = s.ok_call("save_cell", R"({"path":"other.mag","overwrite":true})");
  CHECK(r.cells_changed.empty());
  CHECK(s.files().read("other.mag").value().find("metal2") != std::string::npos);
}

TEST_CASE("save_cell refuses paths outside the project", "[cap:agent-mcp-server][req:Path sandboxing]") {
  McpSession s;
  s.edit_new("t");
  for (const char* path : {"/etc/t.mag", "../t.mag", "lib/../../t.mag"}) {
    const auto r = s.call("save_cell", std::string{R"({"path":")"} + path + R"("})");
    REQUIRE(r.ok());
    INFO(path);
    CHECK(r.value().is_error);
    CHECK(has_code(r.value(), codes::kPathOutsideSandbox));
  }
}

TEST_CASE("save_cell asks the host's path check (links out of the project)",
          "[cap:agent-mcp-server][req:Path sandboxing]") {
  McpSession s;
  s.edit_new("t");
  std::string asked;
  tools::CallContext ctx = s.context();
  ctx.check_path = [&](std::string_view path, bool write) -> hefesto::diag::Status {
    asked = std::string{path} + (write ? " write" : " read");
    return hefesto::diag::make(codes::kPathOutsideSandbox, "out is a link out of the project");
  };
  auto args = hefesto::mcp::parse_json(R"({"path":"out/t"})");
  REQUIRE(args.ok());
  const auto r = s.tools().call("save_cell", args.value(), ctx);
  REQUIRE(r.ok());
  CHECK(r.value().is_error);
  CHECK(has_code(r.value(), codes::kPathOutsideSandbox));
  CHECK(asked == "out/t.mag write");
  CHECK_FALSE(s.files().exists("out/t.mag"));
}

TEST_CASE("label, port, copy, move and delete report the changed cell", "[cap:agent-mcp-server][req:Audit log and provenance]") {
  McpSession s;
  s.edit_new("t");
  (void)s.ok_call("paint", R"({"layer":"metal1","rects":[[0,0,1,1]]})");
  const auto l = s.ok_call("label", R"({"text":"A","rect":[0.5,0.5,0.5,0.5],"layer":"metal1"})");
  CHECK(l.cells_changed == std::vector<std::string>{"t"});
  const auto p = s.ok_call("port", R"({"label":"A","index":1,"direction":["n","s"],"use":"signal"})");
  CHECK(p.cells_changed == std::vector<std::string>{"t"});
  const auto label = s.editor().edit_cell->labels().front();
  CHECK(label.port_index == 1);
  (void)s.ok_call("copy", R"({"select":{"mode":"area","rect":[0,0,1,1]},"by":[2,0]})");
  (void)s.ok_call("select", R"({"mode":"clear"})");
  (void)s.ok_call("delete", R"({"select":{"mode":"area","rect":[2,0,3,1]}})");
  CHECK(s.layout().find("paint metal1 200 0 300 100") == std::string::npos);
  const auto both = s.call("move", R"({"select":{"mode":"current"},"by":[1,0],"to":[1,0]})");
  REQUIRE(both.ok());
  CHECK(both.value().is_error);
}
