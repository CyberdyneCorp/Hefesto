// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Reliability run folders (capability reliability-ir-drop, "Reliability
// run storage"; design D4, D8, D11; Q-RELIABILITY-17..19): run ids (UTC
// time, `%XX`-escaped cell, numeric suffix), the staleness record and its
// comparison, the setup file `reliability/setup/<cell>.json`, the IR CSV
// files (`irdrop-nodes.csv`, `irdrop-devices.csv`, `geometry.csv`),
// `run.json`, the app-storage fallback, and read_run() for views.
//
// Owner: IR (writer), VIS (reader).

#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/common.hpp"
#include "hefesto/reliability/ir/analysis.hpp"
#include "hefesto/reliability/ir/loads.hpp"
#include "hefesto/reliability/network/network.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::reliability {

enum class RunKind : std::uint8_t { irdrop, em };

[[nodiscard]] std::string_view to_string(RunKind kind) noexcept;

/// The cell name with every byte outside [A-Za-z0-9_.-] written `%XX`
/// (upper-case hexadecimal).
[[nodiscard]] std::string escape_cell(std::string_view cell);

/// `<yyyymmdd-hhmmss>-<cell>-<kind>` (UTC, escaped cell), with the first
/// free suffix `-2`, `-3`, ... when `exists(id)` says the folder exists.
[[nodiscard]] std::string make_run_id(std::chrono::system_clock::time_point start, std::string_view cell,
                                      RunKind kind, const std::function<bool(const std::string&)>& exists);

/// ISO 8601 UTC, `2026-11-06T14:30:00Z`.
[[nodiscard]] std::string iso8601_utc(std::chrono::system_clock::time_point when);

/// SHA-256 of `data`, 64 lower-case hex digits.
[[nodiscard]] std::string sha256_hex(std::string_view data);

/// The staleness record of "Reliability run storage" (Q-RELIABILITY-18).
struct StalenessRecord {
  /// (cell name, SHA-256 of its saved file; empty: never saved), in
  /// cell-name code-point order.
  std::vector<std::pair<std::string, std::string>> cells;
  std::string extract_style;
  std::string job;
  std::string job_digest;
  std::string rules_sha256;  // EM runs
  std::string setup_sha256;  // empty: no setup file
  /// Added in R4: the job of an EM run's signal nets, when it is not the
  /// job of the IR run its supply nets came from; empty otherwise (and then
  /// not written to run.json).
  std::string signal_job = {};
  std::string signal_job_digest = {};

  friend bool operator==(const StalenessRecord&, const StalenessRecord&) = default;
};

[[nodiscard]] nlohmann::json to_json(const StalenessRecord& record);
[[nodiscard]] std::optional<StalenessRecord> staleness_from_json(const nlohmann::json& value);

/// A run is stale when any member of its record differs from the current
/// state, or a cell of the analysed hierarchy has unsaved edits.
[[nodiscard]] bool is_stale(const StalenessRecord& stored, const StalenessRecord& current, bool unsaved_edits) noexcept;

/// One source point of a setup file (µm, a layer name).
struct SetupSource {
  double x_um = 0.0;
  double y_um = 0.0;
  std::string layer;
  double series_ohms = 0.0;

  friend bool operator==(const SetupSource&, const SetupSource&) = default;
};

struct SetupSupply {
  std::string net;
  std::optional<std::string> polarity;  // `power` or `ground`
  std::optional<double> volts;
  std::optional<double> budget_v;
  std::vector<SetupSource> sources;

  friend bool operator==(const SetupSupply&, const SetupSupply&) = default;
};

/// `reliability/setup/<cell>.json` (Q-RELIABILITY-19).
struct SetupFile {
  std::vector<SetupSupply> supplies;
  std::map<std::string, double> decaps;  // node name -> F
  std::optional<double> t1;
  std::optional<double> t2;
  std::optional<std::string> method;  // `be` or `trap`
  std::optional<double> em_temp_c;

  friend bool operator==(const SetupFile&, const SetupFile&) = default;
};

/// `reliability/setup/<escaped cell>.json`.
[[nodiscard]] platform::Path setup_path(std::string_view cell);
/// REL-LIMIT-004 above 1 MiB, REL-STORE-001 for malformed content.
[[nodiscard]] diag::Outcome<SetupFile> parse_setup(std::string_view text, const Limits& limits = {});
/// JSON with sorted keys, two-space indentation and `\n` line ends.
[[nodiscard]] std::string render_setup(const SetupFile& setup);

/// The IR run's networks, in supply order (parallel to IrResult::supplies).
using RunNetworks = std::vector<const AnalysisNetwork*>;

/// `irdrop-nodes.csv`: `net,node,x_um,y_um,layer,drop_V,time_s`, one row per
/// non-floating node, sorted by drop descending, then net, then node (code
/// points). `layer` is the layer of the node's first resistor.
[[nodiscard]] std::string render_nodes_csv(const IrResult& result, const RunNetworks& networks,
                                           const tech::Technology& technology);
/// `irdrop-devices.csv`: `net,device,node,drop_V,budget_V,violation`, sorted
/// by drop descending, then net, then device (code points); `violation`
/// is 1 or 0.
[[nodiscard]] std::string render_devices_csv(const IrResult& result, const RunNetworks& networks);

/// The canonical index of each node of a network: its rank in code-point
/// order of the node names ("Grid solver" step 4); `<net>.g<k>` of a
/// co-simulation is the node with index k.
[[nodiscard]] std::vector<std::size_t> canonical_nodes(const AnalysisNetwork& network);

/// The resistors of a network in canonical order: by (smaller, larger
/// canonical node index, resistance), node indices in code-point order of
/// node names ("Grid solver" step 4). Item `R<k>` is the k-th of them.
[[nodiscard]] std::vector<std::size_t> canonical_resistors(const AnalysisNetwork& network);

/// `geometry.csv`: `net,item,kind,layer,x1_um,y1_um,x2_um,y2_um,node_a,node_b`,
/// one row per resistor with a source rectangle, sorted by net then item.
[[nodiscard]] std::string render_geometry_csv(const std::vector<const AnalysisNetwork*>& networks,
                                              const tech::Technology& technology);

/// `irdrop-branches.csv` (Q-RELIABILITY-41): `net,item,current_A`, one row
/// per resistor with a current, sorted by net then item. The current is the
/// static value, or the sample of the largest magnitude over the window; it
/// is positive from `node_a` to `node_b` of `geometry.csv`. Floating and
/// zero-resistance resistors have no row.
[[nodiscard]] std::string render_branches_csv(const IrResult& result, const RunNetworks& networks);

/// The most samples a series keeps ("Dynamic analysis").
inline constexpr std::size_t kSeriesSamples = 2000;

/// `irdrop-series.csv` or `em-series.csv`: `net,kind,name,time_s,value`, the
/// samples of each series in time order: kind `node` (the drop in V) or
/// `item` (the branch current in A, signed as above); sorted by net, nodes
/// before items, node name (code points) or item index. Each series is
/// decimated by interval minimum and maximum to `samples`, at most
/// kSeriesSamples and few enough for the file to keep within
/// Limits::run_file_rows; when two samples a series do not fit, nothing is
/// stored and `omitted` says why.
struct SeriesFile {
  std::string text;  // empty: nothing to store
  std::size_t samples = 0;
  std::string omitted;
};

/// Why the nodes and resistors of `networks` cannot be stored as series (two
/// samples of each do not fit in the row limit); empty when they can. An IR
/// run then keeps no node series in memory either.
[[nodiscard]] std::string series_do_not_fit(const RunNetworks& networks, const Limits& limits = {});

/// The series of a dynamic IR run (SupplyResult::drop_series and branch).
[[nodiscard]] SeriesFile render_ir_series(const IrResult& result, const RunNetworks& networks,
                                          const Limits& limits = {});

/// run.json's `series`: {"stored": true, "maxSamples": n} or {"stored":
/// false, "reason": ...}.
[[nodiscard]] nlohmann::json series_json(const SeriesFile& series);

/// A net of an EM run and the currents of its resistors (network order).
struct ItemSeries {
  const AnalysisNetwork* network = nullptr;
  const std::vector<Waveform>* branch = nullptr;
};
/// The series of an EM run's redistributed nets.
[[nodiscard]] SeriesFile render_item_series(const std::vector<ItemSeries>& nets, const Limits& limits = {});

/// Where runs are stored: `<project>/reliability` when it can be created
/// and written, else `<app storage>/reliability` with warning REL-STORE-002
/// naming it.
[[nodiscard]] diag::Outcome<platform::Path> run_root(platform::FileSystem& files, const platform::Path& project,
                                                     const platform::Path& app_storage, diag::DiagnosticSink& sink);

/// Writes `files` (name -> content) into `<root>/<id>/` (REL-STORE-003 on a
/// failure).
[[nodiscard]] diag::Status write_run_folder(platform::FileSystem& files, const platform::Path& folder,
                                            const std::map<std::string, std::string>& contents);

/// A run folder read back for a view.
struct StoredRun {
  std::string id;
  RunKind kind = RunKind::irdrop;
  std::string cell;
  platform::Path folder;
  StalenessRecord staleness;
  bool estimated = false;
  bool approximate = false;
  bool stale = false;  // the flag stored in run.json when it was written
  nlohmann::json run;  // the whole run.json
};

/// Reads `run.json` of a run folder (REL-VIS-003 when it is missing or
/// malformed).
[[nodiscard]] diag::Outcome<StoredRun> read_run(platform::FileSystem& files, const platform::Path& folder,
                                                const Limits& limits = {});

/// The run ids of a cell and kind under `root`, newest first (ids sort by
/// time, then suffix number).
[[nodiscard]] std::vector<std::string> list_runs(platform::FileSystem& files, const platform::Path& root,
                                                 std::string_view cell, RunKind kind);

}  // namespace hefesto::reliability
