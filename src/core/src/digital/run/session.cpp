// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// FlowRuntime, find_config and prepare_run (run/session.hpp): the one gate
// every launch passes.
//
// Owner: RUN.

#include "hefesto/digital/run/session.hpp"

#include <algorithm>
#include <filesystem>
#include <system_error>

#include "digital/run/json_detail.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/config/design.hpp"
#include "hefesto/digital/run/consent.hpp"
#include "hefesto/pdk/manager.hpp"
#include "hefesto/platform/session_log.hpp"
#include "hefesto/version.hpp"

namespace hefesto::digital::run {

namespace {

constexpr std::string_view kDefaultPdk = "sky130A";

std::string key_of(const platform::Path& design_dir) {
  return canonical_design(design_dir);
}

platform::Path absolute_path(const platform::Path& path) {
  std::error_code ec;
  const platform::Path abs = std::filesystem::absolute(path, ec);
  return (ec ? path : abs).lexically_normal();
}

/// Runs `confirm`, or fails with `code` and `question` when declined.
diag::Status ask(const Confirm& confirm, std::string_view code, const std::string& question) {
  if (confirm && confirm(code, question)) {
    return diag::Done{};
  }
  return diag::make(code, question + " Not confirmed: no run was started.");
}

diag::Status check_platform(FlowRuntime& runtime) {
  if (runtime.platform != HostPlatform::desktop || !runtime.host().supported()) {
    return diag::make(codes::kRunDesktopOnly,
                      "The digital flow is available only in the desktop app on Linux and macOS. No file was written.");
  }
  if (runtime.host().elevated()) {
    return diag::make(codes::kRoot, "Hefesto is running as root: it does not start the flow with elevated "
                                    "privileges. No run was started.");
  }
  return diag::Done{};
}

diag::Status check_not_active(FlowRuntime& runtime, platform::FileSystem& fs, const platform::Path& design_dir) {
  if (const auto tag = active_tag(runtime, fs, design_dir)) {
    return diag::make(codes::kRunActive, "Run " + *tag + " is already active on " + design_dir.string() +
                                             "; only one run per design may be active.");
  }
  return diag::Done{};
}

std::size_t run_limit(const app::SettingsStack& settings) {
  const auto value = settings.effective(install::kRunLimitSetting);
  if (!value) {
    return 1;
  }
  try {
    const long parsed = std::stol(value->value);
    return parsed > 0 ? static_cast<std::size_t>(parsed) : 1;
  } catch (...) {
    return 1;
  }
}

diag::Outcome<install::Installation> choose_installation(const app::SettingsStack& settings, std::string_view name,
                                                         const RunLimits& limits) {
  auto installs = install::read_installations(settings, limits);
  if (!installs) {
    return installs.error();
  }
  if (installs.value().empty()) {
    return diag::make(codes::kInstallUnusable,
                      "No LibreLane installation is registered; add one with `flow install add <name> "
                      "native|nix|container <executable or flake>`.");
  }
  if (name.empty()) {
    return installs.value().front();
  }
  if (const install::Installation* found = install::find_installation(installs.value(), name)) {
    return *found;
  }
  return diag::make(codes::kInstallUnusable, "No LibreLane installation is named '" + std::string{name} + "'.");
}

/// Re-queries the version before the run and stores it (Flow installation).
diag::Status refresh_version(FlowRuntime& runtime, PrepareInputs& in, install::Installation& inst,
                             const Environment& env) {
  auto version = install::query_version(runtime.host(), in.fs, runtime.pacer(), inst, env, runtime.scratch_path(),
                                        runtime.limits);
  if (!version) {
    return version.error();
  }
  if (version.value() == inst.version) {
    return diag::Done{};
  }
  inst.version = version.value();
  auto installs = install::read_installations(in.settings, runtime.limits);
  if (installs) {
    for (install::Installation& i : installs.value()) {
      i.version = i.name == inst.name ? inst.version : i.version;
    }
    install::write_installations(in.settings, installs.value());
    (void)install::persist_user_settings(in.fs, runtime.preferences_path(), in.settings);
  }
  return diag::Done{};
}

diag::Status check_tested(FlowRuntime& runtime, PrepareInputs& in, const install::Installation& inst,
                          std::vector<diag::Diagnostic>& notes) {
  if (install::is_tested(inst.version)) {
    return diag::Done{};
  }
  std::string tested;
  for (const std::string_view v : install::tested_versions()) {
    tested += (tested.empty() ? "" : ", ") + std::string{v};
  }
  const std::string question = "LibreLane " + inst.version + " (installation '" + inst.name +
                               "') is not in Hefesto's tested set (" + tested + "). Run it anyway?";
  notes.push_back(diag::make(codes::kUntestedVersion, question));
  if (install::untested_confirmed(in.settings, inst.name, inst.version)) {
    return diag::Done{};
  }
  if (auto ok = ask(in.confirm, codes::kUntestedVersion, question); !ok) {
    return ok;
  }
  if (in.remember) {
    install::confirm_untested(in.settings, inst.name, inst.version);
    (void)install::persist_user_settings(in.fs, runtime.preferences_path(), in.settings);
  }
  return diag::Done{};
}

std::optional<std::map<std::string, std::string>> pdk_hashes(platform::FileSystem& fs,
                                                             const install::Installation& inst,
                                                             const RunLimits& limits) {
  const auto path = install::find_pdk_hashes(inst, fs);
  if (!path) {
    return std::nullopt;
  }
  const auto text = fs.read_at_most(*path, to_size(limits.pdk_hashes_bytes));
  return text ? std::optional{install::parse_pdk_hashes(text.value())} : std::nullopt;
}

diag::Outcome<PdkChoice> choose_pdk(PrepareInputs& in, const install::Installation& inst, std::string variant,
                                    const RunLimits& limits, std::vector<diag::Diagnostic>& notes) {
  auto selected = select_pdk(in.pdks, variant, in.options.scl, in.options.pdk_commit, pdk_hashes(in.fs, inst, limits));
  if (!selected) {
    return selected.error();
  }
  notes.insert(notes.end(), selected.value().notes.begin(), selected.value().notes.end());
  for (const diag::Diagnostic& warning : selected.value().confirm) {
    notes.push_back(warning);
    if (auto ok = ask(in.confirm, warning.code, warning.text + " Launch anyway?"); !ok) {
      return ok.error();
    }
  }
  return selected.value().choice;
}

diag::Outcome<std::string> read_config(platform::FileSystem& fs, const platform::Path& config, const RunLimits& limits) {
  const auto size = fs.size(config);
  if (size && size.value() > limits.config_bytes) {
    return detail::limit_reached(config.string(), "bytes", limits.config_bytes);
  }
  auto text = fs.read_at_most(config, to_size(limits.config_bytes) + 1);
  if (text && text.value().size() > limits.config_bytes) {
    return detail::limit_reached(config.string(), "bytes", limits.config_bytes);
  }
  return text;
}

/// The tag: the resumed one (its directory must exist), else the requested
/// or clock tag with collision suffixes.
diag::Outcome<std::string> choose_tag(PrepareInputs& in, const platform::Path& design_dir, const RunLimits& limits) {
  const platform::Path runs = design_dir / "runs";
  if (in.options.resume) {
    if (!valid_tag(in.options.tag) || !in.fs.exists(runs / in.options.tag)) {
      return diag::make(diag::codes::kCmdUsage, "No run '" + in.options.tag + "' to resume in " + runs.string() + ".");
    }
    return in.options.tag;
  }
  if (in.options.tag.empty()) {
    return next_tag(in.clock, runs, in.fs, limits);
  }
  if (!valid_tag(in.options.tag)) {
    return diag::make(diag::codes::kCmdUsage, "'" + in.options.tag + "' is not a valid run tag.");
  }
  std::string tag = in.options.tag;
  for (std::size_t n = 2; in.fs.exists(runs / tag); ++n) {
    if (n > limits.tag_suffixes + 1) {
      return detail::limit_reached("run tag " + in.options.tag, "collision suffixes", limits.tag_suffixes);
    }
    tag = in.options.tag + "_" + std::to_string(n);
  }
  return tag;
}

/// The recorded run a rerun or resume starts from.
std::optional<RunRecord> earlier_record(PrepareInputs& in, const platform::Path& design_dir, const RunLimits& limits) {
  const std::string tag = in.options.resume ? in.options.tag : in.options.rerun_of.value_or("");
  if (tag.empty()) {
    return std::nullopt;
  }
  auto record = read_record(in.fs, design_dir, tag, limits);
  return record ? std::optional<RunRecord>{std::move(record).value()} : std::nullopt;
}

diag::Status check_earlier(PrepareInputs& in, const std::optional<RunRecord>& earlier, const PreparedRun& run) {
  if (!earlier) {
    return diag::Done{};
  }
  const std::vector<std::string> diffs = rerun_differences(*earlier, run.installation.version, run.pdk.store_commit,
                                                           run.record.config_sha256, run.record.inputs);
  if (in.options.resume) {
    const bool changed = earlier->version != run.installation.version || earlier->pdk.store_commit != run.pdk.store_commit;
    return changed ? ask(in.confirm, codes::kResumeChanged,
                         "Run " + earlier->tag + " started with LibreLane " + earlier->version + " and PDK commit " +
                             earlier->pdk.store_commit + "; resuming with other ones may mix results. Resume anyway? "
                             "LibreLane continues after the last step that wrote state_out.json.")
                   : diag::Done{};
  }
  if (diffs.empty()) {
    return diag::Done{};
  }
  std::string text = "The rerun of " + earlier->tag + " differs from the record:";
  for (const std::string& d : diffs) {
    text += "\n  " + d;
  }
  return ask(in.confirm, codes::kRerunDiff, text + "\nLaunch anyway?");
}

void apply_record_defaults(LaunchOptions& options, const std::optional<RunRecord>& earlier) {
  if (!earlier) {
    return;
  }
  if (options.pdk.empty()) {
    options.pdk = earlier->pdk.variant;
  }
  if (options.scl.empty()) {
    options.scl = earlier->pdk.scl;
  }
  const auto& argv = earlier->argv;
  for (std::size_t i = 0; i + 1 < argv.size(); ++i) {
    if (argv[i] == "--flow" && !options.flow) {
      options.flow = argv[i + 1];
    }
  }
}

diag::Status check_consent(FlowRuntime& runtime, PrepareInputs& in, const PreparedRun& run) {
  if (has_consent(in.settings, run.installation.version, run.request.design_dir)) {
    return diag::Done{};
  }
  const std::string text =
      consent_text(run.installation.target, run.installation.version, run.launch.argv, run.request.design_dir);
  if (auto ok = ask(in.confirm, codes::kConsent, text); !ok) {
    return ok;
  }
  if (in.remember) {
    record_consent(in.settings, run.installation.version, run.request.design_dir);
    (void)install::persist_user_settings(in.fs, runtime.preferences_path(), in.settings);
  }
  return diag::Done{};
}

RunRecord new_record(const PreparedRun& run, platform::Clock& clock) {
  RunRecord r;
  r.hefesto_version = std::string{hefesto::version()};
  r.tag = run.request.tag;
  r.mode = run.installation.mode;
  r.target = run.installation.target;
  r.version = run.installation.version;
  r.argv = run.launch.argv;
  r.pdk = run.pdk;
  r.config_path = run.request.config_file.string();
  r.status = std::string{status_name(RunStatus::running)};
  r.started = iso_local(clock.wall_now());
  return r;
}

/// The environment-dependent part of prepare_run: version, tested set, PDK.
diag::Status prepare_installation(FlowRuntime& runtime, PrepareInputs& in, PreparedRun& run,
                                  const std::optional<RunRecord>& earlier) {
  auto inst = choose_installation(in.settings, in.options.installation, runtime.limits);
  if (!inst) {
    return inst.error();
  }
  run.installation = std::move(inst).value();
  const Environment env = runtime.login_environment(in.fs, run.notes);
  if (auto v = refresh_version(runtime, in, run.installation, env); !v) {
    return v;
  }
  if (auto t = check_tested(runtime, in, run.installation, run.notes); !t) {
    return t;
  }
  apply_record_defaults(in.options, earlier);
  auto pdk = choose_pdk(in, run.installation, in.options.pdk.empty() ? std::string{kDefaultPdk} : in.options.pdk,
                        runtime.limits, run.notes);
  if (!pdk) {
    return pdk.error();
  }
  run.pdk = std::move(pdk).value();
  return diag::Done{};
}

diag::Status prepare_inputs(FlowRuntime& runtime, PrepareInputs& in, PreparedRun& run) {
  auto text = read_config(in.fs, run.request.config_file, runtime.limits);
  if (!text) {
    return text.error();
  }
  auto inputs = hash_inputs(text.value(), run.request.design_dir, in.fs, runtime.limits);
  if (!inputs) {
    return inputs.error();
  }
  run.record.config_sha256 = pdk::sha256_hex(text.value());
  run.record.inputs = std::move(inputs).value();
  return diag::Done{};
}

}  // namespace

FlowRuntime::FlowRuntime() : host_(std::make_shared<UnsupportedFlowHost>()), pacer_(std::make_shared<SystemPacer>()) {}

void FlowRuntime::set_host(std::shared_ptr<FlowProcessHost> host) {
  std::shared_ptr<FlowProcessHost> next = host ? std::move(host) : std::make_shared<UnsupportedFlowHost>();
  std::lock_guard lock{mutex_};
  host_.swap(next);
}

void FlowRuntime::set_pacer(std::shared_ptr<Pacer> pacer) {
  std::shared_ptr<Pacer> next = pacer ? std::move(pacer) : std::make_shared<SystemPacer>();
  std::lock_guard lock{mutex_};
  pacer_.swap(next);
}

std::shared_ptr<FlowProcessHost> FlowRuntime::shared_host() const {
  std::lock_guard lock{mutex_};
  return host_;
}

std::shared_ptr<Pacer> FlowRuntime::shared_pacer() const {
  std::lock_guard lock{mutex_};
  return pacer_;
}

platform::Path FlowRuntime::preferences_path() const {
  return preferences.empty() ? platform::default_storage_dir() / "preferences.json" : preferences;
}

platform::Path FlowRuntime::scratch_path() const {
  return scratch.empty() ? platform::default_storage_dir() / "flow" : scratch;
}

Environment FlowRuntime::login_environment(platform::FileSystem& fs, std::vector<diag::Diagnostic>& notes) {
  std::lock_guard login_lock{login_mutex_};
  if (!login_env_) {
    const std::shared_ptr<FlowProcessHost> host = shared_host();
    const std::shared_ptr<Pacer> pacer = shared_pacer();
    const Environment own = host->own_environment();
    const auto shell = own.find("SHELL");
    auto captured = install::capture_login_environment(*host, fs, *pacer, shell == own.end() ? "" : shell->second,
                                                       scratch_path(), limits);
    if (captured) {
      login_env_ = std::move(captured).value();
    } else {
      login_env_ = own;
      login_notes_.push_back(captured.error());
      login_notes_.push_back(diag::make(codes::kLoginEnv, "The login environment could not be captured; Hefesto's "
                                                          "own environment is used for the flow."));
    }
  }
  notes.insert(notes.end(), login_notes_.begin(), login_notes_.end());
  return *login_env_;
}

void FlowRuntime::set_login_environment(Environment env) {
  std::lock_guard login_lock{login_mutex_};
  login_env_ = std::move(env);
  login_notes_.clear();
}

std::optional<ActiveRun> FlowRuntime::active_on(const platform::Path& design_dir) const {
  std::lock_guard lock{mutex_};
  const auto it = active_.find(key_of(design_dir));
  return it == active_.end() ? std::nullopt : std::optional<ActiveRun>{it->second};
}

std::size_t FlowRuntime::active_count() const {
  std::lock_guard lock{mutex_};
  return active_.size();
}

void FlowRuntime::add_active(ActiveRun run) {
  std::lock_guard lock{mutex_};
  active_[key_of(run.design_dir)] = std::move(run);
}

void FlowRuntime::remove_active(const platform::Path& design_dir) {
  std::lock_guard lock{mutex_};
  active_.erase(key_of(design_dir));
}

void FlowRuntime::mark_cancelled(const platform::Path& design_dir) {
  std::lock_guard lock{mutex_};
  if (const auto it = active_.find(key_of(design_dir)); it != active_.end()) {
    it->second.cancelled = true;
  }
}

FlowRuntime& flow_runtime() {
  static FlowRuntime runtime;
  return runtime;
}

diag::Outcome<platform::Path> find_config(platform::FileSystem& fs, const platform::Path& path) {
  const platform::Path abs = absolute_path(path);
  if (fs.exists(abs) && !fs.list(abs).ok()) {
    return abs;  // a configuration file named directly
  }
  // CONFIG's design-directory rules: a config.tcl next to a JSON or YAML file
  // counts as a second configuration, so the user names one (Q-DIGITAL-61).
  auto design = config::find_design_config(fs, abs);
  if (!design) {
    return design.error();
  }
  if (!design.value().chosen) {
    return diag::make(codes::kConfigSeveral, abs.string() + " holds several configuration files; name the one to "
                                                            "run (`flow run <design dir>/config.yaml`).");
  }
  return *design.value().chosen;
}

diag::Outcome<PreparedRun> prepare_run(FlowRuntime& runtime, PrepareInputs in) {
  if (auto ok = check_platform(runtime); !ok) {
    return ok.error();
  }
  auto config = find_config(in.fs, in.design_dir);
  if (!config) {
    return config.error();
  }
  PreparedRun run;
  run.request.config_file = config.value();
  run.request.design_dir = config.value().parent_path();
  if (auto ok = check_not_active(runtime, in.fs, run.request.design_dir); !ok) {
    return ok.error();
  }
  if (runtime.active_count() >= run_limit(in.settings)) {
    return diag::make(codes::kRunActive, "The limit of simultaneous runs (" + std::to_string(run_limit(in.settings)) +
                                             ") is reached; wait for a run to end or raise flow-run-limit.");
  }
  const std::optional<RunRecord> earlier = earlier_record(in, run.request.design_dir, runtime.limits);
  if (auto ok = prepare_installation(runtime, in, run, earlier); !ok) {
    return ok.error();
  }
  auto tag = choose_tag(in, run.request.design_dir, runtime.limits);
  if (!tag) {
    return tag.error();
  }
  run.request.tag = std::move(tag).value();
  run.request.flow = in.options.flow;
  run.request.steps = in.options.steps;
  run.request.jobs = in.options.jobs;
  run.request.macro_dirs = in.options.macro_dirs;
  if (auto ok = prepare_inputs(runtime, in, run); !ok) {
    return ok.error();
  }
  std::vector<diag::Diagnostic> reported;  // the login notes are already in run.notes
  auto launch = build_launch(run.installation, run.request, run.pdk, runtime.login_environment(in.fs, reported));
  if (!launch) {
    return launch.error();
  }
  run.launch = std::move(launch).value();
  run.launch.stdout_path = stdout_log_path(run.request.design_dir, run.request.tag);
  const RunRecord partial = run.record;
  run.record = new_record(run, in.clock);
  run.record.config_sha256 = partial.config_sha256;
  run.record.inputs = partial.inputs;
  if (auto ok = check_earlier(in, earlier, run); !ok) {
    return ok.error();
  }
  if (auto ok = check_consent(runtime, in, run); !ok) {
    return ok.error();
  }
  return run;
}

}  // namespace hefesto::digital::run
