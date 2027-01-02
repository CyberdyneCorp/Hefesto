// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What IR and EM runs take from a session (design D6, D8, D11; internal to
// the reliability area): the analysed cell and its `.ext` input model, the
// device instance names (Q-RELIABILITY-33), the analysis network of one
// net, stored simulation jobs, the setup file, the device-current map and
// the staleness record.
//
// Owner: IR (shared with EM).

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/extresist/output/output.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/devcur/devcur.hpp"
#include "hefesto/reliability/ir/loads.hpp"
#include "hefesto/reliability/ir/supply.hpp"
#include "hefesto/reliability/network/network.hpp"
#include "hefesto/reliability/store/store.hpp"
#include "hefesto/sim/engine/engine.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::reliability::session {

/// The analysed cell with its `.ext` input model.
struct CellContext {
  db::CellDef* def = nullptr;
  std::string name;
  double um_per_unit = 1.0;
  extresist::InputModel input;
  std::vector<std::string> device_names;  // per input.devices (Q-RELIABILITY-33)
  /// Added in R3 (task 4.3): the state the cell's networks are cached
  /// under: the SHA-256 of the saved files of the analysed hierarchy and of
  /// the `.ext` files read, and whether a cell of the hierarchy has unsaved
  /// edits (then nothing is taken from or put in the cache).
  std::string state_digest;
  bool unsaved = false;
};

/// The cell `name` (empty: the edit cell) and its `.ext` file (REL-NET-001
/// when the cell is unknown or has not been extracted).
[[nodiscard]] diag::Outcome<CellContext> open_cell(editor::EditorState& editor, platform::FileSystem& files,
                                                   std::string_view name);

/// µm per internal unit, as `measure` converts.
[[nodiscard]] double microns_per_unit(const editor::EditorState& editor);

/// Device instance names (Q-RELIABILITY-33): the flat SPICE netlister's
/// counter names of the cell's own devices in `.ext` order: MOSFETs
/// `M<1000+k>`, subcircuit devices `X<k>`, resistors `R<k>`, capacitors
/// `C<k>`, diodes `D<k>`, others `X<k>` with the subcircuit counter.
[[nodiscard]] std::vector<std::string> device_names(const extresist::InputModel& input);

/// The analysis network of net `net`, its supply sources (may be empty for
/// a signal net) given nodes as ports. Added in R3 (task 4.3): taken from
/// the session's network cache (editor.reliability.networks) when the cell,
/// net, sources, hierarchy state and extract style match; an unsaved edit
/// of the hierarchy drops the cell's cached networks and bypasses the cache.
[[nodiscard]] diag::Outcome<AnalysisNetwork> net_network(const CellContext& cell, editor::EditorState& editor,
                                                         std::string_view net, const std::vector<SourcePoint>& sources,
                                                         const Limits& limits, CancelToken cancel);

/// A stored simulation job: its id, the vectors of its plot (the last
/// transient plot, else the first) and the SHA-256 of its result.
struct JobData {
  std::string id;
  std::vector<sim::Vector> vectors;
  std::string digest;
};

/// Job `id` under `<project>/sim`, or the newest completed one when `id` is
/// empty (REL-CMD-002 when there is none or it cannot be read).
[[nodiscard]] diag::Outcome<JobData> read_job(platform::FileSystem& files, const platform::Path& project,
                                              std::string_view id);

/// Added in R3: the vector of DUT node `node` in a job: `xdut.<node>` or
/// `v(xdut.<node>)`, any case; nullptr when there is none.
[[nodiscard]] const sim::Vector* find_dut_vector(const std::vector<sim::Vector>& vectors, const std::string& node);

/// Added in R3: the job's `time` vector; nullptr when there is none.
[[nodiscard]] const std::vector<double>* time_vector(const std::vector<sim::Vector>& vectors);

/// Added in R3 (task 9.2): the co-simulated voltages of a network's nodes
/// from a job: node k in canonical order (node names in code-point order)
/// is the job's vector `xdut.<net>.g<k>` (or `v(xdut.<net>.g<k>)`, any
/// case); one waveform per network node, in network order. nullopt when
/// the job does not hold every node (it holds no co-simulation of the net).
[[nodiscard]] std::optional<std::vector<Waveform>> cosim_node_volts(const AnalysisNetwork& network,
                                                                    const JobData& job);

/// The cell's setup file, if any, and the SHA-256 of its bytes (empty: none).
struct SetupData {
  std::optional<SetupFile> setup;
  std::string sha256;
};
[[nodiscard]] diag::Outcome<SetupData> read_setup(platform::FileSystem& files, const platform::Path& project,
                                                  std::string_view cell, const Limits& limits);

/// The device-current map: the project's `reliability/device-currents.json`
/// when present, else the bundled map of `pdk`, the technology's name (task
/// 7.2), else an empty map.
[[nodiscard]] diag::Outcome<DeviceCurrentMap> device_map(platform::FileSystem& files, const platform::Path& project,
                                                         std::string_view pdk, const Limits& limits);

/// The file `def` is saved in: the one `load` resolves its name to through
/// the search path; nullopt when there is none.
[[nodiscard]] std::optional<platform::Path> saved_file(const db::CellDef& def, const editor::EditorState& editor,
                                                       platform::FileSystem& files);

/// The SHA-256 of a file's bytes; empty for an empty path or an unreadable file.
[[nodiscard]] std::string file_digest(const platform::Path& path, platform::FileSystem& files);

/// `top` and every cell below it, each once, in no particular order.
[[nodiscard]] std::vector<const db::CellDef*> hierarchy(const db::CellDef& top);

/// The cells of the analysed hierarchy with the SHA-256 of their saved
/// files (the file each cell resolves to through the search path, as `load`
/// finds it; cell-name order), and whether any has unsaved edits.
struct HierarchyState {
  std::vector<std::pair<std::string, std::string>> cells;
  bool unsaved = false;
};
[[nodiscard]] HierarchyState hierarchy_state(const db::CellDef& top, const editor::EditorState& editor,
                                             platform::FileSystem& files);

/// The extract style's name ("" without one).
[[nodiscard]] std::string extract_style(const editor::EditorState& editor);

/// The supply requests of a setup file (positions converted to internal
/// units with the technology's layer names).
[[nodiscard]] std::vector<SupplyRequest> setup_requests(const SetupFile& setup, const editor::EditorState& editor,
                                                        double um_per_unit);

}  // namespace hefesto::reliability::session
