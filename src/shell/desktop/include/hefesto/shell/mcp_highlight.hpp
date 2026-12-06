// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The canvas highlight of the regions an MCP edit touched (board
// docs/design/mockups/AgentMCP.dc.html pin 11; capability agent-mcp-server
// "Desktop approval and activity": "the region an edit touched SHALL be
// highlighted on the canvas for 2 s"; Q-AGENT-19). The regions come from
// the call's arguments (rects, rect, region; µm as exact decimals), are
// kept for 2 s on the caller's clock, and are mapped to canvas pixels
// through the camera with canvas_overlay's world_to_pixels, for the canvas
// to stroke over the layout (dark canvas tokens, ember outline).
//
// Toolkit-free and unit-tested (tests/unit/mcp/shell/). Owner: SHELL.

#pragma once

#include <chrono>
#include <cstddef>
#include <mutex>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/server/call_control.hpp"
#include "hefesto/render/camera.hpp"
#include "hefesto/shell/canvas_overlay.hpp"

namespace hefesto::shell::mcp {

inline constexpr std::chrono::seconds kHighlightDuration{2};
/// At most this many regions are kept (a 10,000-rectangle paint highlights its bounding box).
inline constexpr std::size_t kMaxHighlightRegions = 256;

/// The rectangles a call's arguments name, in internal units
/// (`units_per_micron` from the technology): each of `rects`, then `rect`
/// and `region`. Unit strings are left out (only exact decimals are read
/// here; the tool itself decodes them). Over kMaxHighlightRegions
/// rectangles give their bounding box.
[[nodiscard]] std::vector<db::Rect> touched_regions(const hefesto::mcp::Json& arguments, double units_per_micron);

class McpHighlight {
 public:
  using time_point = hefesto::mcp::Clock::time_point;

  /// Adds regions touched at `now` (thread-safe: called after a call).
  void add(const std::vector<db::Rect>& regions, time_point now);
  /// The regions still shown at `now`, in canvas pixels; expired ones are dropped.
  [[nodiscard]] std::vector<PixelRect> pixels(const render::Camera& camera, double pixel_ratio, time_point now);
  /// True while something is shown (the canvas keeps redrawing until then).
  [[nodiscard]] bool active(time_point now);

 private:
  struct Region {
    db::Rect rect;
    time_point until;
  };
  void prune(time_point now);  // mutex held

  std::mutex mutex_;
  std::vector<Region> regions_;
};

}  // namespace hefesto::shell::mcp
