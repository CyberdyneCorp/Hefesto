// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// irRoute after the options (capability router-maze-iroute "Route
// results", "Route timeout", "iroute behaviour with magic-compat off";
// design D12, D14, D16): the route frame and endpoints, one call of
// route::maze::route with a copy of the session's irouter style, the
// engine's lines in order, then the results. A path is copied into the
// edit cell through the root-to-edit transform (one undo group: the
// command's), selected, redisplayed and queued for the DRC re-check of
// the changed area, as Magic's irRoute does; `Done Routing.` follows. A
// search stopped by the interrupt key, `-timeout` or the search-memory
// limit uses the best path found before it (`Search Interrupted!`), or
// reports `Route Interrupted!`. A start already connected to the
// destination reports Q-LEGACY-42's text (report_already_routed). The
// cancel token belongs to this invocation and ends with it (Q-LEGACY-41).
//
// LEG-MZ-10 (Magic exits 139 in the third probe, a route whose start is
// already connected after a failed label lookup): every engine call owns
// its state, so nothing a failed or aborted route leaves behind reaches the
// next one; fixed in both modes (Q-LEGACY-121).
//
// Ported from Magic VLSI 8.3.694 irouter/irRoute.c (irRoute), Copyright
// (C) 1987, 1990 Michael H. Arnold, Walter S. Scott and the Regents of the
// University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: IROUTE.

#include <algorithm>
#include <chrono>
#include <string>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/db/transform.hpp"
#include "hefesto/drc/engine/marking.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/route/iroute/commands.hpp"
#include "hefesto/route/maze/route.hpp"
#include "hefesto/select/selection.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/ui/state.hpp"
#include "route/iroute/route.hpp"

namespace hefesto::route::iroute_detail {

CancelToken::CancelToken(const std::atomic<bool>& interrupt, std::optional<int> timeout_seconds)
    : interrupt_(interrupt) {
  if (timeout_seconds && *timeout_seconds > 0) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(*timeout_seconds);
    watcher_ = std::thread([this, deadline] { watch(deadline); });
  }
}

CancelToken::~CancelToken() {
  if (watcher_.joinable()) {
    {
      const std::lock_guard<std::mutex> lock(mutex_);
      stop_ = true;
    }
    wake_.notify_all();
    watcher_.join();
  }
}

const std::atomic<bool>* CancelToken::flag() const noexcept {
  return watcher_.joinable() ? &fired_ : &interrupt_;
}

// The deadline and the interrupt key both set the token the engine polls.
void CancelToken::watch(std::chrono::steady_clock::time_point deadline) {
  constexpr auto kPoll = std::chrono::milliseconds(10);
  std::unique_lock<std::mutex> lock(mutex_);
  while (!stop_) {
    if (interrupt_.load()) {
      fired_.store(true);
      return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now >= deadline) {
      timed_out_.store(true);
      fired_.store(true);
      return;
    }
    wake_.wait_for(lock, std::min<std::chrono::steady_clock::duration>(kPoll, deadline - now));
  }
}

namespace {

constexpr std::string_view kZeroLength = "ROUTE-MZ-004";

tech::TypeMask all_but_space() {
  tech::TypeMask types = tech::TypeMask::all();
  types.set(tech::kSpace, false);
  return types;
}

/// Magic's result cell (__mz_result): the path's paint in root
/// coordinates, through the standard paint table.
struct ResultCell {
  db::CellDef def;
  db::Rect bbox;
};

/// Paints the path into `cell` (a CellDef can be neither copied nor moved).
void fill_result_cell(ResultCell& cell, const maze::RouteResult& r, const tech::Technology& tech) {
  for (const maze::PaintRect& p : r.paint) {
    if (p.plane >= cell.def.plane_count()) {
      continue;
    }
    db::PaintRow row{};
    for (std::size_t have = 0; have < row.size(); ++have) {
      row[have] = tech.paint_result(p.plane, static_cast<tech::TileType>(have), p.type);
    }
    (void)cell.def.plane(p.plane).paint(p.rect, row, db::PaintMerge::none);
    cell.bbox = db::include(cell.bbox, p.rect);
  }
}

/// irRoute's paint back: the edit cell, the selection, redisplay and DRC.
void paint_route(Request& q, const maze::RouteResult& r) {
  if (r.paint.empty() || q.editor.edit_cell == nullptr) {
    return;
  }
  ResultCell cell{db::CellDef("__mz_result", q.tech.plane_count()), r.paint.front().rect};
  fill_result_cell(cell, r, q.tech);
  db::CellDef& edit = *q.editor.edit_cell;
  const db::Transform root_to_edit = db::invert(q.editor.edit_transform);
  (void)db::copy_paint(cell.def, cell.bbox, root_to_edit, edit, q.tech, all_but_space());
  db::recompute_bbox(edit, q.magic_compat);
  select::EditCopies selection(q.editor);  // SelectClear, then the route in root coordinates
  selection.add_paint(cell.def, cell.bbox, root_to_edit);
  selection.commit();
  const db::Rect changed = db::apply(root_to_edit, cell.bbox);
  q.editor.windows.area_changed(edit, changed, all_but_space());
  drc::check_this(q.editor, edit, changed);
}

bool stopped(maze::ResultCode code) {
  return code == maze::ResultCode::interrupted || code == maze::ResultCode::best_before_interrupt;
}

bool has_path(maze::ResultCode code) {
  return code == maze::ResultCode::success || code == maze::ResultCode::best_before_interrupt;
}

/// The messages after MZRoute, and the paint back.
void report_result(Request& q, const maze::RouteResult& r) {
  if (r.code == maze::ResultCode::best_before_interrupt) {
    q.out.error(kRouteFailed, "Search Interrupted!");
    q.out.print("Using best path found prior to interrupt.\n");
    ui::state(q.editor).interrupt_pending.store(false);  // cleared to allow the paint back, as Magic
  }
  if (has_path(r.code)) {
    paint_route(q, r);
    q.out.print("Done Routing.\n");
    return;
  }
  if (stopped(r.code)) {
    q.out.error(kRouteFailed, "Route Interrupted!");
    return;
  }
  if (r.code == maze::ResultCode::already_routed) {
    const iroute::AlreadyRoutedReport report = iroute::report_already_routed(q.magic_compat);
    if (report.error) {
      q.out.error(kRouteFailed, report.text);
    } else {
      q.out.emit(diag::make(kAlreadyRouted, report.text));  // information: dropped at verbosity 0
    }
    return;
  }
  q.out.error(kRouteFailed, "Route Failed.");
}

/// MZClean, unless `*iroute debug noclean` keeps the route's state (the
/// estimate plane `*mzroute dumpEstimates` prints).
void clean(Request& q, std::optional<std::vector<maze::EstimateTile>> estimates) {
  if (q.session.iroute_debug.no_clean) {
    if (estimates) {
      q.session.estimates = std::move(estimates);
    }
    return;
  }
  q.session.estimates.reset();
}

/// The engine's lines in order. With magic-compat OFF an already-routed
/// start reports `Already routed.` only, without the engine's "Zero length
/// route!" error (Q-LEGACY-42).
void emit_messages(Request& q, const maze::RouteResult& r) {
  const bool already = !q.magic_compat && r.code == maze::ResultCode::already_routed;
  for (const diag::Diagnostic& message : r.messages) {
    if (!(already && message.code == kZeroLength)) {
      q.out.emit(message);
    }
  }
}

/// With magic-compat OFF at verbosity 2 or more, the engine's search-memory
/// peak after its statistics (Magic prints no such line, so ON mode keeps
/// Magic's output): the figure route-bench gates against 256 MiB.
void report_search_memory(Request& q, const maze::RouteResult& r) {
  if (q.magic_compat || q.style.verbosity < 2) {
    return;
  }
  q.out.print("  Search memory peak: " + std::to_string(r.stats.memory_peak) + " bytes\n");
}

/// The request: the destinations, then the starts (irRoute's MZAddDest
/// before MZAddStart), with a copy of the session style.
std::optional<maze::RouteRequest> build_request(Request& q, const RouteOptions& o, const RouteFrame& f) {
  const std::optional<StartPoint> start = start_point(q, o, f);
  if (!start) {
    return std::nullopt;
  }
  maze::RouteRequest req;
  req.style = q.style;
  req.layout = f.view;
  if (o.dest == DestKind::selection) {
    req.dests = selection_dests(q, o.dest_layers);
  } else {
    const std::optional<DestRect> dest = dest_rect(q, o, f);
    if (!dest) {
      return std::nullopt;
    }
    req.dests = rect_dests(q, *dest, o.dest_layers);
  }
  req.starts = start_terms(q, f, *start, o.start_layers);
  req.controls.magic_compat = q.magic_compat;
  req.controls.keep_estimates = q.session.iroute_debug.no_clean;
  return req;
}

}  // namespace

std::optional<maze::ResultCode> run_route(Request& q, const RouteOptions& o) {
  const std::optional<RouteFrame> frame = route_frame(q);
  if (!frame) {
    return std::nullopt;
  }
  q.session.routed = true;  // MZInitRoute: mzRouteLayers is the irouter copy's list now
  std::optional<maze::RouteRequest> req = build_request(q, o, *frame);
  if (!req) {
    clean(q, std::nullopt);
    return std::nullopt;
  }
  const CancelToken token(ui::state(q.editor).interrupt_pending, o.timeout);
  req->controls.cancel = token.flag();
  maze::RouteResult result = maze::route(*req);
  if (stopped(result.code) && ui::state(q.editor).interrupt_pending.load()) {
    ++q.session.user_interrupts;  // the key, not the deadline or the memory limit
  }
  emit_messages(q, result);
  report_search_memory(q, result);
  report_result(q, result);
  clean(q, req->controls.keep_estimates ? std::optional{std::move(result.estimates)} : std::nullopt);
  return result.code;
}

}  // namespace hefesto::route::iroute_detail
