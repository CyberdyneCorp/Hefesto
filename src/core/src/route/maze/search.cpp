// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The windowed bloom search (capability router-maze "Windowed bloom
// search", "Path records and the hashed-best rule", "Maze router engine
// interface", "Maze search safety and limits").
//
// Q-LEGACY-32 (replicate): the penalty is the mantissa/exponent pair.
// Q-LEGACY-95 (replicate): a stale path taken from a heap still blooms and
// counts. Q-LEGACY-48 (platform (a)): the search memory is checked where a
// bloom is selected and ends the search as an interrupt. The style's
// bloomLimit stops the search where and as Magic stops it
// (mzSearch.c:409-418). Q-LEGACY-130 (both modes): a destination
// walled in by blockage ends the search before the first bloom, or at a
// later check over generated blockage (enclosure.cpp), where Magic's
// search never ends.
// (Magic ref: mzrouter/mzMain.c:724-860 MZRoute, mzrouter/mzSearch.c)
//
// Owner: MZ.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <optional>

#include "route/maze/engine.hpp"
#include "route/maze/text.hpp"

namespace hefesto::route::maze::detail {

bool Engine::interrupted() noexcept {
  if (req_.controls.cancel != nullptr && req_.controls.cancel->load(std::memory_order_relaxed)) {
    cancelled_ = true;
  }
  return cancelled_ || memory_hit_ || generation_hit_;
}

// The search-memory account: path records, hash entries, heaps, stacks,
// the blockage and bounds planes and the estimate plane.
bool Engine::check_memory() {
  if (memory_hit_) {
    return true;  // reported once
  }
  const std::size_t limit = req_.controls.search_memory_limit;
  const std::size_t stacks =
      (bloom_stack_.capacity() + straight_stack_.capacity() + downhill_stack_.capacity() + walk_stack_.capacity()) *
      sizeof(PathId);
  const std::size_t bytes = paths_.capacity() * sizeof(Path) + points_.bytes() + max_togo_.bytes() +
                            min_cost_.bytes() + min_adj_.bytes() + complete_.bytes() + stacks + plane_bytes_ +
                            estimate_bytes_;
  result_.stats.memory_peak = std::max(result_.stats.memory_peak, bytes);
  if (limit == 0 || bytes <= limit) {
    return false;
  }
  memory_hit_ = true;
  message("ROUTE-MZ-002", printf_text("Search memory limit (%zu bytes) reached.", limit));
  return true;
}

// The lazy blockage generation account (Q-LEGACY-153): checked after each
// generation, it ends the search as an interrupt as the memory limit does.
void Engine::check_generations() {
  const std::int64_t limit = req_.controls.blockage_generation_limit;
  if (generation_hit_ || limit <= 0 || block_gen_calls_ < limit) {
    return;
  }
  generation_hit_ = true;
  message("ROUTE-MZ-009",
          printf_text("Blockage generation limit (%lld) reached.", static_cast<long long>(limit)));
}

// The end reason of a search a limit stopped; unchanged when none did.
void Engine::record_limit_end() {
  if (memory_hit_) {
    result_.stats.end_reason = EndReason::memory_limit;
  } else if (generation_hit_) {
    result_.stats.end_reason = EndReason::generation_limit;
  }
}

StatsSnapshot Engine::snapshot() const {
  return StatsSnapshot{blooms_,         outside_blooms_, paths_processed_, paths_gened_,
                       block_gen_calls_, block_gen_area_, window_max_};
}

// mzMakeStatReport.
void Engine::stat_report() {
  if (!verbose(2)) {
    return;
  }
  const double window = 100.0 * (1 - static_cast<double>(window_max_) /
                                         (static_cast<double>(initial_estimate_) +
                                          static_cast<double>(req_.style.window_width)));
  message("ROUTE-MZ-007",
          printf_text("  Blms:%lld(%lld)  Wndw:%.0f(%.0f%%)  Pts:%lld(%lld)  Blkgen: %lldx%.0f(%.0f/icst)",
                 static_cast<long long>(blooms_ - outside_blooms_), static_cast<long long>(blooms_),
                 static_cast<double>(window_max_), window, static_cast<long long>(paths_processed_),
                 static_cast<long long>(paths_gened_), static_cast<long long>(block_gen_calls_),
                 block_gen_area_ / static_cast<double>(block_gen_calls_),
                 block_gen_area_ / static_cast<double>(initial_estimate_)));
}

// The completed-path report of mzAddPoint.
void Engine::report_completion(const Path& p) {
  ++complete_count_;
  result_.stats.completions.push_back(Completion{p.cost, snapshot()});
  if (!verbose(2)) {
    return;
  }
  stat_report();
  std::string line = printf_text("PATH #%lld  cst:%.0f, ", static_cast<long long>(complete_count_),
                            static_cast<double>(p.cost));
  if (p.cost < initial_estimate_) {
    line += "(<est)";
  } else {
    const double excess = 100.0 * static_cast<double>(p.cost - initial_estimate_) /
                          static_cast<double>(initial_estimate_);
    line += printf_text("overrun: %.0f%%", excess);
  }
  message("ROUTE-MZ-007", std::move(line));
}

// mzAddPoint.
void Engine::add_point(PathId prev, db::Point p, std::size_t layer, char orient, std::uint32_t extend, Cost c) {
  if (!db::encloses(bounds_, p)) {
    return;
  }
  const Cost togo = extend == kEcComplete ? 0 : estimate_.estimate(p);
  Cost cost = c;
  if (prev != kNoPath) {
    const Path& pp = paths_[prev];
    if (pp.layer == layer && pp.orient != 'O' && pp.orient != 'X' && pp.orient != orient) {
      cost = sat_add(cost, layers_[layer].jog_cost);
    }
    cost = sat_add(cost, pp.cost);
    if (source_ != Source::init) {
      cost = sat_sub(cost, pp.togo);
    }
  }
  cost = sat_add(cost, togo);
  // One hash lookup: the slot is made here and filled below.
  const auto [slot, fresh] = points_.slot(PointKey{p, static_cast<std::uint32_t>(layer), orient}, kNoPath);
  if (!fresh && paths_[*slot].cost <= cost) {
    return;
  }
  if (source_ == Source::init) {
    min_initial_ = std::min(min_initial_, cost);
  }
  const PathId id = add_raw_path(Path{p, static_cast<std::uint32_t>(layer), orient, extend, cost, togo, prev});
  ++paths_gened_;
  *slot = id;
  if (extend == kEcComplete) {
    complete_.add(cost, id);
    report_completion(paths_[id]);
  } else if (extend >= kEcWalkRight) {
    walk_stack_.push_back(id);
  } else {
    dispatch(id, prev, orient, layer, togo);
  }
}

// The queue of a new non-complete path by the source of its parent.
void Engine::dispatch(PathId id, PathId prev, char orient, std::size_t layer, Cost togo) {
  const Cost cost = paths_[id].cost;
  switch (source_) {
    case Source::bloom: {
      const EngineLayer& l = layers_[layer];
      if (orient == 'O') {
        bloom_stack_.push_back(id);
      } else if ((orient == 'H' && l.h_cost <= l.v_cost) || (orient == 'V' && l.v_cost <= l.h_cost)) {
        straight_stack_.push_back(id);
      } else {
        max_togo_.add(togo, id);
      }
      break;
    }
    case Source::straight:
      if (paths_[prev].orient == orient && cost < bloom_max_) {
        straight_stack_.push_back(id);
      } else {
        downhill_stack_.push_back(id);
      }
      break;
    case Source::downhill:
      if (cost < sat_add(paths_[prev].cost, 1)) {
        downhill_stack_.push_back(id);
      } else {
        max_togo_.add(togo, id);
      }
      break;
    case Source::init:
      max_togo_.add(togo, id);
      break;
    case Source::walk:
      break;  // a walk only adds complete paths (Magic has no case here)
  }
}

void Engine::bloom_init(PathId path) {
  bloom_stack_.push_back(path);
  bloom_max_ = sat_add(paths_[path].cost, req_.style.bloom_delta_cost);
  ++blooms_;
}

bool Engine::pop_stack(PathId& out) {
  const auto pop = [&](std::vector<PathId>& stack, Source source) {
    if (stack.empty()) {
      return false;
    }
    out = stack.back();
    stack.pop_back();
    source_ = source;
    return true;
  };
  return pop(walk_stack_, Source::walk) || pop(downhill_stack_, Source::downhill) ||
         pop(straight_stack_, Source::straight) || pop(bloom_stack_, Source::bloom);
}

// A path taken from a stack: skipped when no longer the hashed path for
// its key, blockage generated around its end, then extended.
void Engine::process_popped(PathId id) {
  const Path path = paths_[id];
  const PathId* hashed = points_.find(PointKey{path.point, path.layer, path.orient});
  if (hashed == nullptr || *hashed != id) {
    return;
  }
  const StripTile hb = h_bounds_.at(path.point);
  if (hb.type == kFree || path.point.x == hb.r.x0 || path.point.x == hb.r.x1) {
    extend_bounds(path.point);
    if (interrupted()) {
      return;
    }
  } else {
    const StripTile vb = v_bounds_.at(path.point);
    if (path.point.y == vb.r.y0 || path.point.y == vb.r.y1) {
      extend_bounds(path.point);
      if (interrupted()) {
        return;
      }
    }
  }
  extend_path(id);
  ++paths_processed_;
}

// mzExtendPath.
void Engine::extend_path(PathId path) {
  const std::uint32_t code = paths_[path].extend;
  if ((code & kEcRight) != 0) {
    extend<true, true>(path);
  }
  if ((code & kEcLeft) != 0) {
    extend<true, false>(path);
  }
  if ((code & kEcUp) != 0) {
    extend<false, true>(path);
  }
  if ((code & kEcDown) != 0) {
    extend<false, false>(path);
  }
  if ((code & kEcUdContacts) != 0) {
    extend_via_contacts(path, false);
  }
  if ((code & kEcLrContacts) != 0) {
    extend_via_contacts(path, true);
  }
  if (code < kEcWalkRight) {
    return;
  }
  for (const std::uint32_t walk : {kEcWalkRight, kEcWalkLeft, kEcWalkUp, kEcWalkDown}) {
    if ((code & walk) != 0) {
      walk_straight(path, walk);
      return;
    }
  }
  if ((code & kEcWalkUdContact) != 0) {
    walk_contact(path, false);
  } else if ((code & kEcWalkLrContact) != 0) {
    walk_contact(path, true);
  }
}

// Moves paths into the window (maxToGo -> minCost) and out of it
// (minCost -> minAdjCost); the first entry that does not move goes back.
void Engine::move_window_paths() {
  std::optional<MagicHeap::Entry> x;
  while ((x = max_togo_.remove_top()) && x->key >= window_min_) {
    min_cost_.add(paths_[x->id].cost, x->id);
  }
  if (x) {
    max_togo_.add(x->key, x->id);
  }
  const Penalty& penalty = req_.style.penalty;
  while ((x = min_cost_.remove_top()) && paths_[x->id].togo > window_max_) {
    const Cost adjusted = sat_add(sat_mul(paths_[x->id].togo, penalty.mantissa) >> penalty.exponent, x->key);
    min_adj_.add(adjusted, x->id);
  }
  if (x) {
    min_cost_.add(x->key, x->id);
  }
}

// Picks the path to bloom from the tops of the heaps. Returns false when
// no path is left.
void Engine::bloom_from_heaps() {
  const auto adj = min_adj_.top();
  const auto togo = max_togo_.top();
  const auto cost = min_cost_.top();
  const Penalty& penalty = req_.style.penalty;
  if (cost && adj) {
    const Path& a = paths_[adj->id];
    const Cost corrected = sat_add(sat_mul(sat_sub(a.togo, window_max_), penalty.mantissa) >> penalty.exponent, a.cost);
    if (cost->key <= corrected) {
      bloom_init(min_cost_.remove_top()->id);
    } else {
      bloom_init(min_adj_.remove_top()->id);
      ++outside_blooms_;
    }
  } else if (cost) {
    bloom_init(min_cost_.remove_top()->id);
  } else if (adj) {
    bloom_init(min_adj_.remove_top()->id);
    ++outside_blooms_;
  } else if (togo) {
    bloom_init(max_togo_.remove_top()->id);
    ++outside_blooms_;
  } else {
    result_.stats.end_reason = EndReason::exhausted;
  }
}

// The heap side of one iteration of mzSearch. Returns false to stop.
bool Engine::select_bloom() {
  const int limit = req_.style.bloom_limit;
  if (limit > 0 && blooms_ > limit) {
    if (verbose(1)) {
      message("ROUTE-MZ-006", printf_text("Bloom limit (%d) hit.", limit));
    }
    result_.stats.end_reason = EndReason::bloom_limit;
    return false;
  }
  if (check_memory()) {
    result_.stats.end_reason = EndReason::memory_limit;
    return false;
  }
  const Cost offset = sat_mul(req_.style.window_rate, blooms_);
  window_min_ = offset <= w_initial_min_ ? w_initial_min_ - offset : 0;
  window_max_ = offset <= w_initial_max_ ? w_initial_max_ - offset : 0;
  if (window_max_ == 0 && complete_.top()) {
    result_.stats.end_reason = EndReason::complete;
    return false;
  }
  move_window_paths();
  bloom_from_heaps();
  result_.stats.heap_peak =
      std::max(result_.stats.heap_peak, max_togo_.size() + min_cost_.size() + min_adj_.size() + complete_.size());
  return result_.stats.end_reason != EndReason::exhausted;
}

// mzSearch.
void Engine::search() {
  if (verbose(2)) {
    message("ROUTE-MZ-007", printf_text("Initial Cost Estimate:   %.0f", static_cast<double>(initial_estimate_)));
  }
  initial_paths_ = paths_.size();
  while (!interrupted()) {
    check_enclosure();  // Q-LEGACY-130
    if (result_.stats.end_reason == EndReason::enclosed) {
      break;
    }
    PathId id = kNoPath;
    if (pop_stack(id)) {
      process_popped(id);
      continue;
    }
    if (!select_bloom()) {
      break;
    }
  }
  if (cancelled_) {
    result_.stats.end_reason = EndReason::interrupted;
  } else {
    record_limit_end();
  }
  stat_report();
  result_.stats.blooms = blooms_;
  result_.stats.points_processed = paths_processed_;
  result_.stats.final_counts = snapshot();
}

// MZRoute up to mzSearch.
bool Engine::prepare_search() {
  for (const Term& term : start_terms_) {
    paint_block(term.rect, term.type, bounds_, kSameNode);
  }
  build_dest_area_blocks();
  if (x_align_.size() == 2) {
    message("ROUTE-MZ-005", "No reachable destination area!");
    result_.code = ResultCode::unroutable;
    return false;
  }
  build_estimate();
  check_memory();  // the blockage and estimate planes are built before the first bloom
  if (interrupted()) {
    result_.code = ResultCode::interrupted;
    record_limit_end();
    return false;
  }
  bloom_max_ = 0;
  const std::vector<Term> terms = start_terms_;  // a copy: start_term may add start terms
  for (const Term& term : terms) {
    extend_bounds(db::Point{term.rect.x0, term.rect.y0});
    if (!start_term(term)) {
      result_.code = ResultCode::already_routed;
      return false;
    }
  }
  initial_estimate_ = min_initial_;
  w_initial_min_ = initial_estimate_;
  w_initial_max_ = sat_add(w_initial_min_, req_.style.window_width);
  result_.initial_estimate = initial_estimate_;
  if (interrupted()) {
    result_.code = ResultCode::interrupted;
    record_limit_end();
    return false;
  }
  return true;
}

void Engine::search_and_convert() {
  search();
  const auto best = complete_.remove_top();
  const bool stopped = cancelled_ || memory_hit_ || generation_hit_;
  if (!best) {
    result_.code = stopped ? ResultCode::interrupted : ResultCode::failure;
    return;
  }
  result_.code = stopped ? ResultCode::best_before_interrupt : ResultCode::success;
  result_.cost = paths_[best->id].cost;
  convert_path(best->id);
}

}  // namespace hefesto::route::maze::detail
