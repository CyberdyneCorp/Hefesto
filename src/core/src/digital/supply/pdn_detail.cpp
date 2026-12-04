// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PDN_MACRO_CONNECTIONS entries (digital/supply/pdn_detail.hpp).
//
// Owner: PLACE (m10-digital-flow round 1, task 5.4).

#include "digital/supply/pdn_detail.hpp"

#include <algorithm>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/label.hpp"

namespace hefesto::digital::supply_detail {

namespace {

constexpr std::string_view kEscaped = "\\.^$*+?()[]{}|";
constexpr std::string_view kUnequalPins = "DIGITAL-PLACE-031";

struct OrderedPort {
  std::uint32_t index = 0;
  std::size_t order = 0;
  const db::Label* label = nullptr;
};

void add_once(std::vector<std::string>& pins, const std::string& name) {
  if (std::find(pins.begin(), pins.end(), name) == pins.end()) {
    pins.push_back(name);
  }
}

std::string net_of(const PdnInstance& inst, const std::string& pin) {
  const auto it = inst.nets.find(pin);
  return it != inst.nets.end() ? it->second : pin;
}

void write_instance(const PdnInstance& inst, std::vector<std::string>& out, std::vector<diag::Diagnostic>& warnings) {
  const std::vector<std::string>& power = inst.pins.power;
  const std::vector<std::string>& ground = inst.pins.ground;
  if (power.size() != ground.size()) {
    warnings.push_back(diag::make(kUnequalPins, "Instance " + inst.name + " has " + std::to_string(power.size()) +
                                                    " power and " + std::to_string(ground.size()) +
                                                    " ground pins; the extra pins are paired with the last pin "
                                                    "of the other kind."));
  }
  if (power.empty() || ground.empty()) {
    return;
  }
  const std::string regex = escape_instance_regex(inst.name);
  const std::size_t pairs = std::max(power.size(), ground.size());
  for (std::size_t i = 0; i < pairs; ++i) {
    const std::string& vdd = power[std::min(i, power.size() - 1)];
    const std::string& gnd = ground[std::min(i, ground.size() - 1)];
    out.push_back(regex + " " + net_of(inst, vdd) + " " + net_of(inst, gnd) + " " + vdd + " " + gnd);
  }
}

}  // namespace

bool SupplyPins::contains(std::string_view pin) const {
  return std::find(power.begin(), power.end(), pin) != power.end() ||
         std::find(ground.begin(), ground.end(), pin) != ground.end();
}

SupplyPins supply_pins(const db::CellDef& block) {
  std::vector<OrderedPort> ports;
  std::size_t order = 0;
  for (const db::Label& l : block.labels()) {
    if (l.is_port() && (l.port_use == db::PortUse::power || l.port_use == db::PortUse::ground)) {
      ports.push_back(OrderedPort{l.port_index, order, &l});
    }
    ++order;
  }
  std::stable_sort(ports.begin(), ports.end(),
                   [](const OrderedPort& a, const OrderedPort& b) { return a.index < b.index; });
  SupplyPins out;
  for (const OrderedPort& p : ports) {
    add_once(p.label->port_use == db::PortUse::power ? out.power : out.ground, p.label->text);
  }
  return out;
}

std::string escape_instance_regex(std::string_view name) {
  std::string out = "^";
  for (const char c : name) {
    if (kEscaped.find(c) != std::string_view::npos) {
      out += '\\';
    }
    out += c;
  }
  return out + "$";
}

std::vector<std::string> pdn_entries(std::vector<PdnInstance> instances, std::vector<diag::Diagnostic>& warnings) {
  std::stable_sort(instances.begin(), instances.end(),
                   [](const PdnInstance& a, const PdnInstance& b) { return a.name < b.name; });
  std::vector<std::string> out;
  for (const PdnInstance& inst : instances) {
    write_instance(inst, out, warnings);
  }
  return out;
}

}  // namespace hefesto::digital::supply_detail
