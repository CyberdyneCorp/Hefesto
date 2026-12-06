// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// lvs.netgen.json of a run's Netgen.LVS step (digital-flow-results "LVS
// report"; lvs-reports "JSON file"). The M9 lvs-reports module writes this
// format but publishes no reader yet, so this reader takes what the result
// browser lists: per pair the cell names, net counts, unmatched nets
// (`badnets`), unmatched instances (`badelements`) and pins present in one
// circuit only. Size and depth limits of Q-DIGITAL-78 (DIGITAL-RESULT-018).
//
// Owner: RESULTS.

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "digital/reports/text_util.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/reports/reports.hpp"

namespace hefesto::digital::reports {

namespace {

using Json = nlohmann::json;

constexpr std::string_view kWhat = "lvs.netgen.json";

std::size_t json_depth(std::string_view text) noexcept {
  std::size_t depth = 0;
  std::size_t deepest = 0;
  bool in_string = false;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (in_string) {
      i += c == '\\' ? 1 : 0;
      in_string = c != '"';
    } else if (c == '"') {
      in_string = true;
    } else if (c == '{' || c == '[') {
      deepest = std::max(deepest, ++depth);
    } else if ((c == '}' || c == ']') && depth > 0) {
      --depth;
    }
  }
  return deepest;
}

bool is_placeholder(const std::string& name) {
  return name == "(no matching net)" || name == "(no matching instance)" || name.empty();
}

// Every `[<name>, [...]]` entry below `node` (badnets / badelements fragments).
void collect_names(const Json& node, std::vector<std::string>& out) {
  if (!node.is_array()) {
    return;
  }
  if (node.size() == 2 && node[0].is_string() && node[1].is_array()) {
    const auto name = node[0].get<std::string>();
    if (!is_placeholder(name)) {
      out.push_back(name);
    }
    return;
  }
  for (const Json& child : node) {
    collect_names(child, out);
  }
}

std::vector<std::string> strings_of(const Json& node) {
  std::vector<std::string> out;
  if (node.is_array()) {
    for (const Json& item : node) {
      if (item.is_string()) {
        out.push_back(item.get<std::string>());
      }
    }
  }
  return out;
}

std::int64_t integer_at(const Json& node, std::size_t index) {
  return node.is_array() && node.size() > index && node[index].is_number_integer() ? node[index].get<std::int64_t>()
                                                                                    : 0;
}

std::vector<std::string> pin_differences(const Json& pins) {
  if (!pins.is_array() || pins.size() != 2) {
    return {};
  }
  const auto one = strings_of(pins[0]);
  const auto two = strings_of(pins[1]);
  const std::set<std::string> a(one.begin(), one.end());
  const std::set<std::string> b(two.begin(), two.end());
  std::vector<std::string> out;
  std::set_symmetric_difference(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(out));
  return out;
}

LvsPair read_pair(const Json& object) {
  LvsPair pair;
  const auto names = strings_of(object.value("name", Json::array()));
  pair.cell1 = names.empty() ? std::string{} : names[0];
  pair.cell2 = names.size() < 2 ? std::string{} : names[1];
  const Json nets = object.value("nets", Json::array());
  pair.nets1 = integer_at(nets, 0);
  pair.nets2 = integer_at(nets, 1);
  collect_names(object.value("badnets", Json::array()), pair.unmatched_nets);
  collect_names(object.value("badelements", Json::array()), pair.unmatched_instances);
  pair.pin_differences = pin_differences(object.value("pins", Json::array()));
  return pair;
}

void add_violations(const LvsPair& pair, std::vector<Violation>& out) {
  const std::string cell = pair.cell1.empty() ? pair.cell2 : pair.cell1;
  for (const std::string& net : pair.unmatched_nets) {
    Violation v;
    v.category = "unmatched net";
    v.cell = cell;
    v.net = net;
    v.description = "net " + net + " is unmatched";
    out.push_back(std::move(v));
  }
  for (const std::string& instance : pair.unmatched_instances) {
    Violation v;
    v.category = "unmatched device";
    v.cell = cell;
    v.description = "instance " + instance + " is unmatched";
    out.push_back(std::move(v));
  }
  for (const std::string& pin : pair.pin_differences) {
    Violation v;
    v.category = "pin mismatch";
    v.cell = cell;
    v.net = pin;
    v.description = "pin " + pin + " is in one circuit only";
    out.push_back(std::move(v));
  }
}

}  // namespace

Report read_lvs_report(std::string_view text, const ResultLimits& limits) {
  Report report;
  report.kind = ReportKind::lvs;
  if (text.size() > limits.netgen_json_bytes) {
    report.truncated = true;
    report.diagnostics.push_back(detail::limit_reached(kWhat, "bytes", limits.netgen_json_bytes));
    return report;
  }
  if (const std::size_t depth = json_depth(text); depth > limits.netgen_json_depth) {
    report.truncated = true;
    report.diagnostics.push_back(detail::limit_reached(kWhat, "nesting depth", limits.netgen_json_depth));
    return report;
  }
  const Json json = Json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (json.is_discarded() || !json.is_array()) {
    report.diagnostics.push_back(diag::make(codes::kMalformedReport, std::string{kWhat} + ": not a JSON array."));
    return report;
  }
  for (const Json& object : json) {
    if (!object.is_object() || !object.contains("name")) {
      continue;  // the per-cell pin objects netgen writes before the pairs
    }
    report.lvs_pairs.push_back(read_pair(object));
    add_violations(report.lvs_pairs.back(), report.violations);
  }
  if (!report.lvs_pairs.empty()) {
    report.cell = report.lvs_pairs.back().cell1;
  }
  return report;
}

}  // namespace hefesto::digital::reports
