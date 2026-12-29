// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The maze engine's request and result (capability router-maze;
// Q-LEGACY-41, J4: a session-scoped API with a structured result and the
// style's bloomLimit as the deterministic bound; openspec/changes/
// m10-plot-route/design.md D4, D11, D23, "Area contracts" MZ). The engine
// owns its blockage planes, estimate plane, heaps and point hash per call;
// nothing is static. Painting the result, the selection, redisplay and the
// DRC queue belong to the caller.
//
// Owner: MZ.

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/route/tech/styles.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::db {
class CellDef;
struct CellUse;
}  // namespace hefesto::db

namespace hefesto::tech {
class Technology;
}

namespace hefesto::route::maze {

/// A start point and the route type (layer or contact) it starts on.
struct StartTerm {
  db::Point point;
  tech::TileType type = tech::kSpace;
};

/// A destination area and its route type.
struct DestArea {
  db::Rect area;
  tech::TileType type = tech::kSpace;
};

/// The read view of the layout the search sees (taken under the session's
/// shared lock, design D16). Magic's expansion mask of the reference
/// window: a use is searched below when `expanded` says so; without
/// `expanded`, a use at depth d below the root (its children at depth 1)
/// is expanded when d <= expansion_depth. Magic's window mask is never
/// zero, so the unexpanded-subcell rules always apply.
struct LayoutView {
  const db::CellDef* root = nullptr;             // not owned
  const tech::Technology* technology = nullptr;  // not owned
  db::Rect reference_area;                       // the reference window area (Magic's routeArea hint)
  int expansion_depth = 0;                       // subcell expansion of the reference window
  std::function<bool(const db::CellUse&)> expanded;  // per-use expansion; overrides expansion_depth
};

/// Defaults of the setting `router.max-search-memory` (Q-LEGACY-48,
/// platform (a); IROUTE wires the setting): 1 GiB on desktop, 256 MiB on
/// iPadOS.
inline constexpr std::size_t kDefaultSearchMemoryDesktop = std::size_t{1} << 30;
inline constexpr std::size_t kDefaultSearchMemoryIpados = std::size_t{256} << 20;

/// Lazy blockage generations one route may run (Q-LEGACY-153, both
/// modes): a style whose initial estimate is many times a layer's cost per
/// unit (one huge hCost, vCost 1) sends a single straight run across the
/// plane, one generation per bounds increment. Routes of the golden cases
/// and the agent routes take at most a few hundred.
inline constexpr std::int64_t kDefaultBlockageGenerations = std::int64_t{1} << 16;

/// Run controls that are not part of the style.
struct RunControls {
  const std::atomic<bool>* cancel = nullptr;  // interrupt or `-timeout`; nullptr = never
  std::size_t search_memory_limit = kDefaultSearchMemoryDesktop;  // bytes; 0 = no limit (Q-LEGACY-48)
  std::int64_t blockage_generation_limit = kDefaultBlockageGenerations;  // 0 = no limit (Q-LEGACY-153)
  bool magic_compat = true;
  bool keep_estimates = false;  // debug: copy the estimate plane into RouteResult::estimates
};

/// A route request. The destinations are registered before the starts, in
/// the order given, as Magic's irRoute calls MZAddDest before MZAddStart.
struct RouteRequest {
  MazeStyle style;  // value copy, never shared; bloom_limit is the bound
  std::vector<StartTerm> starts;
  std::vector<DestArea> dests;
  LayoutView layout;
  RunControls controls;
};

/// How a search ended (Magic's MZ_* results).
enum class ResultCode : std::uint8_t {
  success,
  best_before_interrupt,
  failure,
  unroutable,
  interrupted,
  already_routed,
};

/// Orientation of a path point (Magic's RoutePath rp_orient): the end of a
/// horizontal ('H') or vertical ('V') segment, or a layer change through a
/// contact checked left-right ('O', also a path's first point) or up-down
/// ('X').
enum class Orientation : std::uint8_t { horizontal, vertical, lr_contact, ud_contact };

struct PathPoint {
  db::Point point;
  tech::TileType type = tech::kSpace;
  Orientation orientation = Orientation::lr_contact;
};

/// One tile of the result cell (Magic's __mz_result), in root
/// coordinates: `type` on plane `plane`. The list is in DBCellCopyPaint
/// order (planes in order, each plane's tiles in enumeration order); the
/// caller copies it into the edit cell plane by plane with the standard
/// paint table, as Magic's irRoute does (route.hpp copy_result).
struct PaintRect {
  tech::TileType type = tech::kSpace;
  db::Rect rect;
  tech::PlaneId plane = 0;
};
using PaintList = std::vector<PaintRect>;

/// Magic's dlong costs.
using Cost = std::int64_t;

/// One estimator of an estimate-plane tile (Magic's Estimate): the cost
/// from a point p of the tile is h_cost*|p.x-x0| + v_cost*|p.y-y0| + cost0.
struct EstimateTerm {
  db::Coord x0 = 0;
  db::Coord y0 = 0;
  Cost cost0 = 0;
  int h_cost = 0;
  int v_cost = 0;
};

/// One tile of the estimate plane (RunControls::keep_estimates).
struct EstimateTile {
  db::Rect rect;
  tech::TileType type = 0;  // 0 space, 1 subcell, 2 fence, 3 destination
  int h_cost = 0;
  int v_cost = 0;
  std::vector<EstimateTerm> estimates;  // Magic's list order
};

/// Why the search loop stopped. `enclosed`: the destination is walled in
/// by blockage and no path can complete (Q-LEGACY-130); the route
/// fails as an exhausted search does.
enum class EndReason : std::uint8_t {
  none,
  complete,
  bloom_limit,
  interrupted,
  memory_limit,
  exhausted,
  enclosed,
  generation_limit,  // RunControls::blockage_generation_limit (Q-LEGACY-153)
};

/// The counters of Magic's mzMakeStatReport at one moment (the
/// verbosity-2 lines are built from them).
struct StatsSnapshot {
  std::int64_t blooms = 0;            // mzNumBlooms
  std::int64_t outside_blooms = 0;    // mzNumOutsideBlooms
  std::int64_t points_processed = 0;  // mzNumPaths
  std::int64_t paths_generated = 0;   // mzNumPathsGened
  std::int64_t block_gen_calls = 0;   // mzBlockGenCalls
  double block_gen_area = 0.0;        // mzBlockGenArea (sum of integer areas)
  Cost window_max_to_go = 0;          // mzWindowMaxToGo
};

/// One complete path as it was found ("PATH #n" at verbosity 2).
struct Completion {
  Cost cost = 0;
  StatsSnapshot at;
};

struct SearchStats {
  std::int64_t blooms = 0;
  std::int64_t points_processed = 0;
  std::size_t heap_peak = 0;
  EndReason end_reason = EndReason::none;
  StatsSnapshot final_counts;           // at the end of the search
  std::vector<Completion> completions;  // in the order found
  Cost window_width = 0;                // mzWWidth (for the window percentage)
  std::size_t memory_peak = 0;          // bytes counted against the memory limit
};

struct RouteResult {
  ResultCode code = ResultCode::failure;
  std::vector<PathPoint> path;  // from the destination end back to the start
  PaintList paint;
  Cost cost = 0;
  Cost initial_estimate = 0;
  SearchStats stats;
  /// The engine's own lines, in Magic's order and wording (fence choice,
  /// zero length, unreachable destination, bloom limit, the verbosity-2
  /// statistics, the close-contact diagnostics, the memory limit).
  std::vector<diag::Diagnostic> messages;
  std::vector<EstimateTile> estimates;  // only with RunControls::keep_estimates
};

}  // namespace hefesto::route::maze
