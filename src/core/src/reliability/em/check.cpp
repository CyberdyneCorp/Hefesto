// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Limit comparison, grouping and the EM report (capability
// reliability-em-check, "Limit comparison", "Violation grouping and
// diagnostics", "EM report file", "Modelling limitations"; design D9).
//
// Owner: EM.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <numeric>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/em/em.hpp"
#include "hefesto/reliability/store/format.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::reliability {

namespace {

constexpr std::array<Metric, 5> kMetrics{Metric::avg, Metric::absavg, Metric::rms, Metric::peak, Metric::peakdir};

std::string_view reason_of(Unchecked u) {
  switch (u) {
    case Unchecked::no_rules:
      return "no-rules";
    case Unchecked::no_rule:
      return "no-rule";
    case Unchecked::above_table:
      return "above-table";
    case Unchecked::width_adjust:
      return "width-adjust";
  }
  return "no-rule";
}

ItemStatus status_of(double ratio, double warn_ratio) {
  if (ratio > 1.0) {
    return ItemStatus::fail;
  }
  return ratio > warn_ratio ? ItemStatus::warn : ItemStatus::pass;
}

LimitResult lookup_item(const EmItem& item, LimitQuery query, const RuleSet& rules, diag::DiagnosticSink& sink) {
  if (!item.cut) {
    query.kind = Kind::wire;
    query.width_um = item.width_um;
    return rules.lookup(query, sink);
  }
  query.kind = Kind::via;
  LimitResult r = rules.lookup(query, sink);
  if (r.unchecked == Unchecked::no_rule) {
    query.kind = Kind::contact;
    r = rules.lookup(query, sink);
  }
  return r;
}

double temperature_of(const RuleSet& rules, const std::string& rule_id, std::optional<double> temp_c) {
  if (temp_c) {
    return *temp_c;
  }
  if (const auto basis = rules.default_temperature()) {
    return *basis;
  }
  const auto& all = rules.file().rules;
  const auto it = std::find_if(all.begin(), all.end(), [&](const Rule& r) { return r.id == rule_id; });
  return it == all.end() || it->values.empty() ? 0.0 : it->values.back().t_c;
}

struct Group {
  std::vector<std::size_t> members;  // into results
  double ratio = 0.0;
  Metric metric = Metric::avg;
  RectUm box;
};

std::size_t find_root(std::vector<std::size_t>& parent, std::size_t x) {
  while (parent[x] != x) {
    parent[x] = parent[parent[x]];
    x = parent[x];
  }
  return x;
}

/// Union-find over the results of one status: same net and type, a shared
/// end node.
std::vector<Group> groups_of(const std::vector<ItemResult>& results, ItemStatus status) {
  std::vector<std::size_t> picked;
  for (std::size_t k = 0; k < results.size(); ++k) {
    if (results[k].check.status == status) {
      picked.push_back(k);
    }
  }
  std::vector<std::size_t> parent(picked.size());
  std::iota(parent.begin(), parent.end(), std::size_t{0});
  std::map<std::tuple<std::string, tech::TileType, std::size_t>, std::size_t> owner;
  for (std::size_t p = 0; p < picked.size(); ++p) {
    const EmItem& item = results[picked[p]].item;
    for (const std::size_t node : {item.a, item.b}) {
      const auto [it, added] = owner.try_emplace(std::make_tuple(item.net, item.type, node), p);
      if (!added) {
        parent[find_root(parent, p)] = find_root(parent, it->second);
      }
    }
  }
  std::map<std::size_t, Group> by_root;
  for (std::size_t p = 0; p < picked.size(); ++p) {
    by_root[find_root(parent, p)].members.push_back(picked[p]);
  }
  std::vector<Group> out;
  for (auto& [root, g] : by_root) {
    out.push_back(std::move(g));
  }
  return out;
}

void finish_group(const std::vector<ItemResult>& results, Group& g) {
  bool first = true;
  for (const std::size_t k : g.members) {
    const ItemResult& r = results[k];
    if (const MetricCheck* w = r.check.worst(); w != nullptr && w->ratio > g.ratio) {
      g.ratio = w->ratio;
      g.metric = w->metric;
    }
    if (!r.item.rect) {
      continue;
    }
    const RectUm& b = *r.item.rect;
    g.box = first ? b : RectUm{std::min(g.box.x1, b.x1), std::min(g.box.y1, b.y1), std::max(g.box.x2, b.x2),
                               std::max(g.box.y2, b.y2)};
    first = false;
  }
}

std::string_view group_code(bool cut, ItemStatus status) {
  if (status == ItemStatus::fail) {
    return cut ? codes::kEmCutViolation : codes::kEmWireViolation;
  }
  return cut ? codes::kEmCutWarning : codes::kEmWireWarning;
}

diag::Diagnostic group_diagnostic(const std::vector<ItemResult>& results, const Group& g, ItemStatus status,
                                  const tech::Technology& technology, std::string_view cell, double um_per_unit) {
  const EmItem& first = results[g.members.front()].item;
  std::string items;
  for (const std::size_t k : g.members) {
    items += (items.empty() ? "R" : ", R") + std::to_string(results[k].item.index);
  }
  const double scale = um_per_unit > 0.0 ? um_per_unit : 1.0;
  diag::LayoutLocation at{std::string{cell}, static_cast<std::int64_t>(std::llround(g.box.x1 / scale)),
                          static_cast<std::int64_t>(std::llround(g.box.y1 / scale))};
  diag::Diagnostic d = diag::make_native(
      group_code(first.cut, status),
      "net " + first.net + " " + std::string{technology.type_name(first.type)} + ": " +
          std::string{to_string(g.metric)} + " ratio " + format_f4(g.ratio) + " (" + items + ") in (" +
          format_f4(g.box.x1) + ", " + format_f4(g.box.y1) + ")-(" + format_f4(g.box.x2) + ", " +
          format_f4(g.box.y2) + ") um",
      at);
  d.related = diag::ObjectRef{diag::ObjectKind::net, first.net};
  return d;
}

std::string source_text(const ItemResult& r) {
  std::string s{to_string(r.source)};
  if (r.approximate) {
    s += ";approximate";
  }
  if (r.estimated) {
    s += ";estimated";
  }
  return s;
}

struct Row {
  double ratio;  // -1: unchecked
  const std::string* net;
  std::size_t item;
  std::size_t metric;
  std::string line;
};

std::string row_prefix(const ItemResult& r, const tech::Technology& technology) {
  const EmItem& it = r.item;
  const RectUm box = it.rect.value_or(RectUm{});
  const std::string direction = r.check.direction ? std::string{to_string(*r.check.direction)} : std::string{"-"};
  return it.net + ",R" + std::to_string(it.index) + "," + (it.cut ? "cut" : "wire") + "," +
         std::string{technology.type_name(it.type)} + "," + format_f4(box.x1) + "," + format_f4(box.y1) + "," +
         format_f4(box.x2) + "," + format_f4(box.y2) + "," + (it.cut ? std::string{} : format_f4(it.width_um)) + "," +
         (it.cut ? std::to_string(it.cuts) : std::string{}) + "," + direction + ",";
}

}  // namespace

std::string_view to_string(ItemStatus status) noexcept {
  switch (status) {
    case ItemStatus::pass:
      return "pass";
    case ItemStatus::warn:
      return "warn";
    case ItemStatus::fail:
      return "fail";
    case ItemStatus::unchecked:
      return "unchecked";
  }
  return "unchecked";
}

std::string_view to_string(CurrentSource source) noexcept {
  switch (source) {
    case CurrentSource::irdrop:
      return "irdrop";
    case CurrentSource::cosim:
      return "cosim";
    case CurrentSource::redistribute:
      return "redistribute";
  }
  return "irdrop";
}

const MetricCheck* ItemCheck::worst() const noexcept {
  const MetricCheck* best = nullptr;
  for (const MetricCheck& m : metrics) {
    if (best == nullptr || m.ratio > best->ratio) {
      best = &m;
    }
  }
  return best;
}

ItemCheck unchecked_item(std::string reason) {
  ItemCheck c;
  c.status = ItemStatus::unchecked;
  c.reason = std::move(reason);
  return c;
}

ItemCheck check_item(const EmItem& item, const Metrics& metrics, const RuleSet& rules, std::optional<double> temp_c,
                     double warn_ratio, diag::DiagnosticSink& sink) {
  ItemCheck out;
  out.direction = metrics.direction;
  std::optional<Unchecked> why;
  for (const Metric m : kMetrics) {
    LimitQuery q;
    q.type = item.type;
    q.metric = m;
    q.direction = metrics.direction;
    q.temp_c = temp_c;
    const LimitResult limit = lookup_item(item, q, rules, sink);
    if (!limit.limit_ma) {
      why = why.value_or(limit.unchecked.value_or(Unchecked::no_rule));
      continue;
    }
    MetricCheck c;
    c.metric = m;
    c.value_ma = metrics.value(m) / static_cast<double>(item.cut ? std::max(1, item.cuts) : 1);
    c.limit_ma = *limit.limit_ma;
    c.ratio = c.limit_ma > 0.0 ? c.value_ma / c.limit_ma : HUGE_VAL;
    c.status = status_of(c.ratio, warn_ratio);
    c.rule_id = limit.rule_id;
    c.temp_c = temperature_of(rules, limit.rule_id, temp_c);
    out.metrics.push_back(std::move(c));
  }
  if (out.metrics.empty()) {
    out.status = ItemStatus::unchecked;
    out.reason = std::string{reason_of(why.value_or(Unchecked::no_rule))};
    return out;
  }
  out.status = ItemStatus::pass;
  for (const MetricCheck& c : out.metrics) {
    out.status = std::max(out.status, c.status);
  }
  return out;
}

CurrentSource choose_source(bool supply_net, std::optional<CurrentSource> requested, bool cosim_available) noexcept {
  if (requested) {
    return *requested;
  }
  if (supply_net) {
    return CurrentSource::irdrop;
  }
  return cosim_available ? CurrentSource::cosim : CurrentSource::redistribute;
}

std::vector<diag::Diagnostic> group_diagnostics(const std::vector<ItemResult>& results,
                                                const tech::Technology& technology, std::string_view cell,
                                                double um_per_unit) {
  std::vector<std::pair<Group, ItemStatus>> all;
  for (const ItemStatus status : {ItemStatus::fail, ItemStatus::warn}) {
    for (Group& g : groups_of(results, status)) {
      finish_group(results, g);
      all.emplace_back(std::move(g), status);
    }
  }
  std::stable_sort(all.begin(), all.end(), [&](const auto& x, const auto& y) {
    const std::string& nx = results[x.first.members.front()].item.net;
    const std::string& ny = results[y.first.members.front()].item.net;
    return std::tie(y.first.ratio, nx, x.first.box.y1, x.first.box.x1) <
           std::tie(x.first.ratio, ny, y.first.box.y1, y.first.box.x1);
  });
  std::vector<diag::Diagnostic> out;
  for (const auto& [g, status] : all) {
    out.push_back(group_diagnostic(results, g, status, technology, cell, um_per_unit));
  }
  return out;
}

std::string render_em_csv(const std::vector<ItemResult>& results, const tech::Technology& technology) {
  std::vector<Row> rows;
  for (const ItemResult& r : results) {
    const std::string prefix = row_prefix(r, technology);
    const std::string source = source_text(r);
    if (r.check.status == ItemStatus::unchecked) {
      rows.push_back(Row{-1.0, &r.item.net, r.item.index, 0, prefix + "-,,,,unchecked," + r.check.reason + ",," + source});
      continue;
    }
    for (const MetricCheck& c : r.check.metrics) {
      rows.push_back(Row{c.ratio, &r.item.net, r.item.index, static_cast<std::size_t>(c.metric),
                         prefix + std::string{to_string(c.metric)} + "," + format_e6(c.value_ma) + "," +
                             format_e6(c.limit_ma) + "," + format_f4(c.ratio) + "," +
                             std::string{to_string(c.status)} + "," + c.rule_id + "," + format_e6(c.temp_c) + "," +
                             source});
    }
  }
  std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
    return std::tie(b.ratio, *a.net, a.item, a.metric) < std::tie(a.ratio, *b.net, b.item, b.metric);
  });
  std::string out =
      "net,item,kind,layer,x1_um,y1_um,x2_um,y2_um,width_um,cuts,direction,metric,value_mA,limit_mA,ratio,status,"
      "rule_id,temperature_C,source\n";
  for (const Row& row : rows) {
    out += row.line;
    out += '\n';
  }
  return out;
}

const std::vector<std::string>& em_limitations() {
  static const std::vector<std::string> kLimitations{
      "short-length (Blech) immunity is not modelled: no credit is given",
      "current crowding at wire-to-via junctions and corners is not modelled: the tile resistor current is used",
      "self-heating is not modelled: no temperature rise is computed from the RMS current, and RMS limits apply "
      "only where the rule file has them",
      "slotting rules for wide metal are not checked: these are DRC matters",
      "lifetime extrapolation beyond the rule file's basis is not modelled",
  };
  return kLimitations;
}

}  // namespace hefesto::reliability
