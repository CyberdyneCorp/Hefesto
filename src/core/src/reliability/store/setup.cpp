// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The reliability setup file `reliability/setup/<cell>.json`
// (capability reliability-ir-drop, "Reliability run storage";
// Q-RELIABILITY-19): REL-LIMIT-004, REL-STORE-001. Unknown members are
// refused, as in the other reliability inputs.
//
// Schema: { "supplies": [ { "net", "polarity"?, "volts"?, "budgetV"?,
// "sources"?: [ { "x", "y", "layer", "seriesOhms"? } ] } ],
// "decaps"?: { "<node>": F }, "window"?: [t1, t2], "method"?: "be"|"trap",
// "emTemperatureC"? }.
//
// Owner: IR (store).

#include <algorithm>
#include <initializer_list>
#include <string>
#include <utility>

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/store/store.hpp"

namespace hefesto::reliability {

namespace {

using json = nlohmann::json;
using Problem = std::optional<std::string>;

Problem unknown_member(const json& object, std::initializer_list<std::string_view> allowed, const std::string& where) {
  for (const auto& [key, value] : object.items()) {
    if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
      return where + ": unknown member \"" + key + "\"";
    }
  }
  return std::nullopt;
}

Problem number(const json& object, const char* key, std::optional<double>& out, const std::string& where) {
  const auto it = object.find(key);
  if (it == object.end()) {
    return std::nullopt;
  }
  if (!it->is_number()) {
    return where + ": \"" + key + "\" is not a number";
  }
  out = it->get<double>();
  return std::nullopt;
}

Problem read_source(const json& s, SetupSource& out, const std::string& where) {
  if (!s.is_object()) {
    return where + " is not an object";
  }
  if (auto bad = unknown_member(s, {"x", "y", "layer", "seriesOhms"}, where)) {
    return bad;
  }
  std::optional<double> x;
  std::optional<double> y;
  std::optional<double> rs;
  for (const auto& [key, slot] : {std::pair{"x", &x}, std::pair{"y", &y}, std::pair{"seriesOhms", &rs}}) {
    if (auto bad = number(s, key, *slot, where)) {
      return bad;
    }
  }
  const auto layer = s.find("layer");
  if (!x || !y || layer == s.end() || !layer->is_string()) {
    return where + ": \"x\", \"y\" and \"layer\" are required";
  }
  if (rs && *rs < 0.0) {
    return where + ": \"seriesOhms\" is negative";
  }
  out = SetupSource{*x, *y, layer->get<std::string>(), rs.value_or(0.0)};
  return std::nullopt;
}

Problem read_polarity(const json& s, SetupSupply& out, const std::string& where) {
  const auto it = s.find("polarity");
  if (it == s.end()) {
    return std::nullopt;
  }
  if (!it->is_string() || (*it != "power" && *it != "ground")) {
    return where + ": \"polarity\" must be \"power\" or \"ground\"";
  }
  out.polarity = it->get<std::string>();
  return std::nullopt;
}

Problem read_sources(const json& s, SetupSupply& out, const std::string& where) {
  const auto it = s.find("sources");
  if (it == s.end()) {
    return std::nullopt;
  }
  if (!it->is_array()) {
    return where + ": \"sources\" is not an array";
  }
  for (const json& src : *it) {
    out.sources.emplace_back();
    if (auto bad = read_source(src, out.sources.back(), where + " source")) {
      return bad;
    }
  }
  return std::nullopt;
}

Problem read_supply(const json& s, SetupSupply& out) {
  if (!s.is_object() || !s.contains("net") || !s["net"].is_string()) {
    return std::string{"a supply has no \"net\""};
  }
  out.net = s["net"].get<std::string>();
  const std::string where = "supply " + out.net;
  if (auto bad = unknown_member(s, {"net", "polarity", "volts", "budgetV", "sources"}, where)) {
    return bad;
  }
  if (auto bad = number(s, "volts", out.volts, where)) {
    return bad;
  }
  if (auto bad = number(s, "budgetV", out.budget_v, where)) {
    return bad;
  }
  if (auto bad = read_polarity(s, out, where)) {
    return bad;
  }
  return read_sources(s, out, where);
}

Problem read_supplies(const json& doc, SetupFile& out) {
  const auto it = doc.find("supplies");
  if (it == doc.end()) {
    return std::nullopt;
  }
  if (!it->is_array()) {
    return std::string{"\"supplies\" is not an array"};
  }
  for (const json& s : *it) {
    out.supplies.emplace_back();
    if (auto bad = read_supply(s, out.supplies.back())) {
      return bad;
    }
  }
  return std::nullopt;
}

Problem read_decaps(const json& doc, SetupFile& out) {
  const auto it = doc.find("decaps");
  if (it == doc.end()) {
    return std::nullopt;
  }
  if (!it->is_object()) {
    return std::string{"\"decaps\" is not an object"};
  }
  for (const auto& [node, value] : it->items()) {
    if (!value.is_number() || value.get<double>() < 0.0) {
      return "decap of " + node + " is not a non-negative number";
    }
    out.decaps[node] = value.get<double>();
  }
  return std::nullopt;
}

Problem read_window(const json& doc, SetupFile& out) {
  const auto it = doc.find("window");
  if (it == doc.end()) {
    return std::nullopt;
  }
  if (!it->is_array() || it->size() != 2 || !(*it)[0].is_number() || !(*it)[1].is_number()) {
    return std::string{"\"window\" must be [t1, t2]"};
  }
  out.t1 = (*it)[0].get<double>();
  out.t2 = (*it)[1].get<double>();
  return std::nullopt;
}

Problem read_method(const json& doc, SetupFile& out) {
  const auto it = doc.find("method");
  if (it == doc.end()) {
    return std::nullopt;
  }
  if (!it->is_string() || (*it != "be" && *it != "trap")) {
    return std::string{"\"method\" must be \"be\" or \"trap\""};
  }
  out.method = it->get<std::string>();
  return std::nullopt;
}

Problem read_document(const json& doc, SetupFile& out) {
  if (!doc.is_object()) {
    return std::string{"the document is not an object"};
  }
  if (auto bad = unknown_member(doc, {"supplies", "decaps", "window", "method", "emTemperatureC"}, "the document")) {
    return bad;
  }
  for (Problem bad : {read_supplies(doc, out), read_decaps(doc, out), read_window(doc, out), read_method(doc, out),
                      number(doc, "emTemperatureC", out.em_temp_c, "the document")}) {
    if (bad) {
      return bad;
    }
  }
  return std::nullopt;
}

json supply_json(const SetupSupply& s) {
  json j{{"net", s.net}};
  if (s.polarity) {
    j["polarity"] = *s.polarity;
  }
  if (s.volts) {
    j["volts"] = *s.volts;
  }
  if (s.budget_v) {
    j["budgetV"] = *s.budget_v;
  }
  if (!s.sources.empty()) {
    j["sources"] = json::array();
    for (const SetupSource& src : s.sources) {
      j["sources"].push_back(json{{"x", src.x_um}, {"y", src.y_um}, {"layer", src.layer}, {"seriesOhms", src.series_ohms}});
    }
  }
  return j;
}

}  // namespace

platform::Path setup_path(std::string_view cell) {
  return platform::Path{"reliability"} / "setup" / (escape_cell(cell) + ".json");
}

diag::Outcome<SetupFile> parse_setup(std::string_view text, const Limits& limits) {
  if (text.size() > limits.setup_file_bytes) {
    return diag::make_native(codes::kLimitSetupFile, "reliability setup file: " + std::to_string(text.size()) +
                                                         " bytes is above the limit of " +
                                                         std::to_string(limits.setup_file_bytes) + " bytes");
  }
  const json doc = json::parse(text, nullptr, false);
  if (doc.is_discarded()) {
    return diag::make_native(codes::kStoreSetup, "reliability setup file: not valid JSON");
  }
  SetupFile out;
  if (auto bad = read_document(doc, out)) {
    return diag::make_native(codes::kStoreSetup, "reliability setup file: " + *bad);
  }
  return out;
}

std::string render_setup(const SetupFile& setup) {
  json doc = json::object();
  if (!setup.supplies.empty()) {
    doc["supplies"] = json::array();
    for (const SetupSupply& s : setup.supplies) {
      doc["supplies"].push_back(supply_json(s));
    }
  }
  if (!setup.decaps.empty()) {
    doc["decaps"] = setup.decaps;
  }
  if (setup.t1 && setup.t2) {
    doc["window"] = json::array({*setup.t1, *setup.t2});
  }
  if (setup.method) {
    doc["method"] = *setup.method;
  }
  if (setup.em_temp_c) {
    doc["emTemperatureC"] = *setup.em_temp_c;
  }
  return doc.dump(2) + "\n";
}

}  // namespace hefesto::reliability
