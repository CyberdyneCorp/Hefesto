// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// CoreFlowRunService and the desktop flow host (digital_flow_run_service.hpp).
// Owner: SHELL.

#include "hefesto/shell/digital_flow_run_service.hpp"

#include <algorithm>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <string_view>
#include <utility>

#include "hefesto/app/settings_layers.hpp"
#include "hefesto/app/settings_stack.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/install/install.hpp"
#include "hefesto/digital/run/consent.hpp"
#include "hefesto/digital/run/launch.hpp"
#include "hefesto/digital/run/progress.hpp"
#include "hefesto/digital/run/records.hpp"
#include "hefesto/digital/run/session.hpp"
#include "hefesto/digital/run/status.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform_posix/flow_process_host.hpp"

namespace hefesto::shell::digital {

namespace inst = ::hefesto::digital::install;
namespace run = ::hefesto::digital::run;
namespace dcodes = ::hefesto::digital::codes;

namespace {

constexpr std::string_view kDefaultPdk = "sky130A";
constexpr std::string_view kDefaultFlow = "Classic";

Severity severity_of(diag::Severity s) {
  switch (s) {
    case diag::Severity::error:
      return Severity::error;
    case diag::Severity::warning:
      return Severity::warning;
    default:
      return Severity::info;
  }
}

Finding finding_of(const diag::Diagnostic& d) { return Finding{d.code, severity_of(d.severity), d.text}; }

Finding warning_of(const diag::Diagnostic& d) {
  Finding f = finding_of(d);
  if (f.severity == Severity::error) f.severity = Severity::warning;  // to confirm, not a refusal
  return f;
}

InstallMode shell_mode(inst::LaunchMode m) {
  switch (m) {
    case inst::LaunchMode::nix:
      return InstallMode::nix;
    case inst::LaunchMode::container:
      return InstallMode::container;
    case inst::LaunchMode::native:
      break;
  }
  return InstallMode::native;
}

RunState shell_state(run::RunStatus s) {
  switch (s) {
    case run::RunStatus::succeeded:
      return RunState::succeeded;
    case run::RunStatus::completed_with_errors:
      return RunState::completed_with_errors;
    case run::RunStatus::failed:
      return RunState::failed;
    case run::RunStatus::cancelled:
      return RunState::cancelled;
    case run::RunStatus::running:
      break;
  }
  return RunState::running;
}

run::Signal core_signal(RunSignal s) {
  switch (s) {
    case RunSignal::terminate:
      return run::Signal::terminate;
    case RunSignal::kill:
      return run::Signal::kill;
    case RunSignal::interrupt:
      break;
  }
  return run::Signal::interrupt;
}

std::vector<std::string> lines_of(const std::string& text) {
  std::vector<std::string> out;
  std::size_t at = 0;
  while (at < text.size()) {
    const std::size_t end = text.find('\n', at);
    out.push_back(text.substr(at, end == std::string::npos ? std::string::npos : end - at));
    if (end == std::string::npos) break;
    at = end + 1;
  }
  return out;
}

std::string flow_of(const std::vector<std::string>& argv) {
  for (std::size_t i = 0; i + 1 < argv.size(); ++i) {
    if (argv[i] == "--flow") return argv[i + 1];
  }
  return std::string{kDefaultFlow};
}

/// A watcher update as the progress view's snapshot.
void fill_progress(RunSnapshot& snap, const run::WatchUpdate& u) {
  snap.step_ordinal = u.progress.current_ordinal ? static_cast<std::size_t>(*u.progress.current_ordinal) : 0;
  snap.step_id = u.progress.current_id.empty() ? u.progress.current_slug : u.progress.current_id;
  snap.finished = u.progress.finished + u.progress.skipped;
  snap.total = u.progress.total.value_or(0);
  snap.step_elapsed_s = static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::seconds>(u.step_elapsed).count());
  snap.log_tail = lines_of(u.log_tail);
  snap.warnings = u.warnings;
  snap.errors = u.errors;
  snap.metrics = u.metrics;
}

/// One watched run: the core watcher and the pacer it holds a reference to.
struct Watched {
  std::shared_ptr<run::Pacer> pacer;
  std::unique_ptr<run::RunWatcher> watcher;
};

}  // namespace

void install_desktop_flow_host() {
  run::flow_runtime().set_host(std::make_shared<platform_posix::PosixFlowProcessHost>());
}

struct CoreFlowRunService::Impl {
  editor::EditorState& editor;
  platform::FileSystem& files;
  platform::Clock& clock;

  std::mutex mutex;  // guards the settings copies below (workers: query_version, start)
  std::vector<inst::Installation> installs;          // UI-thread copy of the settings
  std::map<std::string, std::string> found_versions;  // query_version results, applied on the UI thread
  app::SettingsStack settings_copy;                   // what start() prepares with
  std::set<std::string> shown_warnings;               // codes the launch sheet showed
  std::mutex watch_mutex;                             // guards `watched` (the watcher's worker)
  std::map<std::string, Watched> watched;             // "<design>|<tag>"

  Impl(editor::EditorState& e, platform::FileSystem& f, platform::Clock& c) : editor(e), files(f), clock(c) {}

  [[nodiscard]] run::FlowRuntime& runtime() const { return run::flow_runtime(); }

  /// UI thread: writes found versions to the settings, then re-reads them.
  void sync_settings() {
    const std::lock_guard lock(mutex);
    auto read = inst::read_installations(editor.settings, runtime().limits);
    installs = read.ok() ? std::move(read).value() : std::vector<inst::Installation>{};
    bool changed = false;
    for (inst::Installation& i : installs) {
      const auto found = found_versions.find(i.name);
      if (found == found_versions.end() || found->second == i.version) continue;
      i.version = found->second;
      changed = true;
    }
    found_versions.clear();
    if (changed) {
      inst::write_installations(editor.settings, installs);
      (void)inst::persist_user_settings(files, runtime().preferences_path(), editor.settings);
    }
    settings_copy = editor.settings;
  }

  [[nodiscard]] std::optional<inst::Installation> find(const std::string& id) {
    const std::lock_guard lock(mutex);
    const inst::Installation* found = inst::find_installation(installs, id);
    return found != nullptr ? std::optional{*found} : std::nullopt;
  }

  [[nodiscard]] std::optional<platform::Path> pdk_root() const {
    const auto root = editor.settings.effective(app::kPdkRoot);
    return root && !root->value.empty() ? std::optional<platform::Path>{root->value} : std::nullopt;
  }

  [[nodiscard]] std::optional<std::map<std::string, std::string>> hashes(const inst::Installation& i) const {
    const auto path = inst::find_pdk_hashes(i, files);
    if (!path) return std::nullopt;
    const auto text = files.read_at_most(*path, static_cast<std::size_t>(runtime().limits.pdk_hashes_bytes));
    return text ? std::optional{inst::parse_pdk_hashes(text.value())} : std::nullopt;
  }

  [[nodiscard]] static platform::Path config_path(const LaunchRequest& r) {
    const platform::Path file{r.config_file};
    return file.is_absolute() ? file : platform::Path{r.design_dir} / file;
  }

  [[nodiscard]] run::RunRequest run_request(const LaunchRequest& r, std::string tag) const {
    run::RunRequest req;
    req.design_dir = r.design_dir;
    req.config_file = config_path(r);
    req.tag = std::move(tag);
    if (!r.from_step.empty()) req.steps.from = r.from_step;
    if (!r.to_step.empty()) req.steps.to = r.to_step;
    if (r.jobs > 0) req.jobs = static_cast<unsigned>(r.jobs);
    return req;
  }

  [[nodiscard]] run::LaunchOptions options_of(const LaunchRequest& r) const {
    run::LaunchOptions o;
    o.installation = r.installation;
    o.pdk = r.pdk;
    o.scl = r.scl;
    if (!r.from_step.empty()) o.steps.from = r.from_step;
    if (!r.to_step.empty()) o.steps.to = r.to_step;
    if (r.jobs > 0) o.jobs = static_cast<unsigned>(r.jobs);
    if (!r.resume_tag.empty()) {
      o.tag = r.resume_tag;
      o.resume = true;
    }
    return o;
  }

  /// The launch of `r` without a process, or the refusal.
  struct Built {
    LaunchPreview preview;
    std::optional<inst::Installation> installation;
    std::optional<run::PdkChoice> pdk;
    std::optional<run::RunRequest> request;
  };
  [[nodiscard]] Built build(const LaunchRequest& r);
  [[nodiscard]] diag::Outcome<run::PdkChoice> choose_pdk(const inst::Installation& i, const LaunchRequest& r,
                                                         LaunchPreview& p) const;
  [[nodiscard]] diag::Outcome<std::string> tag_for(const LaunchRequest& r) const;
  RunSnapshot snapshot(const RunHandle& handle);
  run::RunWatcher& watcher_for(const RunHandle& handle);
};

diag::Outcome<run::PdkChoice> CoreFlowRunService::Impl::choose_pdk(const inst::Installation& i, const LaunchRequest& r,
                                                                   LaunchPreview& p) const {
  const run::PdkInventory store = run::read_pdk_inventory(files, pdk_root());
  auto selected = run::select_pdk(store, r.pdk.empty() ? kDefaultPdk : std::string_view{r.pdk}, r.scl, "", hashes(i));
  if (!selected) return selected.error();
  for (const diag::Diagnostic& d : selected.value().confirm) p.findings.push_back(warning_of(d));
  for (const diag::Diagnostic& d : selected.value().notes) p.findings.push_back(finding_of(d));
  return selected.value().choice;
}

diag::Outcome<std::string> CoreFlowRunService::Impl::tag_for(const LaunchRequest& r) const {
  if (!r.resume_tag.empty()) return r.resume_tag;
  return run::next_tag(clock, platform::Path{r.design_dir} / "runs", files, runtime().limits);
}

CoreFlowRunService::Impl::Built CoreFlowRunService::Impl::build(const LaunchRequest& r) {
  Built b;
  b.installation = find(r.installation);
  if (!b.installation) {
    b.preview.findings.push_back(
        Finding{std::string{dcodes::kInstallUnusable}, Severity::error, "No installation '" + r.installation + "'."});
    return b;
  }
  if (!runtime().host().supported()) {
    b.preview.findings.push_back(Finding{std::string{dcodes::kRunDesktopOnly}, Severity::error,
                                         "Running LibreLane is available only in the desktop app on Linux and macOS."});
    return b;
  }
  auto pdk = choose_pdk(*b.installation, r, b.preview);
  auto tag = tag_for(r);
  if (!pdk) b.preview.findings.push_back(finding_of(pdk.error()));
  if (!tag) b.preview.findings.push_back(finding_of(tag.error()));
  if (!pdk || !tag) return b;
  run::RunRequest request = run_request(r, tag.value());
  auto launch = run::build_launch(*b.installation, request, pdk.value(), run::Environment{});
  if (!launch) {
    b.preview.findings.push_back(finding_of(launch.error()));
    return b;
  }
  b.preview.argv = launch.value().argv;
  b.preview.working_dir = launch.value().working_directory.string();
  b.preview.tag = request.tag;
  b.pdk = pdk.value();
  b.request = std::move(request);
  return b;
}

run::RunWatcher& CoreFlowRunService::Impl::watcher_for(const RunHandle& handle) {
  const std::string key = handle.design_dir + "|" + handle.tag;
  auto it = watched.find(key);
  if (it != watched.end()) return *it->second.watcher;
  auto record = run::read_record(files, handle.design_dir, handle.tag, runtime().limits);
  const run::StepList* steps =
      record ? run::bundled_steps(record.value().version, flow_of(record.value().argv)) : nullptr;
  Watched w{runtime().shared_pacer(), nullptr};
  w.watcher = std::make_unique<run::RunWatcher>(files, *w.pacer, run::run_dir(handle.design_dir, handle.tag), steps,
                                                run::StepRestriction{}, runtime().limits);
  return *watched.emplace(key, std::move(w)).first->second.watcher;
}

RunSnapshot CoreFlowRunService::Impl::snapshot(const RunHandle& handle) {
  RunSnapshot snap;
  auto status = run::run_status(runtime(), files, clock, handle.design_dir, handle.tag);
  if (!status) {
    snap.state = RunState::lost;
    snap.log_tail.push_back(finding_line(finding_of(status.error())));
    return snap;
  }
  snap.state = shell_state(status.value().status);
  snap.exit_status = status.value().exit_status;
  const std::lock_guard lock(watch_mutex);
  fill_progress(snap, watcher_for(handle).poll());
  if (snap.state != RunState::running) watched.erase(handle.design_dir + "|" + handle.tag);
  return snap;
}

// --- the service ---------------------------------------------------------------------------------

CoreFlowRunService::CoreFlowRunService(editor::EditorState& editor, platform::FileSystem& files,
                                       platform::Clock& clock)
    : impl_(std::make_unique<Impl>(editor, files, clock)) {
  impl_->sync_settings();
}

CoreFlowRunService::~CoreFlowRunService() = default;

std::vector<Installation> CoreFlowRunService::installations() {
  impl_->sync_settings();
  std::vector<Installation> out;
  const std::lock_guard lock(impl_->mutex);
  for (const inst::Installation& i : impl_->installs) {
    Installation row;
    row.id = i.name;
    row.mode = shell_mode(i.mode);
    row.location = i.target;
    row.version = i.version;
    row.tested = inst::is_tested(i.version);
    row.untested_confirmed = inst::untested_confirmed(impl_->editor.settings, i.name, i.version);
    out.push_back(std::move(row));
  }
  return out;
}

std::vector<std::string> CoreFlowRunService::tested_versions() {
  std::vector<std::string> out;
  for (const std::string_view v : inst::tested_versions()) out.emplace_back(v);
  return out;
}

Installation CoreFlowRunService::query_version(const std::string& id) {
  Installation out;
  out.id = id;
  const std::optional<inst::Installation> found = impl_->find(id);
  if (!found) {
    out.usable = false;
    out.findings.push_back(Finding{std::string{dcodes::kInstallUnusable}, Severity::error, "No installation '" + id + "'."});
    return out;
  }
  out.mode = shell_mode(found->mode);
  out.location = found->target;
  run::FlowRuntime& rt = impl_->runtime();
  std::vector<diag::Diagnostic> notes;
  const run::Environment env = rt.login_environment(impl_->files, notes);
  auto version = inst::query_version(rt.host(), impl_->files, rt.pacer(), *found, env, rt.scratch_path(), rt.limits);
  for (const diag::Diagnostic& d : notes) out.findings.push_back(finding_of(d));
  if (!version) {
    out.usable = false;
    out.version = found->version;
    out.findings.push_back(finding_of(version.error()));
    return out;
  }
  out.version = version.value();
  out.tested = inst::is_tested(out.version);
  const std::lock_guard lock(impl_->mutex);
  impl_->found_versions[id] = out.version;
  return out;
}

void CoreFlowRunService::confirm_untested(const std::string& id, const std::string& version) {
  inst::confirm_untested(impl_->editor.settings, id, version);
  (void)inst::persist_user_settings(impl_->files, impl_->runtime().preferences_path(), impl_->editor.settings);
  impl_->sync_settings();
}

std::vector<PdkOption> CoreFlowRunService::pdks() {
  const run::PdkInventory store = run::read_pdk_inventory(impl_->files, impl_->pdk_root());
  std::vector<PdkOption> out;
  for (const run::PdkVariantEntry& e : store.entries) {
    auto it = std::find_if(out.begin(), out.end(), [&e](const PdkOption& p) { return p.pdk == e.variant; });
    if (it == out.end()) {
      out.push_back(PdkOption{e.variant, {}, {}, false});
      it = out.end() - 1;
    }
    if (!e.enabled) continue;
    it->enabled = true;
    it->version = e.commit;
    it->scls = e.libraries;
  }
  return out;
}

std::vector<std::string> CoreFlowRunService::steps(const std::string& installation) {
  std::vector<std::string> out;
  const std::optional<inst::Installation> found = impl_->find(installation);
  const run::StepList* list = found ? run::bundled_steps(found->version, kDefaultFlow) : nullptr;
  if (list == nullptr) return out;  // untested version: indeterminate progress, no step picker (Q-DIGITAL-21)
  for (const run::StepEntry& s : list->steps) out.push_back(s.id);
  return out;
}

LaunchPreview CoreFlowRunService::preview(const LaunchRequest& request) {
  impl_->sync_settings();
  Impl::Built b = impl_->build(request);
  const std::lock_guard lock(impl_->mutex);
  impl_->shown_warnings.clear();
  for (const Finding& f : b.preview.findings) {
    if (f.severity == Severity::warning) impl_->shown_warnings.insert(f.code);
  }
  return b.preview;
}

ConsentFacts CoreFlowRunService::consent_facts(const LaunchRequest& request) {
  const Impl::Built b = impl_->build(request);
  ConsentFacts facts;
  facts.design_dir = request.design_dir;
  facts.argv = b.preview.argv;
  if (!b.installation) return facts;
  facts.executable = b.installation->target;
  facts.version = b.installation->version;
  facts.may_download = b.installation->mode != inst::LaunchMode::native;
  if (b.installation->mode == inst::LaunchMode::container && b.request && b.pdk) {
    facts.mounts = run::container_mounts(*b.request, *b.pdk);
  }
  return facts;
}

bool CoreFlowRunService::has_consent(const LaunchRequest& request) {
  const std::optional<inst::Installation> found = impl_->find(request.installation);
  return found && run::has_consent(impl_->editor.settings, found->version, request.design_dir);
}

void CoreFlowRunService::record_consent(const LaunchRequest& request) {
  const std::optional<inst::Installation> found = impl_->find(request.installation);
  if (!found) return;
  run::record_consent(impl_->editor.settings, found->version, request.design_dir);
  (void)inst::persist_user_settings(impl_->files, impl_->runtime().preferences_path(), impl_->editor.settings);
  impl_->sync_settings();
}

std::optional<RunHandle> CoreFlowRunService::start(const LaunchRequest& request, std::vector<Finding>& findings) {
  app::SettingsStack settings;
  std::set<std::string> confirmed;
  {
    const std::lock_guard lock(impl_->mutex);
    settings = impl_->settings_copy;
    confirmed = impl_->shown_warnings;
  }
  run::FlowRuntime& rt = impl_->runtime();
  const run::PdkInventory store = run::read_pdk_inventory(impl_->files, impl_->pdk_root());
  // The sheet showed these warnings before Run; consent and the untested
  // version were asked by the launch model and are recorded already.
  run::Confirm confirm = [&confirmed](std::string_view code, const std::string&) {
    return confirmed.count(std::string{code}) != 0;
  };
  auto prepared = run::prepare_run(rt, run::PrepareInputs{impl_->files, impl_->clock, settings, store,
                                                          Impl::config_path(request), impl_->options_of(request),
                                                          confirm, true});
  if (!prepared) {
    findings.push_back(finding_of(prepared.error()));
    return std::nullopt;
  }
  for (const diag::Diagnostic& d : prepared.value().notes) findings.push_back(finding_of(d));
  auto launched = run::launch_run(rt, impl_->files, impl_->clock, prepared.value());
  if (!launched) {
    findings.push_back(finding_of(launched.error()));
    return std::nullopt;
  }
  return RunHandle{launched.value().design_dir.string(), launched.value().tag};
}

RunSnapshot CoreFlowRunService::poll(const RunHandle& handle) { return impl_->snapshot(handle); }

ServiceResult CoreFlowRunService::signal(const RunHandle& handle, RunSignal sig) {
  run::FlowRuntime& rt = impl_->runtime();
  const auto process = run::live_process(rt, impl_->files, handle.design_dir, handle.tag);
  if (!process) {
    return ServiceResult{false, {Finding{std::string{dcodes::kRunActive}, Severity::warning,
                                         "Run " + handle.tag + " is not running; nothing to cancel."}}};
  }
  rt.mark_cancelled(handle.design_dir);  // finish_run classifies the ended run as cancelled
  const auto sent = rt.host().signal(*process, core_signal(sig));
  return sent.ok() ? ServiceResult{} : ServiceResult{false, {finding_of(sent.error())}};
}

void CoreFlowRunService::mark_cancelled(const RunHandle& handle) {
  // A re-attached run is not in the runtime's active list, so finish_run did
  // not know it was cancelled: the record is completed here (Run status).
  auto record = run::read_record(impl_->files, handle.design_dir, handle.tag, impl_->runtime().limits);
  if (!record) return;
  run::RunRecord r = std::move(record).value();
  const std::string cancelled{run::status_name(run::RunStatus::cancelled)};
  if (r.status == cancelled || r.status == run::status_name(run::RunStatus::running)) return;
  r.status = cancelled;
  (void)run::write_record(impl_->files, handle.design_dir, r);
}

std::optional<RunHandle> CoreFlowRunService::reattach(const std::string& design_dir) {
  const auto tag = run::active_tag(impl_->runtime(), impl_->files, design_dir);
  if (!tag) return std::nullopt;
  return RunHandle{design_dir, *tag};
}

void CoreFlowRunService::detach(const RunHandle& handle) {
  // The process belongs to the runtime, not to the watcher: it keeps going,
  // stays in the active list (reaped when it ends) and is re-attached by
  // reattach() when the design opens again.
  const std::lock_guard lock(impl_->watch_mutex);
  impl_->watched.erase(handle.design_dir + "|" + handle.tag);
}

}  // namespace hefesto::shell::digital
