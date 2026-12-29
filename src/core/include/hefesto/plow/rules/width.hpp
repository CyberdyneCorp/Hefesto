// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Real width (capability plow, "Real width"; openspec/changes/m12-plowing
// design D8, tasks.md 6.3): the greedy width search of the material of a
// rule's ok-types from a moving edge, rightward for plowing and leftward
// for straightening, and the real-width rule list of rules 2, 4 and 6.
//
// Magic retries the width search after yanking more of the cell when the
// rectangle it found touches the yanked area (plowBuildWidthRules,
// plowYankMore). The working planes hold the whole edit cell grown by the
// halo (Q-LEGACY-105), so nothing lies beyond the loaded area and the first
// search is already the retried one.
//
// Ported from Magic VLSI 8.3.694 plow/PlowWidth.c:65-558 (plowFindWidth,
// plowInitWidthFunc, plowWidthFunc, plowFindWidthBack and its helpers) and
// plow/PlowMain.c:1745-1830 (plowBuildWidthRules), Copyright (C) 1985, 1990
// Regents of the University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: ENGINE (openspec/changes/m12-plowing design D3).

#pragma once

#include <cstddef>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/plow/plane/working_planes.hpp"
#include "hefesto/plow/queue/edge_queue.hpp"
#include "hefesto/plow/tech/rules.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::plow {

/// MAXRULES: the real-width list holds at most this many rules; the rest of
/// a longer bin is dropped, in both magic-compat modes (Q-LEGACY-156).
inline constexpr std::size_t kMaxRealWidthRules = 100;

/// The result of a width search: the width and the largest rectangle found
/// that holds the edge and only material of the searched types.
struct WidthResult {
  db::Coord width = 0;
  db::Rect area;
};

/// plowFindWidth: the width of the material of `types` to the right of
/// `edge`, searched up to bbox.x1 + 1 (`bbox`: the cell's bounding box in
/// the canonical frame).
[[nodiscard]] WidthResult find_width(WorkingPlanes& planes, const Edge& edge, const tech::TypeMask& types,
                                     const db::Rect& bbox);

/// plowFindWidthBack: the leftward variant (straightening), searched down to
/// bbox.x0 - 1.
[[nodiscard]] WidthResult find_width_back(WorkingPlanes& planes, const Edge& edge, const tech::TypeMask& types,
                                          const db::Rect& bbox);

/// plowBuildWidthRules: a copy of W[l][r] for `edge` in which each rule's
/// distance is max(d, the width of its ok-types from the edge); empty when
/// the bin is.
[[nodiscard]] std::vector<PlowRule> real_width_rules(WorkingPlanes& planes, const PlowRuleTables& tables,
                                                     const Edge& edge);

}  // namespace hefesto::plow
