// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The main window's MCP wiring end to end over the real endpoint and its
// socket (wiring_host.hpp; openspec/changes/m11-agent-mcp-server tasks
// 17.2-17.4, round 3; design D7, D12, D14, D15, D19): the command loop
// drains agent calls only between user commands, the status chip follows
// the endpoint, the Agent menu's actions open the screens, the approval
// card of each connection is answered inside the pumped frames ("User
// denies a paint", "Unattended card", "One call, one step" on the
// desktop), the MCP Activity panel shows the approval, a successful edit
// is highlighted, and the scratch review applies the agent's cells.
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/tools/grant.hpp"
#include "hefesto/shell/gui_script.hpp"
#include "hefesto/shell/mcp_activity_model.hpp"
#include "hefesto/shell/mcp_agent_menu.hpp"
#include "hefesto/shell/mcp_scratch_model.hpp"
#include "wiring_host.hpp"

namespace {

using namespace hefesto::shell::mcp;
using hefesto::shell::mcp::test::JsonValue;
using hefesto::shell::mcp::test::WiringHost;
using hefesto::mcp::tools::ToolClass;
namespace codes = hefesto::mcp::codes;
using namespace std::chrono_literals;

#define APPROVAL_TAGS "[cap:agent-mcp-server][req:Desktop approval and activity]"
#define ENDPOINT_TAGS "[cap:agent-mcp-server][req:Desktop endpoint]"
#define ORDERING_TAGS "[cap:agent-mcp-server][req:Call ordering and concurrency]"

const JsonValue kThreeRects = {{"layer", "metal1"}, {"rects", {{0, 0, 1, 1}, {2, 0, 3, 1}, {4, 0, 5, 1}}}};

bool has(const JsonValue& response, std::string_view code) {
  return hefesto::mcp::test::has_code(response, code);
}

bool is_error(const JsonValue& response) {
  return response.at("result").value("isError", false);
}

std::vector<ActivityRow> activity_rows(WiringHost& h) {
  McpActivityModel m;
  m.set_records(h.wiring().load_activity_records());
  return m.rows();
}

}  // namespace

TEST_CASE("the command loop drains agent calls only between user commands", ENDPOINT_TAGS) {
  WiringHost h;
  h.enable({}, false);  // read only
  auto c = h.client();
  REQUIRE(h.wait_clients(1));
  c->send({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"}, {"params", {{"name", "list_cells"}, {"arguments", JsonValue::object()}}}});
  for (int i = 0; i < 400 && h.wiring().endpoint().pending() == 0; ++i) std::this_thread::sleep_for(5ms);
  REQUIRE(h.wiring().endpoint().pending() == 1);
  // A user command runs: nothing is drained and the call waits.
  CHECK(h.wiring().drain(/*busy=*/true) == 0);
  CHECK_FALSE(c->response(1, 50ms));
  CHECK(h.wiring().endpoint().pending() == 1);
  // The waker asked the UI thread for a frame while the call was queued.
  for (int i = 0; i < 400 && h.wakes() == 0; ++i) std::this_thread::sleep_for(5ms);
  CHECK(h.wakes() > 0);
  // Between user commands: the call runs on this (the UI) thread.
  CHECK(h.wiring().drain(/*busy=*/false) == 1);
  const auto r = c->response(1);
  REQUIRE(r);
  CHECK_FALSE(is_error(*r));
  CHECK(h.wiring().endpoint().pending() == 0);
}

TEST_CASE("a frame pumped inside an agent call drains nothing", ENDPOINT_TAGS) {
  WiringHost h;
  h.enable({ToolClass::edit});
  auto c = h.client();
  auto other = h.client("other");
  REQUIRE(h.wait_clients(2));
  c->send({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"}, {"params", {{"name", "paint"}, {"arguments", kThreeRects}}}});
  for (int i = 0; i < 400 && h.wiring().endpoint().pending() < 1; ++i) std::this_thread::sleep_for(5ms);
  other->send({{"jsonrpc", "2.0"}, {"id", 7}, {"method", "tools/call"}, {"params", {{"name", "list_cells"}, {"arguments", JsonValue::object()}}}});
  for (int i = 0; i < 400 && h.wiring().endpoint().pending() < 2; ++i) std::this_thread::sleep_for(5ms);
  REQUIRE(h.wiring().endpoint().pending() == 2);
  std::vector<std::size_t> nested;
  bool read_ran_inside = false;
  h.on_pump([&] {
    nested.push_back(h.wiring().drain(false));  // the frame's own drain call
    CHECK(h.wiring().in_call());
    read_ran_inside = read_ran_inside || other->response(7, 1ms).has_value();
    (void)h.wiring().approvals().choose(ApprovalChoice::allow_once, h.clock().now());
  });
  const auto r = h.await(*c, 1);
  REQUIRE(r);
  CHECK_FALSE(is_error(*r));
  REQUIRE_FALSE(nested.empty());
  for (const std::size_t n : nested) CHECK(n == 0);
  CHECK_FALSE(read_ran_inside);
  CHECK(h.await(*other, 7));  // the read call runs in a later drain
}

// Q-AGENT-75: the command loop runs agent calls for at most the drain
// slice per frame (at least one call), so a burst keeps the frame time.
TEST_CASE("A burst of calls keeps the frame: the slice spreads them over frames", ORDERING_TAGS) {
  WiringHost h{0ms};  // a slice that ends after the first call
  h.enable({}, false);
  auto c = h.client();
  REQUIRE(h.wait_clients(1));
  for (int id = 1; id <= 3; ++id) {
    c->send({{"jsonrpc", "2.0"}, {"id", id}, {"method", "tools/call"},
             {"params", {{"name", "list_cells"}, {"arguments", JsonValue::object()}}}});
  }
  for (int i = 0; i < 400 && h.wiring().endpoint().pending() < 3; ++i) std::this_thread::sleep_for(5ms);
  REQUIRE(h.wiring().endpoint().pending() == 3);
  CHECK(h.wiring().drain(false) == 1);  // one frame: one call
  CHECK(h.wiring().endpoint().pending() == 2);
  CHECK(h.wiring().drain(false) == 1);
  CHECK(h.wiring().drain(false) == 1);
  CHECK(h.wiring().endpoint().pending() == 0);
  for (int id = 1; id <= 3; ++id) CHECK(c->response(id));
}

// Q-AGENT-75 (approved option 1, not option 2's one call per frame): every
// queued call that fits in the slice runs in the same frame.
TEST_CASE("A burst of calls keeps the frame: the calls that fit in the slice run in one frame", ORDERING_TAGS) {
  STATIC_REQUIRE(kDrainSlice == 4ms);
  WiringHost h{1s};  // a slice the three cheap calls fit in
  h.enable({}, false);
  auto c = h.client();
  REQUIRE(h.wait_clients(1));
  for (int id = 1; id <= 3; ++id) {
    c->send({{"jsonrpc", "2.0"}, {"id", id}, {"method", "tools/call"},
             {"params", {{"name", "list_cells"}, {"arguments", JsonValue::object()}}}});
  }
  for (int i = 0; i < 400 && h.wiring().endpoint().pending() < 3; ++i) std::this_thread::sleep_for(5ms);
  REQUIRE(h.wiring().endpoint().pending() == 3);
  CHECK(h.wiring().drain(false) == 3);  // one frame: the whole burst
  CHECK(h.wiring().endpoint().pending() == 0);
  for (int id = 1; id <= 3; ++id) CHECK(c->response(id));
}

// A frame drawn while a user command runs drains nothing; the waker asks
// for another frame, so the queued call does not wait for unrelated input.
TEST_CASE("a call queued behind a user command is woken again after the busy frame", ENDPOINT_TAGS) {
  WiringHost h;
  h.enable({}, false);
  auto c = h.client();
  REQUIRE(h.wait_clients(1));
  c->send({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"},
           {"params", {{"name", "list_cells"}, {"arguments", JsonValue::object()}}}});
  for (int i = 0; i < 400 && h.wakes() == 0; ++i) std::this_thread::sleep_for(5ms);
  REQUIRE(h.wakes() > 0);  // the frame the waker asked for ...
  const int before = h.wakes();
  CHECK(h.wiring().drain(/*busy=*/true) == 0);  // ... is drawn while a user command runs
  for (int i = 0; i < 400 && h.wakes() == before; ++i) std::this_thread::sleep_for(5ms);
  CHECK(h.wakes() > before);  // the waker asks for the next frame
  CHECK(h.wiring().drain(false) == 1);
  CHECK(c->response(1));
}

// The waker polls only while the endpoint listens: with MCP off (the
// default) a desktop session has no thread waking every poll.
TEST_CASE("the waker does not poll while the server is off", ENDPOINT_TAGS) {
  WiringHost h;
  std::this_thread::sleep_for(50ms);  // 25 polls of the old always-on waker
  CHECK(h.wiring().waker_polls() == 0);
  h.enable({}, false);
  for (int i = 0; i < 400 && h.wiring().waker_polls() == 0; ++i) std::this_thread::sleep_for(5ms);
  CHECK(h.wiring().waker_polls() > 0);
  h.sheet().set(SheetToggle::enabled, false);
  REQUIRE(h.sheet().apply().ok());
  REQUIRE_FALSE(h.wiring().snapshot().enabled);
  std::this_thread::sleep_for(10ms);  // a poll that had started ends
  const std::uint64_t settled = h.wiring().waker_polls();
  std::this_thread::sleep_for(50ms);
  CHECK(h.wiring().waker_polls() == settled);
}

// Q-AGENT-74: while an approval card waits, the frames are drawn with the
// layout's input blocked, so no user command starts inside the agent's call.
TEST_CASE("User input while a card waits starts no command", APPROVAL_TAGS) {
  WiringHost h;
  h.enable({ToolClass::edit});
  auto c = h.client();
  REQUIRE(h.wait_clients(1));
  bool blocked_in_every_frame = true;
  bool user_command_refused = true;
  h.on_pump([&] {
    blocked_in_every_frame = blocked_in_every_frame && hefesto::shell::ScriptInputBlock::active();
    const auto typed = hefesto::shell::run_gui_script(h.session().editor(), h.session().dispatcher(), "set ::ran 1");
    user_command_refused = user_command_refused && !typed.ok() && !typed.diagnostics.empty() &&
                           typed.diagnostics.front().code == "SCRIPT-TCL-004";
    (void)h.wiring().approvals().choose(ApprovalChoice::allow_once, h.clock().now());
  });
  const auto r = h.call(*c, 1, "paint", kThreeRects);
  REQUIRE(r);
  CHECK_FALSE(is_error(*r));
  REQUIRE(h.frames() > 0);
  CHECK(blocked_in_every_frame);
  CHECK(user_command_refused);
  CHECK_FALSE(hefesto::shell::ScriptInputBlock::active());  // input is back once the call ends
}

TEST_CASE("the status chip follows the endpoint state", APPROVAL_TAGS) {
  WiringHost h;
  CHECK(h.wiring().status_chip().text == "MCP off");
  h.enable({ToolClass::edit});
  CHECK(h.wiring().status_chip().text == "MCP listening");
  auto c = h.client();
  REQUIRE(h.wait_clients(1));
  CHECK(h.wiring().status_chip().text == "MCP listening · 1 client");
  std::string while_waiting;
  h.on_pump([&] {
    while_waiting = h.wiring().status_chip().text;
    (void)h.wiring().approvals().choose(ApprovalChoice::deny, h.clock().now());
  });
  REQUIRE(h.call(*c, 1, "paint", kThreeRects));
  CHECK(while_waiting == "MCP waiting for approval · 1 client");
  CHECK(h.wiring().status_chip().kind == hefesto::shell::StatusKind::success);
  c.reset();
  REQUIRE(h.wait_clients(0));
  CHECK(h.wiring().status_chip().text == "MCP listening");
  h.sheet().set(SheetToggle::enabled, false);
  REQUIRE(h.sheet().apply().ok());
  CHECK(h.wiring().status_chip().text == "MCP off");
}

TEST_CASE("Agent menu while the server is off: the wired items open the screens and answer the state", APPROVAL_TAGS) {
  WiringHost h;
  REQUIRE_FALSE(register_agent_commands(h.session().commands()).has_value());
  const auto sheet = h.session().run(std::string{kMcpServerScript});
  REQUIRE(sheet.ok());
  CHECK(sheet.value.to_string() == "MCP Server sheet opened; MCP server: off");
  CHECK(h.sheets() == 1);
  CHECK(h.session().run(std::string{kMcpActivityScript}).ok());
  CHECK(h.panels() == 1);
  CHECK_FALSE(h.wiring().endpoint().enabled());  // no socket was opened
  CHECK(h.wiring().snapshot().socket_path.empty());
}

TEST_CASE("User denies a paint on the wired desktop: MCP-TOOL-005, layout unchanged, listed as denied", APPROVAL_TAGS) {
  WiringHost h;
  h.enable({ToolClass::edit});
  auto c = h.client();
  const std::string before = h.session().layout();
  std::optional<ApprovalCardView> card;
  h.on_pump([&] {
    card = h.wiring().approvals().view(h.clock().now());
    (void)h.wiring().approvals().choose(ApprovalChoice::deny, h.clock().now());
  });
  const auto r = h.call(*c, 1, "paint", kThreeRects);
  REQUIRE(r);
  CHECK(is_error(*r));
  CHECK(has(*r, codes::kDenied));
  CHECK(h.session().layout() == before);
  REQUIRE(card);  // shown in the first pumped frame
  CHECK(card->title == "claude-code wants to paint");
  CHECK(h.frames() == 1);
  const auto rows = activity_rows(h);
  REQUIRE_FALSE(rows.empty());
  CHECK(rows[0].tool == "paint");
  CHECK(rows[0].approval == "denied");
  CHECK_FALSE(h.wiring().highlight().active(h.clock().now()));  // nothing was edited
}

TEST_CASE("Unattended card on the wired desktop: MCP-TOOL-006 and the card closes", APPROVAL_TAGS) {
  WiringHost h;
  h.enable({ToolClass::edit});
  auto c = h.client();
  h.on_pump([&] { h.clock().advance(1s); });  // nobody answers
  const auto r = h.call(*c, 1, "paint", kThreeRects);
  REQUIRE(r);
  CHECK(has(*r, codes::kApprovalTimeout));
  CHECK(h.frames() >= 120);
  CHECK_FALSE(h.wiring().approvals().view(h.clock().now()).has_value());
  CHECK(activity_rows(h).at(0).approval == "timed out");
}

TEST_CASE("One call, one step on the wired desktop; the touched region is highlighted for 2 s",
          "[cap:agent-mcp-server][req:Edits are named undo steps]" APPROVAL_TAGS) {
  WiringHost h;
  h.enable({ToolClass::edit});
  auto c = h.client();
  h.on_pump([&] { (void)h.wiring().approvals().choose(ApprovalChoice::allow_once, h.clock().now()); });
  const std::size_t steps = h.session().editor().undo.step_count();
  const auto r = h.call(*c, 1, "paint", kThreeRects);
  REQUIRE(r);
  CHECK_FALSE(is_error(*r));
  auto& undo = h.session().editor().undo;
  REQUIRE(undo.step_count() == steps + 1);
  CHECK(undo.step_label(undo.step_count() - 1) == "MCP paint (claude-code)");
  CHECK(activity_rows(h).at(0).approval == "allowed once");
  CHECK(h.wiring().highlight().active(h.clock().now()));
  h.clock().advance(2s);
  CHECK_FALSE(h.wiring().highlight().active(h.clock().now()));
  h.session().ok("undo");
  CHECK(h.session().layout().find("metal1") == std::string::npos);
}

TEST_CASE("Allow for this connection on the wired desktop: later calls of the tool run without a card", APPROVAL_TAGS) {
  WiringHost h;
  h.enable({ToolClass::edit});
  auto c = h.client();
  h.on_pump([&] { (void)h.wiring().approvals().choose(ApprovalChoice::allow_for_connection, h.clock().now()); });
  REQUIRE(h.call(*c, 1, "paint", kThreeRects));
  REQUIRE(h.frames() == 1);
  const auto again = h.call(*c, 2, "paint", kThreeRects);
  REQUIRE(again);
  CHECK_FALSE(is_error(*again));
  CHECK(h.frames() == 1);  // no second card
  const auto rows = activity_rows(h);
  REQUIRE(rows.size() >= 2);
  CHECK(rows[0].approval == "allowed for this connection");
}

TEST_CASE("Approve without asking on the wired desktop: no card, listed as without asking", APPROVAL_TAGS) {
  WiringHost h;
  h.enable({ToolClass::edit}, /*approve_without_asking=*/true);
  auto c = h.client();
  const auto r = h.call(*c, 1, "paint", kThreeRects);
  REQUIRE(r);
  CHECK_FALSE(is_error(*r));
  REQUIRE(h.call(*c, 2, "list_cells", JsonValue::object()));
  CHECK(h.frames() == 0);
  const auto rows = activity_rows(h);
  REQUIRE(rows.size() == 2);
  CHECK(rows[0].approval == "not asked");  // the read call, newest first
  CHECK(rows[1].approval == "without asking");
}

TEST_CASE("Highlight of a large edit on the wired desktop: one bounding box", APPROVAL_TAGS) {
  WiringHost h;
  h.enable({ToolClass::edit}, /*approve_without_asking=*/true);
  auto c = h.client();
  JsonValue rects = JsonValue::array();
  for (int i = 0; i < 300; ++i) rects.push_back({i, 0, i + 0.5, 1});
  const auto r = h.call(*c, 1, "paint", {{"layer", "metal1"}, {"rects", rects}});
  REQUIRE(r);
  REQUIRE_FALSE(is_error(*r));
  hefesto::render::Camera camera;
  camera.set_viewport(800, 600);
  CHECK(h.wiring().highlight().pixels(camera, 1.0, h.clock().now()).size() == 1);
}

TEST_CASE("scratch review on the wired desktop: Apply copies the agent's cells as one undo step",
          "[cap:agent-mcp-server][req:Scratch-session isolation]") {
  WiringHost h;
  h.enable({ToolClass::edit}, /*approve_without_asking=*/true, /*scratch=*/true);
  auto c = h.client();
  REQUIRE(h.wait_clients(1));
  const std::string before = h.session().layout();
  REQUIRE(h.call(*c, 1, "open_cell", {{"cell", "top"}}));
  const auto r = h.call(*c, 2, "paint", {{"layer", "metal1"}, {"rects", {{0, 0, 1, 1}}}});
  REQUIRE(r);
  REQUIRE_FALSE(is_error(*r));
  CHECK(h.session().layout() == before);  // the user's cells are untouched
  const McpEndpointSnapshot s = h.wiring().snapshot();
  REQUIRE(s.clients.size() == 1);
  CHECK(s.clients[0].scratch);
  auto port = h.wiring().scratch_port(s.clients[0].connection_id, "claude-code");
  REQUIRE(port);
  McpScratchModel review{port.get(), 0.01};
  review.refresh();
  const ScratchReviewView v = review.view();
  REQUIRE(v.rows.size() == 1);
  CHECK(v.rows[0].name == "top");
  const std::size_t steps = h.session().editor().undo.step_count();
  REQUIRE(review.apply().ok());
  CHECK(h.session().layout() != before);
  CHECK(h.session().editor().undo.step_count() == steps + 1);
  h.session().ok("undo");
  CHECK(h.session().layout() == before);
  CHECK(h.wiring().scratch_port("not-a-connection", "x") == nullptr);
}

TEST_CASE("internal units per µm from the status bar's unit scale", APPROVAL_TAGS) {
  CHECK(internal_units_per_micron(hefesto::shell::UnitScale{1, 1, 0.01}) == 100.0);
  CHECK(internal_units_per_micron(hefesto::shell::UnitScale{2, 1, 0.005}) == 400.0);
  CHECK(internal_units_per_micron(hefesto::shell::UnitScale{1, 1, std::nullopt}) == 1.0);
}
