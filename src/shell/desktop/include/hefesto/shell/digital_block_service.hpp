// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The service the digital-flow block screens talk to (openspec/changes/
// m10-digital-flow tasks 7.2, 7.3; design D4, D13, D14; capabilities
// digital-flow-block-import and digital-flow-mixed-signal). The view models
// of the Blocks panel, the Block Inspector, the Import Block sheet, the
// Place Block dialog and the Supply panel depend on this interface only, so
// that they are tested headless with a fake service and never need the core
// implementations (digital::BlockStore, plan_import/commit_import,
// set_representation, placement_transform, supply_check, draw_strap), which
// land in parallel workstreams. The adapter over the core is the only code
// that includes hefesto/digital/** (open item for round 2).
//
// Every mutating call is one undo group in the core (design D4, D13); the
// view models issue exactly one call per user action.
//
// Toolkit-free. Owner: SHELL (openspec/changes/m10-digital-flow/design.md D3).

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace hefesto::shell::digital {

enum class Representation : std::uint8_t { abstract, full };
enum class Severity : std::uint8_t { info, warning, error };

/// One diagnostic of the core, as the screens show it ("■ <code> <message>").
struct Finding {
  std::string code;  // "DIGITAL-BLOCK-004"
  Severity severity = Severity::warning;
  std::string message;

  friend bool operator==(const Finding&, const Finding&) = default;
};

/// The answer of a mutating call: ok, or the refusal, plus any warnings.
struct ServiceResult {
  bool ok = true;
  std::vector<Finding> findings;
};

// --- blocks (digital-flow-block-import) --------------------------------------------------------

/// One indexed block (BlockStore's index: manifests only, Q-DIGITAL-12).
struct BlockSummary {
  std::string name;
  Representation representation = Representation::full;
  bool has_gds = true;        // false: abstract-only (DIGITAL-BLOCK-004)
  std::string pdk;            // manifest PDK name ("sky130A")
  std::string pdk_version;    // manifest PDK version
  bool other_pdk = false;     // DIGITAL-BLOCK-017: not loaded or placed
  std::size_t warnings = 0;   // stored checks with warnings, hash mismatches, version warning
};

/// One stored view file (a layout view or an attachment).
struct ViewFile {
  std::string view;    // view id ("gds", "lib")
  std::string corner;  // corner key as in the manifest ("*_tt_025C_1v80"); empty: none
  std::string path;    // relative to the block folder
  std::uint64_t bytes = 0;
  std::string sha256;  // 64 hex digits
  bool hash_mismatch = false;  // DIGITAL-BLOCK-009 at project open
};

struct BlockPin {
  std::string name;
  std::string direction;  // "input", "output", "inout", "feedthru", "output tristate"
  std::string use;        // "signal", "power", "ground", "clock", "analog"
};

struct BlockCheck {
  int check = 0;  // 1..5
  Severity severity = Severity::warning;
  std::string message;
};

struct BlockMetric {
  std::string name;
  std::string value;  // source text, not rounded (digital-flow-results)
};

/// `block info <name>`: what the inspector shows.
struct BlockDetail {
  BlockSummary summary;
  std::string scl;               // standard-cell library, may be empty
  std::string source_kind;       // "run", "macro", "files"
  std::string source_origin;
  std::string librelane_version;  // may be empty
  std::string run_tag;            // may be empty
  std::string halo = "0";         // exact decimal, microns
  std::string extraction = "abstract";
  std::vector<ViewFile> views;
  std::vector<BlockPin> pins;  // LEF order
  std::vector<BlockCheck> checks;
  std::vector<BlockMetric> metrics;
  std::vector<Finding> findings;  // load-time warnings (PDK version, hashes)
};

// --- import ------------------------------------------------------------------------------------

enum class ImportSourceKind : std::uint8_t { run_final, macro, files };

/// What the Import Block sheet asks the core to plan (ImportSource).
struct ImportRequest {
  ImportSourceKind kind = ImportSourceKind::run_final;
  std::string path;                 // run final/ folder or configuration file
  std::string macro_key;            // MACROS entry key (macro source)
  std::vector<std::string> files;   // loose files, in the user's order
  std::vector<std::pair<std::string, std::string>> view_overrides;  // file -> view id ("skip" drops it)
  std::string name;                 // block name; empty: from the source
  std::string lef_macro;            // check 1 choice when the LEF has several macros; empty: none

  friend bool operator==(const ImportRequest&, const ImportRequest&) = default;
};

/// One file of the plan with its inferred and its effective view.
struct PlannedView {
  std::string file;
  std::string inferred;  // empty: unknown extension
  std::string view;      // effective view id; "skip" when left out
  std::string corner;
};

/// The ImportPlan as the sheet shows it (plan_import reads, writes nothing).
struct ImportPlanView {
  std::string name;
  std::vector<PlannedView> views;
  std::vector<BlockCheck> checks;   // 1..5 in order
  std::vector<Finding> findings;    // DIGITAL-BLOCK-004, -010, -016, -017 ...
  std::vector<std::string> lef_macros;  // check 1: several macros and none matches
  bool abstract_only = false;       // LEF but no GDS (Q-DIGITAL-5)
};

struct Progress {
  std::string step;  // "hashing spef/nom_*/spm.nom.spef"
  std::size_t done = 0;
  std::size_t total = 0;  // 0: indeterminate

  friend bool operator==(const Progress&, const Progress&) = default;
};

using ProgressSink = std::function<void(const Progress&)>;

/// The plan's outcome: the plan, or the refusal (check 1 or 2, no LEF, a
/// limit, a cancel).
struct PlanOutcome {
  std::optional<ImportPlanView> plan;
  std::vector<Finding> findings;
  bool cancelled = false;
};

// --- placement and supply (digital-flow-mixed-signal) ------------------------------------------

/// The eight DEF orientations, in the picker's order.
inline constexpr std::size_t kOrientationCount = 8;

struct PlacementRequest {
  std::string block;
  std::string x_um;  // exact decimal text
  std::string y_um;
  std::string orientation = "N";
  std::string instance;

  friend bool operator==(const PlacementRequest&, const PlacementRequest&) = default;
};

/// placement_transform's answer: placed, or refused off grid with the
/// nearest grid positions below and above (DIGITAL-PLACE-001).
struct PlacementResult {
  ServiceResult result;
  std::vector<std::pair<std::string, std::string>> nearest;  // (x, y) in µm, below then above
};

struct SupplyEntry {
  std::string pin;
  std::string use;  // "power" or "ground"
  std::string net;  // mapped parent net
  bool is_default = true;
};

struct SupplyEdit {
  std::string instance;
  std::vector<std::pair<std::string, std::string>> pins;  // pin -> net

  friend bool operator==(const SupplyEdit&, const SupplyEdit&) = default;
};

struct StrapRequest {
  std::string instance;
  std::string pin;
  std::string layer;
  std::string x_um;
  std::string y_um;

  friend bool operator==(const StrapRequest&, const StrapRequest&) = default;
};

class DigitalBlockService {
 public:
  virtual ~DigitalBlockService() = default;

  [[nodiscard]] virtual std::vector<BlockSummary> list_blocks() = 0;
  [[nodiscard]] virtual std::optional<BlockDetail> block_info(const std::string& name) = 0;

  /// Runs on a worker thread of the job host: reads and checks, writes
  /// nothing; polls `cancel` between files.
  [[nodiscard]] virtual PlanOutcome plan_import(const ImportRequest& request, const ProgressSink& progress,
                                                const std::atomic<bool>& cancel) = 0;
  /// UI thread: copies, writes the manifest, loads (one undo group).
  virtual ServiceResult commit_import(const ImportPlanView& plan) = 0;
  virtual ServiceResult set_representation(const std::string& block, Representation representation) = 0;

  /// The default instance name in the edit cell (`u_<block>`, `u_<block>_<n>`).
  [[nodiscard]] virtual std::string default_instance_name(const std::string& block) = 0;
  virtual PlacementResult place(const PlacementRequest& request) = 0;

  /// The block instances of the edit cell, in name order.
  [[nodiscard]] virtual std::vector<std::string> instances() = 0;
  [[nodiscard]] virtual std::vector<SupplyEntry> supply_map(const std::string& instance) = 0;
  /// The parent nets offered in the net picker.
  [[nodiscard]] virtual std::vector<std::string> parent_nets() = 0;
  /// One HEFESTO_BLOCK_SUPPLY change: one undo group (Q-DIGITAL-15).
  virtual ServiceResult set_supply_map(const SupplyEdit& edit) = 0;
  [[nodiscard]] virtual std::vector<Finding> supply_check() = 0;
  /// One paint edit plus `drc check` of the strap box (Q-DIGITAL-34).
  virtual ServiceResult draw_strap(const StrapRequest& request) = 0;

  // --- round 3 (tasks 4.8 desktop part, 7.2, 7.3): defaults keep older fakes building ---

  /// The PDN_MACRO_CONNECTIONS entries of the edit cell (`block pdn`), one per
  /// supply pin of each block instance; the warnings go to `findings`.
  [[nodiscard]] virtual std::vector<std::string> pdn_entries(std::vector<Finding>& findings) {
    (void)findings;
    return {};
  }
  /// The canvas pick: the block instance in the selection (the first one by
  /// name); nullopt when the selection holds none.
  [[nodiscard]] virtual std::optional<std::string> selected_instance() { return std::nullopt; }
  /// The canvas pick of a point: the box's centre in microns (exact decimal
  /// text); nullopt without a box.
  [[nodiscard]] virtual std::optional<std::pair<std::string, std::string>> box_center_um() { return std::nullopt; }
  /// The stored file of a view row (Reveal file): absolute; "" when unknown.
  [[nodiscard]] virtual std::string stored_path(const std::string& block, const std::string& relative) {
    (void)block;
    (void)relative;
    return {};
  }
  /// Opens the read-only DEF inspection cell `<block>__def` and shows it in
  /// the layout window (Open DEF view).
  virtual ServiceResult open_def_view(const std::string& block) {
    return ServiceResult{false, {Finding{"DIGITAL-BLOCK-002", Severity::error, "Block " + block + " has no def view."}}};
  }
};

/// "■ <code> <message>" (error), "▲ …" (warning), "◆ …" (info): shape plus
/// color, never color alone (hefesto-design-system).
[[nodiscard]] std::string finding_line(const Finding& finding);

/// The status shape of a severity: ■ ▲ ◆.
[[nodiscard]] std::string severity_mark(Severity severity);

/// Tcl word quoting for the echoed command lines: braces around a word with
/// spaces or Tcl metacharacters, the word itself otherwise.
[[nodiscard]] std::string tcl_word(const std::string& word);

}  // namespace hefesto::shell::digital
