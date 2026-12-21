// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Tool calls through the server: queueing, cancellation, deadlines,
// progress, rate and queue limits, errors (m11-agent-mcp-server tasks.md
// 3.5; design D7, D8; Q-AGENT-10, -17, -21, -22, -23).

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <stdexcept>
#include <thread>

#include "hefesto/mcp/codes.hpp"
#include "server/server_fixture.hpp"

using namespace hefesto;
using namespace hefesto::mcp;
using mcp::test::response;

namespace {

#define CANCEL_TAGS "[cap:agent-mcp-server][req:Cancellation, time limits and progress]"
#define ORDER_TAGS "[cap:agent-mcp-server][req:Call ordering and concurrency]"
#define LIMIT_TAGS "[cap:agent-mcp-server][req:MCP input limits]"

std::string call(int id, std::string_view name, std::string_view arguments = "{}", std::string_view meta = "") {
  std::string params = R"({"name":")" + std::string{name} + R"(","arguments":)" + std::string{arguments};
  if (!meta.empty()) {
    params += R"(,"_meta":)" + std::string{meta};
  }
  return R"({"jsonrpc":"2.0","id":)" + std::to_string(id) + R"(,"method":"tools/call","params":)" + params + "}}";
}

// A run tool that loops until it is stopped, reporting progress and moving
// the fake clock 100 ms per step (a long DRC run).
void add_long_tool(test::ServerHarness& h, FakeClock* clock, std::atomic<bool>* started = nullptr) {
  REQUIRE(h.registry
              .add(test::descriptor("long_run", tools::ToolClass::run),
                   [clock, started](tools::CallContext& c, const Json&) {
                     if (started != nullptr) {
                       started->store(true);
                     }
                     double step = 0;
                     while (!c.stopped()) {
                       if (c.progress != nullptr) {
                         c.progress->report(step, 100.0, "checking");
                       }
                       step += 1;
                       if (clock != nullptr) {
                         clock->advance(std::chrono::milliseconds(100));
                       } else {
                         std::this_thread::sleep_for(std::chrono::milliseconds(2));
                       }
                     }
                     return tools::ToolResult::ok("stopped");
                   })
              .ok());
}

void add_echo_tool(test::ServerHarness& h) {
  Json properties = Json::object();
  properties["layer"] = Json{{"type", "string"}, {"maxLength", 32}};
  REQUIRE(h.registry
              .add(test::descriptor("paint", tools::ToolClass::edit, test::object_schema(properties)),
                   [](tools::CallContext&, const Json& args) {
                     return tools::ToolResult::ok(args.value("layer", std::string{"none"}));
                   })
              .ok());
}

}  // namespace

TEST_CASE("A tool call answers with its result", "[cap:agent-mcp-server][req:Tool results equal script results]") {
  test::ServerHarness h;
  add_echo_tool(h);
  h.start();
  h.initialize();
  h.send(call(1, "paint", R"({"layer":"metal1"})"));
  const auto out = h.lines(2);
  CHECK(out[1]["result"]["content"][0] == Json{{"type", "text"}, {"text", "metal1"}});
  CHECK(out[1]["result"]["isError"] == false);
  CHECK(out[1]["result"]["structuredContent"]["diagnostics"] == Json::array());
  h.finish();
  REQUIRE(h.audit.records().size() == 2);
  CHECK(h.audit.records()[1].tool == "paint");
  CHECK(h.audit.records()[1].outcome == "ok");
  CHECK(h.audit.records()[1].client == "claude-code");
  // "Record of a paint": the client's name and version are in both records.
  CHECK(h.audit.records()[0].extra["clientVersion"] == "1");
  CHECK(h.audit.records()[1].extra["clientVersion"] == "1");
}

TEST_CASE("Schema mismatch", "[cap:agent-mcp-server][req:Errors and diagnostic codes]") {
  test::ServerHarness h;
  add_echo_tool(h);
  h.start();
  h.initialize();
  h.send(call(1, "paint", R"({"layer":5})"));
  h.send(call(2, "paint", R"({"layer":"m1","extra":1})"));
  h.send(R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"paint","arguments":[1]}})");
  const auto out = h.lines(4);
  for (std::size_t i = 1; i < 4; ++i) {
    CHECK(out[i]["error"]["code"] == -32602);
    CHECK(out[i]["error"]["data"]["code"] == "MCP-TOOL-002");
  }
}

TEST_CASE("No script path", "[cap:agent-mcp-server][req:Tool registry shared with the layout agent]") {
  test::ServerHarness h;
  add_echo_tool(h);
  h.start();
  h.initialize();
  h.send(call(1, "eval", R"({"script":"exec ls"})"));
  h.send(call(2, "tech_load", R"({})"));
  const auto out = h.lines(3);
  CHECK(out[1]["error"]["code"] == -32602);
  CHECK(out[1]["error"]["data"]["code"] == "MCP-TOOL-001");
  CHECK(out[2]["error"]["code"] == -32602);
  CHECK(out[2]["error"]["data"]["code"] == "MCP-TOOL-001");
}

TEST_CASE("Edit not granted", "[cap:agent-mcp-server][req:Tool classes and allowlist]") {
  test::ServerHarness h;
  h.config.grant = tools::Grant::read_only();
  bool ran = false;
  REQUIRE(h.registry
              .add(test::descriptor("paint", tools::ToolClass::edit),
                   [&ran](tools::CallContext&, const Json&) {
                     ran = true;
                     return tools::ToolResult::ok("");
                   })
              .ok());
  h.start();
  h.initialize();
  h.send(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})");
  h.send(call(2, "paint"));
  const auto out = h.lines(3);
  CHECK(out[1]["result"]["tools"].empty());
  CHECK(out[2]["result"]["isError"] == true);
  CHECK(out[2]["result"]["structuredContent"]["diagnostics"][0]["code"] == "MCP-TOOL-004");
  CHECK(out[2]["result"]["content"][0]["text"].get<std::string>().starts_with("MCP-TOOL-004: "));
  CHECK_FALSE(ran);
}

TEST_CASE("Internal errors do not end the server", "[cap:agent-mcp-server][req:Errors and diagnostic codes]") {
  test::ServerHarness h;
  REQUIRE(h.registry
              .add(test::descriptor("boom", tools::ToolClass::read),
                   [](tools::CallContext&, const Json&) -> tools::ToolResult { throw std::runtime_error("bad"); })
              .ok());
  h.start();
  h.initialize();
  h.send(call(1, "boom"));
  h.send(R"({"jsonrpc":"2.0","id":2,"method":"ping"})");
  const auto out = h.lines(3);
  CHECK(out[1]["error"]["code"] == -32603);
  CHECK(out[2]["id"] == 2);
}

TEST_CASE("Time limit lowered", CANCEL_TAGS) {
  FakeClock clock;
  test::ServerHarness h{CallQueue::Mode::immediate, &clock};
  add_long_tool(h, &clock);
  h.start();
  h.initialize();
  const auto start = clock.now();
  h.send(call(1, "long_run", R"({"timeout_s":1})"));
  const auto out = h.lines(2);
  CHECK(out[1]["result"]["isError"] == true);
  CHECK(out[1]["result"]["structuredContent"]["diagnostics"][0]["code"] == "MCP-LIMIT-005");
  const auto elapsed = clock.now() - start;
  CHECK(elapsed >= std::chrono::seconds(1));
  CHECK(elapsed < std::chrono::milliseconds(1200));
}

TEST_CASE("A timeout cannot raise the limit", CANCEL_TAGS) {
  const tools::ToolDescriptor read = test::descriptor("r", tools::ToolClass::read);
  const tools::ToolDescriptor run = test::descriptor("x", tools::ToolClass::run);
  const Limits limits;
  const Clock::time_point t0{};
  CHECK(tools::call_deadline(read, Json::object(), limits, t0).at == t0 + std::chrono::seconds(30));
  CHECK(tools::call_deadline(run, Json::object(), limits, t0).at == t0 + std::chrono::seconds(600));
  CHECK(tools::call_deadline(read, test::parse(R"({"timeout_s":100})"), limits, t0).at ==
        t0 + std::chrono::seconds(30));
  CHECK(tools::call_deadline(run, test::parse(R"({"timeout_s":1.5})"), limits, t0).at ==
        t0 + std::chrono::milliseconds(1500));
  test::ServerHarness h;
  add_echo_tool(h);
  h.start();
  h.initialize();
  h.send(call(1, "paint", R"({"timeout_s":-1})"));
  h.send(call(2, "paint", R"({"timeout_s":700})"));
  const auto out = h.lines(3);
  CHECK(out[1]["error"]["data"]["code"] == "MCP-TOOL-002");
  CHECK(out[2]["error"]["data"]["code"] == "MCP-TOOL-002");
}

TEST_CASE("Progress is throttled, increasing and before the response", CANCEL_TAGS) {
  FakeClock clock;
  test::ServerHarness h{CallQueue::Mode::immediate, &clock};
  add_long_tool(h, &clock);
  h.start();
  h.initialize();
  h.send(call(1, "long_run", R"({"timeout_s":2})", R"({"progressToken":"p1"})"));
  h.send(call(2, "long_run", R"({"timeout_s":1})"));
  h.send(R"({"jsonrpc":"2.0","id":3,"method":"ping"})");
  REQUIRE(h.transport.wait_for_lines(4, std::chrono::seconds(5)));
  h.finish();
  const auto out = h.all();
  std::vector<double> progress;
  bool responded = false;
  for (const Json& line : out) {
    if (line.value("method", "") == "notifications/progress") {
      CHECK_FALSE(responded);
      CHECK(line["params"]["progressToken"] == "p1");
      CHECK(line["params"]["total"] == 100.0);
      progress.push_back(line["params"]["progress"].get<double>());
    } else if (line.contains("id") && line["id"] == 1) {
      responded = true;
    }
  }
  CHECK(responded);
  // 2 s of 100 ms steps, at most one notification per 250 ms: 7 or 8.
  CHECK(progress.size() >= 6);
  CHECK(progress.size() <= 8);
  CHECK(std::is_sorted(progress.begin(), progress.end(), std::less_equal<>()));
  CHECK(std::adjacent_find(progress.begin(), progress.end()) == progress.end());
  // Call 2 had no token: no notification names another token.
  for (const Json& line : out) {
    if (line.value("method", "") == "notifications/progress") {
      CHECK(line["params"]["progressToken"] == "p1");
    }
  }
}

TEST_CASE("Rate limit per connection", LIMIT_TAGS) {
  FakeClock clock;
  test::ServerHarness h{CallQueue::Mode::immediate, &clock};
  h.config.limits.max_calls_per_window = 3;
  add_echo_tool(h);
  h.start();
  h.initialize();
  for (int i = 1; i <= 4; ++i) {
    h.send(call(i, "paint"));
  }
  REQUIRE(h.transport.wait_for_lines(5, std::chrono::seconds(5)));
  clock.advance(std::chrono::milliseconds(1000));
  h.send(call(5, "paint"));
  const auto out = h.lines(6);
  CHECK(out[3]["result"]["isError"] == false);
  CHECK(out[4]["result"]["isError"] == true);
  CHECK(out[4]["result"]["structuredContent"]["diagnostics"][0]["code"] == "MCP-LIMIT-006");
  CHECK(out[5]["result"]["isError"] == false);
}

TEST_CASE("Queue limit and duplicate ids", LIMIT_TAGS) {
  test::ServerHarness h{CallQueue::Mode::manual};
  h.config.limits.max_pending_per_connection = 2;
  add_echo_tool(h);
  h.start();
  h.initialize();
  h.send(call(1, "paint"));
  h.send(call(1, "paint"));  // id 1 is still queued
  h.send(call(2, "paint"));
  h.send(call(3, "paint"));  // a third pending request
  auto out = h.lines(3);
  CHECK(out[1]["id"] == 1);
  CHECK(out[1]["error"]["code"] == -32600);
  CHECK(out[1]["error"]["data"]["code"] == "MCP-PROTO-006");
  CHECK(out[2]["id"] == 3);
  CHECK(out[2]["result"]["structuredContent"]["diagnostics"][0]["code"] == "MCP-LIMIT-006");
  CHECK(h.queue->run_next());
  CHECK(h.queue->run_next());
  CHECK_FALSE(h.queue->run_next());
  out = h.lines(5);
  CHECK(out[3]["id"] == 1);
  CHECK(out[4]["id"] == 2);
  h.send(call(1, "paint"));  // id 1 is free again once answered
  CHECK(h.queue->pending(h.server->connection()) <= 1);
}

TEST_CASE("Cancelling a queued call removes it", CANCEL_TAGS) {
  test::ServerHarness h{CallQueue::Mode::manual};
  add_echo_tool(h);
  h.start();
  h.initialize();
  h.send(call(1, "paint"));
  h.send(R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":1,"reason":"x"}})");
  h.send(R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":99}})");
  h.send(R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":0}})");
  h.send(R"({"jsonrpc":"2.0","id":2,"method":"ping"})");
  const auto out = h.lines(2);
  CHECK(out[1]["id"] == 2);
  CHECK_FALSE(h.queue->run_next());  // nothing left to run
  h.finish();
  CHECK(h.all().size() == 2);
}

TEST_CASE("Cancelled DRC leaves no trace", CANCEL_TAGS) {
  test::ServerHarness h{CallQueue::Mode::worker};
  std::atomic<bool> started{false};
  add_long_tool(h, nullptr, &started);
  h.start();
  h.initialize();
  h.send(call(7, "long_run"));
  while (!started.load()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  h.send(R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":7}})");
  h.send(R"({"jsonrpc":"2.0","id":8,"method":"tools/call","params":{"name":"long_run","arguments":{"timeout_s":0.05}}})");
  const auto out = h.lines(2);
  CHECK(out[1]["id"] == 8);
  CHECK(out[1]["result"]["structuredContent"]["diagnostics"][0]["code"] == "MCP-LIMIT-005");
  h.send(R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":7}})");  // finished: ignored
  h.finish();
  CHECK(response(h.all(), Json(7)).is_null());
  bool audited = false;
  for (const AuditRecord& r : h.audit.records()) {
    audited = audited || (r.request_id == "7" && r.outcome == "cancelled");
  }
  CHECK(audited);
}

TEST_CASE("Ping during a long call", ORDER_TAGS) {
  test::ServerHarness h{CallQueue::Mode::worker};
  std::atomic<bool> started{false};
  add_long_tool(h, nullptr, &started);
  h.start();
  h.initialize();
  h.send(call(1, "long_run", R"({"timeout_s":0.3})"));
  while (!started.load()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  h.send(R"({"jsonrpc":"2.0","id":2,"method":"ping"})");
  const auto out = h.lines(3);
  CHECK(out[1]["id"] == 2);  // the ping is answered while the call runs
  CHECK(out[2]["id"] == 1);
}

TEST_CASE("Calls run one at a time in arrival order", ORDER_TAGS) {
  test::ServerHarness h{CallQueue::Mode::worker};
  std::vector<int> order;
  std::atomic<int> running{0};
  bool overlapped = false;
  Json properties = Json::object();
  properties["n"] = Json{{"type", "integer"}};
  REQUIRE(h.registry
              .add(test::descriptor("step", tools::ToolClass::read, test::object_schema(properties)),
                   [&](tools::CallContext&, const Json& args) {
                     overlapped = overlapped || running.fetch_add(1) != 0;
                     std::this_thread::sleep_for(std::chrono::milliseconds(2));
                     order.push_back(args["n"].get<int>());
                     running.fetch_sub(1);
                     return tools::ToolResult::ok("");
                   })
              .ok());
  h.start();
  h.initialize();
  for (int i = 1; i <= 10; ++i) {
    h.send(call(i, "step", R"({"n":)" + std::to_string(i) + "}"));
  }
  h.lines(11);
  CHECK_FALSE(overlapped);
  CHECK(order == std::vector<int>{1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
}

TEST_CASE("Cancellation after the call committed", CANCEL_TAGS) {
  // Regression: a cancel that came after the edit was merged into its undo
  // step (here: while the audit record is written) dropped the response
  // although the edit stayed applied.
  test::ServerHarness h{CallQueue::Mode::immediate};
  add_echo_tool(h);
  // The audit hook runs on the server's reader thread; Catch2 assertions are
  // not thread-safe (TSan race in Catch's output redirect), so the hook only
  // records the cancel result and the test thread checks it.
  std::atomic<bool> cancel_signalled{false};
  h.audit.on_append = [&h, &cancel_signalled](const AuditRecord& r) {
    if (r.kind == "tool" && r.request_id == "5") {
      cancel_signalled =
          h.queue->cancel(h.server->connection(), "i:5") == CallQueue::CancelResult::signalled;
    }
  };
  h.start();
  h.initialize();
  h.send(call(5, "paint", R"({"layer":"metal1"})"));
  h.send(R"({"jsonrpc":"2.0","id":6,"method":"ping"})");
  h.lines(3);
  h.finish();
  CHECK(cancel_signalled.load());
  const Json answered = response(h.all(), Json(5));
  REQUIRE_FALSE(answered.is_null());
  CHECK(answered["result"]["isError"] == false);
  CHECK(answered["result"]["content"][0]["text"] == "metal1");
}

TEST_CASE("A late cancel does not interrupt the next command", CANCEL_TAGS) {
  // Regression: a cancel that raised the interrupt flag after the call had
  // lowered it left the flag raised for the next agent command.
  std::atomic<bool> interrupt{false};
  CallQueue queue{CallQueue::Mode::immediate};
  CallQueue::Job job;
  job.connection = 1;
  job.id_key = "i:1";
  job.cancel = std::make_shared<CancelSignal>(&interrupt);
  job.run = [&queue] { CHECK(queue.cancel(1, "i:1") == CallQueue::CancelResult::signalled); };
  REQUIRE(queue.push(std::move(job)).ok());
  CHECK_FALSE(interrupt.load());
}

TEST_CASE("A committed call ignores a later stop", CANCEL_TAGS) {
  std::atomic<bool> interrupt{false};
  CancelSignal signal{&interrupt};
  REQUIRE(signal.commit());
  CHECK(signal.committed());
  signal.request(StopReason::cancelled);
  CHECK_FALSE(signal.stopped());
  CHECK(signal.reason() == StopReason::none);
  CHECK_FALSE(interrupt.load());
  CHECK(signal.commit());  // idempotent
  CancelSignal stopped_first;
  stopped_first.request(StopReason::deadline);
  CHECK_FALSE(stopped_first.commit());
  CHECK(stopped_first.reason() == StopReason::deadline);
}

TEST_CASE("Duplicate id on a method answered inline", LIMIT_TAGS) {
  // Regression: a ping, tools/list or logging/setLevel with the id of a
  // queued call was answered, so two responses carried that id.
  test::ServerHarness h{CallQueue::Mode::manual};
  add_echo_tool(h);
  h.start();
  h.initialize();
  h.send(call(9, "paint"));
  h.send(R"({"jsonrpc":"2.0","id":9,"method":"ping"})");
  h.send(R"({"jsonrpc":"2.0","id":9,"method":"tools/list"})");
  auto out = h.lines(3);
  for (std::size_t i = 1; i < 3; ++i) {
    CHECK(out[i]["id"] == 9);
    CHECK(out[i]["error"]["code"] == -32600);
    CHECK(out[i]["error"]["data"]["code"] == "MCP-PROTO-006");
  }
  CHECK(h.queue->run_next());
  out = h.lines(4);
  CHECK(out[3]["id"] == 9);
  CHECK(out[3].contains("result"));
}
