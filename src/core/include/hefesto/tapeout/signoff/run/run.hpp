// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Sign-off run orchestration (capability tapeout-signoff-checklist
// "Checklist model", "Default check order", "Sign-off input identity and
// freshness", "Sign-off run isolation and execution"; openspec/changes/
// m13-tapeout-signoff/design.md D4, Q-TAPEOUT-53, -54, -57).
//
// run_signoff() evaluates the profile's items one after another, checks the
// cancel flag between items, stops after a blocking failure of top-cell,
// top-name or units-origin, and writes the run folder through report/
// after every item, so an interrupted run is left `incomplete` on disk.
// Items are evaluated by the functions of RunContext::evaluators, keyed by
// item kind (item_kind()); the sign-off session of ENGINE and the default
// evaluator table of CMD arrive in round 2.
//
// Owner: MODEL.

#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/tapeout/signoff/model/types.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "hefesto/tapeout/signoff/run/providers.hpp"
#include "hefesto/tapeout/signoff/waivers/waivers.hpp"

namespace hefesto::tapeout::signoff {

class ExternalToolRunner;  // klayout/runner.hpp (KLAYOUT)

/// What gds write reported for the export that produced the input, when it
/// happened in the same session (Q-TAPEOUT-59).
struct ExportRecord {
  std::string output_sha256;
  std::vector<std::string> renamed_names;
};

/// One sign-off request.
struct RunRequest {
  platform::Path input;          // the GDS, .gds.gz or OASIS file to check
  ChecklistProfile profile;
  PdkPin pdk;                    // the pinned PDK of the project
  platform::Path pdk_root;       // root of the pinned PDK version
  platform::Path out_base;       // the `signoff/` folder (project or --out)
  std::optional<std::string> slot;  // die-area slot name of the profile
  std::optional<platform::Path> netlist;  // LVS reference netlist
  std::optional<platform::Path> lef;
  std::optional<platform::Path> verilog;
};

/// The input identity of Q-TAPEOUT-53.
struct InputIdentity {
  std::string sha256;                              // bytes as submitted
  std::optional<std::string> decompressed_sha256;  // gzip input only
  std::uint64_t size = 0;
};

/// What an item evaluator returns (the provider interfaces of D6 return
/// the same, as ProviderOutcome).
struct ItemOutcome {
  Result result = Result::not_run;
  std::vector<Message> messages;
  std::vector<Marker> markers;
  std::uint64_t unlisted_markers = 0;
  std::vector<std::string> evidence;  // relative to the run folder
  Fingerprint fingerprint;
  /// Set by the item that found the input's single top cell (top-cell):
  /// becomes RunResult::top for the later items.
  std::optional<std::string> top;
};

struct RunContext;

/// What an evaluator sees for one item.
struct ItemContext {
  const RunRequest& request;
  const ItemSpec& spec;
  const RunResult& run;  // the items evaluated so far
  RunContext& context;
  platform::Path evidence_dir;  // <run folder>/<item id with ':' as '_'>/
};

using ItemEvaluator = std::function<ItemOutcome(ItemContext&)>;

/// Progress: the item about to run, its 1-based index and the item count.
using ProgressCallback = std::function<void(const ItemSpec& item, std::size_t index, std::size_t count)>;

/// Everything a run needs from its host.
struct RunContext {
  RunContext(platform::FileSystem& file_system, platform::Clock& run_clock) noexcept
      : files(file_system), clock(run_clock) {}

  platform::FileSystem& files;
  platform::Clock& clock;
  ProviderRegistry providers;
  /// Item kind (item_kind()) -> evaluator. A kind without one is `not-run`
  /// (TAPEOUT-SIGNOFF-012).
  std::map<std::string, ItemEvaluator, std::less<>> evaluators;
  ExternalToolRunner* tool_runner = nullptr;
  /// The services the sign-off session is opened with (ENGINE, LVS, pins);
  /// nullptr: those items are `not-run`.
  const platform::PlatformServices* services = nullptr;
  /// The caller's magic-compat mode, used by the sign-off session.
  bool magic_compat = true;
  std::atomic<bool> cancel{false};
  ProgressCallback progress;
  /// The session's exports; the one whose hash is the input's is used.
  std::vector<ExportRecord> export_records;
  /// The Magic types the caller's loaded layout has no GDS mapping for in
  /// the active cifoutput style; set only when the caller's session has the
  /// checked top cell loaded (Q-TAPEOUT-59).
  std::optional<std::vector<std::string>> dropped_types;
  std::string hefesto_version;
  std::string host;
};

/// The kind of an item id: the id itself, or `klayout` for `klayout:<deck>`.
[[nodiscard]] std::string_view item_kind(std::string_view id) noexcept;

/// SHA-256 of the file bytes and, for a gzip file, of its decompressed
/// stream (TAPEOUT-SIGNOFF-013, -014).
[[nodiscard]] diag::Outcome<InputIdentity> compute_input_identity(platform::FileSystem& files,
                                                                  const platform::Path& input);
/// The run key of a request whose input has `identity`.
[[nodiscard]] RunKey make_run_key(const InputIdentity& identity, const RunRequest& request);
/// The hash that identifies the layout: the decompressed SHA-256 of a
/// gzip input, else the input SHA-256 (`.gds` and `.gds.gz` of one layout agree).
[[nodiscard]] std::string_view layout_sha256(const RunKey& key) noexcept;

/// Runs the checklist. Fails before creating a run folder when the input
/// cannot be hashed or the folder cannot be created; otherwise returns the
/// run, `complete` or `incomplete` (cancelled).
[[nodiscard]] diag::Outcome<RunResult> run_signoff(const RunRequest& request, RunContext& context);

/// Whether a run counts as ready, and the blocking items that keep it from
/// being ready, in run order.
struct Readiness {
  bool ready = false;
  std::vector<std::string> blocking;
  friend bool operator==(const Readiness&, const Readiness&) = default;
};

/// Freshness of one item (Q-TAPEOUT-54).
enum class Staleness : std::uint8_t { fresh, stale_run_key, stale_fingerprint };

/// The inputs as they are now. `fingerprints` lists the items whose extra
/// inputs were looked at again; an item not listed keeps its recorded
/// fingerprint (fresh unless the run key changed).
struct CurrentInputs {
  RunKey key;
  std::map<std::string, Fingerprint, std::less<>> fingerprints;
};

/// `ready` (design D4): state `complete`; every blocking item `pass`, or
/// `fail`/`waived` on a waivable item covered by `waivers`, or
/// `not-applicable`; no item stale. Deck items that are `external` or
/// `not-run` are not `pass`. `staleness` is empty or one entry per item.
[[nodiscard]] Readiness evaluate_ready(const RunResult& run, const ChecklistProfile& profile,
                                       const WaiverEvaluation& waivers, std::span<const Staleness> staleness = {});

/// Per item, in run order: a run-key change stales every item; a changed
/// fingerprint only its item. A waiver change, a layout edit without a new
/// export and a new Hefesto version stale nothing.
[[nodiscard]] std::vector<Staleness> staleness(const RunResult& run, const CurrentInputs& current);

/// True when the run was made by another Hefesto version (shown, never stale).
[[nodiscard]] bool other_hefesto_version(const RunResult& run, std::string_view current_version) noexcept;

}  // namespace hefesto::tapeout::signoff
