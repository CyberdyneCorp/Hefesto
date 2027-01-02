// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The datasets of a stored run (vis/vis.hpp).
//
// Owner: VIS.

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <tuple>
#include <utility>

#include "hefesto/reliability/vis/vis.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/view3d/overlay/legend.hpp"

namespace hefesto::reliability {

namespace overlay = view3d::overlay;

namespace {

constexpr double kNoValue = std::numeric_limits<double>::quiet_NaN();

VisDataset make_dataset(const RunData& data, FieldQuantity quantity) {
  VisDataset d;
  d.quantity = quantity;
  d.run_id = data.run.id;
  d.unit = std::string{overlay::default_unit(quantity)};
  d.qualifier = qualifier_of(data.run);
  const auto warn = data.run.run.find("warnRatio");
  if (warn != data.run.run.end() && warn->is_number()) {
    d.warn_ratio = warn->get<double>();
  }
  d.stale = data.stale;
  d.truncated = data.truncated;
  return d;
}

void fit_range(VisDataset& d) {
  bool any = false;
  for (const Region& r : d.regions) {
    if (std::isfinite(r.value)) {
      d.min = any ? std::min(d.min, r.value) : r.value;
      d.max = any ? std::max(d.max, r.value) : r.value;
      any = true;
    }
  }
}

using NodeIndex = std::map<std::string_view, const NodeRow*>;

/// The two halves of a wire's rectangle, cut at the midpoint across the
/// current direction: the direction of the line between the end nodes, or
/// the rectangle's longer side when a node's position does not tell.
/// `first` is the half with the lower coordinates.
struct Halves {
  RectUm first;
  RectUm second;
  bool horizontal = true;
};

Halves halves_of(const RectUm& r, const NodeRow* a, const NodeRow* b) {
  const double dx = a != nullptr && b != nullptr ? std::abs(a->x_um - b->x_um) : 0.0;
  const double dy = a != nullptr && b != nullptr ? std::abs(a->y_um - b->y_um) : 0.0;
  Halves h{r, r, dx == dy ? r.x2 - r.x1 >= r.y2 - r.y1 : dx > dy};
  if (h.horizontal) {
    h.first.x2 = h.second.x1 = (r.x1 + r.x2) / 2.0;
  } else {
    h.first.y2 = h.second.y1 = (r.y1 + r.y2) / 2.0;
  }
  return h;
}

/// Whether node `a` lies on the first half's side. With one node known, its
/// distance to the cut decides; `a` when neither is.
bool a_is_first(const Halves& h, const NodeRow* a, const NodeRow* b) {
  const auto along = [&](const NodeRow& n) { return h.horizontal ? n.x_um : n.y_um; };
  const double cut = h.horizontal ? h.first.x2 : h.first.y2;
  if (a != nullptr && b != nullptr) {
    return along(*a) <= along(*b);
  }
  if (a != nullptr) {
    return along(*a) <= cut;
  }
  return b == nullptr || along(*b) > cut;
}

using Name = std::pair<std::string_view, std::string_view>;  // (net, node or item)

/// The values of the run's nodes or items at the asked time, from the
/// stored series; empty without a time or without series.
std::map<Name, double> values_at(const RunData& data, bool nodes, std::optional<double> time_s) {
  std::map<Name, double> out;
  if (!time_s || !data.series) {
    return out;
  }
  for (const StoredSeries& s : *data.series) {
    if (s.node == nodes) {
      out.emplace(Name{s.net, s.name}, s.values.at(*time_s));
    }
  }
  return out;
}

void set_time(VisDataset& d, const RunData& data, std::optional<double> time_s) {
  d.time_s = data.series ? time_s : std::nullopt;
}

void add_drop(VisDataset& d, const GeometryRow& g, const RectUm& rect, const NodeRow* node,
              const std::map<Name, double>& now) {
  if (node != nullptr) {  // else floating: no value, not drawn
    const auto at = now.find(Name{node->net, node->node});
    const double drop = at == now.end() ? node->drop_v : at->second;
    d.regions.push_back(Region{rect, g.layer, g.net, node->node, g.item, drop * 1e3});
  }
}

/// |I| of each item: at the asked time, else the stored value of the run.
std::map<Name, double> currents_of(const RunData& data, std::optional<double> time_s) {
  std::map<Name, double> out = values_at(data, false, time_s);
  for (const BranchRow& b : *data.branches) {
    out.emplace(Name{b.net, b.item}, b.current_a);  // kept when the series has the item
  }
  return out;
}

VisDataset current_dataset(const RunData& data, std::optional<double> time_s) {
  VisDataset d = make_dataset(data, FieldQuantity::ir_current);
  if (!data.branches) {
    d.unavailable = "run " + data.run.id +
                    " does not store its branch currents (it was made before they were stored); run irdrop again";
    return d;
  }
  set_time(d, data, time_s);
  const std::map<Name, double> currents = currents_of(data, time_s);
  for (const GeometryRow& g : data.geometry) {
    if (const auto it = currents.find(Name{g.net, g.item}); it != currents.end()) {
      d.regions.push_back(Region{g.rect, g.layer, g.net, item_key(g.net, g.item), g.item, std::abs(it->second) * 1e3});
    }
  }
  fit_range(d);
  return d;
}

VisDataset drop_dataset(const RunData& data, std::optional<double> time_s) {
  VisDataset d = make_dataset(data, FieldQuantity::ir_drop);
  set_time(d, data, time_s);
  const std::map<Name, double> now = values_at(data, true, time_s);
  NodeIndex nodes;
  for (const NodeRow& n : data.nodes) {
    nodes.emplace(n.node, &n);
  }
  const auto find = [&](const std::string& name) {
    const auto it = nodes.find(name);
    return it == nodes.end() ? nullptr : it->second;
  };
  for (const GeometryRow& g : data.geometry) {
    if (g.cut) {
      add_drop(d, g, g.rect, find(std::min(g.node_a, g.node_b)), now);
      continue;
    }
    const NodeRow* a = find(g.node_a);
    const NodeRow* b = find(g.node_b);
    const Halves h = halves_of(g.rect, a, b);
    const bool a_first = a_is_first(h, a, b);
    add_drop(d, g, h.first, a_first ? a : b, now);
    add_drop(d, g, h.second, a_first ? b : a, now);
  }
  fit_range(d);
  return d;
}

/// The row of each item an EM dataset shows, in file order: the asked
/// metric's, or the item's first row (the file is sorted by ratio, so that
/// is its worst).
std::vector<std::pair<const EmRow*, bool>> shown_rows(const RunData& data, const std::string& metric) {
  std::vector<std::pair<const EmRow*, bool>> out;  // (row, the row has the value asked for)
  std::map<std::pair<std::string_view, std::string_view>, std::size_t> seen;
  for (const EmRow& r : data.em) {
    const bool wanted = r.status != "unchecked" && (metric.empty() || r.metric == metric);
    const auto [it, added] = seen.emplace(std::pair{std::string_view{r.net}, std::string_view{r.item}}, out.size());
    if (added) {
      out.emplace_back(&r, wanted);
    } else if (wanted && !out[it->second].second) {
      out[it->second] = {&r, true};
    }
  }
  return out;
}

double em_value(FieldQuantity quantity, const EmRow& r) {
  switch (quantity) {
    case FieldQuantity::em_ratio:
      return r.ratio.value_or(kNoValue);
    case FieldQuantity::em_density:
      return r.value_ma && r.width_um && *r.width_um > 0.0 ? *r.value_ma / *r.width_um : kNoValue;
    default:
      return r.value_ma.value_or(kNoValue);
  }
}

bool shows(FieldQuantity quantity, const EmRow& r) {
  return r.has_rect && (quantity == FieldQuantity::em_ratio || r.cut == (quantity == FieldQuantity::em_cut));
}

VisDataset em_dataset(const RunData& data, FieldQuantity quantity,
                      const std::vector<std::pair<const EmRow*, bool>>& rows) {
  VisDataset d = make_dataset(data, quantity);
  for (const auto& [row, has_value] : rows) {
    if (shows(quantity, *row)) {
      d.regions.push_back(Region{row->rect, row->layer, row->net, item_key(row->net, row->item), row->item,
                                 has_value ? em_value(quantity, *row) : kNoValue});
    }
  }
  fit_range(d);
  return d;
}

std::int32_t to_unit(double um, double um_per_unit) {
  const double v = std::clamp(um_per_unit > 0.0 ? um / um_per_unit : um, -1e9, 1e9);
  return static_cast<std::int32_t>(std::llround(v));
}

bool contains(const RectUm& r, double x, double y) {
  return x >= r.x1 && x <= r.x2 && y >= r.y1 && y <= r.y2;
}

}  // namespace

std::string item_key(std::string_view net, std::string_view item) {
  return std::string{net} + "/" + std::string{item};
}

std::vector<VisDataset> datasets(const RunData& data, const DatasetOptions& options) {
  if (data.run.kind == RunKind::irdrop) {
    return {drop_dataset(data, options.time_s), current_dataset(data, options.time_s)};
  }
  const auto rows = shown_rows(data, options.metric);
  std::vector<VisDataset> out;
  for (const FieldQuantity q : {FieldQuantity::em_ratio, FieldQuantity::em_density, FieldQuantity::em_cut}) {
    out.push_back(em_dataset(data, q, rows));
  }
  return out;
}

overlay::FieldSet to_field_set(const VisDataset& dataset, const tech::Technology& technology, double um_per_unit) {
  overlay::FieldSet set;
  set.quantity = dataset.quantity;
  set.run_id = dataset.run_id;
  set.unit = dataset.unit;
  set.qualifier = dataset.qualifier;
  set.warn_ratio = dataset.warn_ratio;
  set.truncated = dataset.truncated;
  std::map<std::string_view, std::optional<tech::TileType>> types;
  for (const Region& r : dataset.regions) {
    const auto [it, added] = types.try_emplace(r.layer);
    if (added) {
      const auto found = technology.find_type(r.layer);
      it->second = found.ok() ? std::optional<tech::TileType>{*found.id} : std::nullopt;
    }
    const db::Rect area{to_unit(r.rect.x1, um_per_unit), to_unit(r.rect.y1, um_per_unit),
                        to_unit(r.rect.x2, um_per_unit), to_unit(r.rect.y2, um_per_unit)};
    set.samples.push_back(overlay::FieldSample{area, it->second, r.key, r.value});
    set.no_value += std::isfinite(r.value) ? 0U : 1U;
  }
  return set;
}

std::string readout(const VisDataset& dataset, double value) {
  return std::isfinite(value) ? overlay::format_with_unit(value, dataset.unit) : std::string{"unchecked"};
}

const Region* region_at(const VisDataset& dataset, double x_um, double y_um) {
  const Region* best = nullptr;
  for (const Region& r : dataset.regions) {
    if (!contains(r.rect, x_um, y_um)) {
      continue;
    }
    if (best == nullptr || std::isnan(best->value) || r.value > best->value) {
      best = std::isnan(r.value) && best != nullptr ? best : &r;
    }
  }
  return best;
}

}  // namespace hefesto::reliability
