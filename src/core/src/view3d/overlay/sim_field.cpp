// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Current density from M9 edge currents (sim_field.hpp;
// openspec/changes/m10-3d-view/design.md D16, task 15.4).
//
// Owner: OVERLAY (round 8).

#include "hefesto/view3d/overlay/sim_field.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/view3d/overlay/legend.hpp"
#include "view3d/overlay/internal.hpp"

namespace hefesto::view3d::overlay {

namespace {

constexpr db::Coord kMaxCoord = std::numeric_limits<db::Coord>::max();

diag::Diagnostic no_sim_data(const std::string& run_id, FieldQuantity quantity, const std::string& reason) {
  return detail::no_field_data(run_id.empty() ? std::string{"the simulation run"} : "run " + run_id, quantity, reason);
}

/// [lo, hi] widened to at least one unit (to the left or below at the
/// largest coordinate, so nothing overflows).
std::pair<db::Coord, db::Coord> widen(db::Coord a, db::Coord b) {
  const db::Coord lo = std::min(a, b);
  const db::Coord hi = std::max(a, b);
  if (lo != hi) {
    return {lo, hi};
  }
  return lo == kMaxCoord ? std::pair{lo - 1, hi} : std::pair{lo, hi + 1};
}

db::Rect edge_area(db::Point a, db::Point b) {
  const auto [x0, x1] = widen(a.x, b.x);
  const auto [y0, y1] = widen(a.y, b.y);
  return db::Rect{x0, y0, x1, y1};
}

}  // namespace

EdgeCurrentFeed overlay_feed_currents(const sim::OverlayFeed& feed, const sim::Job& job) {
  return [feed, job](double time) { return feed.currents(job, time); };
}

SimFieldSource::SimFieldSource(EdgeCurrentFeed feed, const ResistanceNetwork& network,
                               const tech::Technology* technology, SimFieldOptions options,
                               const CapacitanceData* ext_nodes)
    : feed_(std::move(feed)), options_(std::move(options)) {
  for (auto& [name, end] : detail::network_endpoints(technology, network, ext_nodes)) {
    places_.emplace(name, Place{end.location, end.type});
  }
  if (technology == nullptr || ext_nodes == nullptr) {
    return;
  }
  for (const CapNode& node : ext_nodes->nodes) {
    const std::optional<tech::TileType> type = node.substrate ? std::nullopt : layer_type(*technology, node.layer);
    if (type) {
      net_nodes_.try_emplace(node.name, NetSeed{node.location, *type});
    }
  }
}

std::vector<NetSeed> SimFieldSource::net_seeds(const std::string& net, const Place& a, const Place& b) const {
  std::vector<NetSeed> seeds;
  if (const auto it = net_nodes_.find(net); it != net_nodes_.end()) {
    seeds.push_back(it->second);
  }
  for (const Place* end : {&a, &b}) {
    if (end->type) {
      seeds.push_back(NetSeed{end->location, *end->type});
    }
  }
  return seeds;
}

std::vector<FieldQuantity> SimFieldSource::quantities() const { return {FieldQuantity::current_density}; }

diag::Outcome<FieldSet> SimFieldSource::load(FieldQuantity quantity) const {
  if (quantity != FieldQuantity::current_density) {
    return no_sim_data(options_.run_id, quantity, "a simulation result gives current density only");
  }
  if (!feed_) {
    return no_sim_data(options_.run_id, quantity, "no simulation result is loaded");
  }
  auto currents = feed_(options_.time.value_or(0.0));
  if (!currents.ok()) {
    return no_sim_data(options_.run_id, quantity, currents.error().code + ": " + currents.error().text);
  }
  FieldSet set;
  set.quantity = quantity;
  set.run_id = options_.run_id;
  set.unit = std::string{default_unit(quantity)};
  set.qualifier = options_.qualifier;
  set.time = options_.time;
  const std::vector<sim::EdgeCurrent>& edges = currents.value();
  const std::size_t count = std::min(edges.size(), options_.max_edges);
  set.truncated = edges.size() > count;
  set.samples.reserve(count);
  set.net_seeds.reserve(count);
  for (std::size_t i = 0; i < count; ++i) {
    const sim::EdgeCurrent& e = edges[i];
    const auto a = places_.find(e.node1);
    const auto b = places_.find(e.node2);
    if (a == places_.end() || b == places_.end()) {
      ++set.no_position;
      continue;
    }
    if (!e.linear_density || !std::isfinite(*e.linear_density)) {  // a NaN or inf density is no value
      ++set.no_value;
    }
    set.samples.push_back(FieldSample{
        edge_area(a->second.location, b->second.location), a->second.type ? a->second.type : b->second.type,
        e.net + ":" + e.node1 + "-" + e.node2, e.linear_density.value_or(std::numeric_limits<double>::quiet_NaN())});
    set.net_seeds.push_back(net_seeds(e.net, a->second, b->second));
  }
  return set;
}

}  // namespace hefesto::view3d::overlay
