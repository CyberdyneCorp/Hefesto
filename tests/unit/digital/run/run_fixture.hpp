// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared helpers of the RUN unit tests: a scripted in-memory process host
// (no process is ever started), a design folder on disk with a registered
// installation and a PDK store, and the runtime reset between tests.
//
// Owner: RUN.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "digital_fixture.hpp"
#include "hefesto/app/settings_stack.hpp"
#include "hefesto/digital/install/install.hpp"
#include "hefesto/digital/run/host.hpp"
#include "hefesto/digital/run/launch.hpp"
#include "hefesto/digital/run/session.hpp"
#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"


namespace hefesto::digital::test {

/// A process host whose processes are scripts: `on_start` writes their
/// output (it may also grow a run directory); each process ends after
/// `polls_to_exit` polls (never when negative) with `exit_status`; signals
/// are recorded and `ends_on` decides which one ends it.
class ScriptedHost final : public run::FlowProcessHost {
 public:
  struct Process {
    run::FlowLaunch launch;
    int polls = 0;
    bool ended = false;
    int exit_status = 0;
  };

  bool supported_ = true;
  bool elevated_ = false;
  run::Environment own{{"HOME", "/home/u"}, {"PATH", "/usr/bin:/bin"}, {"SHELL", "/bin/sh"}};
  int polls_to_exit = 1;  // flow launches
  int query_polls = 1;    // version queries and login shells
  int exit_status = 0;
  std::function<void(const run::FlowLaunch&)> on_start;
  std::function<bool(run::Signal)> ends_on = [](run::Signal s) { return s == run::Signal::kill; };
  std::vector<run::FlowLaunch> starts;
  std::vector<run::Signal> signals;
  std::map<std::int64_t, Process> processes;
  std::int64_t next_pid = 4242;
  std::optional<run::ProcessRecord> alive;  // what reattach accepts

  [[nodiscard]] bool supported() const noexcept override { return supported_; }
  [[nodiscard]] bool elevated() const noexcept override { return elevated_; }
  [[nodiscard]] run::Environment own_environment() const override { return own; }

  [[nodiscard]] diag::Outcome<run::ProcessHandle> start(const run::FlowLaunch& launch) override {
    starts.push_back(launch);
    if (on_start) {
      on_start(launch);
    }
    const std::int64_t pid = next_pid++;
    const bool flow = std::find(launch.argv.begin(), launch.argv.end(), "--run-tag") != launch.argv.end();
    processes[pid] = Process{launch, 0, false, flow ? exit_status : 0};  // queries succeed
    return run::ProcessHandle{run::ProcessRecord{pid, pid, "start-" + std::to_string(pid), ""}, true};
  }

  [[nodiscard]] run::ProcessState poll(const run::ProcessHandle& handle) override {
    auto it = processes.find(handle.record.pid);
    if (it == processes.end()) {
      const bool live = alive && alive->pid == handle.record.pid && alive->start_time == handle.record.start_time;
      return {live, std::nullopt};
    }
    Process& p = it->second;
    const bool flow = std::find(p.launch.argv.begin(), p.launch.argv.end(), "--run-tag") != p.launch.argv.end();
    const int limit = flow ? polls_to_exit : query_polls;
    if (!p.ended && limit >= 0 && ++p.polls >= limit) {
      p.ended = true;
    }
    return p.ended ? run::ProcessState{false, p.exit_status} : run::ProcessState{true, std::nullopt};
  }

  [[nodiscard]] diag::Status signal(const run::ProcessHandle& handle, run::Signal signal) override {
    signals.push_back(signal);
    auto it = processes.find(handle.record.pid);
    if (it != processes.end() && ends_on(signal)) {
      it->second.ended = true;
      it->second.exit_status = 128 + (signal == run::Signal::kill ? 9 : signal == run::Signal::terminate ? 15 : 2);
    }
    return diag::Done{};
  }

  [[nodiscard]] std::optional<run::ProcessHandle> reattach(const run::ProcessRecord& record) override {
    if (alive && alive->pid == record.pid && alive->start_time == record.start_time) {
      return run::ProcessHandle{record, false};
    }
    return std::nullopt;
  }

  /// The flow launches (not version queries or login shells).
  [[nodiscard]] std::size_t flow_starts() const {
    std::size_t n = 0;
    for (const run::FlowLaunch& l : starts) {
      if (std::find(l.argv.begin(), l.argv.end(), "--run-tag") != l.argv.end()) {
        ++n;
      }
    }
    return n;
  }

  /// A `--bare-version` (or login shell) script printing `out` on stdout.
  void answer(std::string out, std::string err = {}) {
    on_start = [out = std::move(out), err = std::move(err)](const run::FlowLaunch& l) {
      write_file(l.stdout_path, out);
      if (l.stderr_path) {
        write_file(*l.stderr_path, err);
      }
    };
  }
};

/// A time point whose local time is `y-m-d h:mi:s` (format_tag reads local time).
inline std::chrono::system_clock::time_point local_time(int y, int mo, int d, int h, int mi, int s) {
  std::tm tm{};
  tm.tm_year = y - 1900;
  tm.tm_mon = mo - 1;
  tm.tm_mday = d;
  tm.tm_hour = h;
  tm.tm_min = mi;
  tm.tm_sec = s;
  tm.tm_isdst = -1;
  return std::chrono::system_clock::from_time_t(std::mktime(&tm));
}

/// The installation used by most tests: native, version 3.0.17.
inline install::Installation native_install(std::string target = "/opt/ll/bin/librelane") {
  return install::Installation{"ll", install::LaunchMode::native, std::move(target), {}, {}, "3.0.17"};
}

/// A store holding sky130A at `commit`, enabled, with sky130_fd_sc_hd.
inline run::PdkInventory sky130_store(std::string root, std::string commit = "8afc8346a57fe1ab7934ba5a6056ea8b43078e71") {
  run::PdkInventory store;
  store.root = std::move(root);
  store.entries.push_back(run::PdkVariantEntry{"sky130", "sky130A", std::move(commit), true, {"sky130_fd_sc_hd"}});
  return store;
}

/// A design folder on disk, the runtime pointed at a scripted host, a
/// preferences file in the scratch folder and an installation registered.
struct RunWorld {
  Scratch scratch;
  platform::LocalFileSystem fs;
  platform::FixedClock clock{local_time(2026, 11, 6, 14, 3, 9)};
  app::SettingsStack settings;
  std::shared_ptr<ScriptedHost> host = std::make_shared<ScriptedHost>();
  std::shared_ptr<run::ManualPacer> pacer = std::make_shared<run::ManualPacer>();
  run::PdkInventory pdks;
  std::filesystem::path design;
  std::vector<std::string> asked;  // the confirmation codes asked, in order
  bool answer = true;

  RunWorld() {
    design = scratch.dir / "spm";
    write_file(design / "config.yaml", "DESIGN_NAME: spm\nVERILOG_FILES: dir::src/*.v\n");
    write_file(design / "src" / "spm.v", "module spm; endmodule\n");
    pdks = sky130_store((scratch.dir / "pdks").string());
    run::FlowRuntime& rt = run::flow_runtime();
    rt.set_host(host);
    rt.set_pacer(pacer);
    rt.platform = HostPlatform::desktop;
    rt.preferences = scratch.dir / "prefs" / "preferences.json";
    rt.scratch = scratch.dir / "flow-scratch";
    rt.limits = run::RunLimits{};
    rt.set_login_environment(run::Environment{{"HOME", "/home/u"}, {"PATH", "/usr/bin:/bin"}});
    install::write_installations(settings, {native_install()});
    host->answer("3.0.17\n");
  }
  ~RunWorld() {
    run::FlowRuntime& rt = run::flow_runtime();
    rt.remove_active(design);
    rt.set_host(nullptr);
    rt.set_pacer(nullptr);
    rt.preferences.clear();
    rt.scratch.clear();
  }
  RunWorld(const RunWorld&) = delete;
  RunWorld& operator=(const RunWorld&) = delete;

  run::Confirm confirm() {
    return [this](std::string_view code, const std::string&) {
      asked.emplace_back(code);
      return answer;
    };
  }

  diag::Outcome<run::PreparedRun> prepare(run::LaunchOptions options = {}) {
    return run::prepare_run(run::flow_runtime(),
                            run::PrepareInputs{fs, clock, settings, pdks, design, std::move(options), confirm()});
  }

  /// prepare + launch; the scripted process grows nothing unless on_start says so.
  diag::Outcome<run::ActiveRun> launch(run::LaunchOptions options = {}) {
    auto prepared = prepare(std::move(options));
    if (!prepared) {
      return prepared.error();
    }
    return run::launch_run(run::flow_runtime(), fs, clock, prepared.value());
  }
};

}  // namespace hefesto::digital::test
