// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "Grid solver" steps 1-4 (capability reliability-ir-drop; design D7):
// merging of R = 0 resistors (union-find, the representative is the member
// first in code-point order of the node names), sources (R_s = 0 fixes the
// node; R_s > 0 adds a conductance to an ideal source), floating parts, and
// the assembly in canonical order: unknowns numbered in code-point order of
// the node names, entries summed in the order of resistors sorted by
// (smaller index, larger index, resistance).
//
// Owner: SOLVER.

#include "reliability/solver/system.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <numeric>
#include <sstream>
#include <tuple>

#include "hefesto/reliability/codes.hpp"

namespace hefesto::reliability::solver_detail {

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

class UnionFind {
 public:
  explicit UnionFind(std::size_t n) : parent_(n) { std::iota(parent_.begin(), parent_.end(), std::size_t{0}); }

  std::size_t find(std::size_t x) {
    while (parent_[x] != x) {
      parent_[x] = parent_[parent_[x]];
      x = parent_[x];
    }
    return x;
  }

  /// Joins two sets; the root with the smaller rank (canonical position) wins.
  void join(std::size_t a, std::size_t b, const std::vector<std::size_t>& rank) {
    a = find(a);
    b = find(b);
    if (a == b) {
      return;
    }
    if (rank[b] < rank[a]) {
      std::swap(a, b);
    }
    parent_[b] = a;
  }

 private:
  std::vector<std::size_t> parent_;
};

bool bad_value(double r) {
  return !std::isfinite(r) || r < 0.0;
}

diag::Status validate(const Grid& grid) {
  const std::size_t n = grid.node_names.size();
  for (const GridResistor& r : grid.resistors) {
    if (bad_value(r.ohms) || r.a >= n || r.b >= n) {
      std::ostringstream text;
      text << "net " << grid.net << ": resistor between nodes " << r.a << " and " << r.b << " has resistance "
           << r.ohms << " ohm (negative, non-finite or with an unknown node)";
      return diag::make_native(codes::kIrBadResistor, text.str());
    }
  }
  for (const GridSource& s : grid.sources) {
    if (bad_value(s.series_ohms) || !std::isfinite(s.volts) || s.node >= n) {
      return diag::make_native(codes::kIrBadResistor, "net " + grid.net + ": a source point has an invalid series "
                                                                          "resistance, voltage or node");
    }
  }
  return diag::Done{};
}

std::vector<std::size_t> canonical_order(const Grid& grid) {
  std::vector<std::size_t> order(grid.node_names.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  std::stable_sort(order.begin(), order.end(),
                   [&](std::size_t a, std::size_t b) { return grid.node_names[a] < grid.node_names[b]; });
  return order;
}

std::vector<std::size_t> ranks(const std::vector<std::size_t>& order) {
  std::vector<std::size_t> rank(order.size());
  for (std::size_t i = 0; i < order.size(); ++i) {
    rank[order[i]] = i;
  }
  return rank;
}

/// Representatives that a source reaches; fixed voltages of R_s = 0 sources
/// (the first source in canonical order wins on a node with several).
std::vector<bool> sourced(const Grid& grid, NodeMap& map, const std::vector<std::size_t>& rank) {
  std::vector<GridSource> sources = grid.sources;
  std::stable_sort(sources.begin(), sources.end(), [&](const GridSource& a, const GridSource& b) {
    return std::tie(rank[a.node], a.series_ohms, a.volts) < std::tie(rank[b.node], b.series_ohms, b.volts);
  });
  std::vector<bool> out(grid.node_names.size(), false);
  for (const GridSource& s : sources) {
    const std::size_t r = map.rep[s.node];
    out[r] = true;
    if (s.series_ohms == 0.0 && std::isnan(map.fixed_v[r])) {
      map.fixed_v[r] = s.volts;
    }
  }
  return out;
}

std::vector<std::vector<std::size_t>> adjacency(const Grid& grid, const NodeMap& map) {
  std::vector<std::vector<std::size_t>> adj(grid.node_names.size());
  for (const GridResistor& r : grid.resistors) {
    const std::size_t a = map.rep[r.a];
    const std::size_t b = map.rep[r.b];
    if (a != b) {
      adj[a].push_back(b);
      adj[b].push_back(a);
    }
  }
  return adj;
}

/// Breadth-first flood from `seeds` over representatives; returns the
/// representatives reached, in visit order.
std::vector<std::size_t> flood(const std::vector<std::vector<std::size_t>>& adj, std::vector<bool>& seen,
                               std::vector<std::size_t> seeds) {
  std::deque<std::size_t> queue(seeds.begin(), seeds.end());
  std::vector<std::size_t> reached;
  while (!queue.empty()) {
    const std::size_t x = queue.front();
    queue.pop_front();
    reached.push_back(x);
    for (const std::size_t y : adj[x]) {
      if (!seen[y]) {
        seen[y] = true;
        queue.push_back(y);
      }
    }
  }
  return reached;
}

/// Marks floating representatives and groups the floating nodes into parts
/// (each part listed in canonical order, parts ordered by first member).
void find_floating(const Grid& grid, NodeMap& map, const std::vector<bool>& has_source) {
  const auto adj = adjacency(grid, map);
  const std::size_t n = grid.node_names.size();
  std::vector<bool> seen(n, false);
  std::vector<std::size_t> seeds;
  for (std::size_t i = 0; i < n; ++i) {
    if (map.rep[i] == i && has_source[i]) {
      seen[i] = true;
      seeds.push_back(i);
    }
  }
  (void)flood(adj, seen, seeds);
  std::vector<std::int64_t> part_of(n, kNone);
  for (const std::size_t node : map.canonical) {
    const std::size_t r = map.rep[node];
    if (seen[r] && part_of[r] == kNone) {
      continue;
    }
    if (part_of[r] == kNone) {
      seen[r] = true;
      for (const std::size_t member : flood(adj, seen, {r})) {
        part_of[member] = static_cast<std::int64_t>(map.floating_parts.size());
      }
      map.floating_parts.emplace_back();
    }
    map.floating[node] = true;
    map.floating_parts[static_cast<std::size_t>(part_of[r])].push_back(node);
  }
}

void number_unknowns(NodeMap& map) {
  for (const std::size_t node : map.canonical) {
    const std::size_t r = map.rep[node];
    if (map.floating[node] || !std::isnan(map.fixed_v[r])) {
      continue;
    }
    if (map.unknown[r] == kNone) {
      map.unknown[r] = static_cast<std::int64_t>(map.unknowns++);
    }
    map.unknown[node] = map.unknown[r];
  }
}

}  // namespace

diag::Outcome<NodeMap> map_nodes(const Grid& grid) {
  if (auto st = validate(grid); !st.ok()) {
    return st.error();
  }
  const std::size_t n = grid.node_names.size();
  NodeMap map;
  map.canonical = canonical_order(grid);
  const std::vector<std::size_t> rank = ranks(map.canonical);
  UnionFind uf(n);
  for (const GridResistor& r : grid.resistors) {
    if (r.ohms == 0.0) {
      uf.join(r.a, r.b, rank);
    }
  }
  map.rep.resize(n);
  for (std::size_t i = 0; i < n; ++i) {
    map.rep[i] = uf.find(i);
  }
  map.unknown.assign(n, kNone);
  map.fixed_v.assign(n, kNaN);
  map.floating.assign(n, false);
  const std::vector<bool> has_source = sourced(grid, map, rank);
  find_floating(grid, map, has_source);
  number_unknowns(map);
  return map;
}

std::uint64_t nonzero_bound(const Grid& grid, const NodeMap& map) {
  std::uint64_t nnz = map.unknowns;
  for (const GridResistor& r : grid.resistors) {
    const std::int64_t a = map.unknown[r.a];
    const std::int64_t b = map.unknown[r.b];
    if (r.ohms > 0.0 && a != kNone && b != kNone && a != b) {
      nnz += 2;
    }
  }
  return nnz;
}

namespace {

struct Ordered {
  std::size_t lo = 0;
  std::size_t hi = 0;
  double ohms = 0.0;
  std::size_t a = 0;
  std::size_t b = 0;
};

std::vector<Ordered> sorted_resistors(const Grid& grid, const NodeMap& map) {
  const std::vector<std::size_t> rank = ranks(map.canonical);
  std::vector<Ordered> out;
  out.reserve(grid.resistors.size());
  for (const GridResistor& r : grid.resistors) {
    const std::size_t a = map.rep[r.a];
    const std::size_t b = map.rep[r.b];
    if (r.ohms == 0.0 || a == b || map.floating[a]) {
      continue;
    }
    out.push_back(Ordered{std::min(rank[a], rank[b]), std::max(rank[a], rank[b]), r.ohms, a, b});
  }
  std::stable_sort(out.begin(), out.end(), [](const Ordered& x, const Ordered& y) {
    return std::tie(x.lo, x.hi, x.ohms) < std::tie(y.lo, y.hi, y.ohms);
  });
  return out;
}

void stamp(System& s, const Ordered& r) {
  const double g = 1.0 / r.ohms;
  const std::int64_t ua = s.map.unknown[r.a];
  const std::int64_t ub = s.map.unknown[r.b];
  if (ua != kNone) {
    s.g.push_back(Entry{ua, ua, g});
  }
  if (ub != kNone) {
    s.g.push_back(Entry{ub, ub, g});
  }
  if (ua != kNone && ub != kNone) {
    s.g.push_back(Entry{ua, ub, -g});
    s.g.push_back(Entry{ub, ua, -g});
  } else if (ua != kNone) {
    s.source_b[static_cast<std::size_t>(ua)] += g * s.map.fixed_v[r.b];
  } else if (ub != kNone) {
    s.source_b[static_cast<std::size_t>(ub)] += g * s.map.fixed_v[r.a];
  }
}

void stamp_series_sources(const Grid& grid, System& s) {
  const std::vector<std::size_t> rank = ranks(s.map.canonical);
  std::vector<GridSource> sources = grid.sources;
  std::stable_sort(sources.begin(), sources.end(), [&](const GridSource& a, const GridSource& b) {
    return std::tie(rank[a.node], a.series_ohms, a.volts) < std::tie(rank[b.node], b.series_ohms, b.volts);
  });
  for (const GridSource& src : sources) {
    const std::int64_t u = s.map.unknown[src.node];
    if (src.series_ohms > 0.0 && u != kNone) {
      s.g.push_back(Entry{u, u, 1.0 / src.series_ohms});
      s.source_b[static_cast<std::size_t>(u)] += src.volts / src.series_ohms;
    }
  }
}

}  // namespace

System assemble(const Grid& grid, NodeMap map) {
  System s;
  s.map = std::move(map);
  s.source_b.assign(s.map.unknowns, 0.0);
  s.cap.assign(s.map.unknowns, 0.0);
  for (const Ordered& r : sorted_resistors(grid, s.map)) {
    stamp(s, r);
  }
  stamp_series_sources(grid, s);
  for (const std::size_t node : s.map.canonical) {
    const std::int64_t u = s.map.unknown[node];
    if (u != kNone && node < grid.node_cap.size()) {
      s.cap[static_cast<std::size_t>(u)] += grid.node_cap[node];
    }
  }
  return s;
}

std::vector<double> rhs(const System& system, std::span<const double> loads_a) {
  std::vector<double> b = system.source_b;
  for (const std::size_t node : system.map.canonical) {
    const std::int64_t u = system.map.unknown[node];
    if (u != kNone && node < loads_a.size()) {
      b[static_cast<std::size_t>(u)] -= loads_a[node];
    }
  }
  return b;
}

std::vector<double> expand(const System& system, std::span<const double> x) {
  const NodeMap& m = system.map;
  std::vector<double> v(m.rep.size(), kNaN);
  for (std::size_t node = 0; node < v.size(); ++node) {
    const std::int64_t u = m.unknown[node];
    if (u != kNone) {
      v[node] = x[static_cast<std::size_t>(u)];
    } else if (!m.floating[node]) {
      v[node] = m.fixed_v[m.rep[node]];
    }
  }
  return v;
}

std::vector<FloatingPart> report_floating(const Grid& grid, const NodeMap& map, std::span<const double> loads_a,
                                          diag::DiagnosticSink& sink) {
  std::vector<FloatingPart> parts;
  for (const std::vector<std::size_t>& nodes : map.floating_parts) {
    FloatingPart part;
    part.nodes = nodes.size();
    for (const std::size_t node : nodes) {
      part.load_a += node < loads_a.size() ? loads_a[node] : 0.0;
      if (node < grid.positions.size()) {
        const GridPoint p = grid.positions[node];
        part.lo = GridPoint{std::min(part.lo.value_or(p).x_um, p.x_um), std::min(part.lo.value_or(p).y_um, p.y_um)};
        part.hi = GridPoint{std::max(part.hi.value_or(p).x_um, p.x_um), std::max(part.hi.value_or(p).y_um, p.y_um)};
      }
    }
    std::ostringstream text;
    text << "net " << grid.net << ": " << part.nodes << " nodes are not connected to any source (load "
         << part.load_a * 1e3 << " mA)";
    if (part.lo && part.hi) {
      text << " in (" << part.lo->x_um << ", " << part.lo->y_um << ")-(" << part.hi->x_um << ", " << part.hi->y_um
           << ") um";
    }
    text << "; they are excluded";
    sink.emit(diag::make_native(codes::kIrFloating, text.str()));
    parts.push_back(part);
  }
  return parts;
}

}  // namespace hefesto::reliability::solver_detail
