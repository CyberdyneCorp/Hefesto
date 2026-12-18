// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Supply panel's view model (digital_supply_model.hpp). Owner: SHELL.

#include "hefesto/shell/digital_supply_model.hpp"

#include <algorithm>
#include <utility>

#include "hefesto/shell/digital_place_model.hpp"

namespace hefesto::shell::digital {

namespace {

std::vector<std::string> lines_of(const std::vector<Finding>& findings) {
  std::vector<std::string> out;
  out.reserve(findings.size());
  for (const Finding& f : findings) out.push_back(finding_line(f));
  return out;
}

}  // namespace

void DigitalSupplyModel::refresh() {
  instances_ = service_.instances();
  nets_ = service_.parent_nets();
  if (instance_ && std::find(instances_.begin(), instances_.end(), *instance_) == instances_.end()) instance_.reset();
  if (!instance_ && !instances_.empty()) instance_ = instances_.front();
  map_ = instance_ ? service_.supply_map(*instance_) : std::vector<SupplyEntry>{};
  staged_ = SupplyEdit{instance_.value_or(std::string{}), {}};
  strap_.instance = staged_.instance;
}

void DigitalSupplyModel::select_instance(const std::string& instance) {
  instance_ = instance;
  refresh();
}

const SupplyEntry* DigitalSupplyModel::entry(const std::string& pin) const {
  const auto it = std::find_if(map_.begin(), map_.end(), [&pin](const SupplyEntry& e) { return e.pin == pin; });
  return it == map_.end() ? nullptr : &*it;
}

std::vector<SupplyRow> DigitalSupplyModel::rows() const {
  std::vector<SupplyRow> out;
  for (const SupplyEntry& e : map_) {
    SupplyRow row{e.pin, e.use, e.net, false, e.is_default};
    for (const auto& [pin, net] : staged_.pins) {
      if (pin == e.pin) {
        row.net = net;
        row.edited = true;
      }
    }
    out.push_back(std::move(row));
  }
  return out;
}

bool DigitalSupplyModel::edit(const std::string& pin, const std::string& net) {
  const SupplyEntry* e = entry(pin);
  if (e == nullptr) return false;
  std::erase_if(staged_.pins, [&pin](const auto& p) { return p.first == pin; });
  if (net != e->net) staged_.pins.emplace_back(pin, net);
  return true;
}

std::string DigitalSupplyModel::map_command() const {
  if (staged_.pins.empty()) return {};
  std::string line = "block supply map " + tcl_word(staged_.instance);
  for (const auto& [pin, net] : staged_.pins) line += " " + tcl_word(pin) + " " + tcl_word(net);
  return line;
}

ServiceResult DigitalSupplyModel::apply() {
  if (staged_.pins.empty()) return {};
  ServiceResult r = service_.set_supply_map(staged_);
  if (r.ok) refresh();
  return r;
}

void DigitalSupplyModel::run_check() { check_lines_ = lines_of(service_.supply_check()); }

void DigitalSupplyModel::set_strap_pin(std::string pin) { strap_.pin = std::move(pin); }
void DigitalSupplyModel::set_strap_layer(std::string layer) { strap_.layer = std::move(layer); }

void DigitalSupplyModel::set_strap_point(std::string x_um, std::string y_um) {
  strap_.x_um = std::move(x_um);
  strap_.y_um = std::move(y_um);
}

bool DigitalSupplyModel::can_draw_strap() const {
  return !strap_.instance.empty() && entry(strap_.pin) != nullptr && !strap_.layer.empty() && is_decimal(strap_.x_um) &&
         is_decimal(strap_.y_um);
}

std::string DigitalSupplyModel::strap_command() const {
  return "block supply strap " + tcl_word(strap_.instance) + " " + tcl_word(strap_.pin) + " " + tcl_word(strap_.layer) +
         " " + tcl_word(strap_.x_um) + " " + tcl_word(strap_.y_um);
}

ServiceResult DigitalSupplyModel::draw_strap() {
  if (!can_draw_strap()) return {false, {}};
  ServiceResult r = service_.draw_strap(strap_);
  strap_lines_ = lines_of(r.findings);
  return r;
}

// --- round 3: Copy PDN entries and the canvas picks ---------------------------------------------

std::string DigitalSupplyModel::pdn_text() {
  pdn_lines_.clear();
  std::vector<Finding> warnings;
  const std::vector<std::string> entries = service_.pdn_entries(warnings);
  for (const Finding& f : warnings) pdn_lines_.push_back(finding_line(f));
  std::string text;
  for (const std::string& e : entries) text += e + "\n";
  const std::size_t n = entries.size();
  pdn_lines_.push_back(n == 0 ? std::string{"◆ No block supply pins to connect in the edit cell."}
                              : "● " + std::to_string(n) + (n == 1 ? " PDN_MACRO_CONNECTIONS entry" : " PDN_MACRO_CONNECTIONS entries") +
                                    " copied");
  return text;
}

bool DigitalSupplyModel::use_selection() {
  const std::optional<std::string> picked = service_.selected_instance();
  if (!picked) {
    pdn_lines_ = {"◆ Select a block instance on the canvas first."};
    return false;
  }
  select_instance(*picked);
  return true;
}

bool DigitalSupplyModel::use_box_point() {
  const auto point = service_.box_center_um();
  if (!point) return false;
  set_strap_point(point->first, point->second);
  return true;
}

}  // namespace hefesto::shell::digital
