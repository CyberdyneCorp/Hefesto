// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Launch, re-attach, status, cancellation and the end of a run
// (run/session.hpp).
//
// Owner: RUN.

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <system_error>

#include "digital/run/json_detail.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/run/progress.hpp"
#include "hefesto/digital/run/session.hpp"

namespace hefesto::digital::run {

namespace {

/// The tags with Hefesto per-run data (`.hefesto/runs/*`).
std::vector<std::string> data_tags(platform::FileSystem& fs, const platform::Path& design_dir, const RunLimits& limits) {
  std::vector<std::string> tags;
  const auto entries = fs.list(design_dir / ".hefesto" / "runs");
  if (!entries) {
    return tags;
  }
  for (const platform::Path& entry : entries.value()) {
    if (tags.size() >= limits.runs_listed) {
      break;
    }
    if (valid_tag(entry.filename().string())) {
      tags.push_back(entry.filename().string());
    }
  }
  return tags;
}

bool recorded_running(platform::FileSystem& fs, const platform::Path& design_dir, const std::string& tag,
                      const RunLimits& limits) {
  const auto record = read_record(fs, design_dir, tag, limits);
  return !record || record.value().status == status_name(RunStatus::running);
}

RunRecord minimal_record(std::string_view tag) {
  RunRecord r;
  r.tag = std::string{tag};
  return r;
}

const StepList* steps_for(const RunRecord& record) {
  std::string flow = "Classic";
  for (std::size_t i = 0; i + 1 < record.argv.size(); ++i) {
    if (record.argv[i] == "--flow") {
      flow = record.argv[i + 1];
    }
  }
  return bundled_steps(record.version, flow);
}

}  // namespace

diag::Outcome<ActiveRun> launch_run(FlowRuntime& runtime, platform::FileSystem& fs, platform::Clock& clock,
                                    PreparedRun& prepared) {
  const platform::Path& design = prepared.request.design_dir;
  const std::string& tag = prepared.request.tag;
  if (auto made = fs.create_directories(data_dir(design, tag)); !made) {
    return made.error();
  }
  prepared.record.started = iso_local(clock.wall_now());
  if (auto written = write_record(fs, design, prepared.record); !written) {
    return written.error();
  }
  auto started = runtime.host().start(prepared.launch);
  if (!started) {
    prepared.record.status = std::string{status_name(RunStatus::failed)};
    prepared.record.ended = iso_local(clock.wall_now());
    (void)write_record(fs, design, prepared.record);
    return started.error();
  }
  ProcessHandle handle = std::move(started).value();
  handle.record.launched = prepared.record.started;
  if (auto written = fs.write_atomic(process_path(design, tag), process_json(handle.record)); !written) {
    (void)runtime.host().signal(handle, Signal::kill);
    return written.error();
  }
  ActiveRun run{design, tag, handle, false};
  runtime.add_active(run);
  return run;
}

diag::Outcome<RunRecord> finish_run(FlowRuntime& runtime, platform::FileSystem& fs, platform::Clock& clock,
                                    const platform::Path& design_dir, std::string_view tag,
                                    std::optional<int> exit_status, bool cancelled) {
  auto snap = take_snapshot(fs, run_dir(design_dir, tag), runtime.limits, false);
  const RunDirSnapshot snapshot = snap ? snap.value() : RunDirSnapshot{};
  auto read = read_record(fs, design_dir, tag, runtime.limits);
  RunRecord record = read ? std::move(read).value() : minimal_record(tag);
  record.status = std::string{status_name(classify(exit_status, snapshot, cancelled))};
  record.exit_status = exit_status;
  record.ended = iso_local(clock.wall_now());
  runtime.remove_active(design_dir);
  if (auto written = write_record(fs, design_dir, record); !written) {
    return written.error();
  }
  return record;
}

std::optional<ProcessHandle> live_process(FlowRuntime& runtime, platform::FileSystem& fs,
                                          const platform::Path& design_dir, std::string_view tag) {
  if (const auto active = runtime.active_on(design_dir); active && active->tag == tag) {
    return active->handle;
  }
  const auto record = read_process(fs, design_dir, tag, runtime.limits);
  if (!record) {
    return std::nullopt;
  }
  return runtime.host().reattach(record.value());
}

std::optional<std::string> active_tag(FlowRuntime& runtime, platform::FileSystem& fs,
                                      const platform::Path& design_dir) {
  if (const auto active = runtime.active_on(design_dir)) {
    if (runtime.host().poll(active->handle).running) {
      return active->tag;
    }
  }
  for (const std::string& tag : data_tags(fs, design_dir, runtime.limits)) {
    if (!recorded_running(fs, design_dir, tag, runtime.limits)) {
      continue;
    }
    const auto record = read_process(fs, design_dir, tag, runtime.limits);
    if (record && runtime.host().reattach(record.value())) {
      return tag;
    }
  }
  return std::nullopt;
}

diag::Outcome<CancelResult> cancel_run(FlowRuntime& runtime, platform::FileSystem& fs, platform::Clock& clock,
                                       const platform::Path& design_dir, std::string_view tag) {
  const auto handle = live_process(runtime, fs, design_dir, tag);
  if (!handle || !runtime.host().poll(*handle).running) {
    return diag::make(diag::codes::kCmdUsage, "Run " + std::string{tag} + " of " + design_dir.string() +
                                                  " is not running; nothing to cancel.");
  }
  runtime.mark_cancelled(design_dir);
  CancelResult result = cancel_sequence(runtime.host(), *handle, runtime.pacer());
  if (auto ended = finish_run(runtime, fs, clock, design_dir, tag, result.exit_status, true); !ended) {
    return ended.error();
  }
  return result;
}

diag::Outcome<StatusReport> run_status(FlowRuntime& runtime, platform::FileSystem& fs, platform::Clock& clock,
                                       const platform::Path& design_dir, std::string_view tag) {
  if (!fs.exists(run_dir(design_dir, tag)) && !fs.exists(data_dir(design_dir, tag))) {
    return diag::make(diag::codes::kCmdUsage, "No run " + std::string{tag} + " in " + design_dir.string() + ".");
  }
  auto read = read_record(fs, design_dir, tag, runtime.limits);
  const RunRecord record = read ? std::move(read).value() : minimal_record(tag);
  StatusReport report;
  auto snap = take_snapshot(fs, run_dir(design_dir, tag), runtime.limits);
  if (snap) {
    report.progress = read_progress(snap.value(), steps_for(record));
  }
  const auto handle = live_process(runtime, fs, design_dir, tag);
  const ProcessState state = handle ? runtime.host().poll(*handle) : ProcessState{false, std::nullopt};
  report.attached = handle && state.running;
  if (report.attached) {
    report.status = RunStatus::running;
    return report;
  }
  if (record.status == status_name(RunStatus::running) && read) {
    const bool cancelled = runtime.active_on(design_dir).value_or(ActiveRun{}).cancelled;
    auto ended = finish_run(runtime, fs, clock, design_dir, tag, state.exit_status, cancelled);
    if (!ended) {
      return ended.error();
    }
    report.status = parse_status(ended.value().status).value_or(RunStatus::failed);
    report.exit_status = ended.value().exit_status;
    return report;
  }
  report.status = parse_status(record.status).value_or(classify(record.exit_status, snap.ok() ? snap.value() : RunDirSnapshot{}, false));
  report.exit_status = record.exit_status;
  return report;
}

diag::Outcome<RunRecord> watch_until_end(FlowRuntime& runtime, platform::FileSystem& fs, platform::Clock& clock,
                                         const ActiveRun& run, const std::function<void(const WatchUpdate&)>& on_update) {
  auto read = read_record(fs, run.design_dir, run.tag, runtime.limits);
  const RunRecord record = read ? std::move(read).value() : minimal_record(run.tag);
  RunWatcher watcher{fs, runtime.pacer(), run_dir(run.design_dir, run.tag), steps_for(record), {}, runtime.limits};
  ProcessState state = runtime.host().poll(run.handle);
  while (state.running) {
    if (on_update) {
      on_update(watcher.poll());
    }
    runtime.pacer().sleep_for(kWatchInterval);
    state = runtime.host().poll(run.handle);
  }
  if (on_update) {
    on_update(watcher.poll());
  }
  const bool cancelled = runtime.active_on(run.design_dir).value_or(ActiveRun{}).cancelled;
  return finish_run(runtime, fs, clock, run.design_dir, run.tag, state.exit_status, cancelled);
}

bool set_run_option(LaunchOptions& o, std::string_view name, const std::string& value) {
  using Text = std::string& (*)(LaunchOptions&);
  using Optional = std::optional<std::string>& (*)(LaunchOptions&);
  static constexpr std::pair<std::string_view, Text> kTexts[] = {
      {"-tag", [](LaunchOptions& x) -> std::string& { return x.tag; }},
      {"-pdk", [](LaunchOptions& x) -> std::string& { return x.pdk; }},
      {"-scl", [](LaunchOptions& x) -> std::string& { return x.scl; }},
      {"-install", [](LaunchOptions& x) -> std::string& { return x.installation; }}};
  static constexpr std::pair<std::string_view, Optional> kOptionals[] = {
      {"-flow", [](LaunchOptions& x) -> std::optional<std::string>& { return x.flow; }},
      {"-from", [](LaunchOptions& x) -> std::optional<std::string>& { return x.steps.from; }},
      {"-to", [](LaunchOptions& x) -> std::optional<std::string>& { return x.steps.to; }},
      {"-only", [](LaunchOptions& x) -> std::optional<std::string>& { return x.steps.only; }},
      {"-rerun", [](LaunchOptions& x) -> std::optional<std::string>& { return x.rerun_of; }}};
  for (const auto& [n, field] : kTexts) {
    if (n == name) {
      field(o) = value;
      return true;
    }
  }
  for (const auto& [n, field] : kOptionals) {
    if (n == name) {
      field(o) = value;
      return true;
    }
  }
  if (name == "-skip") {
    o.steps.skip.push_back(value);
    return true;
  }
  if (name == "-resume") {
    o.resume = true;
    o.tag = value;
    return true;
  }
  unsigned jobs = 0;
  const auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), jobs);
  const bool number = ec == std::errc{} && ptr == value.data() + value.size() && jobs > 0;
  if (name == "-j" && number) {
    o.jobs = jobs;
  }
  return name == "-j" && number;
}

diag::Outcome<std::pair<platform::Path, std::string>> split_run_dir(const platform::Path& path) {
  std::error_code ec;
  const platform::Path abs = std::filesystem::absolute(path, ec).lexically_normal();
  platform::Path dir = abs;
  if (dir.filename().empty()) {
    dir = dir.parent_path();  // a trailing separator
  }
  const std::string tag = dir.filename().string();
  if (!valid_tag(tag) || dir.parent_path().filename() != "runs") {
    return diag::make(diag::codes::kCmdUsage, path.string() + " is not a run directory (<design dir>/runs/<tag>).");
  }
  return std::make_pair(dir.parent_path().parent_path(), tag);
}

}  // namespace hefesto::digital::run
