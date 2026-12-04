// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Detach (digital-flow-block-import "Read-only block cells"; design D6;
// tasks.md 4.6): digital::detach, declared in hefesto/digital/block/attach/
// attach.hpp, makes an editable copy of a block's top cell under a new
// name: the same paint, labels (ports included) and subcell uses, every
// property except the block's own (below), not read-only. The block is
// unchanged. The new cell is one undo event of the command's step
// (def-read's CreatedCellEvent, shared): undo deletes it, redo makes it
// again.
//
// Owner: PLACE (m10-digital-flow round 1, task 4.6).

#pragma once

#include <array>
#include <string_view>

namespace hefesto::digital::rep_detail {

/// The properties a detached copy does not keep: the block marker, the
/// abstract-view flag and the vendor-GDS references (a copy is written
/// from its own geometry).
inline constexpr std::array<std::string_view, 6> kDetachStripped{
    "HEFESTO_BLOCK", "LEFview", "GDS_FILE", "GDS_START", "GDS_END", "GDS_BEGIN"};

}  // namespace hefesto::digital::rep_detail
