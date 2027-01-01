// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop Sign-off panel's toolkit-free session (see
// hefesto/tapeout/signoff/view/panel_session.hpp; design D15).
//
// Owner: SHELL (round 3).

#include "hefesto/tapeout/signoff/view/panel_session.hpp"

#include <algorithm>
#include <mutex>
#include <thread>
#include <utility>

#include "hefesto/tapeout/signoff/cmd/command.hpp"
#include "hefesto/tapeout/signoff/cmd/support.hpp"
#include "hefesto/tapeout/signoff/profile/program.hpp"

namespace hefesto::tapeout::signoff {

namespace {

constexpr std::string_view kSpecial = " \t\n\r;\"\\$[]{}";

bool balanced_braces(std::string_view text) {
  int depth = 0;
  for (const char c : text) {
    depth += c == '{' ? 1 : (c == '}' ? -1 : 0);
    if (depth < 0 || c == '\\') {
      return false;
    }
  }
  return depth == 0;
}

std::string result_line(const RunOutcome& outcome) {
  const RunResult& run = outcome.run;
  if (run.state != RunState::complete) {
    return run.run_id + ": incomplete (" + run.incomplete_reason + ")";
  }
  return run.run_id + (outcome.readiness.ready ? ": ready" : ": not ready");
}

}  // namespace

std::string tcl_word(std::string_view text) {
  if (!text.empty() && text.find_first_of(kSpecial) == std::string_view::npos) {
    return std::string{text};
  }
  if (balanced_braces(text)) {
    return "{" + std::string{text} + "}";
  }
  std::string out = "\"";
  for (const char c : text) {
    if (c == '"' || c == '\\' || c == '$' || c == '[' || c == ']') {
      out += '\\';
    }
    out += c;
  }
  return out + "\"";
}

/// The worker thread and what it shares with the UI thread.
struct SignoffPanelSession::Worker {
  std::thread thread;
  std::atomic<bool> running{true};
  std::mutex mutex;
  std::atomic<bool>* cancel_flag = nullptr;  // guarded by `mutex`
  bool cancel_requested = false;             // guarded by `mutex`
  std::optional<std::string> progress_item;  // guarded by `mutex`
  std::size_t progress_index = 0;
  std::size_t progress_count = 0;
  FinishedRun finished;  // written before `running` turns false

  ~Worker() {
    if (thread.joinable()) {
      thread.join();
    }
  }

  void set_flag(std::atomic<bool>* flag) {
    const std::lock_guard lock{mutex};
    cancel_flag = flag;
    if (flag != nullptr && cancel_requested) {
      flag->store(true);
    }
  }

  void cancel() {
    const std::lock_guard lock{mutex};
    cancel_requested = true;
    if (cancel_flag != nullptr) {
      cancel_flag->store(true);
    }
  }

  void progress(const ItemSpec& item, std::size_t index, std::size_t count) {
    const std::lock_guard lock{mutex};
    progress_item = item.title.empty() ? item.id : item.title;
    progress_index = index;
    progress_count = count;
  }
};

SignoffPanelSession::SignoffPanelSession(platform::PlatformServices services, bool magic_compat)
    : services_(services), magic_compat_(magic_compat) {}

SignoffPanelSession::~SignoffPanelSession() { wait(); }

std::vector<std::string> SignoffPanelSession::profile_ids() {
  std::vector<std::string> ids = generic_profile_ids();
  const std::vector<std::string> programs = builtin_program_profile_ids();
  ids.insert(ids.end(), programs.begin(), programs.end());
  return ids;
}

bool SignoffPanelSession::start_run(std::shared_ptr<const fill::WrittenLayouts> written) {
  if (busy() || settings_.input.empty()) {
    return false;
  }
  wait();  // a finished worker not polled yet
  worker_ = std::make_unique<Worker>();
  SignoffArguments args;
  args.subcommand = "run";
  args.positional = {settings_.input};
  args.profile = settings_.profile;
  args.out = settings_.out;
  Worker* worker = worker_.get();
  worker->finished.command = run_command();
  RegisterProviders providers = capture_ ? capture_() : RegisterProviders{};
  worker->thread = std::thread([this, worker, args, providers = std::move(providers), written = std::move(written)] {
    RunControls controls;
    controls.providers = providers;
    controls.written = written;
    controls.progress = [worker](const ItemSpec& item, std::size_t k, std::size_t n) { worker->progress(item, k, n); };
    controls.cancel_flag = [worker](std::atomic<bool>* flag) { worker->set_flag(flag); };
    auto outcome = run_with_arguments(args, services_, magic_compat_, controls);
    worker->finished.ok = outcome.ok();
    worker->finished.result = outcome.ok() ? result_line(outcome.value()) : outcome.error().code + ": " + outcome.error().text;
    worker->running.store(false);
  });
  model_.set_progress("starting", 0, 0);
  return true;
}

void SignoffPanelSession::cancel() {
  if (worker_) {
    worker_->cancel();
  }
}

bool SignoffPanelSession::busy() const noexcept { return worker_ && worker_->running.load(); }

std::optional<FinishedRun> SignoffPanelSession::poll() {
  if (!worker_) {
    return std::nullopt;
  }
  if (worker_->running.load()) {
    const std::lock_guard lock{worker_->mutex};
    if (worker_->progress_item) {
      model_.set_progress(*worker_->progress_item, worker_->progress_index, worker_->progress_count);
    }
    return std::nullopt;
  }
  if (worker_->thread.joinable()) {
    worker_->thread.join();
  }
  FinishedRun finished = std::move(worker_->finished);
  worker_.reset();
  (void)load();  // clears the progress; a failed run leaves the last run shown
  return finished;
}

void SignoffPanelSession::wait() {
  if (worker_ && worker_->thread.joinable()) {
    worker_->thread.join();
  }
}

std::vector<std::string> SignoffPanelSession::history() const {
  std::vector<std::string> ids = list_runs(services_.files, platform::Path{settings_.out});
  std::sort(ids.rbegin(), ids.rend());  // run ids start with the UTC time: newest first
  return ids;
}

diag::Status SignoffPanelSession::load(const std::optional<std::string>& run_id) {
  const platform::Path base{settings_.out};
  auto stored = load_run(services_.files, base, run_id);
  if (!stored.ok()) {
    model_.load(RunResult{}, ChecklistProfile{}, WaiverEvaluation{}, {}, PanelContext{false, settings_.input, settings_.out});
    run_id_.clear();
    return stored.error();
  }
  WaiverEvaluation evaluation;
  if (auto store = load_waivers(services_.files, base); store.ok()) {
    auto evaluated = evaluate(store.value(), stored.value().run, stored.value().profile);
    evaluation = evaluated.ok() ? std::move(evaluated).value() : WaiverEvaluation{};
  }
  run_id_ = stored.value().run.run_id;
  model_.load(stored.value().run, stored.value().profile, evaluation, {},
              PanelContext{false, settings_.input, settings_.out});
  return diag::Done{};
}

std::string SignoffPanelSession::run_command() const {
  return "signoff run -profile " + tcl_word(settings_.profile) + " -out " + tcl_word(settings_.out) + " " +
         tcl_word(settings_.input);
}

std::optional<std::string> SignoffPanelSession::waive_command(const std::string& reason,
                                                              std::optional<std::size_t> marker) const {
  if (!model_.selected() || reason.empty()) {
    return std::nullopt;
  }
  std::string line = "signoff waive " + tcl_word(*model_.selected());
  if (marker) {
    line += " -marker " + std::to_string(*marker);
  }
  line += " -reason " + tcl_word(reason) + " -out " + tcl_word(settings_.out);
  return run_id_.empty() ? line : line + " -run " + tcl_word(run_id_);
}

std::optional<std::string> SignoffPanelSession::attach_command(const std::string& report) const {
  if (!model_.selected() || report.empty()) {
    return std::nullopt;
  }
  std::string line = "signoff attach " + tcl_word(*model_.selected()) + " " + tcl_word(report) + " -out " +
                     tcl_word(settings_.out);
  return run_id_.empty() ? line : line + " -run " + tcl_word(run_id_);
}

platform::Path SignoffPanelSession::report_folder() const {
  const platform::Path base{settings_.out};
  return run_id_.empty() ? base : base / run_id_;
}

}  // namespace hefesto::tapeout::signoff
