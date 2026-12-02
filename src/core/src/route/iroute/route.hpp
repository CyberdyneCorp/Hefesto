// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private parts of `iroute route` (capability router-maze-iroute "iroute
// route options", "Route context and endpoints", "Route results", "Route
// timeout"; design D12, D14): the parsed options, the route frame (the
// reference window, its root and expansion), the endpoint resolution of
// irRoute and the per-invocation cancel token.
//
// Ported from Magic VLSI 8.3.694 irouter/irCommand.c (irRouteCmd) and
// irouter/irRoute.c, Copyright (C) 1987, 1990 Michael H. Arnold, Walter S.
// Scott and the Regents of the University of California (see
// THIRD_PARTY_NOTICES.md).
//
// Owner: IROUTE.

#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/route/maze/types.hpp"
#include "route/iroute/internal.hpp"

namespace hefesto::view {
class LayoutWindow;
}

namespace hefesto::route::iroute_detail {

enum class StartKind : std::uint8_t { cursor, label, point };
enum class DestKind : std::uint8_t { box, label, rect, selection };

/// A `-sLayers` / `-dLayers` list: indices into MazeStyle::layers in the
/// order of Magic's List (LIST_ADD prepends, so the route layers come in
/// reverse style order, and a repeated option adds its layers in front,
/// duplicates kept: Q-LEGACY-46 (5)).
using LayerList = std::vector<std::size_t>;

/// What irRouteCmd hands irRoute. Coordinates are edit-cell coordinates.
struct RouteOptions {
  StartKind start = StartKind::cursor;
  DestKind dest = DestKind::box;
  std::string start_label;
  std::string dest_label;
  db::Point start_point;
  db::Rect dest_rect;
  LayerList start_layers;
  LayerList dest_layers;
  /// `-timeout n` (seconds); nullopt or n <= 0: no deadline.
  std::optional<int> timeout;
};

/// irRouteCmd's option loop; nullopt after an error (reported on q.out).
[[nodiscard]] std::optional<RouteOptions> parse_route_options(Request& q);

/// The routed context irRoute works in: the reference window, its root
/// (Magic's routeUse) and the read view the engine searches.
struct RouteFrame {
  const view::LayoutWindow* window = nullptr;
  db::CellDef* root = nullptr;
  maze::LayoutView view;
};

/// irRoute's window checks; nullopt after an error.
[[nodiscard]] std::optional<RouteFrame> route_frame(Request& q);

/// A start point (root coordinates) and the layer of its label, if any
/// (kSpace: choose with choose_endpoint_layers).
struct StartPoint {
  db::Point point;
  tech::TileType label_type = tech::kSpace;
};
/// irGetStartPoint; nullopt after an error.
[[nodiscard]] std::optional<StartPoint> start_point(Request& q, const RouteOptions& o, const RouteFrame& f);

/// A destination rectangle (root coordinates) and its label's layer.
struct DestRect {
  db::Rect rect;
  tech::TileType label_type = tech::kSpace;
};
/// irGetDestRect; nullopt after an error.
[[nodiscard]] std::optional<DestRect> dest_rect(Request& q, const RouteOptions& o, const RouteFrame& f);

/// The destination areas of `-dSelection` (irSelectedTileFunc through
/// SelEnumPaint for each permitted active route layer).
[[nodiscard]] std::vector<maze::DestArea> selection_dests(Request& q, const LayerList& dest_layers);

/// The destination areas of a rectangle destination.
[[nodiscard]] std::vector<maze::DestArea> rect_dests(Request& q, const DestRect& d, const LayerList& dest_layers);

/// The start terms of a start point: the first active route layer
/// connecting to a label's layer, else irChooseEndPtLayers (which may ask
/// through the prompt host).
[[nodiscard]] std::vector<maze::StartTerm> start_terms(Request& q, const RouteFrame& f, const StartPoint& s,
                                                       const LayerList& start_layers);

/// irChooseEndPtLayers (with its prompt, Q-LEGACY-40): the layers a route
/// may start on at `point`, in Magic's List order.
[[nodiscard]] LayerList choose_endpoint_layers(Request& q, const RouteFrame& f, db::Point point,
                                               const LayerList& arg_layers);

/// The cancel token of one `iroute route` invocation (Q-LEGACY-41): the
/// session's interrupt flag, and with `-timeout n` a deadline n seconds
/// from construction, watched by a thread that ends with the token. No
/// signal or process-wide timer is used, and the deadline cannot outlive
/// the command on any exit path.
class CancelToken {
 public:
  CancelToken(const std::atomic<bool>& interrupt, std::optional<int> timeout_seconds);
  ~CancelToken();
  CancelToken(const CancelToken&) = delete;
  CancelToken& operator=(const CancelToken&) = delete;

  /// What the engine polls (RunControls::cancel).
  [[nodiscard]] const std::atomic<bool>* flag() const noexcept;
  /// The deadline was reached.
  [[nodiscard]] bool timed_out() const noexcept { return timed_out_.load(); }

 private:
  void watch(std::chrono::steady_clock::time_point deadline);

  const std::atomic<bool>& interrupt_;
  std::atomic<bool> fired_{false};
  std::atomic<bool> timed_out_{false};
  bool stop_ = false;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::thread watcher_;
};

/// irRoute after the options: nullopt is Magic's MZ_NO_ACTION (no
/// scripting result).
[[nodiscard]] std::optional<maze::ResultCode> run_route(Request& q, const RouteOptions& o);

/// The scripting result of a route result (Magic's Tcl_SetResult texts).
[[nodiscard]] std::string result_text(maze::ResultCode code);

}  // namespace hefesto::route::iroute_detail
