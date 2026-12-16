// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The cap on `hefesto::plugin::snapshot_paint` (capability plugin-api,
// Requirement "Plugin input limits"; Q-PLUGIN-58): one call returns at most
// 1 000 000 rectangles, and no more than the plugin's memory limit holds at
// kPaintRectBytes each. The host builds the whole list before Tcl's
// allocator (which the memory limit accounts) sees it, so without the
// second bound a plugin with the 16 MiB minimum could make the host hold
// hundreds of MiB it is never charged for. Past either bound the call fails
// with PLUGIN-SCR-005 and nothing is returned.
//
// Owner: SCRIPT (m13-plugins design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>

#include "hefesto/plugin.h"

namespace hefesto::plugin::script {

inline constexpr std::size_t kMaxPaintRects = 1'000'000;
/// What one rectangle costs: the host's list element, then about 330 bytes
/// of Tcl objects (five Tcl_Obj and a list representation) in the result.
inline constexpr std::uint64_t kPaintRectBytes = 512;
/// Rectangles asked of the host per paint_iter_next call.
inline constexpr std::uint32_t kPaintBatch = 4096;

/// The rectangles one snapshot_paint call may return under `memory_bytes`.
[[nodiscard]] constexpr std::size_t paint_rect_cap(std::uint64_t memory_bytes) noexcept {
  const std::uint64_t held = memory_bytes / kPaintRectBytes;
  return held < kMaxPaintRects ? static_cast<std::size_t>(held) : kMaxPaintRects;
}

enum class PaintEnd { done, too_many, failed };

struct PaintDrained {
  PaintEnd end = PaintEnd::done;
  hf_status status = HF_OK;  // the host's status when `failed`
};

/// paint_iter_next: fills `batch`, sets `count` (0 at the end).
using PaintNext = std::function<hf_status(std::span<hf_rect> batch, std::uint32_t& count)>;

/// Every rectangle `next` yields, handed to `take`, until the end, a host
/// failure, or a batch that would take the total past `cap` (too_many:
/// that batch is not handed over).
[[nodiscard]] PaintDrained drain_paint(const PaintNext& next, std::size_t cap,
                                       const std::function<void(const hf_rect&)>& take);

}  // namespace hefesto::plugin::script
