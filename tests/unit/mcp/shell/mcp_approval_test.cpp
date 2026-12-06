// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The approval card's model and the desktop approver (board
// AgentMCP.dc.html pin 5; capability agent-mcp-server "Desktop approval and
// activity"; Q-AGENT-19; design D12, D20).
// Owner: SHELL (openspec/changes/m11-agent-mcp-server task 17.3).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/server/audit_sink.hpp"
#include "hefesto/shell/mcp_approval_model.hpp"
#include "hefesto/shell/mcp_desktop_approver.hpp"

namespace {

using namespace hefesto::shell::mcp;
using hefesto::mcp::ApprovalRequest;
using hefesto::mcp::Decision;
using hefesto::mcp::Json;
using hefesto::mcp::tools::ToolClass;
using namespace std::chrono_literals;

/// A clock tests move from any thread.
class TestClock final : public hefesto::mcp::Clock {
 public:
  [[nodiscard]] time_point now() const override { return time_point{} + std::chrono::nanoseconds{ns_.load()}; }
  void advance(std::chrono::nanoseconds by) { ns_ += by.count(); }

 private:
  std::atomic<long long> ns_{1'000'000'000};
};

Json args(std::string_view text) {
  auto parsed = hefesto::mcp::parse_json(text);
  REQUIRE(parsed.ok());
  return parsed.value();
}

ApprovalRequest paint_request() {
  return ApprovalRequest{"claude-code", "paint", ToolClass::edit,
                         args(R"({"cell":"inv","layer":"metal1","rects":[[0,0,1.5,1],[0.5,0.25,1,2.72],[0,0,0.1,0.1]]})")};
}

}  // namespace

TEST_CASE("approval summary names cell, layers, counts and region in µm",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  CHECK(approval_summary("paint", paint_request().arguments) ==
        "cell inv · metal1 · 3 rectangles in (0, 0)–(1.5, 2.72) µm");
  CHECK(approval_summary("erase", args(R"({"layers":["metal1","metal2"],"rects":[["1um","2um","3um","4um"]]})")) ==
        "metal1, metal2 · 1 rectangle");
  CHECK(approval_summary("drc_check", args(R"({"cell":"top","region":[0,0,10,10]})")) ==
        "cell top · region (0, 0)–(10, 10) µm");
  CHECK(approval_summary("place_instance", args(R"({"cell":"top","child":"inv","at":[1.25,"3um"]})")) ==
        "cell top · child inv · at (1.25, 3um)");
  CHECK(approval_summary("undo", args(R"({"steps":2})")) == "2 steps");
  CHECK(approval_summary("extract", args("{}")) == "extract (no arguments)");
  const std::string long_text(500, 'x');
  CHECK(approval_summary("label", Json{{"text", long_text}}).size() <= 160);
}

TEST_CASE("countdown text", "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  CHECK(countdown_text(120s) == "2:00");
  CHECK(countdown_text(114s) == "1:54");
  CHECK(countdown_text(9s) == "0:09");
  CHECK(countdown_text(-3s) == "0:00");
}

TEST_CASE("card in front: title, class, countdown from the front, queued calls",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  McpApprovalModel model;
  TestClock clock;
  CHECK_FALSE(model.view(clock.now()).has_value());
  const auto first = model.post("c1", paint_request(), clock.now());
  REQUIRE_FALSE(first.immediate);
  clock.advance(6s);
  const auto second = model.post("c2", ApprovalRequest{"codex", "drc_check", ToolClass::run, args("{}")}, clock.now());
  const auto third = model.post("c1", paint_request(), clock.now());
  auto v = model.view(clock.now());
  REQUIRE(v);
  CHECK(v->title == "claude-code wants to paint");
  CHECK(v->class_text == "edit");
  CHECK(v->countdown == "1:54");
  CHECK(v->countdown_kind == hefesto::shell::StatusKind::info);
  CHECK(v->waiting == 2);
  CHECK(v->waiting_text == "+2 waiting");
  CHECK(v->actions == std::vector<std::string>{"Allow once", "Allow for this connection", "Deny"});
  CHECK(v->accessible.find("Denied in 1:54") != std::string::npos);

  clock.advance(105s);  // 9 s left
  CHECK(model.view(clock.now())->countdown_kind == hefesto::shell::StatusKind::warning);
  REQUIRE(model.choose(ApprovalChoice::allow_once, clock.now()));
  CHECK(model.result(first.ticket) == ApprovalLabel::allowed_once);
  CHECK_FALSE(model.result(first.ticket).has_value());  // read once
  v = model.view(clock.now());
  REQUIRE(v);
  CHECK(v->title == "codex wants to drc_check");
  CHECK(v->class_text == "run");
  CHECK(v->countdown == "2:00");  // its countdown starts when it reaches the front
  REQUIRE(model.choose(ApprovalChoice::deny, clock.now()));
  CHECK(model.result(second.ticket) == ApprovalLabel::denied);
  CHECK(model.pending() == 1);
  CHECK(model.result(third.ticket) == std::nullopt);
}

TEST_CASE("Unattended card: 120 s without an answer times out and the card closes",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  McpApprovalModel model;
  TestClock clock;
  const auto a = model.post("c1", paint_request(), clock.now());
  const auto b = model.post("c1", paint_request(), clock.now());
  clock.advance(119s);
  CHECK(model.expire(clock.now()) == 0);
  clock.advance(1s);
  CHECK(model.expire(clock.now()) == 1);
  CHECK(model.result(a.ticket) == ApprovalLabel::timed_out);
  CHECK(decision_of(ApprovalLabel::timed_out) == Decision::timeout);
  // The next card's 120 s start when the first closed.
  REQUIRE(model.view(clock.now()));
  CHECK(model.view(clock.now())->countdown == "2:00");
  clock.advance(240s);
  CHECK(model.expire(clock.now()) == 1);
  CHECK(model.result(b.ticket) == ApprovalLabel::timed_out);
  CHECK_FALSE(model.view(clock.now()).has_value());
}

TEST_CASE("Allow for this connection answers that tool on that connection at once",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  McpApprovalModel model;
  TestClock clock;
  const auto first = model.post("c1", paint_request(), clock.now());
  REQUIRE(model.choose(ApprovalChoice::allow_for_connection, clock.now()));
  CHECK(model.result(first.ticket) == ApprovalLabel::allowed_for_connection);
  CHECK(model.post("c1", paint_request(), clock.now()).immediate == ApprovalLabel::allowed_for_connection);
  CHECK_FALSE(model.post("c2", paint_request(), clock.now()).immediate);  // another connection asks
  CHECK_FALSE(model.post("c1", ApprovalRequest{"claude-code", "erase", ToolClass::edit, args("{}")}, clock.now())
                  .immediate);  // another tool asks
  model.forget_connection("c1", clock.now());  // disconnect: the grant and c1's waiting calls go
  CHECK(model.pending() == 1);
  CHECK_FALSE(model.post("c1", paint_request(), clock.now()).immediate);
}

TEST_CASE("Approve without asking shows no card", "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  McpApprovalModel model;
  TestClock clock;
  model.set_approve_without_asking(true);
  const auto posted = model.post("c1", paint_request(), clock.now());
  CHECK(posted.immediate == ApprovalLabel::without_asking);
  CHECK_FALSE(model.view(clock.now()).has_value());
  CHECK(approval_label_text(ApprovalLabel::without_asking) == "without asking");
}

TEST_CASE("desktop approver on a server thread waits on the condition variable",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  McpApprovalModel model;
  TestClock clock;
  McpConnectionApprover approver{model, clock, "c1"};
  std::atomic<int> decision{-1};
  std::thread call{[&] { decision = static_cast<int>(approver.ask(paint_request(), hefesto::mcp::kApprovalTimeout)); }};
  while (model.pending() == 0) std::this_thread::yield();
  REQUIRE(model.choose(ApprovalChoice::deny, clock.now()));
  call.join();
  CHECK(decision == static_cast<int>(Decision::deny));
  CHECK(approver.take_last() == ApprovalLabel::denied);
  CHECK_FALSE(approver.take_last().has_value());

  // Unattended on a server thread: the UI clock passes 120 s.
  std::thread late{[&] { decision = static_cast<int>(approver.ask(paint_request(), hefesto::mcp::kApprovalTimeout)); }};
  while (model.pending() == 0) std::this_thread::yield();
  clock.advance(121s);
  late.join();
  CHECK(decision == static_cast<int>(Decision::timeout));
  CHECK(model.pending() == 0);
}

TEST_CASE("Stalled interface clock: the real-time backstop times the card out (Q-AGENT-66)",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  McpApprovalModel model;
  TestClock clock;  // never advanced: the UI clock is stalled
  // Another connection's card stays in front, so the card below never reaches
  // the front and its injectable countdown never runs out.
  static_cast<void>(model.post("c0", paint_request(), clock.now(), hefesto::mcp::kApprovalTimeout));
  McpConnectionApprover approver{model, clock, "c1"};
  const auto started = std::chrono::steady_clock::now();
  // A zero timeout keeps the test short: the backstop is the timeout plus kBackstopSlack.
  const Decision decision = approver.ask(paint_request(), 0s);
  CHECK(decision == Decision::timeout);
  CHECK(std::chrono::steady_clock::now() - started >= McpConnectionApprover::kBackstopSlack);
  CHECK(model.pending() == 1);  // only the other connection's card is left
}

TEST_CASE("the card never blocks drawing: the approver pumps frames while it waits",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  // Design D7/D20: on the desktop the call runs on the UI thread between
  // user commands; the wait draws frames, and the card is in the very
  // first frame after the request arrives (latency <= 1 frame).
  McpApprovalModel model;
  TestClock clock;
  int frames = 0;
  int first_card_frame = -1;
  std::vector<std::chrono::nanoseconds> frame_times;
  McpConnectionApprover approver{model, clock, "c1", [&] {
                                   const auto start = std::chrono::steady_clock::now();
                                   ++frames;
                                   const auto card = model.view(clock.now());
                                   if (card && first_card_frame < 0) first_card_frame = frames;
                                   frame_times.push_back(std::chrono::steady_clock::now() - start);
                                   if (frames == 30) (void)model.choose(ApprovalChoice::allow_once, clock.now());
                                   clock.advance(16ms);
                                 }};
  CHECK(approver.ask(paint_request(), hefesto::mcp::kApprovalTimeout) == Decision::allow);
  CHECK(first_card_frame == 1);
  CHECK(frames == 30);
  std::sort(frame_times.begin(), frame_times.end());
  const auto p99 = frame_times[frame_times.size() * 99 / 100];
  CHECK(p99 < std::chrono::microseconds{16'700});  // the model's share of a frame stays far below 16.7 ms

  // Pumped and unanswered: the countdown on the UI clock closes the card.
  McpConnectionApprover unattended{model, clock, "c1", [&clock] { clock.advance(1s); }};
  CHECK(unattended.ask(paint_request(), hefesto::mcp::kApprovalTimeout) == Decision::timeout);
}

TEST_CASE("the audit decorator writes the approval into tool records",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  McpApprovalModel model;
  TestClock clock;
  model.set_approve_without_asking(true);
  McpConnectionApprover approver{model, clock, "c1"};
  hefesto::mcp::MemoryAuditSink inner;
  McpApprovalAuditSink sink{inner, approver};
  CHECK(approver.ask(paint_request(), hefesto::mcp::kApprovalTimeout) == Decision::allow);
  hefesto::mcp::AuditRecord edit;
  edit.kind = "tool";
  edit.tool = "paint";
  edit.tool_class = "edit";
  REQUIRE(sink.append(edit).ok());
  hefesto::mcp::AuditRecord read = edit;
  read.tool = "list_cells";
  read.tool_class = "read";
  REQUIRE(sink.append(read).ok());
  hefesto::mcp::AuditRecord init;
  init.kind = "initialize";
  REQUIRE(sink.append(init).ok());
  hefesto::mcp::AuditRecord refused = edit;  // refused before any approval (class not granted)
  REQUIRE(sink.append(refused).ok());
  REQUIRE(inner.records().size() == 4);
  CHECK(inner.records()[0].extra.at("approval") == "without asking");
  CHECK(inner.records()[1].extra.at("approval") == "not asked");
  CHECK_FALSE(inner.records()[2].extra.contains("approval"));
  CHECK_FALSE(inner.records()[3].extra.contains("approval"));
  CHECK(sink.writable());
  inner.fail_from_now();
  CHECK_FALSE(sink.writable());
}
