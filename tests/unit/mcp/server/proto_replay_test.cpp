// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The fake-clock replay of the MCP golden transcripts MCP-PROTO-19..23
// (m11-agent-mcp-server design D16, tasks.md 14.8; harness semantics in
// tests/golden/AGENT/mcp/README.md, "The fake-clock harness").
//
// The server runs over an in-memory transport with a FakeClock starting at
// 0, a `manual` call queue drained by a runner thread (as the desktop drains
// it between user commands) and a registry holding only the stub tool
// `test_wait` (proto_replay_stub.hpp; it exists in this test binary only,
// never in hefesto-cli). Steps are driven in order; each `clock` step
// advances the clock and lets the running `test_wait` call do one tick. The
// output is then compared with the transcript under the rules of the
// `mcp-transcript` comparator (tools/golden/compare/mcp_transcript.py).
//
// Before a `clock` step, and after a `test_wait` call with `ticks: 0`, the
// driver settles the server: it sends a `ping` with a private string id
// (`__replay-sync-N`) and waits for its answer, so every earlier line was
// read (cancellations included), then waits until the stub is parked on a
// tick or the connection has no queued or running request. Those pings and
// their answers are not part of the comparison.
//
// Owner: DOCS workstream (m11-agent-mcp-server round 2).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "server/proto_replay_match.hpp"
#include "server/proto_replay_stub.hpp"
#include "server/server_fixture.hpp"

using namespace hefesto;
using namespace hefesto::mcp;

namespace {

constexpr auto kWait = std::chrono::seconds(10);
constexpr std::string_view kSyncPrefix = "__replay-sync-";

struct Transcript {
  Json header;
  std::vector<Json> steps;
};

/// The non-blank lines of `in`, parsed: the header first, then the steps.
Transcript parse_lines(std::istream& in) {
  Transcript t;
  std::string line;
  while (std::getline(in, line)) {
    if (line.find_first_not_of(" \t\r") == std::string::npos) {
      continue;
    }
    Json value = Json::parse(line);
    if (t.header.is_null()) {
      t.header = std::move(value);
    } else {
      t.steps.push_back(std::move(value));
    }
  }
  return t;
}

Transcript load(const std::string& id) {
  const std::string path = std::string{HEFESTO_SOURCE_DIR} + "/tests/golden/AGENT/mcp/proto/" + id + ".jsonl";
  std::ifstream in{path};
  REQUIRE(in.good());
  Transcript t = parse_lines(in);
  REQUIRE(t.header.value("format", "") == "hefesto.mcp-transcript/1");
  REQUIRE(t.header.value("harness", "") == "fake-clock");
  return t;
}

bool is_sync_message(const Json& message) {
  return message.contains("id") && message["id"].is_string() &&
         message["id"].get<std::string>().starts_with(kSyncPrefix);
}

/// Drives one transcript against a server on the fake clock.
class Replay {
 public:
  /// `start_delay` holds each call between leaving the queue and running
  /// (a slow runner thread on a loaded machine).
  explicit Replay(Json ignore, std::chrono::milliseconds start_delay = {})
      : ignore_(std::move(ignore)), harness_(CallQueue::Mode::manual, &clock_) {
    harness_.config.grant = tools::Grant::read_only();  // setup: enable --classes read
    stub_.register_in(harness_.registry);
    harness_.start();
    if (start_delay.count() > 0) {
      harness_.queue->on_call_start([start_delay] { std::this_thread::sleep_for(start_delay); });
    }
    runner_ = std::thread([this] { run_calls(); });
  }
  ~Replay() { stop(); }
  Replay(const Replay&) = delete;
  Replay& operator=(const Replay&) = delete;

  void drive(const std::vector<Json>& steps) {
    for (const Json& step : steps) {
      drive_step(step);
    }
    stop();
  }

  /// Every output line but the driver's own pings, parsed and masked (the
  /// lines read before are parsed once).
  [[nodiscard]] const std::vector<Json>& messages() {
    const std::vector<std::string> lines = harness_.transport.written();
    for (; parsed_lines_ < lines.size(); ++parsed_lines_) {
      Json message = Json::parse(lines[parsed_lines_]);
      if (!is_sync_message(message)) {
        messages_.push_back(test::replay::mask(message));
      }
    }
    return messages_;
  }

 private:
  void drive_step(const Json& step) {
    if (step.contains("send")) {
      send(step["send"]);
    } else if (step.contains("send_text")) {
      harness_.send(step["send_text"].get<std::string>());
    } else if (step.contains("expect")) {
      wait_for_relevant(++expected_);
    } else if (step.contains("await")) {
      await(step["await"]);
    } else if (step.contains("clock")) {
      tick(std::chrono::milliseconds(step["clock"].value("advance_ms", 0)));
    } else if (step.contains("close") || step.contains("exit")) {
      close(step);
    } else {
      check_whole_output_step(step);
    }
  }

  void close(const Json& step) {
    CHECK(step.value("exit", Json::object()).value("status", 0) == 0);
    stop();
  }

  // expect_progress and expect_none are checked on the whole output.
  static void check_whole_output_step(const Json& step) {
    CHECK((step.contains("expect_progress") || step.contains("expect_none")));
  }

  void send(const Json& message) {
    harness_.send(message.dump());
    const bool instant_wait = message.value("method", "") == "tools/call" &&
                              message["params"].value("name", "") == std::string{test::replay::kStubName} &&
                              message["params"]["arguments"].value("ticks", -1) == 0;
    if (instant_wait) {
      settle();
    }
  }

  void tick(std::chrono::milliseconds by) {
    settle();
    clock_.advance(by);
    if (stub_.parked()) {
      REQUIRE(stub_.grant_tick(kWait));
    }
  }

  /// Every line sent so far was read, and the running call (if any) is
  /// parked on a tick.
  void settle() {
    const std::string id = std::string{kSyncPrefix} + std::to_string(++syncs_);
    harness_.send(R"({"jsonrpc":"2.0","id":")" + id + R"(","method":"ping"})");
    REQUIRE(wait_until([&] { return answered(id); }));
    const std::uint64_t connection = harness_.server->connection();
    const auto wall = std::chrono::system_clock::now();
    const bool settled = wait_until([&] { return stub_.parked() || harness_.queue->pending(connection) == 0; });
    INFO("sync " << syncs_ << ": parked " << stub_.parked() << ", pending " << harness_.queue->pending(connection)
                 << ", wall ms " << std::chrono::duration_cast<std::chrono::milliseconds>(
                                        std::chrono::system_clock::now() - wall).count());
    REQUIRE(settled);
  }

  // The newest lines first: the ping's answer is among the last ones.
  [[nodiscard]] bool answered(const std::string& id) const {
    const std::vector<std::string> lines = harness_.transport.written();
    const std::string quoted = "\"" + id + "\"";
    return std::any_of(lines.rbegin(), lines.rend(), [&](const std::string& l) { return l.find(quoted) != std::string::npos; });
  }

  void wait_for_relevant(std::size_t count) {
    INFO("waiting for expected message " << count);
    CHECK(wait_until([&] { return test::replay::relevant(messages(), ignore_).size() >= count; }));
  }

  void await(const Json& pattern) {
    CHECK(wait_until([&] {
      for (const Json& message : messages()) {
        if (!test::replay::match(test::replay::mask(pattern), message)) {
          return true;
        }
      }
      return false;
    }));
  }

  template <class Pred>
  static bool wait_until(Pred pred) {
    const auto until = std::chrono::steady_clock::now() + kWait;
    while (!pred()) {
      if (std::chrono::steady_clock::now() >= until) {
        return false;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
  }

  void run_calls() {
    while (!stopping_.load()) {
      if (!harness_.queue->run_next()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
    }
  }

  void stop() {
    harness_.finish();  // end of input: run() stops the running call and returns
    stopping_.store(true);
    if (runner_.joinable()) {
      runner_.join();
    }
  }

  Json ignore_;
  FakeClock clock_;
  test::replay::TickStub stub_;
  test::ServerHarness harness_;
  std::thread runner_;
  std::atomic<bool> stopping_{false};
  std::size_t expected_ = 0;
  std::size_t syncs_ = 0;
  std::size_t parsed_lines_ = 0;
  std::vector<Json> messages_;
};

/// Replays transcript `id` and returns the first difference (empty: none).
std::string replay(const std::string& id, std::chrono::milliseconds start_delay) {
  const Transcript t = load(id);
  const Json ignore = t.header.value("ignore", Json::array({"notifications/message"}));
  Replay r{ignore, start_delay};
  r.drive(t.steps);
  return test::replay::compare(t.steps, r.messages(), ignore).value_or("");
}

void check_replay(const std::string& id, std::chrono::milliseconds start_delay = {}) {
  INFO("replaying " << id);
  const std::string difference = replay(id, start_delay);
  INFO(id << ": " << difference);
  CHECK(difference.empty());
}

}  // namespace

TEST_CASE("MCP-PROTO-19 fake-clock replay: ping answered while a call runs",
          "[cap:agent-mcp-server][req:Call ordering and concurrency][req:Protocol version and capabilities]") {
  check_replay("MCP-PROTO-19");
}

TEST_CASE("MCP-PROTO-20 fake-clock replay: duplicate id, lowered time limit, rate limit",
          "[cap:agent-mcp-server][req:MCP input limits][req:Cancellation, time limits and progress]") {
  check_replay("MCP-PROTO-20");
}

TEST_CASE("MCP-PROTO-21 fake-clock replay: cancelling a running call",
          "[cap:agent-mcp-server][req:Cancellation, time limits and progress]") {
  check_replay("MCP-PROTO-21");
}

TEST_CASE("MCP-PROTO-22 fake-clock replay: cancelling queued, unknown and finished requests",
          "[cap:agent-mcp-server][req:Cancellation, time limits and progress][req:Call ordering and concurrency]") {
  check_replay("MCP-PROTO-22");
}

TEST_CASE("MCP-PROTO-23 fake-clock replay: progress with and without a token",
          "[cap:agent-mcp-server][req:Cancellation, time limits and progress]") {
  check_replay("MCP-PROTO-23");
}

TEST_CASE("Fake-clock replays with a slow call start",
          "[cap:agent-mcp-server][req:Call ordering and concurrency][req:Cancellation, time limits and progress]") {
  // Regression: a call taken off the queue but not yet marked running was
  // counted by neither, so the driver's settle() saw "nothing pending",
  // advanced the clock without granting the stub its tick and the call
  // never answered (flaky on loaded CI runners). The delay widens that
  // window to 30 ms on every call.
  const std::string id = GENERATE("MCP-PROTO-19", "MCP-PROTO-21", "MCP-PROTO-23");
  check_replay(id, std::chrono::milliseconds(30));
}

namespace {

const Json kIgnore = Json::array({"notifications/message"});
const Json kPong = Json::parse(R"({"jsonrpc":"2.0","id":2,"result":{}})");
const Json kCall = Json::parse(R"({"jsonrpc":"2.0","id":7,"result":{"content":[{"type":"text","text":"waited 3"}]}})");

Json progress(int value) {
  return Json::parse(R"({"jsonrpc":"2.0","method":"notifications/progress","params":{"progressToken":"p","progress":)" +
                     std::to_string(value) + "}}");
}

bool differs(const std::vector<Json>& steps, const std::vector<Json>& messages) {
  return test::replay::compare(steps, messages, kIgnore).has_value();
}

}  // namespace

TEST_CASE("The fake-clock comparator finds missing and extra messages",
          "[cap:agent-mcp-server][req:Cancellation, time limits and progress]") {
  const std::vector<Json> expect_pong{Json{{"expect", kPong}}};
  CHECK_FALSE(differs(expect_pong, {kPong}));
  CHECK(differs(expect_pong, {kPong, kPong}));  // extra message
  CHECK(differs(expect_pong, {}));              // missing message
  const std::vector<Json> none7{Json{{"expect_none", Json::parse(R"({"$subset":{"id":7}})")}}, Json{{"expect", kPong}}};
  CHECK_FALSE(differs(none7, {kPong}));
  CHECK(differs(none7, {kCall, kPong}));
}

TEST_CASE("The fake-clock comparator checks progress notifications",
          "[cap:agent-mcp-server][req:Cancellation, time limits and progress]") {
  const std::vector<Json> prog{Json{{"expect_progress", Json::parse(R"({"token":"p","for":7,"min":1,"max":2})")}},
                               Json{{"expect", Json::parse(R"({"$subset":{"id":7}})")}}};
  CHECK_FALSE(differs(prog, {progress(1), progress(2), kCall}));
  CHECK(differs(prog, {progress(1), kCall, progress(2)}));               // after the response
  CHECK(differs(prog, {progress(2), progress(2), kCall}));               // not increasing
  CHECK(differs(prog, {progress(1), progress(2), progress(3), kCall}));  // too many
}

TEST_CASE("The fake-clock comparator matches $regex patterns",
          "[cap:agent-mcp-server][req:Cancellation, time limits and progress]") {
  const Json regex = Json::parse(R"({"$regex":"(?s).*MCP-LIMIT-005.*"})");
  CHECK_FALSE(test::replay::match(regex, Json("MCP-LIMIT-005: line one\nline two")).has_value());
  CHECK(test::replay::match(regex, Json("MCP-LIMIT-006")).has_value());
}
