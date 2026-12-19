// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// post_command, submit_task and exporters on a worker, through the C ABI
// (capability plugin-api, Requirement "Threading rules"; Q-PLUGIN-11,
// Q-PLUGIN-46, Q-PLUGIN-47, Q-PLUGIN-50..52; m13-plugins tasks 12.1, 12.2).
// Owner: THREAD.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "bridge/abi_fixture.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/plugin.hpp"
#include "hefesto/platform/task_executor.hpp"
#include "hefesto/plugin/snapshot/snapshot.hpp"
#include "hefesto/plugin/thread/threads.hpp"

namespace {

using hefesto::plugin::test::AbiSession;
using hefesto::plugin::test::str;
namespace thread = hefesto::plugin::thread;
namespace perm = hefesto::plugin::perm;

#define THREADING_TAGS "[cap:plugin-api][req:Threading rules]"
#define LIMIT_TAGS "[cap:plugin-api][req:Threading rules][req:Plugin input limits]"

/// The last invocation the observers saw.
class LastCommand final : public hefesto::cmd::CommandObserver {
 public:
  void on_command(const hefesto::cmd::Invocation& invocation, const hefesto::cmd::CommandResult&) override {
    last = invocation;
  }
  hefesto::cmd::Invocation last;
};

/// An AbiSession with a worker pool and the THREAD services bound.
struct ThreadSession : AbiSession {
  explicit ThreadSession(bool compat = true, std::size_t workers = 2) : AbiSession(compat), pool(workers) {
    services.threads = &threads;
    session.dispatcher().add_observer(observed);
  }
  ~ThreadSession() {
    threads.tasks().stop_all();
    session.dispatcher().remove_observer(observed);
  }
  ThreadSession(const ThreadSession&) = delete;
  ThreadSession& operator=(const ThreadSession&) = delete;

  hf_status post(std::string_view line) { return host().post_command(ctx(), str(line)); }

  hefesto::platform::ThreadPoolExecutor pool;
  thread::Threads threads{&pool};
  LastCommand observed;
};

/// Runs `fn` on a thread of its own and waits for it.
template <class Fn>
void on_other_thread(Fn&& fn) {
  std::thread t{std::forward<Fn>(fn)};
  t.join();
}

}  // namespace

TEST_CASE("Posted command", THREADING_TAGS) {
  const bool compat = GENERATE(true, false);
  ThreadSession s{compat};
  s.session.edit_new("top");
  s.session.ok("box values 0 0 10 10");
  const std::string before = s.session.paint("top");
  const auto logged = s.session.log().history().size();
  hf_status run = HF_OK;
  hf_status posted = HF_E_INTERNAL;
  on_other_thread([&] {
    run = s.host().run_command(s.ctx(), str("paint metal1"), nullptr, nullptr);
    posted = s.post("paint metal1");
  });
  CHECK(run == HF_E_WRONG_THREAD);
  CHECK(posted == HF_OK);
  CHECK(s.session.paint("top") == before);  // later, not now
  CHECK(s.threads.posts().pending(*s.slot) == 1);

  s.threads.drain();
  CHECK(s.session.paint("top") != before);
  CHECK(s.threads.posts().size() == 0);
  // Logged as a top-level command, with the plugin as its origin.
  REQUIRE(s.session.log().history().size() == logged + 1);
  CHECK(s.session.log().history().back() == "paint metal1");
  CHECK(s.observed.last.origin == hefesto::cmd::Origin::plugin);
  REQUIRE(s.observed.last.source.has_value());
  CHECK(s.observed.last.source->file == "plugin:org.example.viafix@1.2.0");
  // Its own undo group: one undo removes exactly the paint.
  s.session.ok("undo");
  CHECK(s.session.paint("top") == before);
}

// Review of PR #198: a line taken for a drain whose plugin was disabled
// before it ran was skipped without PLUGIN-THR-004.
TEST_CASE("A posted line of a plugin disabled before it runs is dropped with PLUGIN-THR-004", THREADING_TAGS) {
  const bool compat = GENERATE(true, false);
  ThreadSession s{compat};
  s.session.edit_new("top");
  s.session.ok("box values 0 0 10 10");
  const std::string before = s.session.paint("top");
  REQUIRE(s.post("paint metal1") == HF_OK);
  const auto state = s.slot->state;
  s.slot->state = hefesto::plugin::abi::SlotState::disabled;  // as a line drained before it would leave it
  s.threads.drain();
  s.slot->state = state;
  CHECK(s.session.paint("top") == before);
  CHECK(s.slot.count("PLUGIN-THR-004") == 1);
}

TEST_CASE("A posted command waits while a plugin callback is open", THREADING_TAGS) {
  ThreadSession s;
  s.session.edit_new("top");
  s.session.ok("box values 0 0 10 10");
  const std::string before = s.session.paint("top");
  REQUIRE(s.post("paint metal1") == HF_OK);
  {
    const hefesto::plugin::bridge::Session::Callback callback{s.session.session()};
    s.threads.drain();  // inside a callback: the line must not join its undo group
    CHECK(s.session.paint("top") == before);
  }
  on_other_thread([&] { s.threads.drain(); });  // off the command thread: nothing runs
  CHECK(s.session.paint("top") == before);
  s.threads.drain();
  CHECK(s.session.paint("top") != before);
}

TEST_CASE("A posted command is checked against the plugin's grants when it runs", THREADING_TAGS) {
  const bool compat = GENERATE(true, false);
  ThreadSession s{compat};
  s.slot->granted = perm::PermissionSet::parse(std::vector<std::string>{"layout.read"}).value();
  s.session.edit_new("top");
  s.session.ok("box values 0 0 10 10");
  const std::string before = s.session.paint("top");
  REQUIRE(s.post("paint metal1") == HF_OK);  // the class is checked when it runs
  REQUIRE(s.post("frobnicate") == HF_OK);
  s.threads.drain();
  CHECK(s.session.paint("top") == before);
  REQUIRE(s.slot.count("PLUGIN-THR-001") == 2);
  CHECK(s.slot.count("PLUGIN-SEC-001") == 0);  // reported inside PLUGIN-THR-001's text
  bool named = false;
  for (const auto& d : *s.slot.seen) {
    named = named || (d.diagnostic.code == "PLUGIN-THR-001" &&
                      d.diagnostic.text.find("PLUGIN-SEC-001") != std::string::npos &&
                      d.diagnostic.text.find("layout.write") != std::string::npos);
  }
  CHECK(named);
}

TEST_CASE("Posted commands waiting per plugin: 10000 accepted, the next refused", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  ThreadSession s{compat};
  for (std::size_t i = 0; i < thread::kMaxPostedPerPlugin; ++i) {
    REQUIRE(s.post("echo x") == HF_OK);
  }
  CHECK(s.post("echo x") == HF_E_LIMIT);
  CHECK(s.slot.count("PLUGIN-THR-002") == 1);
  CHECK(s.threads.posts().pending(*s.slot) == thread::kMaxPostedPerPlugin);
}

TEST_CASE("A posted line follows the run_command line rules", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  ThreadSession s{compat};
  const std::string at_cap(hefesto::plugin::abi::kMaxStringArgument, 'x');
  CHECK(s.post(at_cap) == HF_OK);
  const std::string past_cap(hefesto::plugin::abi::kMaxStringArgument + 1, 'x');
  CHECK(s.post(past_cap) == HF_E_LIMIT);
  CHECK(s.slot.count("PLUGIN-CMD-002") == 1);
  CHECK(s.post(std::string_view{"paint\0m1", 8}) == HF_E_INVALID_ARG);
  CHECK(s.threads.posts().pending(*s.slot) == 1);
}

TEST_CASE("Stopping a plugin drops its posted commands", THREADING_TAGS) {
  ThreadSession s;
  REQUIRE(s.post("echo a") == HF_OK);
  REQUIRE(s.post("echo b") == HF_OK);
  s.threads.stop(*s.slot);
  CHECK(s.threads.posts().size() == 0);
  REQUIRE(s.slot.count("PLUGIN-THR-004") == 1);
  CHECK(s.slot.seen->back().diagnostic.text ==
        "2 posted commands of org.example.viafix were dropped: the plugin stopped");
}

// ---- tasks -----------------------------------------------------------------

namespace {

/// What a task saw.
struct TaskProbe {
  const hf_host_api* host = nullptr;
  std::thread::id thread;
  hf_status run_command = HF_OK;
  hf_status progress = HF_E_INTERNAL;
  hf_status bad_progress = HF_OK;
  hf_status cancelled_call = HF_E_INTERNAL;
  bool cancelled = true;
  hf_task handle = nullptr;
  std::promise<void> done;
};

hf_status probe_task(hf_ctx ctx, void* user, hf_task task) {
  auto& p = *static_cast<TaskProbe*>(user);
  p.thread = std::this_thread::get_id();
  p.handle = task;
  p.run_command = p.host->run_command(ctx, str("echo hi"), nullptr, nullptr);
  p.progress = p.host->task_progress(ctx, task, 0.5, str("half"));
  p.bad_progress = p.host->task_progress(ctx, task, 1.5, str("too far"));
  p.cancelled_call = p.host->task_cancelled(ctx, task, &p.cancelled);
  p.done.set_value();
  return HF_OK;
}

}  // namespace

TEST_CASE("A task runs on a worker, reports progress and sees cancellation", THREADING_TAGS) {
  ThreadSession s;
  TaskProbe probe;
  probe.host = &s.host();
  REQUIRE(s.host().submit_task(s.ctx(), &probe_task, &probe, str("probe")) == HF_OK);
  probe.done.get_future().wait();
  s.threads.tasks().stop(*s.slot);  // joined
  CHECK(probe.thread != std::this_thread::get_id());
  CHECK(probe.run_command == HF_E_WRONG_THREAD);  // a worker never runs commands
  CHECK(probe.progress == HF_OK);
  CHECK(probe.bad_progress == HF_E_INVALID_ARG);
  CHECK(probe.cancelled_call == HF_OK);
  CHECK_FALSE(probe.cancelled);
  CHECK(s.slot.count("PLUGIN-THR-005") == 1);
  // The handle is dead once the task returned.
  bool cancelled = false;
  CHECK(s.host().task_cancelled(s.ctx(), probe.handle, &cancelled) == HF_E_INVALID_ARG);
  CHECK(s.slot.count("PLUGIN-THR-005") == 2);
}

namespace {

/// A task that waits until released or cancelled.
struct Gate {
  const hf_host_api* host = nullptr;
  std::atomic<bool> open{false};
  std::atomic<int> started{0};
  std::atomic<int> cancelled{0};
};

hf_status gated_task(hf_ctx ctx, void* user, hf_task task) {
  auto& g = *static_cast<Gate*>(user);
  ++g.started;
  for (;;) {
    bool stop = false;
    (void)g.host->task_cancelled(ctx, task, &stop);
    if (stop) {
      ++g.cancelled;
      return HF_E_CANCELLED;
    }
    if (g.open.load()) {
      return HF_OK;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}

}  // namespace

TEST_CASE("Tasks per plugin: 64 accepted, the next refused", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  ThreadSession s{compat};
  Gate gate;
  gate.host = &s.host();
  for (std::size_t i = 0; i < thread::kMaxTasksPerPlugin; ++i) {
    REQUIRE(s.host().submit_task(s.ctx(), &gated_task, &gate, str("gated")) == HF_OK);
  }
  CHECK(s.host().submit_task(s.ctx(), &gated_task, &gate, str("one too many")) == HF_E_LIMIT);
  CHECK(s.slot.count("PLUGIN-THR-003") == 1);
  CHECK(s.threads.tasks().running(*s.slot) == thread::kMaxTasksPerPlugin);
  gate.open = true;
  s.threads.tasks().stop(*s.slot);
  CHECK(s.threads.tasks().running(*s.slot) == 0);
}

TEST_CASE("Stopping a plugin cancels and joins its tasks", THREADING_TAGS) {
  ThreadSession s;
  Gate gate;
  gate.host = &s.host();
  REQUIRE(s.host().submit_task(s.ctx(), &gated_task, &gate, str("a")) == HF_OK);
  REQUIRE(s.host().submit_task(s.ctx(), &gated_task, &gate, str("b")) == HF_OK);
  while (gate.started.load() < 2) {
    std::this_thread::yield();
  }
  s.threads.stop(*s.slot);
  CHECK(gate.cancelled.load() == 2);
  CHECK(s.threads.tasks().running(*s.slot) == 0);
  CHECK(s.host().submit_task(s.ctx(), &gated_task, &gate, str("c")) == HF_E_STATE);  // stopped
  CHECK(s.slot.count("PLUGIN-THR-006") == 0);  // HF_E_CANCELLED is not a failure
  s.threads.resume(*s.slot);
  gate.open = true;
  REQUIRE(s.host().submit_task(s.ctx(), &gated_task, &gate, str("d")) == HF_OK);
  s.threads.tasks().stop(*s.slot);
}

namespace {

/// A task that only records how it was run (it owns nothing).
struct Counted {
  const hf_host_api* host = nullptr;
  std::atomic<int> runs{0};
  std::atomic<bool> saw_cancelled{false};
};

hf_status counted_task(hf_ctx ctx, void* user, hf_task task) {
  auto& c = *static_cast<Counted*>(user);
  ++c.runs;
  bool cancelled = false;
  c.saw_cancelled = c.host->task_cancelled(ctx, task, &cancelled) == HF_OK && cancelled;
  return cancelled ? HF_E_CANCELLED : HF_OK;
}

}  // namespace

// Regression (PR #207's linux-asan leg): a task still queued when its plugin
// was stopped was dropped without calling run, so the C++ wrapper's task
// record (its `user`) leaked. One worker, held by a gated task, keeps the
// second task queued until stop() has cancelled it.
TEST_CASE("A task cancelled before it starts still runs once, seeing itself cancelled", THREADING_TAGS) {
  ThreadSession s{true, 1};
  Gate gate;
  gate.host = &s.host();
  Counted queued;
  queued.host = &s.host();
  REQUIRE(s.host().submit_task(s.ctx(), &gated_task, &gate, str("holds the worker")) == HF_OK);
  REQUIRE(s.host().submit_task(s.ctx(), &counted_task, &queued, str("queued")) == HF_OK);
  while (gate.started.load() < 1) {
    std::this_thread::yield();
  }
  CHECK(queued.runs.load() == 0);  // still queued behind the gate
  s.threads.stop(*s.slot);
  CHECK(gate.cancelled.load() == 1);
  CHECK(queued.runs.load() == 1);  // run exactly once, so the plugin can free `user`
  CHECK(queued.saw_cancelled.load());
  CHECK(s.threads.tasks().running(*s.slot) == 0);
  CHECK(s.slot.count("PLUGIN-THR-006") == 0);  // HF_E_CANCELLED is not a failure
}

// The same through the C++ wrapper: hf::Host::submit's task record is freed
// (the body and what it captured destroyed) and the body never starts.
TEST_CASE("hf::Host::submit frees the record of a task cancelled before it starts", THREADING_TAGS) {
  ThreadSession s{true, 1};
  Gate gate;
  gate.host = &s.host();
  REQUIRE(s.host().submit_task(s.ctx(), &gated_task, &gate, str("holds the worker")) == HF_OK);
  auto captured = std::make_shared<int>(0);
  std::atomic<int> bodies{0};
  const hf::Host host{&s.host(), s.ctx(), "viafix"};
  REQUIRE(host.submit("queued", [captured, &bodies](hf::Host&, hf::Task&) {
                ++bodies;
                return hf::Status::ok;
              }).ok());
  CHECK(captured.use_count() == 2);  // one copy lives in the queued task's record
  while (gate.started.load() < 1) {
    std::this_thread::yield();
  }
  s.threads.stop(*s.slot);
  CHECK(captured.use_count() == 1);  // the record was freed: no leak
  CHECK(bodies.load() == 0);
  CHECK(s.slot.count("PLUGIN-THR-006") == 0);
}

namespace {

hf_status failing_task(hf_ctx, void* user, hf_task) {
  ++*static_cast<std::atomic<int>*>(user);
  return HF_E_INTERNAL;
}

}  // namespace

TEST_CASE("PLUGIN-FLT-02: faulting tasks count like any callback", "[cap:plugin-api][req:Fault handling]") {
  ThreadSession s;
  std::atomic<int> runs{0};
  int disables = 0;
  s.services.on_fault_limit = [&disables](hefesto::plugin::abi::PluginSlot&) { ++disables; };
  for (int i = 0; i < 5; ++i) {
    REQUIRE(s.host().submit_task(s.ctx(), &failing_task, &runs, str("fails")) == HF_OK);
    while (s.threads.tasks().running(*s.slot) > 0) {
      std::this_thread::yield();
    }
  }
  CHECK(runs.load() == 5);
  CHECK(s.slot.count("PLUGIN-THR-006") == 5);
  CHECK(s.slot.count("PLUGIN-FAULT-001") == 1);
  CHECK(disables == 1);
}

// ---- exporters on a worker (Q-PLUGIN-51) -----------------------------------

namespace {

struct ExportProbe {
  const hf_host_api* host = nullptr;
  std::thread::id thread;
  hf_status paint = HF_OK;
  hf_status read = HF_E_INTERNAL;
  hf_status write = HF_E_INTERNAL;
  hf_status snapshot = HF_OK;
};

hf_status probe_export(hf_ctx ctx, void* user, hf_snapshot, hf_cell, hf_ostream out) {
  auto& p = *static_cast<ExportProbe*>(user);
  p.thread = std::this_thread::get_id();
  p.paint = p.host->run_command(ctx, str("paint metal1"), nullptr, nullptr);  // refused: read-only scope
  p.read = p.host->run_command(ctx, str("echo exporting"), nullptr, nullptr);  // read class: served
  hf_snapshot own = nullptr;
  p.snapshot = p.host->snapshot_open(ctx, &own);  // command-thread only (Q-PLUGIN-47)
  p.write = p.host->ostream_write(ctx, out, "ok\n", 3);
  return HF_OK;
}

}  // namespace

TEST_CASE("An exporter runs on a worker while the command thread serves its run_command calls",
          THREADING_TAGS) {
  const bool compat = GENERATE(true, false);
  ThreadSession s{compat};
  s.session.io().delegate_exporters = true;
  ExportProbe probe;
  probe.host = &s.host();
  const std::vector<hf_str> extensions{str(".csv")};
  hf_exporter_desc desc{};
  desc.struct_size = sizeof desc;
  desc.format = hefesto::plugin::test::format("viafix.probe", extensions);
  desc.run = &probe_export;
  desc.user = &probe;
  REQUIRE(s.in_init([&] { return s.host().register_exporter(s.ctx(), &desc); }) == HF_OK);
  s.session.edit_new("top");
  s.session.ok("box values 0 0 10 10");
  const std::string before = s.session.paint("top");
  s.session.ok("export -format viafix.probe /work/top.csv");
  CHECK(probe.thread != std::this_thread::get_id());
  CHECK(probe.paint == HF_E_PERMISSION);
  CHECK(s.slot.count("PLUGIN-SEC-001") == 1);
  CHECK(probe.read == HF_OK);
  CHECK(probe.snapshot == HF_E_WRONG_THREAD);
  CHECK(probe.write == HF_OK);
  CHECK(s.session.paint("top") == before);
  const auto text = s.session.files().read("/work/top.csv");
  REQUIRE(text.ok());
  CHECK(text.value() == "ok\n");
}

namespace {

hf_status write_ok(hf_ctx ctx, void* user, hf_snapshot, hf_cell, hf_ostream out) {
  const auto* host = static_cast<const hf_host_api*>(user);
  return host->ostream_write(ctx, out, "ok\n", 3);
}

}  // namespace

// Regression (review of PR #198): the exporter ran on the pool the plugin's
// tasks use, behind them; tasks that never end until cancelled left the
// command thread waiting for it forever (only that thread could cancel them).
TEST_CASE("An export completes while the plugin's tasks fill every worker", THREADING_TAGS) {
  const bool compat = GENERATE(true, false);
  ThreadSession s{compat};
  s.session.io().delegate_exporters = true;
  Gate gate;
  gate.host = &s.host();
  for (int i = 0; i < 2; ++i) {  // the pool has 2 workers
    REQUIRE(s.host().submit_task(s.ctx(), &gated_task, &gate, str("spins")) == HF_OK);
  }
  while (gate.started.load() < 2) {
    std::this_thread::yield();
  }
  std::atomic<bool> finished{false};
  std::thread watchdog{[&] {  // a regression fails instead of hanging the test run
    for (int i = 0; i < 1000 && !finished.load(); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    gate.open = true;
  }};
  const std::vector<hf_str> extensions{str(".csv")};
  hf_exporter_desc desc{};
  desc.struct_size = sizeof desc;
  desc.format = hefesto::plugin::test::format("viafix.busy", extensions);
  desc.run = &write_ok;
  desc.user = const_cast<hf_host_api*>(&s.host());  // NOLINT(cppcoreguidelines-pro-type-const-cast): user pointer
  REQUIRE(s.in_init([&] { return s.host().register_exporter(s.ctx(), &desc); }) == HF_OK);
  s.session.edit_new("top");
  s.session.ok("export -format viafix.busy /work/top.csv");
  const bool tasks_still_running = !gate.open.load();
  finished = true;
  watchdog.join();
  CHECK(tasks_still_running);
  CHECK(s.session.files().read("/work/top.csv").value() == "ok\n");
  s.threads.tasks().stop(*s.slot);
  CHECK(s.threads.tasks().running(*s.slot) == 0);
}

TEST_CASE("A delegate's exception is rethrown on the command thread", THREADING_TAGS) {
  const bool compat = GENERATE(true, false);
  ThreadSession s{compat};
  auto& session = s.session.session();
  CHECK_THROWS_AS(session.run_delegated([] { throw std::runtime_error("bad_alloc in records_of"); }),
                  std::runtime_error);
  // The session is not left waiting: a call the delegate makes is still served.
  std::thread::id served;
  session.run_delegated([&] { session.call_on_command_thread([&] { served = std::this_thread::get_id(); }); });
  CHECK(served == std::this_thread::get_id());
  CHECK_THROWS_AS(session.run_delegated([&] { session.call_on_command_thread([] { throw std::logic_error("x"); }); }),
                  std::logic_error);
}

TEST_CASE("A worker keeps reading its snapshot while the command thread edits", THREADING_TAGS) {
  ThreadSession s;
  s.session.edit_new("top");
  s.session.ok("box values 0 0 10 10; paint metal1");
  auto& editor = s.session.editor();
  const hefesto::plugin::snapshot::Snapshot snap =
      hefesto::plugin::snapshot::take(editor, editor.cells.find("top"));
  const auto count = [&snap] {
    const auto& cell = snap.data().cells[*snap.data().root];
    std::vector<hefesto::db::Rect> rects;
    for (const auto& layer : cell.paint) {
      rects.insert(rects.end(), layer.begin(), layer.end());
    }
    return rects;
  };
  const auto taken = count();
  std::promise<void> edited;
  std::future<std::vector<hefesto::db::Rect>> seen = std::async(std::launch::async, [&] {
    edited.get_future().wait();  // read only after the command thread painted more
    return count();
  });
  const std::string before = s.session.paint("top");
  s.session.ok("box values 20 0 30 10; paint metal1");
  REQUIRE(s.session.paint("top") != before);
  edited.set_value();
  CHECK(seen.get() == taken);  // the snapshot still has what it was taken with
}
