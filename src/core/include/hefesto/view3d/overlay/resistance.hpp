// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The resistance-network overlay from `extresist` output
// (hefesto-3d-visualization "Parasitic and field overlays", scenario
// "Resistance network edges with values"; openspec/changes/m10-3d-view/
// design.md D16, task 15.3).
//
// read_resistance reads `<cell>.res.ext` with extflat::read_res_overlay
// (found where `<cell>.ext` is, tokenized as efReadLine does) under E2:
// 256 MiB per file, 16 MiB per line (extflat's ReadLimits default), 2^22
// records and 2^25 tokens (a file over a cap fails the load with
// VIEW3D-OVERLAY-002, as the decision table's E2 says; parse_resistance
// cuts instead). The record and token caps are checked on the file's text
// before the reader tokenizes it, so a crafted file of short lines never
// builds more records than the cap. The
// records kept (capability
// extresist-output "Overlay file grammar and order"):
// - `scale <resistScale> <capScale> <unitsPerLambda>`;
// - `rnode "<name>" 0 <C> <x> <y> <type>`: a network node at (x, y)
//   (database units), C x capScale aF; Magic writes type 0, so the
//   layer is used only when it names a tile type;
// - `resist "<a>" "<b>" <R>`: a network edge of R x resistScale mohm,
//   shown in ohms (R x resistScale / 1000), unrecomputed.
// `killnode` and device records are skipped; a malformed rnode, resist or
// scale record is skipped and counted (VIEW3D-OVERLAY-004 to the sink).
//
// resistance_scene draws every edge between its two nodes' positions:
// an rnode's location at the middle of its layer's heights, or at the top
// of the drawn stack when the layer is not a tile type (Magic's 0); an
// endpoint that is no rnode (the net that kept its name, e.g. `resist
// "out" "out.n0" 12.3`) at the `.ext` node of that name when the
// capacitance data is given. An edge whose endpoint has no position is
// left out and counted in the notice. Edges are colored by their
// resistance on heat_map(); `value` is the resistance in ohms and `label`
// its text with the unit "Ω".
//
// Owner: OVERLAY (round 7).

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cell/search_path.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/extflat/hierarchy.hpp"
#include "hefesto/view3d/overlay/capacitance.hpp"
#include "hefesto/view3d/overlay/geometry.hpp"
#include "hefesto/view3d/overlay/scene.hpp"

namespace hefesto::view3d::overlay {

/// E2: records kept of one `.res.ext`.
inline constexpr std::size_t kMaxResRecords = std::size_t{1} << 22;
/// E2: tokens of one `.res.ext` (8 per record on average; an rnode has 7).
inline constexpr std::uint64_t kMaxResTokens = std::uint64_t{1} << 25;
/// E2: bytes of one `.res.ext` (about 64 bytes per record at the record cap).
inline constexpr std::uint64_t kMaxResFileBytes = std::uint64_t{1} << 28;

/// extflat's ReadLimits defaults with E2's file cap.
[[nodiscard]] inline extflat::ReadLimits res_read_limits() noexcept {
  extflat::ReadLimits limits;
  limits.max_file_bytes = kMaxResFileBytes;
  return limits;
}

struct ResNode {
  std::string name;
  db::Point location;
  std::string layer;   // as written (Magic: "0")
  double cap_fF = 0.0;
};

struct ResEdge {
  std::string a;
  std::string b;
  double ohms = 0.0;
};

struct ResistanceNetwork {
  std::string cell;
  double resist_scale = 1.0;  // the scale record's resistScale (1 without one)
  double cap_scale = 1.0;     // its capScale
  std::vector<ResNode> nodes;  // in file order
  std::vector<ResEdge> edges;  // in file order
  std::size_t malformed = 0;   // rnode, resist and scale records skipped
  bool truncated = false;      // records past the cap were dropped
};

struct ResistanceOptions {
  bool magic_compat = true;
  /// E2: the file cap (256 MiB) and line cap (extflat's default 16 MiB).
  extflat::ReadLimits limits = res_read_limits();
  std::size_t max_records = kMaxResRecords;
  std::uint64_t max_tokens = kMaxResTokens;
};

/// The network of the overlay's records (no file access; the fuzz entry
/// point). At most `max_records` records are read.
[[nodiscard]] ResistanceNetwork parse_resistance(std::span<const extflat::OverlayRecord> records,
                                                 std::size_t max_records = kMaxResRecords);

/// Reads `<cell>.res.ext` through `ctx`. Fails with VIEW3D-OVERLAY-002
/// naming the file and the reader's reason (no file, a cap of E2,
/// including more than `max_records` records).
[[nodiscard]] diag::Outcome<ResistanceNetwork> read_resistance(cell::LookupContext& ctx, std::string_view cell,
                                                               const ResistanceOptions& options = {});

/// The "Resistance network" scene (kind resistance_network). `ext_nodes`
/// (may be null) places endpoints that are no rnode.
[[nodiscard]] OverlayScene resistance_scene(const MeshModel& mesh, const editor::EditorState& editor,
                                            const WindowState& window, const ResistanceNetwork& network,
                                            const CapacitanceData* ext_nodes = nullptr,
                                            const GeometryOptions& options = {});

}  // namespace hefesto::view3d::overlay
