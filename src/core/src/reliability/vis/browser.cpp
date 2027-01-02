// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The violation browser's model (vis/browser.hpp).
//
// Owner: VIS.

#include "hefesto/reliability/vis/browser.hpp"

#include <algorithm>
#include <iterator>
#include <numeric>
#include <tuple>
#include <utility>

namespace hefesto::reliability {

namespace {

constexpr double kZoomMargin = 0.10;
constexpr double kPointMarginUm = 0.1;  // of a box without an extent

using ItemKey = std::pair<std::string_view, std::string_view>;  // net, item
using GeometryIndex = std::map<ItemKey, const GeometryRow*>;

RectUm united(const RectUm& a, const RectUm& b) {
  return RectUm{std::min(a.x1, b.x1), std::min(a.y1, b.y1), std::max(a.x2, b.x2), std::max(a.y2, b.y2)};
}

/// Union-find over the items of one status.
class Groups {
 public:
  explicit Groups(std::size_t n) : parent_(n) { std::iota(parent_.begin(), parent_.end(), std::size_t{0}); }

  std::size_t root(std::size_t k) {
    while (parent_[k] != k) {
      parent_[k] = parent_[parent_[k]];
      k = parent_[k];
    }
    return k;
  }
  /// The earlier item stays the root, so a group is found at its worst item.
  void join(std::size_t a, std::size_t b) {
    a = root(a);
    b = root(b);
    parent_[std::max(a, b)] = std::min(a, b);
  }

 private:
  std::vector<std::size_t> parent_;
};

/// The worst row of every checked item, in file order (ratio descending).
std::vector<const EmRow*> worst_rows(const RunData& data) {
  std::vector<const EmRow*> out;
  std::map<ItemKey, bool> seen;
  for (const EmRow& r : data.em) {
    if (seen.emplace(ItemKey{r.net, r.item}, true).second) {
      out.push_back(&r);
    }
  }
  return out;
}

/// Joins the items of one net and layer that share an end node.
Groups grouped(const std::vector<const EmRow*>& items, const GeometryIndex& geometry) {
  Groups groups(items.size());
  std::map<std::tuple<std::string_view, std::string_view, std::string_view>, std::size_t> at_node;
  for (std::size_t k = 0; k < items.size(); ++k) {
    const auto g = geometry.find(ItemKey{items[k]->net, items[k]->item});
    if (g == geometry.end()) {
      continue;
    }
    for (const std::string* node : {&g->second->node_a, &g->second->node_b}) {
      const std::tuple<std::string_view, std::string_view, std::string_view> key{items[k]->net, items[k]->layer, *node};
      const auto [it, added] = at_node.emplace(key, k);
      if (!added) {
        groups.join(it->second, k);
      }
    }
  }
  return groups;
}

BrowserRow em_row(const EmRow& r) {
  BrowserRow out;
  out.status = r.status;
  out.net = r.net;
  out.layer = r.layer;
  out.metric = r.metric;
  out.value = r.value_ma.value_or(0.0);
  out.limit = r.limit_ma.value_or(0.0);
  out.ratio = r.ratio.value_or(0.0);
  out.unit = "mA";
  out.box = r.rect;
  out.rule_id = r.rule_id;
  out.cut = r.cut;
  out.worst_item = r.item;
  out.items = {r.item};
  return out;
}

void add_groups(const std::vector<const EmRow*>& all, std::string_view status, const GeometryIndex& geometry,
                std::vector<BrowserRow>& out) {
  std::vector<const EmRow*> items;
  std::copy_if(all.begin(), all.end(), std::back_inserter(items), [&](const EmRow* r) { return r->status == status; });
  Groups groups = grouped(items, geometry);
  std::map<std::size_t, std::size_t> row_of;  // the group's root -> its row
  for (std::size_t k = 0; k < items.size(); ++k) {
    const auto [it, added] = row_of.emplace(groups.root(k), out.size());
    if (added) {
      out.push_back(em_row(*items[k]));
      continue;
    }
    BrowserRow& row = out[it->second];
    row.items.push_back(items[k]->item);
    row.box = items[k]->has_rect ? united(row.box, items[k]->rect) : row.box;
  }
}

/// The report order of "Violation grouping and diagnostics".
bool reported_before(const BrowserRow& a, const BrowserRow& b) {
  return std::tie(b.ratio, a.net, a.box.y1, a.box.x1) < std::tie(a.ratio, b.net, b.box.y1, b.box.x1);
}

std::vector<BrowserRow> em_rows(const RunData& data) {
  GeometryIndex geometry;
  for (const GeometryRow& g : data.geometry) {
    geometry.emplace(ItemKey{g.net, g.item}, &g);
  }
  const std::vector<const EmRow*> items = worst_rows(data);
  std::vector<BrowserRow> out;
  add_groups(items, "fail", geometry, out);
  add_groups(items, "warn", geometry, out);
  std::stable_sort(out.begin(), out.end(), reported_before);
  return out;
}

/// The items that end at each node, and their box.
struct NodePlace {
  RectUm box;
  std::vector<std::string> items;
};

std::map<std::string_view, NodePlace> places_of(const RunData& data) {
  std::map<std::string_view, NodePlace> out;
  const auto add = [&](std::string_view node, const GeometryRow& g) {
    const auto [it, added] = out.try_emplace(node, NodePlace{g.rect, {}});
    it->second.box = united(it->second.box, g.rect);
    it->second.items.push_back(g.item);
  };
  for (const GeometryRow& g : data.geometry) {
    add(g.node_a, g);
    if (g.node_b != g.node_a) {
      add(g.node_b, g);
    }
  }
  return out;
}

std::vector<BrowserRow> ir_rows(const RunData& data) {
  const std::map<std::string_view, NodePlace> places = places_of(data);
  std::map<std::string_view, const NodeRow*> nodes;
  for (const NodeRow& n : data.nodes) {
    nodes.emplace(n.node, &n);
  }
  std::vector<BrowserRow> out;
  for (const DeviceRow& d : data.devices) {
    if (!d.violation) {
      continue;
    }
    BrowserRow row;
    row.status = "fail";
    row.net = d.net;
    row.device = d.device;
    row.metric = "drop";
    row.value = d.drop_v.value_or(0.0) * 1e3;
    row.limit = d.budget_v * 1e3;
    row.ratio = row.limit > 0.0 ? row.value / row.limit : 0.0;
    row.unit = "mV";
    if (const auto node = nodes.find(d.node); node != nodes.end()) {
      row.layer = node->second->layer;
      row.box = RectUm{node->second->x_um, node->second->y_um, node->second->x_um, node->second->y_um};
    }
    if (const auto place = places.find(d.node); place != places.end()) {
      row.box = place->second.box;
      row.items = place->second.items;
    }
    out.push_back(std::move(row));
  }
  return out;
}

const std::string& where_of(const BrowserRow& r) {
  return r.device.empty() ? r.layer : r.device;
}

bool matches(const BrowserRow& r, const BrowserFilter& f) {
  const auto is = [](const std::string& want, const std::string& have) { return want.empty() || want == have; };
  return is(f.net, r.net) && (f.where.empty() || f.where == r.layer || f.where == r.device) && is(f.status, r.status) &&
         is(f.metric, r.metric);
}

/// Three-way order of two rows by a column.
int compare(const BrowserRow& a, const BrowserRow& b, BrowserColumn column) {
  const auto order = [](const auto& x, const auto& y) { return x < y ? -1 : y < x ? 1 : 0; };
  switch (column) {
    case BrowserColumn::status:
      return order(a.status, b.status);
    case BrowserColumn::net:
      return order(a.net, b.net);
    case BrowserColumn::where:
      return order(where_of(a), where_of(b));
    case BrowserColumn::metric:
      return order(a.metric, b.metric);
    case BrowserColumn::value:
      return order(a.value, b.value);
    case BrowserColumn::limit:
      return order(a.limit, b.limit);
    case BrowserColumn::ratio:
      return order(a.ratio, b.ratio);
    case BrowserColumn::location:
      return order(std::tie(a.box.y1, a.box.x1), std::tie(b.box.y1, b.box.x1));
    case BrowserColumn::rule_id:
      return order(a.rule_id, b.rule_id);
  }
  return 0;
}

}  // namespace

std::vector<BrowserRow> browser_rows(const RunData& data) {
  return data.run.kind == RunKind::em ? em_rows(data) : ir_rows(data);
}

RectUm zoom_box(const BrowserRow& row) {
  const auto margin = [](double lo, double hi) { return hi > lo ? (hi - lo) * kZoomMargin : kPointMarginUm; };
  const double mx = margin(row.box.x1, row.box.x2);
  const double my = margin(row.box.y1, row.box.y2);
  return RectUm{row.box.x1 - mx, row.box.y1 - my, row.box.x2 + mx, row.box.y2 + my};
}

ViolationBrowser::ViolationBrowser(const RunData& data)
    : run_id_(data.run.id), stale_(data.stale), rows_(browser_rows(data)) {
  count(data);
  refresh();
}

void ViolationBrowser::count(const RunData& data) {
  const auto add = [&](const std::string& net, const std::string& status) {
    ++counts_[status];
    ++net_counts_[net][status];
  };
  for (const EmRow* r : worst_rows(data)) {
    add(r->net, r->status);
  }
  for (const DeviceRow& d : data.devices) {
    add(d.net, d.violation ? "fail" : "pass");
  }
}

void ViolationBrowser::refresh() {
  shown_.clear();
  for (std::size_t k = 0; k < rows_.size(); ++k) {
    if (matches(rows_[k], filter_)) {
      shown_.push_back(k);
    }
  }
  if (column_) {
    std::stable_sort(shown_.begin(), shown_.end(), [&](std::size_t a, std::size_t b) {
      const int c = compare(rows_[a], rows_[b], *column_);
      return descending_ ? c > 0 : c < 0;
    });
  }
  if (!selected()) {
    picked_.reset();
  }
}

void ViolationBrowser::sort(std::optional<BrowserColumn> column, bool descending) {
  column_ = column;
  descending_ = descending;
  refresh();
}

void ViolationBrowser::filter(BrowserFilter filter) {
  filter_ = std::move(filter);
  refresh();
}

std::optional<std::size_t> ViolationBrowser::selected() const {
  const auto it = picked_ ? std::find(shown_.begin(), shown_.end(), *picked_) : shown_.end();
  return it == shown_.end() ? std::nullopt : std::optional{static_cast<std::size_t>(it - shown_.begin())};
}

std::optional<RectUm> ViolationBrowser::select(std::size_t index) {
  if (index >= shown_.size()) {
    return std::nullopt;
  }
  picked_ = shown_[index];
  return zoom_box(rows_[*picked_]);
}

std::optional<RectUm> ViolationBrowser::next() {
  const auto at = selected();
  return shown_.empty() ? std::nullopt : select(at ? (*at + 1) % shown_.size() : 0);
}

std::optional<RectUm> ViolationBrowser::previous() {
  const auto at = selected();
  return shown_.empty() ? std::nullopt : select((at.value_or(0) + shown_.size() - 1) % shown_.size());
}

std::optional<RectUm> ViolationBrowser::select_item(std::string_view net, std::string_view item) {
  for (std::size_t k = 0; k < shown_.size(); ++k) {
    const BrowserRow& r = rows_[shown_[k]];
    if (r.net == net && std::find(r.items.begin(), r.items.end(), item) != r.items.end()) {
      return select(k);
    }
  }
  return std::nullopt;
}

}  // namespace hefesto::reliability
