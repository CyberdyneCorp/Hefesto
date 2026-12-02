// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The matched name pairs of one compared pair (see partners.hpp).
//
// Owner: LVSCMD (M9 R9).

#include "lvs/hier/partners.hpp"

#include <string>
#include <utility>
#include <vector>

namespace hefesto::lvs::hier_detail {

namespace {

std::string without_slash(const std::string& name) {
  return name.starts_with('/') ? name.substr(1) : name;
}

std::vector<std::string> members(const Instance& instance) {
  std::vector<std::string> names;
  names.reserve(instance.merged.size() + 1);
  names.push_back(without_slash(instance.name));
  for (const auto& name : instance.merged) {
    names.push_back(without_slash(name));
  }
  return names;
}

bool valid_net(const Cell& cell, NetId net) {
  return net != kNoNet && net <= cell.nets.size();
}

}  // namespace

void fill_partners(const NetlistDb& db1, CellId cell1, const NetlistDb& db2, CellId cell2, const Matching& matching,
                   PairReport& report) {
  if (cell1 >= db1.cells.size() || cell2 >= db2.cells.size()) {
    return;
  }
  const Cell& first = db1.cells[cell1];
  const Cell& second = db2.cells[cell2];
  for (const auto& [n1, n2] : matching.nets) {
    if (valid_net(first, n1) && valid_net(second, n2)) {
      report.net_pairs.emplace_back(first.net(n1).name, second.net(n2).name);
    }
  }
  for (const auto& [i1, i2] : matching.devices) {
    if (i1 < first.instances.size() && i2 < second.instances.size()) {
      const Instance& d1 = first.instances[i1];
      const Instance& d2 = second.instances[i2];
      report.device_pairs.emplace_back(without_slash(d1.name), without_slash(d2.name));
      report.device_members.emplace_back(members(d1), members(d2));
    }
  }
}

}  // namespace hefesto::lvs::hier_detail
