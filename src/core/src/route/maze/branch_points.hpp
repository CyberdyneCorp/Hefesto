// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The maze engine's magic-compat branch points (capability router-maze
// "Maze router behaviour with magic-compat off"; design D5). Each compat
// row has exactly one function here; the engine calls it where Magic's
// code differs from the intended behaviour, and the unit tests call it in
// both modes.
//
// Owner: MZ.

#pragma once

#include "hefesto/db/geometry.hpp"

namespace hefesto::route::maze {

/// Q-LEGACY-85 (mzStart.c:330-370): whether an initial path through a
/// contact in the left-right direction is offered, given the free run
/// `run` = tile.xtop - p.x of the contact's h-plane tile and
/// `length_minus_width` = length(C) - width(C). ON: Magic's inverted test
/// `run <= length_minus_width`. OFF: `run > length_minus_width`, as the
/// up-down direction and the in-search contact extension test.
[[nodiscard]] constexpr bool initial_lr_contact_fits(bool magic_compat, db::Coord run,
                                                     db::Coord length_minus_width) noexcept {
  return magic_compat ? run <= length_minus_width : run > length_minus_width;
}

/// Q-LEGACY-87 (mzXtndUp.c:230-236): the end point of an upward extension
/// whose next blockage tile is free and does not constrict. `pruned` is
/// the nearest candidate after pruning to that tile's bottom; ON: Magic
/// sets the end point to the tile's bottom `next_bottom` unconditionally.
/// OFF: the nearest candidate, as the other three directions.
[[nodiscard]] constexpr db::Coord extend_up_end_point(bool magic_compat, db::Coord pruned,
                                                      db::Coord next_bottom) noexcept {
  return magic_compat ? next_bottom : pruned;
}

/// Q-LEGACY-89 (mzBlock.c:380-405): whether blocked material of a contact's
/// residue layer, painted into that contact's route type over same-node
/// area, is exempt. ON: Magic tests the contact-plane tile again
/// (`contact_plane_same_node`, always true where it is asked). OFF: the
/// residue layer's own h-plane tile (`layer_plane_same_node`).
[[nodiscard]] constexpr bool contact_same_node_exempt(bool magic_compat, bool contact_plane_same_node,
                                                      bool layer_plane_same_node) noexcept {
  return magic_compat ? contact_plane_same_node : layer_plane_same_node;
}

/// Q-LEGACY-110 (proposed; mzBlock.c:300-302): whether an unexpanded
/// subcell's bounding box is painted into the blockage planes. Magic tests
/// DBTypePlaneMaskTbl[TT_SUBCELL], one entry past the end of the table; in
/// the capture build that reads no plane, so subcells never block (LEG-MZ-14
/// routes through one). ON: as the capture. OFF: a subcell interacts with
/// every route type, as the spacing tables' SUBCELL column intends.
[[nodiscard]] constexpr bool subcell_blocks_route_types(bool magic_compat) noexcept {
  return !magic_compat;
}

}  // namespace hefesto::route::maze
