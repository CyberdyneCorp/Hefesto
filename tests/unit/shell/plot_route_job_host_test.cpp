// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop host of the M10 plot and route jobs (shell::PlotRouteJobHost;
// openspec/changes/m10-plot-route tasks 13.2, 13.3, design D16, D17): a
// long command that reports and polls the interrupt token, run through a
// real Dispatcher as one command of a job, is stopped by a Stop delivered
// from the frame pump while it runs; a Stop between two commands leaves the
// token alone; the end callback runs on the job's thread; a pure step runs
// on a worker while the calling thread pumps; destroying the host from the
// pump while the worker runs joins it (run under ASan/UBSan in CI); and the
// Export Image lines and a maze helper Route run as jobs take Stop and
// Interrupt mid-run (on origin/main they ran synchronously, with no frame
// drawn inside a command).
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/shell/core_command_sink.hpp"
#include "hefesto/shell/gui_script.hpp"
#include "hefesto/shell/maze_helper_model.hpp"
#include "hefesto/shell/plot_export_model.hpp"
#include "hefesto/shell/plot_route_job_host.hpp"
#include "hefesto/ui/diag_codes.hpp"
#include "hefesto/ui/line.hpp"
#include "hefesto/ui/state.hpp"

using namespace hefesto;
using namespace hefesto::shell;
using namespace std::chrono_literals;

#define EXPORT_REQ "[cap:plot-output][req:Plot export from the desktop]"
#define HELPER_REQ "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]"

namespace {

constexpr int kCap = 20000;  // the fake command's iterations when nothing stops it

platform::PortableOptions test_options() {
  return platform::PortableOptions{.storage_root = "/app", .pdk_roots = {}, .in_memory = true, .inline_tasks = true};
}

bool interrupted(const cmd::CommandResult& result) {
  for (const diag::Diagnostic& d : result.diagnostics) {
    if (d.code == ::hefesto::ui::codes::kInterrupted) return true;
  }
  return false;
}

/// A session with `slowjob`: a long command that reports a progress line
/// each step (as `plot pnm` reports "N% done") and polls the interrupt
/// token, as the plot writers and the maze engine do.
struct SlowSession {
  CoreSession core{test_options()};
  int steps = 0;

  SlowSession() {
    REQUIRE_FALSE(core.registry()
                      .add(cmd::CommandSpec{"slowjob", "slowjob", "a long command for the job host tests",
                                            [this](cmd::CommandContext& ctx, const cmd::Invocation&) {
                                              return slowjob(ctx);
                                            }})
                      .has_value());
  }

  cmd::CommandResult slowjob(cmd::CommandContext& ctx) {
    const std::atomic<bool>& token = ::hefesto::ui::state(core.editor()).interrupt_pending;
    for (steps = 0; steps < kCap; ++steps) {
      ctx.emit(diag::make("PLOT-CMD-003", std::to_string(steps) + " done"));
      if (token.load()) return cmd::CommandResult::failure(diag::make("PLOT-PNM-009", " *** interrupted ***"));
    }
    return cmd::CommandResult::success();
  }

  cmd::CommandResult run(std::string_view line) {
    std::vector<cmd::CommandResult> results = ::hefesto::ui::run_command_line(core.dispatcher(), line, cmd::Origin::gui);
    REQUIRE(results.size() == 1);
    return results.front();
  }

  std::atomic<bool>& token() { return ::hefesto::ui::state(core.editor()).interrupt_pending; }
};

}  // namespace

// --- the host --------------------------------------------------------------------------------

TEST_CASE("Stop delivered from the frame pump ends a long command mid-run", EXPORT_REQ) {
  SlowSession s;
  PlotRouteJobHost jobs(s.token(), &s.core.dispatcher());
  int pumps = 0;
  const std::thread::id caller = std::this_thread::get_id();
  bool pumped_elsewhere = false;
  jobs.set_pump(
      [&] {
        ++pumps;
        pumped_elsewhere = pumped_elsewhere || std::this_thread::get_id() != caller;
        if (pumps == 3) CHECK(jobs.request_cancel());  // the user clicks Stop in this frame
      },
      0ms);
  std::optional<PlotRouteJobState> ended;
  std::thread::id ended_on;
  jobs.set_on_end([&](const PlotRouteJobState& state, const cmd::CommandResult&) {
    ended = state;
    ended_on = std::this_thread::get_id();
  });
  const cmd::CommandResult result =
      jobs.run(PlotRouteJobKind::export_plot, "inv.pnm", [&] { return jobs.command([&] { return s.run("slowjob"); }); });
  // The command saw the token at its next check: it did not run to its end.
  CHECK_FALSE(result.ok());
  CHECK(s.steps < kCap);
  CHECK(s.steps >= 1);
  CHECK(interrupted(result));  // the Dispatcher took the token after the command
  CHECK_FALSE(s.token().load());
  CHECK_FALSE(pumped_elsewhere);
  // The end callback, on the job's own thread, after the job.
  REQUIRE(ended.has_value());
  CHECK(ended->label == "inv.pnm");
  CHECK(ended->cancel_requested);
  CHECK(ended_on == caller);
  CHECK_FALSE(jobs.busy());
  CHECK_FALSE(PlotRouteJobHost::any_busy());
  // No live sink is left on the Dispatcher: a later command draws no frame.
  const int before = pumps;
  (void)s.run("slowjob");
  CHECK(pumps == before);
  s.token().store(false);
}

TEST_CASE("Stop between two commands of a job leaves the interrupt token alone", EXPORT_REQ) {
  std::atomic<bool> token{false};
  PlotRouteJobHost jobs(token);
  int commands = 0;
  jobs.set_pump([&] { CHECK(jobs.request_cancel()); }, 0ms);
  (void)jobs.run(PlotRouteJobKind::maze_route, "Routing 2 nets", [&] {
    // The pump runs before the command: the click falls between commands.
    (void)jobs.command([&] {
      ++commands;
      CHECK_FALSE(token.load());
      return cmd::CommandResult::success();
    });
    CHECK(jobs.cancel_requested());
    return cmd::CommandResult::success();
  });
  CHECK(commands == 1);
  CHECK_FALSE(token.load());
  CHECK(jobs.cancel_requested());  // the last job's, until the next one starts
  CHECK_FALSE(jobs.request_cancel());  // nothing runs
}

TEST_CASE("a job does not start inside another one or inside a script's frame", EXPORT_REQ) {
  std::atomic<bool> token{false};
  PlotRouteJobHost a(token);
  PlotRouteJobHost b(token);
  bool nested_ran = false;
  cmd::CommandResult nested;
  (void)a.run(PlotRouteJobKind::export_plot, "a.ps", [&] {
    CHECK(PlotRouteJobHost::any_busy());
    nested = b.run(PlotRouteJobKind::maze_route, "b", [&] {
      nested_ran = true;
      return cmd::CommandResult::success();
    });
    return cmd::CommandResult::success();
  });
  CHECK_FALSE(nested_ran);
  REQUIRE_FALSE(nested.ok());
  CHECK(nested.diagnostics.front().code == "SCRIPT-TCL-004");
  {
    const ScriptInputBlock frame;  // a frame drawn from inside a running script
    CHECK_FALSE(a.run(PlotRouteJobKind::export_plot, "a.ps", [] { return cmd::CommandResult::success(); }).ok());
  }
  CHECK(a.run(PlotRouteJobKind::export_plot, "a.ps", [] { return cmd::CommandResult::success(); }).ok());
}

TEST_CASE("a pure step runs on a worker while the calling thread pumps", EXPORT_REQ) {
  std::atomic<bool> token{false};
  PlotRouteJobHost jobs(token);
  std::atomic<int> pumps{0};
  std::atomic<bool> release{false};
  jobs.set_pump(
      [&] {
        if (++pumps == 3) release = true;  // frames go on while the worker waits
      },
      1ms);
  std::thread::id worker;
  const cmd::CommandResult result = jobs.run(PlotRouteJobKind::export_png, "inv.png", [&] {
    return jobs.run_on_worker([&] {
      worker = std::this_thread::get_id();
      while (!release.load()) std::this_thread::sleep_for(1ms);
      return cmd::CommandResult::success(cmd::Value{"written"});
    });
  });
  CHECK(result.ok());
  CHECK(worker != std::this_thread::get_id());
  CHECK(pumps.load() >= 3);
  // A PNG export is one step: Stop is not offered.
  CHECK_FALSE(token.load());
}

TEST_CASE("a cancellable worker step polls the token Stop sets", EXPORT_REQ) {
  std::atomic<bool> token{false};
  PlotRouteJobHost jobs(token);
  int pumps = 0;
  jobs.set_pump(
      [&] {
        if (++pumps == 2) CHECK(jobs.request_cancel());
      },
      1ms);
  const cmd::CommandResult result = jobs.run(PlotRouteJobKind::export_plot, "x", [&] {
    return jobs.run_on_worker([&] {
      for (int i = 0; i < 100000; ++i) {
        if (token.load()) return cmd::CommandResult::failure(diag::make("PLOT-PNM-009", " *** interrupted ***"));
        std::this_thread::sleep_for(1ms);
      }
      return cmd::CommandResult::success();
    });
  });
  CHECK_FALSE(result.ok());
  CHECK_FALSE(token.load());  // no command is left to take it
}

TEST_CASE("destroying the host while its worker runs interrupts and joins it", EXPORT_REQ) {
  std::atomic<bool> token{false};
  auto jobs = std::make_unique<PlotRouteJobHost>(token);
  PlotRouteJobHost* raw = jobs.get();
  std::atomic<bool> worker_ended{false};
  bool ended_called = false;
  jobs->set_on_end([&](const PlotRouteJobState&, const cmd::CommandResult&) { ended_called = true; });
  int pumps = 0;
  jobs->set_pump(
      [&] {
        // The window closes in this frame: its host goes while the job runs.
        if (++pumps == 2) jobs.reset();
      },
      1ms);
  const cmd::CommandResult result = raw->run(PlotRouteJobKind::export_plot, "x", [&] {
    return raw->run_on_worker([&] {
      while (!token.load()) std::this_thread::sleep_for(1ms);
      worker_ended = true;
      return cmd::CommandResult::failure(diag::make("PLOT-PNM-009", " *** interrupted ***"));
    });
  });
  CHECK(jobs == nullptr);
  CHECK(worker_ended.load());
  CHECK_FALSE(result.ok());
  CHECK_FALSE(ended_called);  // no callback into the destroyed owner
  CHECK_FALSE(token.load());
  CHECK_FALSE(PlotRouteJobHost::any_busy());
}

// --- Export Image ----------------------------------------------------------------------------

namespace {

/// The window's run_script_action for Export's lines: `plot …` is a long
/// command that polls the token and, like `plot pnm`, reports progress
/// (each report is a chance for the job to draw a frame).
struct ScriptedExport {
  PlotRouteJobHost& jobs;
  std::atomic<bool>& token;
  std::vector<std::string> lines;
  int plot_steps = 0;

  cmd::CommandResult operator()(const std::string& line) {
    lines.push_back(line);
    if (!line.starts_with("plot ")) return cmd::CommandResult::success();
    for (plot_steps = 0; plot_steps < kCap; ++plot_steps) {
      jobs.checkpoint();  // as the job's live sink does on "N% done"
      if (token.exchange(false)) return cmd::CommandResult::failure(diag::make("PLOT-PNM-009", " *** interrupted ***"));
    }
    return cmd::CommandResult::success();
  }
};

const std::vector<std::string> kCellLines = {"pushbox", "box values -10i -20i 200i 100i", "plot pnm inv.pnm 4000",
                                             "popbox"};

}  // namespace

TEST_CASE("Stop during a long export", EXPORT_REQ) {
  // GIVEN the dialog's export of the cell to inv.pnm at 4000 pixels running
  std::atomic<bool> token{false};
  PlotRouteJobHost jobs(token);
  ScriptedExport run{jobs, token, {}, 0};
  PlotExportRun card;
  int pumps = 0;
  // WHEN the user presses Stop in a frame drawn while the plot runs
  jobs.set_pump(
      [&] {
        if (run.lines.size() == 3 && ++pumps == 5) CHECK(card.stop(jobs));
      },
      0ms);
  card.begin("inv.pnm");
  const cmd::CommandResult result = jobs.run(PlotRouteJobKind::export_plot, "inv.pnm", [&] {
    return run_export_lines(kCellLines, jobs, [&run](const std::string& line) { return run(line); });
  });
  // THEN the plot ends at its next check, the box is restored, and the
  // dialog shows the export as interrupted
  CHECK(run.plot_steps < kCap);
  CHECK(run.lines == kCellLines);
  CHECK(card.finish(result) == "▲ [Interrupted]");
}

TEST_CASE("Stop before the plot line skips it and still restores the box", EXPORT_REQ) {
  std::atomic<bool> token{false};
  PlotRouteJobHost jobs(token);
  ScriptedExport run{jobs, token, {}, 0};
  PlotExportRun card;
  jobs.set_pump(
      [&] {
        if (run.lines.size() == 2) (void)card.stop(jobs);  // after `box values`
      },
      0ms);
  card.begin("inv.pnm");
  const cmd::CommandResult result = jobs.run(PlotRouteJobKind::export_plot, "inv.pnm", [&] {
    return run_export_lines(kCellLines, jobs, [&run](const std::string& line) { return run(line); });
  });
  CHECK(run.lines == std::vector<std::string>{"pushbox", "box values -10i -20i 200i 100i", "popbox"});
  CHECK(interrupted(result));
  CHECK_FALSE(token.load());
  CHECK(card.finish(result) == "▲ [Interrupted]");
}

TEST_CASE("an export with no Stop runs every line", EXPORT_REQ) {
  std::atomic<bool> token{false};
  PlotRouteJobHost jobs(token);
  std::vector<std::string> lines;
  const cmd::CommandResult result = jobs.run(PlotRouteJobKind::export_plot, "inv.ps", [&] {
    return run_export_lines({"plot postscript inv.ps"}, jobs, [&](const std::string& line) {
      lines.push_back(line);
      return cmd::CommandResult::success();
    });
  });
  CHECK(result.ok());
  CHECK(lines == std::vector<std::string>{"plot postscript inv.ps"});
  PlotExportRun card;
  CHECK_FALSE(card.stop(jobs));  // nothing runs
}

// --- the maze helper -------------------------------------------------------------------------

namespace {

/// The window's run_script_action for the helper's lines: `iroute route`
/// searches until the token is set (or a step limit), reporting as it goes;
/// it answers "Route best before interrupt" when stopped, as Magic's
/// irouter does after SigInterruptPending.
struct ScriptedRouter {
  PlotRouteJobHost& jobs;
  std::atomic<bool>& token;
  std::vector<std::string> lines;
  int search_steps = 0;

  cmd::CommandResult operator()(const std::string& line) {
    lines.push_back(line);
    if (line == "drc status") return cmd::CommandResult::success(cmd::Value{1});
    if (!line.starts_with("iroute route")) return cmd::CommandResult::success();
    for (search_steps = 0; search_steps < kCap; ++search_steps) {
      jobs.checkpoint();
      if (token.exchange(false)) return cmd::CommandResult::success(cmd::Value{"Route best before interrupt"});
    }
    return cmd::CommandResult::success(cmd::Value{"Route success"});
  }

  [[nodiscard]] std::vector<std::string> routes() const {
    std::vector<std::string> out;
    for (const std::string& l : lines) {
      if (l.starts_with("iroute route")) out.push_back(l);
    }
    return out;
  }
};

}  // namespace

TEST_CASE("Interrupt during a helper run", HELPER_REQ) {
  // Q-LEGACY-139 (native, both modes): the run ends after the current route;
  // nets not yet tried stay selected.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    std::atomic<bool> token{false};
    PlotRouteJobHost jobs(token);
    ScriptedRouter router{jobs, token, {}, 0};
    std::vector<std::pair<std::string, bool>> printed;
    JobMazeHost host(jobs, [&router](const std::string& line) { return router(line); },
                     [&printed](const std::string& text, bool error) { printed.emplace_back(text, error); });
    MazeHelperModel model{compat};
    model.load_netlist_text(" h\na\nb\nc\n\nd\ne\n\nf\ng\n", "f.net", host);
    model.select_all(MazeList::unrouted);
    router.lines.clear();
    // GIVEN a Route run over three nets; WHEN the user presses Interrupt in a
    // frame drawn while the second route ({a b c}'s b → c) searches
    int pumps = 0;
    jobs.set_pump(
        [&] {
          if (router.routes().size() == 2 && ++pumps == 4) {
            CHECK(model.running());
            CHECK(jobs.request_cancel());
          }
        },
        0ms);
    const MazeRouteReport report = model.route_job(jobs, host);
    // THEN that route ends at its next check (accepted as Magic accepts
    // "Route best before interrupt"), the run ends after it, and the nets not
    // yet tried stay selected in the unrouted list
    CHECK(router.search_steps < kCap);
    CHECK(report.interrupted);
    CHECK(router.routes() == std::vector<std::string>{"iroute route -slabel a -dlabel b -timeout 3",
                                                      "iroute route -slabel b -dlabel c -timeout 3"});
    REQUIRE(model.nets(MazeList::routed).size() == 1);
    CHECK(net_text(model.nets(MazeList::routed).front().pins) == "{a b c}");
    REQUIRE(model.nets(MazeList::unrouted).size() == 2);
    CHECK(model.nets(MazeList::unrouted)[0].selected);
    CHECK(model.nets(MazeList::unrouted)[1].selected);
    CHECK(router.lines.back() == "drc on");  // the run's own clean-up still runs
    CHECK_FALSE(token.load());
    CHECK_FALSE(model.running());
  }
}

TEST_CASE("regression: Interrupt between two commands of a helper run tries no further net", HELPER_REQ) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    std::atomic<bool> token{false};
    PlotRouteJobHost jobs(token);
    ScriptedRouter router{jobs, token, {}, 0};
    JobMazeHost host(jobs, [&router](const std::string& line) { return router(line); },
                     [](const std::string&, bool) {});
    MazeHelperModel model{compat};
    model.load_netlist_text(" h\na\nb\n\nd\ne\n", "f.net", host);
    model.select_all(MazeList::unrouted);
    router.lines.clear();
    // The click lands in the frame drawn after `drc off`, before any route.
    jobs.set_pump(
        [&] {
          if (!router.lines.empty() && router.lines.back() == "drc off") (void)jobs.request_cancel();
        },
        0ms);
    const MazeRouteReport report = model.route_job(jobs, host);
    CHECK(report.interrupted);
    CHECK(router.routes().empty());
    CHECK_FALSE(token.load());  // no command was running: the token is left alone
    REQUIRE(model.nets(MazeList::unrouted).size() == 2);
    CHECK(model.nets(MazeList::unrouted)[0].selected);
    CHECK(model.nets(MazeList::unrouted)[1].selected);
    CHECK(router.lines.back() == "drc on");
  }
}

TEST_CASE("the helper takes no other action while a Route run goes", HELPER_REQ) {
  std::atomic<bool> token{false};
  PlotRouteJobHost jobs(token);
  ScriptedRouter router{jobs, token, {}, 0};
  JobMazeHost host(jobs, [&router](const std::string& line) { return router(line); },
                   [](const std::string&, bool) {});
  MazeHelperModel model;
  model.load_netlist_text(" h\na\nb\n\nd\ne\n", "f.net", host);
  model.select_all(MazeList::unrouted);
  bool tried = false;
  jobs.set_pump(
      [&] {
        if (tried || router.routes().size() != 1) return;
        tried = true;
        // Clicks in a frame drawn mid-run: a new netlist, Sort, Fence and
        // the lists change nothing (on origin/main a Load here replaced the
        // lists under the running loop).
        model.load_netlist_text(" h\nx\ny\n", "other.net", host);
        model.sort(host);
        model.fence(host);
        model.clear_selection(MazeList::unrouted);
        CHECK_FALSE(model.fenced());
        CHECK(model.netlist_label() == "f.net");
      },
      0ms);
  const MazeRouteReport report = model.route_job(jobs, host);
  CHECK(tried);
  CHECK(report.routed == 2);
  CHECK(model.nets(MazeList::unrouted).empty());
}
