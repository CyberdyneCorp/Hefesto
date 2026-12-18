// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// bridge::invoke, the helper every plugin callback goes through: the
// long-callback timer (PLUGIN-PERF-001), the fault counter (PLUGIN-FAULT-001)
// and the breadcrumb (capability plugin-api, Requirements "Threading rules",
// "Fault handling", "Fault counter and breadcrumbs"; m13-plugins tasks
// 12.2-12.4). Owner: CMD/FAULT.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <chrono>
#include <thread>

#include "bridge/abi_fixture.hpp"
#include "hefesto/plugin/bridge/invoke.hpp"
#include "hefesto/plugin/fault/breadcrumb.hpp"

namespace {

using hefesto::plugin::test::AbiSession;
namespace bridge = hefesto::plugin::bridge;
namespace fault = hefesto::plugin::fault;
using namespace std::chrono_literals;

#define THREADING_TAGS "[cap:plugin-api][req:Threading rules]"
#define COUNTER_TAGS "[cap:plugin-api][req:Fault counter and breadcrumbs]"
#define FAULT_TAGS "[cap:plugin-api][req:Fault handling]"

/// A monotonic clock the test moves.
struct FakeClock {
  std::chrono::nanoseconds now{1s};
  void install(bridge::Services& services) {
    services.clock = [this] { return now; };
  }
};

}  // namespace

TEST_CASE("A command-thread callback longer than 2 s warns with PLUGIN-PERF-001", THREADING_TAGS) {
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  FakeClock clock;
  clock.install(s.services);
  // At the threshold: no warning.
  CHECK(bridge::invoke(*s.slot, fault::CallbackKind::command, [&] {
          clock.now += 2s;
          return HF_OK;
        }) == HF_OK);
  CHECK(s.slot.count("PLUGIN-PERF-001") == 0);
  // One nanosecond past it: one warning naming the plugin and the callback.
  CHECK(bridge::invoke(*s.slot, fault::CallbackKind::command, [&] {
          clock.now += 2s + 1ns;
          return HF_OK;
        }) == HF_OK);
  REQUIRE(s.slot.count("PLUGIN-PERF-001") == 1);
  const auto& warning = s.slot.seen->back().diagnostic;
  CHECK(warning.severity == hefesto::diag::Severity::warning);
  CHECK(warning.text ==
        "plugin org.example.viafix 1.2.0: command callback ran 2.0 s on the command thread (longer than 2 s); move "
        "long work to a task (submit_task)");
}

TEST_CASE("A callback on another thread is not timed", THREADING_TAGS) {
  AbiSession s;
  FakeClock clock;
  clock.install(s.services);
  std::thread worker([&] {
    (void)bridge::invoke(*s.slot, fault::CallbackKind::task, [&] {
      clock.now += 10s;
      return HF_OK;
    });
  });
  worker.join();
  CHECK(s.slot.count("PLUGIN-PERF-001") == 0);
}

TEST_CASE("PLUGIN-FLT-02: five consecutive faults disable the plugin once", FAULT_TAGS) {
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  int disables = 0;
  s.services.on_fault_limit = [&disables](hefesto::plugin::abi::PluginSlot&) { ++disables; };
  for (int i = 0; i < 4; ++i) {
    (void)bridge::invoke(*s.slot, fault::CallbackKind::command, [] { return HF_E_INTERNAL; });
  }
  CHECK(disables == 0);
  CHECK(s.slot.count("PLUGIN-FAULT-001") == 0);
  CHECK(bridge::invoke(*s.slot, fault::CallbackKind::importer, [] { return 42; }) == 42);  // undocumented counts
  CHECK(disables == 1);
  REQUIRE(s.slot.count("PLUGIN-FAULT-001") == 1);
  CHECK(s.slot.seen->back().diagnostic.text ==
        "plugin org.example.viafix 1.2.0 returned HF_E_INTERNAL or an undocumented status from 5 consecutive "
        "callbacks; it is disabled for this session (`plugin enable org.example.viafix` enables it again)");
}

TEST_CASE("Success resets the counter through invoke", COUNTER_TAGS) {
  AbiSession s;
  int disables = 0;
  s.services.on_fault_limit = [&disables](hefesto::plugin::abi::PluginSlot&) { ++disables; };
  for (const hf_status status : {HF_E_INTERNAL, HF_E_INTERNAL, HF_E_INTERNAL, HF_E_INTERNAL, HF_OK, HF_E_INTERNAL,
                                 HF_E_INTERNAL, HF_E_INTERNAL, HF_E_INTERNAL}) {
    (void)bridge::invoke(*s.slot, fault::CallbackKind::command, [status] { return status; });
  }
  CHECK(disables == 0);
  CHECK(s.slot.count("PLUGIN-FAULT-001") == 0);
  CHECK(s.slot->faults.value() == 4);
}

TEST_CASE("The breadcrumb names the callback while it runs", FAULT_TAGS) {
  AbiSession s;
  hefesto::plugin::MemoryBreadcrumbStore store;
  fault::Breadcrumb crumb{store.bytes()};
  crumb.start_session();
  s.services.breadcrumb = &crumb;
  std::optional<fault::BreadcrumbRecord> during;
  (void)bridge::invoke(*s.slot, fault::CallbackKind::exporter, [&] {
    during = fault::Breadcrumb::read_open(store.bytes());
    return HF_OK;
  });
  REQUIRE(during.has_value());
  CHECK(during->id == "org.example.viafix");
  CHECK(during->version == "1.2.0");
  CHECK(during->kind == "exporter");
  CHECK_FALSE(fault::Breadcrumb::read_open(store.bytes()).has_value());
}
