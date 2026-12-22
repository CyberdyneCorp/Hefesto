// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `lvs` arguments, input resolution and the background run (lvs-command
// "lvs command syntax", "Setup file and input resolution", "Execution
// model", "Headless LVS"; Q-LVS-31).
//
// Owner: LVSCMD.

#include "hefesto/lvs/cmd/lvs_command.hpp"

#include <algorithm>
#include <exception>
#include <future>
#include <iterator>
#include <memory>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/lvs/cmd/codes.hpp"
#include "hefesto/lvs/cmd/run_host.hpp"
#include "hefesto/pcell/framework/tcl_list.hpp"

namespace hefesto::lvs {

namespace {

constexpr std::size_t kMaxNoFlattenEntries = 65536;
constexpr std::size_t kMaxNoFlattenEntry = 4096;
// The largest -noflatten file or list read: every entry at its longest,
// each on its own line.
constexpr std::size_t kMaxNoFlattenFileBytes = kMaxNoFlattenEntries * (kMaxNoFlattenEntry + 1);

diag::Diagnostic usage(std::string text) {
  return diag::make(cmd_codes::kUsage, std::move(text));
}

/// Sets the flag of an exact option word; false when `word` is none.
bool take_option(const std::string& word, LvsArguments& out) {
  if (word == "-list") {
    out.list = true;
  } else if (word == "-json") {
    out.json = true;
  } else if (word == "-blackbox") {
    out.blackbox = true;
  } else if (word.starts_with("-noflatten=")) {
    out.noflatten = word.substr(11);
  } else {
    return false;
  }
  return true;
}

}  // namespace

diag::Outcome<LvsArguments> parse_lvs_arguments(const std::vector<std::string>& args) {
  LvsArguments out;
  std::vector<std::string> positional;
  for (const auto& word : args) {
    if (word == "-layout" && positional.empty() && !out.layout) {
      out.layout = true;
    } else if (!take_option(word, out)) {
      if (word.starts_with('-') && word.size() > 1) {
        return usage("lvs: unknown option \"" + word + "\".");
      }
      positional.push_back(word);
    }
  }
  if (positional.size() < 2 || positional.size() > 4) {
    return usage("Usage: lvs <name1> <name2> [<setup> [<log>]] [-list] [-json] [-blackbox] "
                 "[-noflatten=<file-or-list>]");
  }
  out.name1 = positional[0];
  out.name2 = positional[1];
  if (positional.size() > 2) {
    out.setup = positional[2];
  }
  if (positional.size() > 3) {
    out.log = positional[3];
  }
  return out;
}

diag::Outcome<NetlistName> parse_netlist_name(std::string_view word) {
  auto parts = pcell::split_tcl_list(word);
  if (!parts || parts.value().empty() || parts.value().size() > 2) {
    return usage("lvs: a name is a file or a list {file cell}: \"" + std::string{word} + "\".");
  }
  NetlistName name;
  name.file = parts.value()[0];
  if (parts.value().size() == 2) {
    name.cell = parts.value()[1];
  }
  return name;
}

bool logging_off(std::string_view log) noexcept {
  return log.find("nolog") != std::string_view::npos;
}

std::vector<platform::Path> setup_candidates(std::string_view name, std::string_view active_pdk,
                                             const std::vector<platform::Path>& pdk_roots) {
  std::vector<platform::Path> candidates{platform::Path{std::string{name}}};
  const platform::Path given{std::string{name}};
  if (given.has_parent_path() || active_pdk.empty() || name.empty()) {
    return candidates;
  }
  const std::string pdk{active_pdk};
  for (const auto& root : pdk_roots) {
    const auto folder = root / pdk / "libs.tech" / "netgen";
    candidates.push_back(folder / given);
    if (name == active_pdk) {
      candidates.push_back(folder / (pdk + "_setup.tcl"));
    }
  }
  return candidates;
}

std::optional<platform::Path> resolve_setup(platform::FileSystem& files, std::string_view name,
                                            std::string_view active_pdk,
                                            const std::vector<platform::Path>& pdk_roots) {
  for (const auto& candidate : setup_candidates(name, active_pdk, pdk_roots)) {
    if (files.exists(candidate)) {
      return candidate;
    }
  }
  return std::nullopt;
}

namespace {

diag::Diagnostic noflatten_limit() {
  return diag::make(cmd_codes::kNoFlattenLimit, "lvs: the -noflatten list is limited to " +
                                                    std::to_string(kMaxNoFlattenEntries) + " entries of at most " +
                                                    std::to_string(kMaxNoFlattenEntry) + " bytes.");
}

/// Appends `words` to `entries`; false when that passes either limit.
bool add_entries(std::vector<std::string>& entries, std::vector<std::string> words) {
  const bool too_long = std::any_of(words.begin(), words.end(),
                                    [](const std::string& e) { return e.size() > kMaxNoFlattenEntry; });
  if (too_long || words.size() > kMaxNoFlattenEntries - entries.size()) {
    return false;
  }
  entries.insert(entries.end(), std::make_move_iterator(words.begin()), std::make_move_iterator(words.end()));
  return true;
}

diag::Outcome<std::vector<std::string>> noflatten_file(const std::string& text) {
  std::vector<std::string> entries;
  std::size_t start = 0;
  while (start <= text.size()) {
    const auto end = std::min(text.find('\n', start), text.size());
    const auto line = std::string_view{text}.substr(start, end - start);
    start = end + 1;
    auto words = pcell::split_tcl_list(line);
    if (!words) {
      return usage("lvs: bad line in the -noflatten file: " + words.error().text);
    }
    if (words.value().empty() || words.value().front().starts_with('#')) {
      continue;
    }
    if (!add_entries(entries, std::move(words).value())) {
      return noflatten_limit();  // checked per line: the work stays within the limit
    }
  }
  return entries;
}

}  // namespace

diag::Outcome<std::vector<std::string>> parse_noflatten(std::string_view value, platform::FileSystem& files) {
  const platform::Path path{std::string{value}};
  if (!value.empty() && files.exists(path)) {
    auto text = files.read_at_most(path, kMaxNoFlattenFileBytes + 1);
    if (!text) {
      return text.error();
    }
    if (text.value().size() > kMaxNoFlattenFileBytes) {
      return noflatten_limit();
    }
    return noflatten_file(text.value());
  }
  if (value.size() > kMaxNoFlattenFileBytes) {
    return noflatten_limit();
  }
  auto words = pcell::split_tcl_list(value);
  if (!words) {
    return usage("lvs: bad -noflatten list: " + words.error().text);
  }
  std::vector<std::string> entries;
  if (!add_entries(entries, std::move(words).value())) {
    return noflatten_limit();
  }
  return entries;
}

void apply_setup(const SetupState& setup, RunOptions& options) {
  options.equated_classes.insert(options.equated_classes.end(), setup.equated_classes.begin(),
                                 setup.equated_classes.end());
  options.equated.insert(options.equated.end(), setup.equated.begin(), setup.equated.end());
  for (const auto& cell : setup.no_flatten) {
    (cell.circuit == 1 ? options.prohibited1 : options.prohibited2).push_back(cell.cell);
  }
  options.blackbox = options.blackbox || setup.auto_blackbox;
  options.strict_topology = setup.strict_topology;
  options.parallel_open = setup.parallel_open;
  options.widths = ColumnWidths{setup.column_left, setup.column_right};
}

std::string progress_text(std::string_view cell1, std::string_view cell2, std::size_t index, std::size_t count) {
  return std::to_string(index + 1) + "/" + std::to_string(count) + " " + std::string{cell1} + " vs " +
         std::string{cell2};
}

int headless_status(const LvsResult& result) noexcept {
  if (result.input_error) {
    return 2;
  }
  return result.clean && !result.cancelled ? 0 : 1;
}

Session::InputStamp stamp_input(platform::FileSystem& files, const platform::Path& path) {
  return Session::InputStamp{path.string(), files.modified_time(path)};
}

namespace {

class CallbackProgress final : public ProgressSink {
 public:
  explicit CallbackProgress(const std::function<void(const std::string&)>& callback) : callback_(callback) {}
  void pair_started(std::string_view cell1, std::string_view cell2, std::size_t index, std::size_t count) override {
    if (callback_) {
      callback_(progress_text(cell1, cell2, index, count));
    }
  }

 private:
  const std::function<void(const std::string&)>& callback_;
};

}  // namespace

namespace {

/// The result of a run that ended without one (an exception or a dropped
/// task): an input error, so that the headless status is 2.
LvsResult failed_run(const std::string& why) {
  LvsResult failed;
  failed.input_error = true;
  failed.diagnostics.push_back(diag::make(cmd_codes::kNetlist, "LVS run failed: " + why));
  return failed;
}

/// Runs the job on the calling thread and fulfils `done`. A task must not
/// throw: every exception becomes a failed run instead of leaving the caller
/// waiting.
void run_task(LvsJob& job, std::promise<LvsResult>& done) {
  try {
    CallbackProgress progress{job.on_progress};
    done.set_value(run_lvs_in_place(job.first, job.second, job.setup, job.options, progress));
  } catch (const std::exception& e) {
    done.set_value(failed_run(e.what()));
  } catch (...) {
    done.set_value(failed_run("unknown error"));
  }
}

/// Clears `Session::running` when the run ends, however it ends.
class RunningGuard {
 public:
  explicit RunningGuard(Session& session) : session_(session) {}
  RunningGuard(const RunningGuard&) = delete;
  RunningGuard& operator=(const RunningGuard&) = delete;
  RunningGuard(RunningGuard&&) = delete;
  RunningGuard& operator=(RunningGuard&&) = delete;
  ~RunningGuard() { session_.running.reset(); }

 private:
  Session& session_;
};

/// Waits for `future`, letting the host draw about every interval. A host
/// that throws is ignored: the task refers to the job, so the wait must not
/// end before the task does.
LvsResult wait_for(std::future<LvsResult>& future, RunHost* host) {
  if (host != nullptr) {
    const auto interval = host->wait_interval();
    while (future.wait_for(interval) != std::future_status::ready) {
      try {
        host->run_waiting();
      } catch (...) {  // NOLINT(bugprone-empty-catch): see above
      }
    }
  }
  return future.get();
}

/// Submits the job and waits for its result; a task the executor drops
/// (broken promise on shutdown) or cannot take is a failed run.
LvsResult submit_and_wait(platform::TaskExecutor& tasks, LvsJob& job, RunHost* host) {
  try {
    // The task owns the promise: a task the executor destroys unrun breaks
    // it, and future.get() throws instead of waiting forever.
    auto done = std::make_shared<std::promise<LvsResult>>();
    auto future = done->get_future();
    tasks.submit([&job, promise = std::move(done)] { run_task(job, *promise); });
    return wait_for(future, host);
  } catch (const std::exception& e) {
    return failed_run(e.what());
  }
}

/// Adds the host's progress to the job's own callback.
void route_progress(LvsJob& job, RunHost* host) {
  if (host == nullptr) {
    return;
  }
  job.on_progress = [own = std::move(job.on_progress), host](const std::string& text) {
    if (own) {
      own(text);
    }
    host->run_progress(text);
  };
}

/// The console's session database (Session::loaded): with netgen-compat ON
/// each netlist file side stays as the run left it.
void keep_loaded(Session& session, LvsJob& job) {
  if (!session.console || !job.options.netgen_compat) {
    return;
  }
  // M9 R11: the files of the last compared pair stay `-circuit1` and
  // `-circuit2` for the console's later commands (NG-SET-14).
  session.console_circuits = {job.first.source.name, job.second.source.name};
  for (Circuit* side : {&job.first, &job.second}) {
    if (!side->names && !side->source.name.empty()) {
      session.loaded.insert_or_assign(side->source.name, std::move(*side));
    }
  }
}

/// Runs the job with the document marked running; records its outcome.
LvsResult run_marked(platform::TaskExecutor& tasks, Session& session, LvsJob& job,
                     std::vector<Session::InputStamp> stamps) {
  session.running = job.document;
  const RunningGuard guard{session};
  session.cancel->store(false);
  job.options.cancel.flag = session.cancel.get();
  RunHost* host = session.host;
  route_progress(job, host);
  if (host != nullptr) {
    host->run_started(job.document, session.cancel);
  }
  LvsResult result = submit_and_wait(tasks, job, host);
  session.last_results[job.document] = result;
  session.inputs[job.document] = std::move(stamps);
  session.layout_cells[job.document] = {job.layout_cells.begin(), job.layout_cells.end()};
  session.changed.erase(job.document);
  session.last_document = job.document;
  session.headless_status = headless_status(result);
  keep_loaded(session, job);
  return result;
}

}  // namespace

diag::Outcome<LvsResult> run_job(platform::TaskExecutor& tasks, Session& session, LvsJob job,
                                 std::vector<Session::InputStamp> stamps) {
  if (second_run(session, FrontEnd::headless) == SecondRun::refuse) {
    return busy_error(session);
  }
  LvsResult result = run_marked(tasks, session, job, std::move(stamps));
  if (RunHost* host = session.host; host != nullptr) {
    try {
      host->run_ended(job.document, result);
    } catch (...) {  // NOLINT(bugprone-empty-catch): a host must not throw (run_host.hpp)
    }
  }
  return result;
}

bool cancel_run(Session& session, std::string_view document) {
  if (!session.running || *session.running != document) {
    return false;
  }
  session.cancel->store(true);
  return true;
}

}  // namespace hefesto::lvs
