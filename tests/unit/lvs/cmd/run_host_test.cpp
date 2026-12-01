// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// lvs-command "Execution model" and "LVS status chip", LVSFLOW (M9 R4):
// the second-run rule of decision R3-11 (headless and core refuse with
// LVS-CMD-008, the GUI asks to replace), the desktop RunHost seen by
// run_job, the layout edit hook and the chip of the active layout. The
// netgen-compat setting changes none of it; the command cases run in both
// modes. Every netlist is Hefesto-authored.
//
// Owner: LVSCMD (LVSFLOW).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "../hier/hier_fixture.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/lvs/cmd/codes.hpp"
#include "hefesto/lvs/cmd/commands.hpp"
#include "hefesto/lvs/cmd/lvs_command.hpp"
#include "hefesto/lvs/cmd/run_host.hpp"
#include "hefesto/lvs/cmd/view_model.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace {

namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace lvs = hefesto::lvs;
namespace platform = hefesto::platform;
using lvs_hier_test::circuit;
using lvs_hier_test::kInv;

const std::string kTop = std::string{kInv} + ".subckt top A Y VDD VSS\nXinv1 A n VDD VSS inv\nXinv2 n Y VDD VSS inv\n.ends\n";

/// `lvs` over an in-memory file system with inline tasks.
struct Console {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  diag::CollectingSink sink;
  std::unique_ptr<cmd::Dispatcher> dispatcher;

  explicit Console(bool netgen_compat) {
    project.compat.netgen_compat = netgen_compat;
    REQUIRE(lvs::register_lvs_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    dispatcher->add_sink(sink);
    file("setup.tcl", "# test setup\n");
    file("a.spice", kInv);
    file("b.spice", kInv);
  }

  void file(const std::string& path, std::string_view text) { REQUIRE(services.files().write_atomic(path, text).ok()); }

  cmd::CommandResult lvs(std::vector<std::string> args) {
    cmd::Invocation invocation;
    invocation.name = "lvs";
    invocation.args = std::move(args);
    return dispatcher->execute(invocation);
  }
};

bool has_code(const cmd::CommandResult& result, std::string_view code) {
  for (const auto& d : result.diagnostics) {
    if (d.code == code) {
      return true;
    }
  }
  return false;
}

lvs::LvsJob job_for(std::string document) {
  lvs::LvsJob job;
  job.document = std::move(document);
  job.first = circuit(kTop, "a.spice", 0);
  job.second = circuit(kTop, "b.spice", 1);
  return job;
}

/// A host that records what run_job tells it. run_progress comes from the
/// worker thread (run_host.hpp), so every record takes the lock; the test
/// reads `events()` after run_job returned. `waited()` becomes ready at the
/// first run_waiting, so a LateExecutor can hold the task until the caller
/// has waited at least once.
class RecordingHost final : public lvs::RunHost {
 public:
  std::shared_ptr<std::atomic<bool>> cancel;
  bool throw_while_waiting = false;

  [[nodiscard]] std::shared_future<void> waited() const { return waited_future_; }

  [[nodiscard]] std::vector<std::string> events() const {
    const std::lock_guard lock{mutex_};
    return events_;
  }

  void run_started(std::string_view document, std::shared_ptr<std::atomic<bool>> flag) override {
    record("start " + std::string{document});
    cancel = std::move(flag);
  }
  void run_progress(const std::string& text) override { record("progress " + text); }
  void run_waiting() override {
    record("waiting");
    if (!waited_set_.exchange(true)) {
      waited_.set_value();
    }
    if (throw_while_waiting) {
      throw std::runtime_error("pump failed");
    }
  }
  void run_ended(std::string_view document, const lvs::LvsResult& result) override {
    record("end " + std::string{document} + (result.clean ? " clean" : " not clean"));
  }

 private:
  void record(std::string event) {
    const std::lock_guard lock{mutex_};
    events_.push_back(std::move(event));
  }

  mutable std::mutex mutex_;
  std::vector<std::string> events_;
  std::promise<void> waited_;
  std::shared_future<void> waited_future_{waited_.get_future().share()};
  std::atomic<bool> waited_set_{false};
};

/// Runs each task on a new thread once `gate` is ready, so that the caller
/// waits however the threads are scheduled. The timeout only keeps a broken
/// run_job (one that never calls run_waiting) from hanging the test; the
/// test then fails on its own checks.
class LateExecutor final : public platform::TaskExecutor {
 public:
  explicit LateExecutor(std::shared_future<void> gate) : gate_(std::move(gate)) {}
  ~LateExecutor() override { wait_idle(); }
  void submit(platform::Task task) override {
    threads_.emplace_back([gate = gate_, task = std::move(task)] {
      (void)gate.wait_for(std::chrono::seconds{10});
      task();
    });
  }
  void wait_idle() override {
    for (auto& t : threads_) {
      if (t.joinable()) {
        t.join();
      }
    }
  }

 private:
  std::shared_future<void> gate_;
  std::vector<std::thread> threads_;
};

}  // namespace

// ------------------------------------------------------------ R3-11

TEST_CASE("A second lvs while one runs is refused headless", "[cap:lvs-command][req:Execution model]") {
  const bool netgen_compat = GENERATE(true, false);
  Console console{netgen_compat};
  lvs::Session& session = console.editor.lvs;
  session.running = "x.spice";  // a run in progress (its worker has not ended)
  session.headless_status = 1;
  CHECK(lvs::second_run(session, lvs::FrontEnd::headless) == lvs::SecondRun::refuse);
  const auto refused = console.lvs({"a.spice", "b.spice"});
  REQUIRE_FALSE(refused.ok());
  CHECK(has_code(refused, lvs::cmd_codes::kBusy));
  // Regression: the refused call cleared the running run's cancel flag and
  // headless status before run_job refused it.
  session.cancel->store(true);
  CHECK_FALSE(console.lvs({"a.spice", "b.spice"}).ok());
  CHECK(session.cancel->load());
  REQUIRE(session.headless_status);
  CHECK(*session.headless_status == 1);
  CHECK(session.running == "x.spice");
  CHECK(session.last_results.empty());
  session.running.reset();
  session.cancel->store(false);
  REQUIRE(console.lvs({"a.spice", "b.spice"}).ok());
  CHECK(lvs::status_chip(session, "a.spice", nullptr).text == "LVS match");
}

TEST_CASE("The GUI asks to replace a running run", "[cap:lvs-command][req:Execution model]") {
  lvs::Session session;
  CHECK(lvs::second_run(session, lvs::FrontEnd::gui) == lvs::SecondRun::start);
  CHECK_FALSE(lvs::answer_replace(session, true));  // nothing runs
  session.running = "inv";
  CHECK(lvs::second_run(session, lvs::FrontEnd::gui) == lvs::SecondRun::confirm);
  CHECK(lvs::replace_question(session) == "An LVS run is in progress for inv. Stop it and start the new run?");
  CHECK(lvs::busy_error(session).code == lvs::cmd_codes::kBusy);
  SECTION("declined: nothing changes") {
    CHECK_FALSE(lvs::answer_replace(session, false));
    CHECK_FALSE(session.cancel->load());
    CHECK(session.running == "inv");
  }
  SECTION("confirmed: the running run is cancelled") {
    CHECK(lvs::answer_replace(session, true));
    CHECK(session.cancel->load());
    CHECK(session.running == "inv");  // it ends on its own; the new run waits
  }
}

// ------------------------------------------------------------ the desktop host

TEST_CASE("run_job reports to the session's host while the caller waits", "[cap:lvs-command][req:Execution model]") {
  lvs::Session session;
  RecordingHost host;
  LateExecutor tasks{host.waited()};
  session.host = &host;
  auto job = job_for("a.spice");
  std::vector<std::string> own;
  job.on_progress = [&own](const std::string& text) { own.push_back(text); };
  const auto result = lvs::run_job(tasks, session, std::move(job), {});
  REQUIRE(result.ok());
  CHECK(result.value().clean);
  const auto events = host.events();
  REQUIRE(events.size() >= 4);
  CHECK(events.front() == "start a.spice");
  CHECK(events.back() == "end a.spice clean");
  CHECK(std::find(events.begin(), events.end(), "waiting") != events.end());
  CHECK(std::find(events.begin(), events.end(), "progress 2/2 top vs top") != events.end());
  CHECK(own == std::vector<std::string>{"1/2 inv vs inv", "2/2 top vs top"});
  CHECK(host.cancel == session.cancel);
  CHECK_FALSE(session.running);
  CHECK(session.last_document == "a.spice");
}

TEST_CASE("A host that throws while the caller waits does not end the wait", "[cap:lvs-command][req:Execution model]") {
  lvs::Session session;
  RecordingHost host;
  LateExecutor tasks{host.waited()};
  host.throw_while_waiting = true;
  session.host = &host;
  const auto result = lvs::run_job(tasks, session, job_for("a.spice"), {});
  REQUIRE(result.ok());
  CHECK(result.value().clean);
  const auto events = host.events();
  CHECK(std::find(events.begin(), events.end(), "waiting") != events.end());  // the host did throw
  CHECK(events.back() == "end a.spice clean");
}

// ------------------------------------------------------------ stale and the chip

TEST_CASE("A layout edit makes the documents that read the cell stale", "[cap:lvs-command][req:LVS status chip]") {
  platform::InlineExecutor tasks;
  lvs::Session session;
  auto job = job_for("inv");
  job.layout_cells = {"inv", "via_stack"};
  REQUIRE(lvs::run_job(tasks, session, std::move(job), {}).ok());
  REQUIRE(lvs::run_job(tasks, session, job_for("other.spice"), {}).ok());
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS match");
  CHECK(lvs::note_layout_edit(session, "unrelated") == 0);
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS match");
  CHECK(lvs::note_layout_edit(session, "via_stack") == 1);  // a subcell the run read
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS stale");
  CHECK(lvs::status_chip(session, "other.spice", nullptr).text == "LVS match");
  CHECK(lvs::note_layout_edit(session, "inv") == 0);  // already stale
  auto rerun = job_for("inv");
  rerun.layout_cells = {"inv"};
  REQUIRE(lvs::run_job(tasks, session, std::move(rerun), {}).ok());
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS match");
}

TEST_CASE("The chip shows the active layout's run", "[cap:lvs-command][req:LVS status chip]") {
  platform::InlineExecutor tasks;
  lvs::Session session;
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS not run");
  CHECK_FALSE(lvs::chip_document(session, "inv"));
  // A netlist-file run reads no layout: the chip shows it until a layout run.
  REQUIRE(lvs::run_job(tasks, session, job_for("a.spice"), {}).ok());
  CHECK(lvs::chip_document(session, "inv") == "a.spice");
  auto layout = job_for("inv");
  layout.layout_cells = {"inv"};
  REQUIRE(lvs::run_job(tasks, session, std::move(layout), {}).ok());
  CHECK(lvs::chip_document(session, "inv") == "inv");
  CHECK_FALSE(lvs::chip_document(session, "nand2"));  // the last run read another layout
  REQUIRE(lvs::run_job(tasks, session, job_for("a.spice"), {}).ok());
  CHECK(lvs::chip_document(session, "inv") == "inv");  // the run of the layout wins
}
