// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The CSV files of an IR run (capability reliability-ir-drop, "Reliability
// run storage"): `irdrop-nodes.csv`, `irdrop-devices.csv`, `geometry.csv`,
// and the canonical resistor order that names items `R<k>`.
//
// Owner: IR (store).

#include <algorithm>
#include <cmath>
#include <numeric>
#include <string>
#include <tuple>
#include <vector>

#include "hefesto/reliability/store/format.hpp"
#include "hefesto/reliability/store/store.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::reliability {

namespace {

struct NodeRow {
  const std::string* net;
  const std::string* node;
  double drop;
  std::string line;
};

/// The layer name of each node: the type of its first resistor.
std::vector<std::string> node_layers(const AnalysisNetwork& n, const tech::Technology& technology) {
  std::vector<std::string> out(n.nodes.size());
  for (const AnalysisResistor& r : n.resistors) {
    for (const std::size_t end : {r.a, r.b}) {
      if (end < out.size() && out[end].empty()) {
        out[end] = std::string{technology.type_name(r.type)};
      }
    }
  }
  return out;
}

std::vector<std::size_t> canonical_nodes(const AnalysisNetwork& n) {
  std::vector<std::size_t> order(n.nodes.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return n.nodes[a].name < n.nodes[b].name; });
  std::vector<std::size_t> rank(n.nodes.size());
  for (std::size_t k = 0; k < order.size(); ++k) {
    rank[order[k]] = k;
  }
  return rank;
}

template <typename Row>
void sort_rows(std::vector<Row>& rows) {
  std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
    return std::tie(b.drop, *a.net, *a.node) < std::tie(a.drop, *b.net, *b.node);
  });
}

std::string join_rows(const std::string& header, const std::vector<std::string>& lines) {
  std::string out = header + "\n";
  for (const std::string& line : lines) {
    out += line;
    out += '\n';
  }
  return out;
}

}  // namespace

std::vector<std::size_t> canonical_resistors(const AnalysisNetwork& network) {
  const std::vector<std::size_t> rank = canonical_nodes(network);
  std::vector<std::size_t> order(network.resistors.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  const auto key = [&](std::size_t k) {
    const AnalysisResistor& r = network.resistors[k];
    return std::make_tuple(std::min(rank[r.a], rank[r.b]), std::max(rank[r.a], rank[r.b]), r.ohms);
  };
  std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return key(a) < key(b); });
  return order;
}

std::string render_nodes_csv(const IrResult& result, const RunNetworks& networks, const tech::Technology& technology) {
  std::vector<NodeRow> rows;
  for (std::size_t s = 0; s < result.supplies.size() && s < networks.size(); ++s) {
    const SupplyResult& r = result.supplies[s];
    const AnalysisNetwork& n = *networks[s];
    const std::vector<std::string> layers = node_layers(n, technology);
    for (std::size_t k = 0; k < n.nodes.size(); ++k) {
      if (std::isnan(r.drop[k])) {
        continue;  // floating
      }
      const AnalysisNode& node = n.nodes[k];
      rows.push_back(NodeRow{&r.net, &node.name, r.drop[k],
                             r.net + "," + node.name + "," + format_f4(node.x_um) + "," + format_f4(node.y_um) + "," +
                                 layers[k] + "," + format_e6(r.drop[k]) + "," + format_e6(r.drop_time[k])});
    }
  }
  sort_rows(rows);
  std::vector<std::string> lines;
  for (NodeRow& row : rows) {
    lines.push_back(std::move(row.line));
  }
  return join_rows("net,node,x_um,y_um,layer,drop_V,time_s", lines);
}

std::string render_devices_csv(const IrResult& result, const RunNetworks& networks) {
  std::vector<NodeRow> rows;
  for (std::size_t s = 0; s < result.supplies.size() && s < networks.size(); ++s) {
    const SupplyResult& r = result.supplies[s];
    for (const DeviceDrop& d : r.devices) {
      const double drop = std::isnan(d.drop_v) ? -HUGE_VAL : d.drop_v;
      rows.push_back(NodeRow{&r.net, &d.device, drop,
                             r.net + "," + d.device + "," + networks[s]->nodes[d.node].name + "," + format_e6(d.drop_v) +
                                 "," + format_e6(r.budget_v) + "," + (d.violation ? "1" : "0")});
    }
  }
  sort_rows(rows);
  std::vector<std::string> lines;
  for (NodeRow& row : rows) {
    lines.push_back(std::move(row.line));
  }
  return join_rows("net,device,node,drop_V,budget_V,violation", lines);
}

std::string render_geometry_csv(const std::vector<const AnalysisNetwork*>& networks,
                                const tech::Technology& technology) {
  std::vector<const AnalysisNetwork*> sorted = networks;
  std::stable_sort(sorted.begin(), sorted.end(), [](const auto* a, const auto* b) { return a->net < b->net; });
  std::vector<std::string> lines;
  for (const AnalysisNetwork* n : sorted) {
    const std::vector<std::size_t> order = canonical_resistors(*n);
    for (std::size_t item = 0; item < order.size(); ++item) {
      const AnalysisResistor& r = n->resistors[order[item]];
      if (!r.rect) {
        continue;
      }
      lines.push_back(n->net + ",R" + std::to_string(item) + "," + (r.cut ? "cut" : "wire") + "," +
                      std::string{technology.type_name(r.type)} + "," + format_f4(r.rect->x1) + "," +
                      format_f4(r.rect->y1) + "," + format_f4(r.rect->x2) + "," + format_f4(r.rect->y2) + "," +
                      n->nodes[r.a].name + "," + n->nodes[r.b].name);
    }
  }
  return join_rows("net,item,kind,layer,x1_um,y1_um,x2_um,y2_um,node_a,node_b", lines);
}

}  // namespace hefesto::reliability
