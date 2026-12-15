// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The stub tool `test_wait` of the fake-clock harness (tests/golden/AGENT/
// mcp/README.md, "The fake-clock harness"; design D16, tasks.md 14.8).
// Class `read`, arguments {"ticks": N} (the server takes `timeout_s` out
// before validation). Each tick waits until the driver grants one (after a
// `clock` step), reports progress `tick` of `N` to the progress sink, then
// checks the cancel signal; after N ticks it answers `waited N`, and
// `ticks: 0` answers at once. It is registered only in this test binary and
// is never part of hefesto-cli.
//
// Owner: DOCS workstream (m11-agent-mcp-server round 2).

#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>

#include "hefesto/mcp/server/call_control.hpp"
#include "hefesto/mcp/tools/registry.hpp"
#include "server/server_fixture.hpp"

namespace hefesto::mcp::test::replay {

inline constexpr std::string_view kStubName = "test_wait";

class TickStub {
 public:
  void register_in(tools::Registry& registry) {
    Json properties = Json::object();
    properties["ticks"] = Json{{"type", "integer"}, {"minimum", 0}, {"maximum", 100000}};
    tools::ToolDescriptor d =
        test::descriptor(std::string{kStubName}, tools::ToolClass::read,
                         test::object_schema(std::move(properties), Json::array({"ticks"})));
    REQUIRE(registry.add(std::move(d), [this](tools::CallContext& c, const Json& args) { return run(c, args); }).ok());
  }

  /// True while a call waits for its next tick.
  [[nodiscard]] bool parked() const {
    const std::lock_guard lock{mutex_};
    return parked_;
  }

  /// Lets the parked call do one tick and waits until the tick is done
  /// (progress reported, cancel signal checked).
  [[nodiscard]] bool grant_tick(std::chrono::milliseconds timeout) {
    std::unique_lock lock{mutex_};
    const std::uint64_t target = ++granted_;
    changed_.notify_all();
    return changed_.wait_for(lock, timeout, [&] { return done_ >= target; });
  }

 private:
  tools::ToolResult run(tools::CallContext& c, const Json& args) {
    const auto ticks = args.value("ticks", std::int64_t{0});
    for (std::int64_t tick = 1; tick <= ticks; ++tick) {
      if (!wait_for_grant(c)) {
        return tools::ToolResult::ok("shut down");
      }
      if (c.progress != nullptr) {
        c.progress->report(static_cast<double>(tick), static_cast<double>(ticks), "");
      }
      const bool stopped = c.stopped();
      finish_tick();
      if (stopped) {
        return tools::ToolResult::ok("stopped");
      }
    }
    return tools::ToolResult::ok("waited " + std::to_string(ticks));
  }

  // False when the call is shut down (end of input) while parked, or no
  // grant came within kParkLimit: a lost shutdown signal makes the replay
  // fail instead of hanging the test binary.
  bool wait_for_grant(tools::CallContext& c) {
    std::unique_lock lock{mutex_};
    parked_ = true;
    const auto shut_down = [&c] { return c.cancel != nullptr && c.cancel->reason() == StopReason::shutdown; };
    const auto give_up = std::chrono::steady_clock::now() + kParkLimit;
    while (granted_ <= done_ && !shut_down() && std::chrono::steady_clock::now() < give_up) {
      changed_.wait_for(lock, std::chrono::milliseconds(5));
    }
    parked_ = false;
    return granted_ > done_;
  }

  void finish_tick() {
    const std::lock_guard lock{mutex_};
    ++done_;
    changed_.notify_all();
  }

  static constexpr std::chrono::seconds kParkLimit{30};

  mutable std::mutex mutex_;
  std::condition_variable changed_;
  bool parked_ = false;
  std::uint64_t granted_ = 0;
  std::uint64_t done_ = 0;
};

}  // namespace hefesto::mcp::test::replay
