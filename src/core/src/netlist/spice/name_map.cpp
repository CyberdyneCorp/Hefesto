// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// netlist::NameMap: sorting and lookups (netlist/name_map.hpp; design D4).
//
// Owner: MAPS.

#include "hefesto/netlist/name_map.hpp"

#include <algorithm>
#include <numeric>
#include <tuple>
#include <utility>

namespace hefesto::netlist {

namespace {

template <typename Entry>
auto key_of(const Entry& e) {
  return std::tie(e.hier_path, e.netlist_name);
}

template <typename Entry>
const Entry* find_in(const std::vector<Entry>& entries, std::string_view name, std::string_view hier_path) {
  const auto key = std::make_pair(hier_path, name);
  const auto it = std::lower_bound(entries.begin(), entries.end(), key, [](const Entry& e, const auto& k) {
    return std::make_pair(std::string_view{e.hier_path}, std::string_view{e.netlist_name}) < k;
  });
  if (it == entries.end() || it->hier_path != hier_path || it->netlist_name != name) {
    return nullptr;
  }
  return &*it;
}

}  // namespace

NameMap NameMap::make(std::vector<NetEntry> nets, std::vector<DeviceEntry> devices) {
  NameMap map;
  map.nets = std::move(nets);
  map.devices = std::move(devices);
  map.sort();
  return map;
}

void NameMap::sort() {
  std::stable_sort(nets.begin(), nets.end(), [](const NetEntry& a, const NetEntry& b) { return key_of(a) < key_of(b); });
  std::stable_sort(devices.begin(), devices.end(),
                   [](const DeviceEntry& a, const DeviceEntry& b) { return key_of(a) < key_of(b); });
  by_layout_name.resize(nets.size());
  std::iota(by_layout_name.begin(), by_layout_name.end(), std::size_t{0});
  std::stable_sort(by_layout_name.begin(), by_layout_name.end(),
                   [this](std::size_t a, std::size_t b) { return nets[a].layout_name < nets[b].layout_name; });
}

const NetEntry* NameMap::find_net(std::string_view netlist_name, std::string_view hier_path) const {
  return find_in(nets, netlist_name, hier_path);
}

std::vector<const NetEntry*> NameMap::find_layout_names(std::string_view name) const {
  const auto less = [this](std::size_t i, std::string_view n) { return std::string_view{nets[i].layout_name} < n; };
  std::vector<const NetEntry*> out;
  for (auto it = std::lower_bound(by_layout_name.begin(), by_layout_name.end(), name, less);
       it != by_layout_name.end() && *it < nets.size() && nets[*it].layout_name == name; ++it) {
    out.push_back(&nets[*it]);
  }
  return out;
}

const NetEntry* NameMap::find_layout_name(std::string_view name) const {
  const auto all = find_layout_names(name);
  return all.empty() ? nullptr : all.front();
}

const DeviceEntry* NameMap::find_device(std::string_view netlist_name, std::string_view hier_path) const {
  return find_in(devices, netlist_name, hier_path);
}

}  // namespace hefesto::netlist
