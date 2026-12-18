// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The fault counter and the crash breadcrumbs (capability plugin-api,
// Requirements "Fault handling", "Fault counter and breadcrumbs";
// Q-PLUGIN-20, Q-PLUGIN-21, Q-PLUGIN-53; m13-plugins tasks 12.3, 12.4).
// Owner: FAULT.

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <catch2/generators/catch_generators.hpp>

#include <cstring>
#include <string>
#include <vector>

#include "hefesto/plugin/fault/breadcrumb.hpp"
#include "hefesto/plugin/fault/codes.hpp"
#include "hefesto/plugin/fault/counter.hpp"

namespace {

namespace fault = hefesto::plugin::fault;
using fault::Breadcrumb;
using fault::CallbackKind;

#define COUNTER_TAGS "[cap:plugin-api][req:Fault counter and breadcrumbs]"
#define FAULT_TAGS "[cap:plugin-api][req:Fault handling]"

}  // namespace

TEST_CASE("Statuses that count as faults", COUNTER_TAGS) {
  CHECK(fault::counts_as_fault(HF_E_INTERNAL));
  CHECK(fault::counts_as_fault(1));            // positive: undocumented
  CHECK(fault::counts_as_fault(HF_E_LAST - 1));  // below the documented set
  CHECK(fault::counts_as_fault(INT32_MIN));
  for (const hf_status s : {HF_OK, HF_E_INVALID_ARG, HF_E_STATE, HF_E_PERMISSION, HF_E_CANCELLED, HF_E_IO}) {
    INFO(s);
    CHECK_FALSE(fault::counts_as_fault(s));
  }
}

TEST_CASE("Success resets the counter", COUNTER_TAGS) {
  fault::Counter counter;
  for (int i = 0; i < 4; ++i) {
    CHECK_FALSE(counter.record(HF_E_INTERNAL));
  }
  CHECK(counter.value() == 4);
  CHECK_FALSE(counter.record(HF_OK));
  CHECK(counter.value() == 0);
  for (int i = 0; i < 4; ++i) {
    CHECK_FALSE(counter.record(HF_E_INTERNAL));
  }
  CHECK(counter.value() == 4);  // nine callbacks, never five in a row: still active
}

TEST_CASE("Any status other than a fault resets the counter", COUNTER_TAGS) {
  fault::Counter counter;
  for (int i = 0; i < 4; ++i) {
    (void)counter.record(-99);
  }
  CHECK_FALSE(counter.record(HF_E_INVALID_ARG));
  CHECK(counter.value() == 0);
}

TEST_CASE("The fifth consecutive fault trips the counter once", COUNTER_TAGS) {
  fault::Counter counter;
  for (int i = 0; i < 4; ++i) {
    CHECK_FALSE(counter.record(HF_E_INTERNAL));
  }
  CHECK(counter.record(7));  // the fifth: an undocumented status counts too
  CHECK_FALSE(counter.record(HF_E_INTERNAL));  // the sixth does not trip again
  counter.reset();
  CHECK(counter.value() == 0);
}

TEST_CASE("A breadcrumb is open during the callback and closed after", COUNTER_TAGS) {
  hefesto::plugin::MemoryBreadcrumbStore store;
  Breadcrumb crumb{store.bytes()};
  crumb.start_session();
  CHECK_FALSE(Breadcrumb::read_open(store.bytes()).has_value());
  const auto ticket = crumb.open("org.example.viafix", "1.2.0", CallbackKind::command);
  REQUIRE(ticket != Breadcrumb::kNone);
  const auto open = Breadcrumb::read_open(store.bytes());
  REQUIRE(open.has_value());
  CHECK(open->id == "org.example.viafix");
  CHECK(open->version == "1.2.0");
  CHECK(open->kind == "command");
  CHECK(open->sequence == 1);
  crumb.close(ticket);
  CHECK_FALSE(Breadcrumb::read_open(store.bytes()).has_value());
}

TEST_CASE("The latest open record names the crash", FAULT_TAGS) {
  hefesto::plugin::MemoryBreadcrumbStore store;
  Breadcrumb crumb{store.bytes()};
  crumb.start_session();
  const auto task = crumb.open("org.example.worker", "2.0.0", CallbackKind::task);
  const auto command = crumb.open("org.example.viafix", "1.2.0", CallbackKind::command);
  REQUIRE(task != command);
  const auto open = Breadcrumb::read_open(store.bytes());
  REQUIRE(open.has_value());
  CHECK(open->id == "org.example.viafix");  // the higher sequence
  crumb.close(command);
  CHECK(Breadcrumb::read_open(store.bytes())->id == "org.example.worker");
  crumb.close(task);
}

TEST_CASE("A clean exit leaves nothing to report", COUNTER_TAGS) {
  hefesto::plugin::MemoryBreadcrumbStore store;
  Breadcrumb crumb{store.bytes()};
  crumb.start_session();
  (void)crumb.open("org.example.viafix", "1.2.0", CallbackKind::command);
  crumb.mark_clean();
  CHECK_FALSE(Breadcrumb::read_open(store.bytes()).has_value());
  crumb.start_session();  // the next session clears the slots and `clean`
  CHECK_FALSE(Breadcrumb::read_open(store.bytes()).has_value());
}

TEST_CASE("Breadcrumb slots: 15 callbacks open at once, the 16th writes no record", COUNTER_TAGS) {
  const bool compat = GENERATE(true, false);  // native: the same in both modes
  INFO("magic-compat " << compat);
  hefesto::plugin::MemoryBreadcrumbStore store;
  Breadcrumb crumb{store.bytes()};
  crumb.start_session();
  std::vector<Breadcrumb::Ticket> tickets;
  for (std::size_t i = 0; i < fault::kBreadcrumbSlots; ++i) {
    tickets.push_back(crumb.open("org.example.p" + std::to_string(i), "1.0.0", CallbackKind::task));
    CHECK(tickets.back() != Breadcrumb::kNone);
  }
  CHECK(fault::kBreadcrumbSlots == 15);
  CHECK(crumb.open("org.example.extra", "1.0.0", CallbackKind::task) == Breadcrumb::kNone);
  crumb.close(tickets.front());
  CHECK(crumb.open("org.example.extra", "1.0.0", CallbackKind::task) == tickets.front());
}

TEST_CASE("Long ids and versions are cut to their slot", COUNTER_TAGS) {
  hefesto::plugin::MemoryBreadcrumbStore store;
  Breadcrumb crumb{store.bytes()};
  crumb.start_session();
  const std::string id(fault::kBreadcrumbIdBytes + 1, 'a');
  const std::string version(fault::kBreadcrumbVersionBytes + 1, '1');
  (void)crumb.open(id, version, CallbackKind::importer);
  const auto open = Breadcrumb::read_open(store.bytes());
  REQUIRE(open.has_value());
  CHECK(open->id.size() == fault::kBreadcrumbIdBytes);
  CHECK(open->version.size() == fault::kBreadcrumbVersionBytes);
}

TEST_CASE("A breadcrumb file that is not ours reports nothing", COUNTER_TAGS) {
  hefesto::plugin::MemoryBreadcrumbStore store;
  CHECK_FALSE(Breadcrumb::read_open(store.bytes()).has_value());  // all zero: no magic
  Breadcrumb crumb{store.bytes()};
  crumb.start_session();
  (void)crumb.open("org.example.viafix", "1.2.0", CallbackKind::command);
  auto bytes = store.bytes();
  bytes[fault::kBreadcrumbHeaderBytes + 1] = std::byte{200};  // an unknown kind
  CHECK_FALSE(Breadcrumb::read_open(bytes).has_value());
  bytes[fault::kBreadcrumbHeaderBytes + 1] = std::byte{2};
  bytes[fault::kBreadcrumbHeaderBytes + 2] = std::byte{0};  // an empty id
  CHECK_FALSE(Breadcrumb::read_open(bytes).has_value());
  bytes[fault::kBreadcrumbHeaderBytes + 2] = std::byte{200};  // an id past its slot
  CHECK_FALSE(Breadcrumb::read_open(bytes).has_value());
  CHECK_FALSE(Breadcrumb::read_open(bytes.first(100)).has_value());
}

TEST_CASE("Crash attribution: the previous session's record is reported and kept for the crash reporter",
          FAULT_TAGS) {
  hefesto::plugin::MemoryBreadcrumbStore store;
  {
    Breadcrumb previous{store.bytes()};
    previous.start_session();
    (void)previous.open("org.example.viafix", "1.2.0", CallbackKind::command);  // the process "dies" here
  }
  const auto record = fault::check_previous_session(store);
  REQUIRE(record.has_value());
  CHECK(hefesto::plugin::last_breadcrumb() == record);
  const auto warning = fault::previous_session_warning(*record);
  CHECK(warning.code == fault::codes::kPreviousSession);
  CHECK(warning.severity == hefesto::diag::Severity::warning);
  CHECK(warning.text ==
        "the previous session ended during a call into org.example.viafix 1.2.0 (command callback); start with "
        "--safe-mode, or run `plugin disable org.example.viafix`, to start without it");

  Breadcrumb next{store.bytes()};
  next.start_session();
  next.mark_clean();
  CHECK_FALSE(fault::check_previous_session(store).has_value());
  CHECK_FALSE(hefesto::plugin::last_breadcrumb().has_value());
}

// Regression (CI of PR #198): the session held the breadcrumb file from
// startup, so hefesto-cli's `*files` listed one descriptor more than Magic;
// the writer now starts in memory and moves to the file with the first
// native plugin.
TEST_CASE("Rebind moves the breadcrumb writer to another span", COUNTER_TAGS) {
  hefesto::plugin::MemoryBreadcrumbStore memory;
  hefesto::plugin::MemoryBreadcrumbStore file;
  Breadcrumb crumb{memory.bytes()};
  crumb.start_session();
  const auto early = crumb.open("org.example.script", "1.0.0", CallbackKind::script);
  REQUIRE(early != Breadcrumb::kNone);
  crumb.rebind(file.bytes());
  CHECK_FALSE(Breadcrumb::read_open(file.bytes()).has_value());  // started there: header written, every slot closed
  const auto late = crumb.open("org.example.viafix", "1.2.0", CallbackKind::init);
  REQUIRE(late != Breadcrumb::kNone);
  CHECK(late != early);  // the slot claimed before the move is still taken
  REQUIRE(Breadcrumb::read_open(file.bytes()).has_value());
  CHECK(Breadcrumb::read_open(file.bytes())->id == "org.example.viafix");
  crumb.close(early);  // closes nothing open in the new span
  CHECK(Breadcrumb::read_open(file.bytes())->id == "org.example.viafix");
  crumb.close(late);
  crumb.mark_clean();
  CHECK_FALSE(Breadcrumb::read_open(file.bytes()).has_value());
  CHECK(Breadcrumb::read_open(memory.bytes())->id == "org.example.script");  // the old span is left as it was

  std::array<std::byte, 16> small{};
  crumb.rebind(small);  // too small: ignored
  CHECK(crumb.open("org.example.viafix", "1.2.0", CallbackKind::command) != Breadcrumb::kNone);
}

TEST_CASE("Every callback kind has its name", COUNTER_TAGS) {
  CHECK(fault::callback_kind_name(CallbackKind::init) == "init");
  CHECK(fault::callback_kind_name(CallbackKind::exporter) == "exporter");
  CHECK(fault::callback_kind_name(CallbackKind::task) == "task");
  CHECK(fault::callback_kind_name(CallbackKind::script) == "script");
}
