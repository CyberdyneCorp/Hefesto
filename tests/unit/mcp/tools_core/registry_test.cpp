// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The tool registry and its call path (m11-agent-mcp-server tasks.md 4.3;
// design D8; Q-AGENT-12, -13, -16, -18, -21).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "../../undo/undo_fixture.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/server/approver.hpp"
#include "hefesto/mcp/server/audit_sink.hpp"
#include "hefesto/mcp/tools/registry.hpp"
#include "hefesto/mcp/tools/tcl_result_text.hpp"
#include "hefesto/mcp/tools/undo_step.hpp"
#include "server/server_fixture.hpp"

using namespace hefesto;
using namespace hefesto::mcp;

namespace {

#define REGISTRY_TAGS "[cap:agent-mcp-server][req:Tool registry shared with the layout agent]"
#define UNDO_TAGS "[cap:agent-mcp-server][req:Edits are named undo steps]"

tools::ToolResult nothing(tools::CallContext&, const Json&) {
  return tools::ToolResult::ok("");
}

std::string first_code(const tools::ToolResult& r) {
  return r.diagnostics.empty() ? std::string{} : r.diagnostics.front().code;
}

class FixedApprover final : public Approver {
 public:
  explicit FixedApprover(Decision d) : decision_(d) {}
  Decision ask(const ApprovalRequest& request, std::chrono::seconds timeout) override {
    asked.push_back(request.tool);
    CHECK(timeout == std::chrono::seconds(120));
    return decision_;
  }
  std::vector<std::string> asked;

 private:
  Decision decision_;
};

// A session with the db and undo commands, a registry with a `paint` edit
// tool that paints each rectangle of its `n` argument on metal1.
struct EditSession {
  db::test::MtTech mt = *db::test::build_mt();
  undo::test::UndoSession s{mt};
  tools::Registry registry;
  std::function<void(tools::CallContext&, int)> between;  // runs after each rectangle

  EditSession() {
    Json properties = Json::object();
    properties["n"] = Json{{"type", "integer"}, {"minimum", 1}, {"maximum", 10}};
    REQUIRE(registry
                .add(test::descriptor("paint", tools::ToolClass::edit, test::object_schema(properties)),
                     [this](tools::CallContext& c, const Json& args) {
                       tools::ToolResult result = tools::ToolResult::ok("");
                       for (int i = 0; i < args.value("n", 1); ++i) {
                         c.editor->box = db::Rect{i * 10, 0, i * 10 + 4, 4};
                         const cmd::CommandResult painted = c.run("paint", {"metal1"});
                         if (!painted.ok()) {
                           break;
                         }
                         result.content[0].text = tools::tcl_result_text(painted.value);
                         if (between) {
                           between(c, i);
                         }
                       }
                       result.cells_changed = {"top"};
                       return result;
                     })
                .ok());
  }

  tools::CallContext context(CancelSignal& cancel) {
    tools::CallContext c;
    c.dispatcher = s.dispatcher.get();
    c.editor = &s.editor;
    c.grant = tools::Grant::all();
    c.cancel = &cancel;
    c.client = "claude-code";
    return c;
  }
};

}  // namespace

TEST_CASE("No script path can be registered", REGISTRY_TAGS) {
  tools::Registry registry;
  for (const char* name : {"eval", "tcl", "tcl_eval", "run_command", "exec", "script", "shell", "source"}) {
    INFO(name);
    const diag::Status added = registry.add(test::descriptor(name, tools::ToolClass::run), nothing);
    REQUIRE_FALSE(added.ok());
    CHECK(added.error().code == codes::kCommandRefused);
  }
  for (const char* command : {"eval", "uplevel", "interp", "source", "shell", "quit", "magic::eval", "pdk"}) {
    INFO(command);
    tools::ToolDescriptor d = test::descriptor("wrapper", tools::ToolClass::read);
    d.commands = {"box", command};
    CHECK_FALSE(registry.add(d, nothing).ok());
  }
  CHECK(registry.all().empty());
  CHECK_FALSE(registry.add(test::descriptor("Bad-Name", tools::ToolClass::read), nothing).ok());
  REQUIRE(registry.add(test::descriptor("ok_tool", tools::ToolClass::read), nothing).ok());
  CHECK_FALSE(registry.add(test::descriptor("ok_tool", tools::ToolClass::read), nothing).ok());  // duplicate
  // Magic's cell-loading `load` is a layout command, not Tcl's library load.
  tools::ToolDescriptor loads = test::descriptor("loads_cell", tools::ToolClass::edit);
  loads.commands = {"load"};
  CHECK(registry.add(loads, nothing).ok());
}

TEST_CASE("Schemas outside the subset are refused at registration",
          "[cap:agent-mcp-server][req:Tool registry shared with the layout agent][req:MCP input limits]") {
  tools::Registry registry;
  Json open = test::object_schema();
  open.erase("additionalProperties");
  CHECK_FALSE(registry.add(test::descriptor("a", tools::ToolClass::read, open), nothing).ok());
  Json unbounded = test::object_schema(Json{{"s", Json{{"type", "string"}}}});
  CHECK_FALSE(registry.add(test::descriptor("b", tools::ToolClass::read, unbounded), nothing).ok());
  Json regex = test::object_schema(Json{{"s", Json{{"type", "string"}, {"maxLength", 8}, {"pattern", "^a.*$"}}}});
  CHECK_FALSE(registry.add(test::descriptor("c", tools::ToolClass::read, regex), nothing).ok());
  REQUIRE(registry.add(test::descriptor("d", tools::ToolClass::read), nothing).ok());
  CHECK(registry.self_check().ok());
}

TEST_CASE("Digital tool absent without the digital flow", REGISTRY_TAGS) {
  tools::Registry registry;
  tools::ToolDescriptor place = test::descriptor("place_block", tools::ToolClass::edit);
  place.commands = {"block"};
  REQUIRE(registry.add(place, nothing).ok());
  REQUIRE(registry.add(test::descriptor("session_info", tools::ToolClass::read), nothing).ok());
  cmd::CommandRegistry commands;
  auto names = [&] {
    std::vector<std::string> out;
    for (const tools::ToolDescriptor* d : registry.listed(commands, tools::Grant::all())) {
      out.push_back(d->name);
    }
    return out;
  };
  CHECK(names() == std::vector<std::string>{"session_info"});
  REQUIRE_FALSE(commands.add(cmd::CommandSpec{"block", "block place", "test", [](cmd::CommandContext&,
                                                                               const cmd::Invocation&) {
    return cmd::CommandResult::success();
  }}));
  CHECK(names() == std::vector<std::string>{"place_block", "session_info"});
}

TEST_CASE("Tool list of a grant", "[cap:agent-mcp-server][req:Tool classes and allowlist]") {
  tools::Registry registry;
  REQUIRE(registry.add(test::descriptor("r", tools::ToolClass::read), nothing).ok());
  REQUIRE(registry.add(test::descriptor("e", tools::ToolClass::edit), nothing).ok());
  REQUIRE(registry.add(test::descriptor("x", tools::ToolClass::run), nothing).ok());
  CHECK(registry.listed(tools::Grant::read_only()).size() == 1);
  tools::Grant grant = tools::Grant::all();
  grant.denied_tools.insert("e");
  const auto listed = registry.listed(grant);
  REQUIRE(listed.size() == 2);
  CHECK(listed[0]->name == "r");
  CHECK(listed[1]->name == "x");
  CHECK(tools::grant_text(grant) == "read,edit,run");
  CHECK(tools::parse_class("edit") == tools::ToolClass::edit);
  CHECK_FALSE(tools::parse_class("write").has_value());
  const Json described = tools::Registry::describe(*registry.find("e"));
  CHECK(described["annotations"]["readOnlyHint"] == false);
  CHECK(described["annotations"]["openWorldHint"] == false);
}

TEST_CASE("Approval, audit and denied tools on the call path",
          "[cap:agent-mcp-server][req:Tool classes and allowlist][req:Audit log and provenance]") {
  tools::Registry registry;
  REQUIRE(registry.add(test::descriptor("r", tools::ToolClass::read), nothing).ok());
  REQUIRE(registry.add(test::descriptor("e", tools::ToolClass::edit), nothing).ok());
  CancelSignal cancel;
  MemoryAuditSink audit;
  FixedApprover deny{Decision::deny};
  tools::CallContext c;
  c.grant = tools::Grant::all();
  c.cancel = &cancel;
  c.audit = &audit;
  c.approver = &deny;
  CHECK(first_code(registry.call("e", Json::object(), c).value()) == codes::kDenied);
  CHECK_FALSE(registry.call("r", Json::object(), c).value().is_error);  // read tools are never asked
  CHECK(deny.asked == std::vector<std::string>{"e"});
  FixedApprover late{Decision::timeout};
  c.approver = &late;
  CHECK(first_code(registry.call("e", Json::object(), c).value()) == codes::kApprovalTimeout);
  c.approver = nullptr;
  c.grant.denied_tools.insert("e");
  CHECK(first_code(registry.call("e", Json::object(), c).value()) == codes::kClassNotGranted);
  c.grant.denied_tools.clear();
  audit.fail_from_now();
  CHECK(first_code(registry.call("e", Json::object(), c).value()) == codes::kAuditNotWritable);
  CHECK_FALSE(registry.call("r", Json::object(), c).value().is_error);
  CHECK(audit.records().size() == 4);
  CHECK(audit.records()[0].outcome == "error");
  CHECK(audit.records()[1].outcome == "ok");
}

TEST_CASE("Tcl result text", "[cap:agent-mcp-server][req:Tool results equal script results]") {
  using cmd::Value;
  CHECK(tools::tcl_result_text(Value{}).empty());
  CHECK(tools::tcl_result_text(Value{"a b"}) == "a b");
  CHECK(tools::tcl_result_text(Value{42}) == "42");
  CHECK(tools::tcl_result_text(Value{0.5}) == "0.5");
  CHECK(tools::tcl_result_text(Value{1e20}) == "1e+20");
  CHECK(tools::tcl_result_text(Value{Value::List{Value{"a b"}, Value{"c"}, Value{""}}}) == "{a b} c {}");
  CHECK(tools::tcl_result_text(Value{Value::List{Value{Value::List{Value{1}, Value{2}}}, Value{"x{"}}}) ==
        "{1 2} x\\{");
}

TEST_CASE("One call, one step", UNDO_TAGS) {
  EditSession e;
  CancelSignal cancel;
  tools::CallContext c = e.context(cancel);
  const std::size_t before = e.s.editor.undo.step_count();
  std::vector<std::string> provenance;
  c.provenance = [&](tools::CallContext&, const std::vector<std::string>& cells) { provenance = cells; };
  const auto result = e.registry.call("paint", test::parse(R"({"n":3})"), c);
  REQUIRE(result.ok());
  CHECK_FALSE(result.value().is_error);
  CHECK(e.s.rects(e.mt.metal1).size() == 3);
  REQUIRE(e.s.editor.undo.step_count() == before + 1);
  CHECK(e.s.editor.undo.step_label(e.s.editor.undo.step_count() - 1) == "MCP paint (claude-code)");
  CHECK(provenance == std::vector<std::string>{"top"});
  e.s.ok("undo");
  CHECK(e.s.rects(e.mt.metal1).empty());
}

TEST_CASE("Cancelled edit is rolled back", "[cap:agent-mcp-server][req:Cancellation, time limits and progress]") {
  EditSession e;
  e.s.paint("metal1", 100, 100, 104, 104);  // an earlier user step, kept
  CancelSignal cancel{&ui::state(e.s.editor).interrupt_pending};
  tools::CallContext c = e.context(cancel);
  e.between = [&](tools::CallContext&, int i) {
    if (i == 1) {
      cancel.request(StopReason::cancelled);
    }
  };
  const std::size_t position = e.s.editor.undo.position();
  const auto result = e.registry.call("paint", test::parse(R"({"n":5})"), c);
  REQUIRE(result.ok());
  CHECK(result.value().is_error);
  CHECK(first_code(result.value()) == codes::kCancelled);
  CHECK(e.s.rects(e.mt.metal1) == std::vector<db::Rect>{{100, 100, 104, 104}});
  CHECK(e.s.editor.undo.position() == position);  // no done step for the call
  CHECK(e.s.editor.undo.step_count() == position);  // and none kept for redo
  CHECK_FALSE(ui::state(e.s.editor).interrupt_pending.load());
  e.s.ok("undo");  // the user's own step is still there
  CHECK(e.s.rects(e.mt.metal1).empty());
}

TEST_CASE("An edit past its deadline is rolled back", "[cap:agent-mcp-server][req:Cancellation, time limits and progress]") {
  EditSession e;
  FakeClock clock;
  CancelSignal cancel;
  tools::CallContext c = e.context(cancel);
  c.clock = &clock;
  e.between = [&](tools::CallContext&, int) { clock.advance(std::chrono::seconds(20)); };
  const auto result = e.registry.call("paint", test::parse(R"({"n":5})"), c);
  REQUIRE(result.ok());
  CHECK(first_code(result.value()) == codes::kTimeLimit);
  CHECK(e.s.rects(e.mt.metal1).empty());
}

TEST_CASE("Run with undo step without an editor", UNDO_TAGS) {
  CancelSignal cancel;
  tools::CallContext c;
  c.cancel = &cancel;
  const auto ok = tools::run_with_undo_step(c, "x", [] { return tools::ToolResult::ok("done"); });
  CHECK(ok.content[0].text == "done");
  CHECK(cancel.committed());  // a signal belongs to one call: the next gets its own
  CancelSignal second;
  c.cancel = &second;
  second.request(StopReason::cancelled);
  const auto stopped = tools::run_with_undo_step(c, "x", [] { return tools::ToolResult::ok("done"); });
  CHECK(first_code(stopped) == codes::kCancelled);
  CHECK(tools::undo_step_name("paint", "") == "MCP paint (client)");
  CHECK(c.run("paint").diagnostics.front().code == codes::kCancelled);
}

TEST_CASE("Tool results as CallToolResult", "[cap:agent-mcp-server][req:Errors and diagnostic codes]") {
  tools::ToolResult r = tools::ToolResult::error(diag::make(codes::kNoSuchCell, "No cell named \"x\"."),
                                                 {diag::make("CELL-READ-001", "cannot read", diag::LayoutLocation{"t", 1, 2})});
  r.content.push_back(tools::Content::make_image("\x89PNG", "image/png"));
  r.content.push_back(tools::Content::make_link("hefesto://cells", "cells", "application/json"));
  const Json j = tools::to_json(r);
  CHECK(j["isError"] == true);
  CHECK(j["content"][0]["text"] == "MCP-TOOL-010: No cell named \"x\".");
  CHECK(j["content"][1]["type"] == "image");
  CHECK(j["content"][1]["data"] == "iVBORw==");
  CHECK(j["content"][2]["type"] == "resource_link");
  CHECK(j["structuredContent"]["diagnostics"].size() == 2);
  CHECK(j["structuredContent"]["diagnostics"][1]["location"] == Json{{"cell", "t"}, {"x", 1}, {"y", 2}});
}

#define LIMIT_TAGS "[cap:agent-mcp-server][req:MCP input limits]"

TEST_CASE("UTF-8 prefixes never end inside a sequence", LIMIT_TAGS) {
  const std::string text = "a\xC3\xA9" "b\xE2\x82\xAC";  // a é b €
  CHECK(tools::utf8_prefix(text, 100) == text.size());
  CHECK(tools::utf8_prefix(text, 1) == 1);
  CHECK(tools::utf8_prefix(text, 2) == 1);  // inside é
  CHECK(tools::utf8_prefix(text, 3) == 3);
  CHECK(tools::utf8_prefix(text, 5) == 4);  // inside €
  CHECK(tools::utf8_prefix(text, 6) == 4);
}

TEST_CASE("Result text over the limit", LIMIT_TAGS) {
  // Regression: the 8 MiB result-text limit was only advertised; nothing
  // cut a result.
  tools::Registry registry;
  REQUIRE(registry
              .add(test::descriptor("big", tools::ToolClass::read),
                   [](tools::CallContext&, const Json&) {
                     tools::ToolResult r = tools::ToolResult::ok(std::string(10, 'x') + "\xE2\x82\xAC" + "tail");
                     r.structured = Json{{"output", std::string(64, 'y')}};
                     r.rest_uri = "hefesto://drc/top";
                     return r;
                   })
              .ok());
  REQUIRE(registry.add(test::descriptor("small", tools::ToolClass::read), nothing).ok());
  Limits limits;
  limits.max_result_text = 12;
  tools::CallContext c;
  c.grant = tools::Grant::all();
  c.limits = &limits;
  const auto result = registry.call("big", Json::object(), c);
  REQUIRE(result.ok());
  const tools::ToolResult& r = result.value();
  CHECK_FALSE(r.is_error);
  CHECK(r.content.front().text == std::string(10, 'x'));  // cut before the euro sign
  CHECK(r.structured.empty());                            // longer than the limit: left out
  REQUIRE(r.diagnostics.size() == 2);
  CHECK(r.diagnostics[0].code == codes::kResultCut);
  CHECK(r.diagnostics[0].severity == diag::Severity::warning);
  CHECK(r.diagnostics[1].code == codes::kResultCut);
  REQUIRE(r.content.size() == 2);
  CHECK(r.content.back().kind == tools::Content::Kind::resource_link);
  CHECK(r.content.back().uri == "hefesto://drc/top");
  CHECK(tools::to_json(r)["content"][1]["uri"] == "hefesto://drc/top");

  const auto small = registry.call("small", Json::object(), c);
  REQUIRE(small.ok());
  CHECK(small.value().diagnostics.empty());
  CHECK(small.value().content.size() == 1);
}
