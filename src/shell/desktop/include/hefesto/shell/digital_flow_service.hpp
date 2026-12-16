// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The services the digital-flow run screens talk to (openspec/changes/
// m10-digital-flow tasks 10.2-10.4, 13.2; design D4, D8-D10, D13, D14;
// capabilities digital-flow-run and digital-flow-results). As with
// DigitalBlockService, the view models of the Flow Designs list, the
// configuration editor, the installations and launch sheets, the consent
// dialog, the progress view and the Runs window depend on these interfaces
// only, so they are tested headless with fakes; the adapters over the core
// CONFIG, RUN and RESULTS modules (ConfigDocument, Installation,
// build_launch, FlowProcessHost, read_progress, classify, read_results,
// evaluate_gates, compare_runs) are written at integration.
//
//   FlowConfigService   design folders, the configuration document, the
//                       variable catalogue (Q-DIGITAL-20) and value checks
//   FlowRunService      installations and their version query, PDKs, the
//                       bundled step list, the launch preview (the argument
//                       vector, no process), consent, start, the watcher's
//                       snapshot, signals, re-attach and detach
//   FlowResultsService  the runs of a design and one run's summary and
//                       metrics with the gate table
//
// Toolkit-free. Owner: SHELL (openspec/changes/m10-digital-flow/design.md D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/shell/digital_block_service.hpp"

namespace hefesto::shell::digital {

/// A run's status (digital-flow-run "Run status", Q-DIGITAL-27); `lost`: a
/// detached run whose process is gone without a recorded end.
enum class RunState : std::uint8_t { running, succeeded, completed_with_errors, failed, cancelled, lost };

// --- configuration (digital-flow-run "Design directory and configuration file", "Configuration editor") ---

enum class ConfigFormat : std::uint8_t { json, yaml, tcl };

/// The catalogue's types (digital-flow-run "Configuration editor": number,
/// boolean, string, list, dictionary, path); `unknown` for an untested version.
enum class KeyType : std::uint8_t { unknown, number, integer, boolean, string, list, dictionary, path, choice };

/// One variable of the bundled catalogue for the installation's version and flow.
struct CatalogueEntry {
  std::string key;
  KeyType type = KeyType::unknown;
  std::string type_text;      // as the catalogue words it ("Decimal", "List[Path]")
  std::string default_text;   // "" when none
  std::string documentation;  // first paragraph
  std::vector<std::string> choices;  // KeyType::choice
};

/// One top-level key of the document, its value as source text.
struct ConfigEntry {
  std::string key;
  std::string value_text;  // e.g. `45`, `dir::src/impl.sdc`, `["a", "b"]`

  friend bool operator==(const ConfigEntry&, const ConfigEntry&) = default;
};

/// A flow design folder (one row of the Flow Designs list).
struct FlowDesign {
  std::string name;                       // the folder name
  std::string dir;                        // absolute
  std::vector<std::string> config_files;  // config.json/.yaml/.yml/.tcl found; several: the user picks
  std::string last_run_tag;               // "" when never run
  std::optional<RunState> last_state;     // nullopt when never run
  bool run_active = false;
};

/// An opened configuration document.
struct ConfigSnapshot {
  std::string path;
  ConfigFormat format = ConfigFormat::json;
  std::vector<ConfigEntry> entries;           // document order
  std::optional<Finding> read_only;           // Tcl, or DIGITAL-CONFIG-028 naming line and construct
  std::string librelane_version;              // the selected installation's version; "" none
  bool tested_version = false;                // in the tested set (types and unknown-key warnings)
};

struct NewDesignRequest {
  std::string parent_dir;
  std::string name;
  std::string verilog_file;  // relative to the design ("src/counter.v")
  std::string clock_port;
  std::string clock_period;  // ns, decimal text
  ConfigFormat format = ConfigFormat::json;

  friend bool operator==(const NewDesignRequest&, const NewDesignRequest&) = default;
};

class FlowConfigService {
 public:
  virtual ~FlowConfigService() = default;
  [[nodiscard]] virtual std::vector<FlowDesign> list_designs() = 0;
  /// Opens `config_file` of `design_dir` (ConfigDocument); nullopt plus a
  /// finding when it cannot be read.
  [[nodiscard]] virtual std::optional<ConfigSnapshot> open_config(const std::string& design_dir,
                                                                  const std::string& config_file,
                                                                  std::vector<Finding>& findings) = 0;
  /// The catalogue of `version` (empty for an untested version: no types).
  [[nodiscard]] virtual std::vector<CatalogueEntry> catalogue(const std::string& version) = 0;
  /// Replaces the value text of `key` (inserted at the end when new) in the
  /// open document, which keeps every other byte; the refusal is
  /// DIGITAL-CONFIG-003 (type) or -028 (read-only).
  virtual ServiceResult set_value(const std::string& key, const std::string& value_text) = 0;
  /// Writes the open document atomically.
  virtual ServiceResult save() = 0;
  virtual ServiceResult new_design(const NewDesignRequest& request) = 0;
};

// --- runs (digital-flow-run "Flow installation" … "Consent and isolation") ---

enum class InstallMode : std::uint8_t { native, nix, container };

struct Installation {
  std::string id;          // the settings key
  InstallMode mode = InstallMode::native;
  std::string location;    // executable path or flake reference
  std::string version;     // recorded `--bare-version`; "" unknown
  bool usable = true;      // false: the query failed (DIGITAL-RUN-002)
  bool tested = false;     // version in the tested set (Q-DIGITAL-19)
  bool untested_confirmed = false;  // the once-per-version warning was confirmed
  std::vector<Finding> findings;
};

struct PdkOption {
  std::string pdk;                  // "sky130A"
  std::string version;              // the enabled version's commit; "" not installed
  std::vector<std::string> scls;    // standard-cell libraries, default first
  bool enabled = true;              // false: DIGITAL-RUN-025 (no enabled version)
};

struct LaunchRequest {
  std::string design_dir;
  std::string config_file;
  std::string installation;
  std::string pdk;
  std::string scl;
  std::string from_step;  // "" = from the start
  std::string to_step;    // "" = to the end
  int jobs = 0;           // 0 = LibreLane's default (no -j)
  std::string resume_tag; // "" = a new run

  friend bool operator==(const LaunchRequest&, const LaunchRequest&) = default;
};

/// build_launch without a process: what the launch sheet shows.
struct LaunchPreview {
  std::vector<std::string> argv;
  std::string working_dir;
  std::string tag;
  std::vector<Finding> findings;  // an error blocks Run (DIGITAL-RUN-004, -025, -006 ...)
};

/// What the consent dialog shows (digital-flow-run "Consent and isolation").
struct ConsentFacts {
  std::string executable;
  std::string version;
  std::string design_dir;
  std::vector<std::string> argv;
  bool may_download = false;  // nix and container modes
  std::vector<std::string> mounts;  // container mode: --container-mount folders
};

struct RunHandle {
  std::string design_dir;
  std::string tag;

  friend bool operator==(const RunHandle&, const RunHandle&) = default;
};

enum class RunSignal : std::uint8_t { interrupt, terminate, kill };

/// One watcher snapshot (read_progress over the run folder, every 250 ms).
struct RunSnapshot {
  RunState state = RunState::running;
  std::string step_id;          // "OpenROAD.GlobalRouting"; "" before the first step
  std::size_t step_ordinal = 0; // 1-based; 0 before the first step
  std::size_t finished = 0;     // steps with state_out.json (+ skipped)
  std::size_t total = 0;        // 0: indeterminate (untested version or no bundled list)
  std::uint64_t step_elapsed_s = 0;
  std::vector<std::string> log_tail;  // newest last
  std::size_t warnings = 0;
  std::size_t errors = 0;
  std::vector<std::pair<std::string, std::string>> metrics;  // newest state_out.json, source text
  std::optional<int> exit_status;

  friend bool operator==(const RunSnapshot&, const RunSnapshot&) = default;
};

class FlowRunService {
 public:
  virtual ~FlowRunService() = default;
  [[nodiscard]] virtual std::vector<Installation> installations() = 0;
  /// The tested LibreLane versions compiled into Hefesto (Q-DIGITAL-19).
  [[nodiscard]] virtual std::vector<std::string> tested_versions() = 0;
  /// `--bare-version` with the 60 s timeout (a job of the desktop job host).
  [[nodiscard]] virtual Installation query_version(const std::string& id) = 0;
  /// Records the user's confirmation of an untested version (once per installation and version).
  virtual void confirm_untested(const std::string& id, const std::string& version) = 0;
  [[nodiscard]] virtual std::vector<PdkOption> pdks() = 0;
  /// The bundled step list of the installation's version and the design's flow (empty: none).
  [[nodiscard]] virtual std::vector<std::string> steps(const std::string& installation) = 0;
  [[nodiscard]] virtual LaunchPreview preview(const LaunchRequest& request) = 0;
  [[nodiscard]] virtual ConsentFacts consent_facts(const LaunchRequest& request) = 0;
  /// Consent keyed by (installation version, canonical design path) in user settings.
  [[nodiscard]] virtual bool has_consent(const LaunchRequest& request) = 0;
  virtual void record_consent(const LaunchRequest& request) = 0;
  /// Starts the process (FlowProcessHost::start); the only call that does.
  [[nodiscard]] virtual std::optional<RunHandle> start(const LaunchRequest& request, std::vector<Finding>& findings) = 0;
  /// The watcher's snapshot (worker thread of the run watcher).
  [[nodiscard]] virtual RunSnapshot poll(const RunHandle& run) = 0;
  /// A signal to the run's process group.
  virtual ServiceResult signal(const RunHandle& run, RunSignal signal) = 0;
  /// Marks the run cancelled in hefesto-run.json once its process ended.
  virtual void mark_cancelled(const RunHandle& run) = 0;
  /// The live run of a design (process.json with PID and start time), if any.
  [[nodiscard]] virtual std::optional<RunHandle> reattach(const std::string& design_dir) = 0;
  /// Leaves the run going when the app closes (it is re-attached later).
  virtual void detach(const RunHandle& run) = 0;
};

// --- results (digital-flow-results "Run summary", "Metrics model", "Metric evaluation") ---

enum class GateResult : std::uint8_t { pass, fail, missing };

struct RunRow {
  std::string tag;
  RunState state = RunState::succeeded;
  std::string started;   // local time text
  std::string duration;  // "1 h 12 min"
  std::string librelane_version;
  std::string pdk;
  std::string label;     // user label (digital.json)
  bool kept = false;
};

struct GateRow {
  std::string name;       // "DRC errors (Magic)"
  std::string metric;     // "magic__drc_error__count"
  std::string value;      // source text; "" missing
  std::string threshold;  // "= 0", "≥ 0"
  GateResult result = GateResult::missing;
};

struct MetricValue {
  std::string name;                                     // full name with modifiers
  std::string base;                                     // name before the first "__" modifier part
  std::vector<std::pair<std::string, std::string>> dimensions;  // key:value modifiers (corner:nom_tt_025C_1v80)
  std::string value;                                    // source text, never rounded
};

struct RunSummary {
  RunRow run;
  std::string design;
  std::string config_file;
  std::vector<std::string> argv;
  std::string final_dir;   // "" when the flow did not reach its end
  std::vector<GateRow> gates;
  std::vector<Finding> findings;  // unreadable files, limits
};

// --- results detail (digital-flow-results "Logs", "Report viewers", "Mapping results to layout",
//     "Run comparison"; round 3, task 13.3) ---

enum class LogLevel : std::uint8_t { info, warning, error };

struct LogLineView {
  std::uint64_t number = 0;  // 1-based
  LogLevel level = LogLevel::info;
  std::string text;

  friend bool operator==(const LogLineView&, const LogLineView&) = default;
};

/// One opened log (results::LogView): whole below the paged threshold, a
/// line index above it; pages are read on demand (bounded reads).
class RunLog {
 public:
  RunLog() = default;
  RunLog(const RunLog&) = delete;
  RunLog& operator=(const RunLog&) = delete;
  virtual ~RunLog() = default;
  [[nodiscard]] virtual std::uint64_t line_count() = 0;
  [[nodiscard]] virtual bool paged() const = 0;
  /// Lines [first, first + count), 0-based, unfiltered.
  [[nodiscard]] virtual std::vector<LogLineView> page(std::uint64_t first, std::size_t count) = 0;
  /// Up to `max` lines from line `from` (0-based) whose level is in `levels`
  /// (empty: all) and whose text contains `text` (empty: all).
  [[nodiscard]] virtual std::vector<LogLineView> find(const std::vector<LogLevel>& levels, const std::string& text,
                                                      std::uint64_t from, std::size_t max) = 0;
  /// Re-reads the end of a growing file (follow mode); the new line count.
  virtual std::uint64_t follow() = 0;
};

/// A report file of a run's steps.
struct ReportRow {
  std::string name;  // file name ("drc.magic.rpt")
  std::string kind;  // "Magic DRC", "OpenROAD DRC", "KLayout", "antenna", "LVS"
  std::string step;  // step directory ("53-magic-drc")
  std::string path;  // absolute

  friend bool operator==(const ReportRow&, const ReportRow&) = default;
};

/// A violation's area in the layout's internal units.
struct ViolationArea {
  std::int64_t x1 = 0;
  std::int64_t y1 = 0;
  std::int64_t x2 = 0;
  std::int64_t y2 = 0;

  friend bool operator==(const ViolationArea&, const ViolationArea&) = default;
};

struct ViolationItem {
  std::string category;
  std::string text;                 // "<category>: <description>"
  std::optional<ViolationArea> area;  // nullopt: listed without a location

  friend bool operator==(const ViolationItem&, const ViolationItem&) = default;
};

struct ViolationReport {
  std::vector<ViolationItem> items;
  std::vector<std::pair<std::string, std::size_t>> categories;  // first-appearance order, counts
  std::vector<Finding> findings;  // DIGITAL-RESULT-001/-002/-003/-018
};

struct ComparisonRow {
  std::string metric;
  std::vector<std::string> values;  // per run ("" missing)
  std::vector<std::string> deltas;  // per run: "-60 (-5.00 %) better"; "" for the baseline
  bool changed = false;             // a run's value differs from the baseline's

  friend bool operator==(const ComparisonRow&, const ComparisonRow&) = default;
};

struct ComparisonView {
  std::vector<std::string> tags;
  std::size_t baseline = 0;
  std::vector<ComparisonRow> metrics;
  std::vector<std::string> config;       // "+ KEY = v", "- KEY = v", "~ KEY: a → b"
  std::vector<std::string> environment;  // "librelane_version: 3.0.16 → 3.0.17"
  bool layout_available = false;        // Q-DIGITAL-29: always false in M10
  std::string layout_notice;
  std::vector<Finding> findings;
};

class FlowResultsService {
 public:
  virtual ~FlowResultsService() = default;
  /// The runs of a design, newest first.
  [[nodiscard]] virtual std::vector<RunRow> runs(const std::string& design_dir) = 0;
  /// read_results + evaluate_gates (a job of the desktop job host).
  [[nodiscard]] virtual std::optional<RunSummary> summary(const RunHandle& run) = 0;
  [[nodiscard]] virtual std::vector<MetricValue> metrics(const RunHandle& run) = 0;

  // Round 3 (task 13.3); defaults keep older fakes building. Each runs on a
  // job host worker; none starts a process.
  /// The run's logs: "flow.log", then each step's "<step dir>/<slug>.log".
  [[nodiscard]] virtual std::vector<std::string> logs(const RunHandle& run) {
    (void)run;
    return {};
  }
  /// Opens one of logs(); nullptr plus a finding when it cannot be read.
  [[nodiscard]] virtual std::unique_ptr<RunLog> open_log(const RunHandle& run, const std::string& name,
                                                         std::vector<Finding>& findings) {
    (void)run;
    (void)name;
    (void)findings;
    return nullptr;
  }
  [[nodiscard]] virtual std::vector<ReportRow> reports(const RunHandle& run) {
    (void)run;
    return {};
  }
  /// Reads one report and maps it onto the layout (internal units of the
  /// session's output style); nullopt when unreadable (the finding inside).
  [[nodiscard]] virtual ViolationReport violations(const ReportRow& report) {
    (void)report;
    return {};
  }
  /// compare_runs over `tags` of `design_dir`; `baseline` indexes `tags`.
  [[nodiscard]] virtual std::optional<ComparisonView> compare(const std::string& design_dir,
                                                              const std::vector<std::string>& tags,
                                                              std::size_t baseline) {
    (void)design_dir;
    (void)tags;
    (void)baseline;
    return std::nullopt;
  }
};

/// "succeeded", "completed with errors", "failed", "cancelled", "running", "lost".
[[nodiscard]] std::string run_state_text(RunState state);
/// The status chip's shape: ● succeeded, ▲ completed with errors, ■ failed, ◆ others.
[[nodiscard]] std::string run_state_mark(RunState state);

}  // namespace hefesto::shell::digital
