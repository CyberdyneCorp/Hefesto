// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Place Block dialog's view model (digital_place_model.hpp). Owner: SHELL.

#include "hefesto/shell/digital_place_model.hpp"

#include <algorithm>
#include <cctype>
#include <utility>

namespace hefesto::shell::digital {

namespace {

struct Alias {
  std::string_view macros;
  std::string_view def;
};

// digital-flow-mixed-signal "Placing block instances": the MACROS names.
constexpr std::array<Alias, 8> kAliases{{{"R0", "N"},
                                         {"MY", "FN"},
                                         {"R90", "W"},
                                         {"MXR90", "FW"},
                                         {"R180", "S"},
                                         {"MX", "FS"},
                                         {"R270", "E"},
                                         {"MYR90", "FE"}}};

bool all_digits(std::string_view s) {
  return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); });
}

}  // namespace

std::optional<std::string_view> def_orientation(std::string_view name) {
  for (const std::string_view o : kDefOrientations) {
    if (o == name) return o;
  }
  for (const Alias& a : kAliases) {
    if (a.macros == name) return a.def;
  }
  return std::nullopt;
}

bool is_decimal(std::string_view text) {
  if (!text.empty() && text.front() == '-') text.remove_prefix(1);
  const std::size_t dot = text.find('.');
  if (dot == std::string_view::npos) return all_digits(text);
  return all_digits(text.substr(0, dot)) && all_digits(text.substr(dot + 1));
}

void DigitalPlaceModel::open(const std::string& block) {
  request_ = PlacementRequest{};
  request_.block = block;
  request_.x_um = "0";
  request_.y_um = "0";
  request_.instance = service_.default_instance_name(block);
  clear_refusal();
}

void DigitalPlaceModel::set_x(std::string x) {
  request_.x_um = std::move(x);
  clear_refusal();
}

void DigitalPlaceModel::set_y(std::string y) {
  request_.y_um = std::move(y);
  clear_refusal();
}

bool DigitalPlaceModel::set_orientation(std::string_view name) {
  const std::optional<std::string_view> def = def_orientation(name);
  if (!def) return false;
  request_.orientation = std::string{*def};
  return true;
}

void DigitalPlaceModel::set_instance(std::string name) { request_.instance = std::move(name); }

std::vector<std::pair<std::string, bool>> DigitalPlaceModel::orientation_options() const {
  std::vector<std::pair<std::string, bool>> out;
  for (const std::string_view o : kDefOrientations) out.emplace_back(std::string{o}, o == request_.orientation);
  return out;
}

std::string DigitalPlaceModel::command() const {
  return "block place " + tcl_word(request_.block) + " " + tcl_word(request_.x_um) + " " + tcl_word(request_.y_um) +
         " " + request_.orientation + " -name " + tcl_word(request_.instance);
}

std::string DigitalPlaceModel::field_error() const {
  if (!is_decimal(request_.x_um) || !is_decimal(request_.y_um)) {
    return "■ Position must be a decimal number of microns, such as 100 or 10.005";
  }
  if (request_.instance.empty()) return "■ Instance name is empty";
  return {};
}

bool DigitalPlaceModel::can_place() const { return field_error().empty() && refusal_.empty(); }

ServiceResult DigitalPlaceModel::place() {
  if (!can_place()) return {false, {}};
  PlacementResult r = service_.place(request_);
  if (r.result.ok) return r.result;
  const auto refused = std::find_if(r.result.findings.begin(), r.result.findings.end(),
                                    [](const Finding& f) { return f.severity == Severity::error; });
  refusal_ = refused == r.result.findings.end() ? std::string{"■ placement refused"} : finding_line(*refused);
  for (auto& [x, y] : r.nearest) nearest_.push_back({"Use (" + x + ", " + y + ")", x, y});
  return r.result;
}

bool DigitalPlaceModel::use_nearest(std::size_t index) {
  if (index >= nearest_.size()) return false;
  const NearestButton b = nearest_[index];
  request_.x_um = b.x;
  request_.y_um = b.y;
  clear_refusal();
  return true;
}

void DigitalPlaceModel::clear_refusal() {
  refusal_.clear();
  nearest_.clear();
}

}  // namespace hefesto::shell::digital
