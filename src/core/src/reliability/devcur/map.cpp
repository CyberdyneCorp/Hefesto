// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Device-current maps (capability reliability-ir-drop, "Load current
// sources", Q-RELIABILITY-15; design D8): nlohmann/json under the 1 MiB
// limit of "Reliability input limits" (REL-LIMIT-002), schema checks
// (REL-DEVCUR-001), lookup by model and vector-name expansion.
//
// Owner: DEVCUR.

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <set>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/devcur/devcur.hpp"

namespace hefesto::reliability {

namespace {

using json = nlohmann::json;

diag::Diagnostic malformed(const std::string& text) {
  return diag::make_native(codes::kDevcurMalformed, "device-current map: " + text);
}

std::optional<std::string> unknown_member(const json& object, std::initializer_list<std::string_view> allowed,
                                          const std::string& where) {
  for (const auto& [key, value] : object.items()) {
    if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
      return where + ": unknown member \"" + key + "\"";
    }
  }
  return std::nullopt;
}

std::optional<std::string> read_terminal(const std::string& where, const json& t, TerminalVector& out) {
  if (!t.is_object()) {
    return where + " is not an object";
  }
  if (auto bad = unknown_member(t, {"vector", "sign"}, where)) {
    return bad;
  }
  const auto vector = t.find("vector");
  if (vector == t.end() || !vector->is_string() || vector->get_ref<const std::string&>().empty()) {
    return where + ": \"vector\" is missing or not a non-empty string";
  }
  out.vector = vector->get<std::string>();
  const auto sign = t.find("sign");
  if (sign == t.end()) {
    return std::nullopt;  // `into` by default
  }
  if (!sign->is_string() || (*sign != "into" && *sign != "out")) {
    return where + ": \"sign\" must be \"into\" or \"out\"";
  }
  out.sign = *sign == "into" ? 1.0 : -1.0;
  return std::nullopt;
}

std::optional<std::string> read_entry(const std::string& model, const json& e, DeviceCurrentEntry& out) {
  const std::string where = "device \"" + model + "\"";
  if (!e.is_object()) {
    return where + " is not an object";
  }
  if (auto bad = unknown_member(e, {"element", "terminals"}, where)) {
    return bad;
  }
  const auto element = e.find("element");
  if (element != e.end()) {
    if (!element->is_string()) {
      return where + ": \"element\" is not a string";
    }
    out.element = element->get<std::string>();
  }
  const auto terminals = e.find("terminals");
  if (terminals == e.end() || !terminals->is_object() || terminals->empty()) {
    return where + ": \"terminals\" is missing or empty";
  }
  for (const auto& [name, t] : terminals->items()) {
    if (auto bad = read_terminal(where + " terminal \"" + name + "\"", t, out.terminals[name])) {
      return bad;
    }
  }
  return std::nullopt;
}

std::optional<std::string> read_header(const json& doc, DeviceCurrentMap& out) {
  if (!doc.is_object()) {
    return std::string{"the document is not an object"};
  }
  if (auto bad = unknown_member(doc, {"schema", "pdk", "devices"}, "the document")) {
    return bad;
  }
  const auto schema = doc.find("schema");
  if (schema == doc.end() || !schema->is_number_integer() || schema->get<int>() != 1) {
    return std::string{"\"schema\" must be 1"};
  }
  const auto pdk = doc.find("pdk");
  if (pdk != doc.end()) {
    if (!pdk->is_string()) {
      return std::string{"\"pdk\" is not a string"};
    }
    out.pdk = pdk->get<std::string>();
  }
  return std::nullopt;
}

std::string lower(std::string_view text) {
  std::string out{text};
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

void replace_all(std::string& text, std::string_view from, std::string_view to) {
  for (std::size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
    text.replace(at, from.size(), to);
  }
}

}  // namespace

const DeviceCurrentEntry* DeviceCurrentMap::find(std::string_view model) const {
  const auto it = devices.find(model);
  return it == devices.end() ? nullptr : &it->second;
}

diag::Outcome<DeviceCurrentMap> parse_device_current_map(std::string_view text, const Limits& limits) {
  if (text.size() > limits.device_map_bytes) {
    return diag::make_native(codes::kLimitDeviceMap, "device-current map: " + std::to_string(text.size()) +
                                                         " bytes is above the limit of " +
                                                         std::to_string(limits.device_map_bytes) + " bytes");
  }
  const json doc = json::parse(text, nullptr, false);
  if (doc.is_discarded()) {
    return malformed("not valid JSON");
  }
  DeviceCurrentMap out;
  if (auto bad = read_header(doc, out)) {
    return malformed(*bad);
  }
  const auto devices = doc.find("devices");
  if (devices == doc.end() || !devices->is_object()) {
    return malformed("\"devices\" is missing or not an object");
  }
  for (const auto& [model, entry] : devices->items()) {
    if (auto bad = read_entry(model, entry, out.devices[model])) {
      return malformed(*bad);
    }
  }
  return out;
}

std::optional<std::string> terminal_vector(const DeviceCurrentEntry& entry, std::string_view terminal,
                                           std::string_view instance) {
  const auto it = entry.terminals.find(terminal);
  if (it == entry.terminals.end()) {
    return std::nullopt;
  }
  std::string name = it->second.vector;
  replace_all(name, "{inst}", lower(instance));
  replace_all(name, "{element}", lower(entry.element));
  return lower(name);
}

std::vector<std::string> saved_current_vectors(const DeviceCurrentMap& map, const std::vector<DeviceInstance>& devices) {
  std::set<std::string> names;
  for (const DeviceInstance& d : devices) {
    const DeviceCurrentEntry* entry = map.find(d.model);
    if (entry == nullptr) {
      continue;
    }
    for (const auto& [terminal, vector] : entry->terminals) {
      if (auto name = terminal_vector(*entry, terminal, d.name)) {
        names.insert(std::move(*name));
      }
    }
  }
  return {names.begin(), names.end()};
}

}  // namespace hefesto::reliability
