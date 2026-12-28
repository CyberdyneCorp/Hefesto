// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The EM rule-file reader (capability reliability-em-rules, "EM rule file in
// the PDK store" and "Rule file validation"; design D5): nlohmann/json
// under the limits of Q-RELIABILITY-22, the structural checks in the order
// the spec lists them (REL-EMR-001, -002 for the whole file, then -003,
// -004, -005 over every rule, then -007). Unknown members are refused
// (REL-EMR-002). The checks that need the technology (-006, -008, -009)
// are in resolve.cpp.
//
// Owner: RULES.

#include <cmath>
#include <initializer_list>
#include <string>

#include <nlohmann/json.hpp>

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/rules/rules.hpp"

namespace hefesto::reliability {

namespace {

using json = nlohmann::json;

/// A structural problem: the message of REL-EMR-002 (or another code).
struct Problem {
  std::string_view code;
  std::string text;
};

using Check = std::optional<Problem>;

Problem schema_problem(std::string text) {
  return Problem{codes::kRuleSchema, std::move(text)};
}

Check only_members(const json& object, std::initializer_list<std::string_view> allowed, std::string_view where) {
  for (const auto& item : object.items()) {
    bool known = false;
    for (const std::string_view name : allowed) {
      known = known || item.key() == name;
    }
    if (!known) {
      return schema_problem("unknown member \"" + item.key() + "\" in " + std::string{where});
    }
  }
  return std::nullopt;
}

template <typename Enum>
struct EnumName {
  std::string_view name;
  Enum value;
};

template <typename Enum>
Check read_enum(const json& object, std::string_view key, std::initializer_list<EnumName<Enum>> names, Enum& out,
                std::string_view where) {
  const auto it = object.find(key);
  if (it == object.end() || !it->is_string()) {
    return schema_problem(std::string{where} + ": \"" + std::string{key} + "\" is missing or not a string");
  }
  const std::string& text = it->get_ref<const std::string&>();
  for (const auto& n : names) {
    if (text == n.name) {
      out = n.value;
      return std::nullopt;
    }
  }
  return schema_problem(std::string{where} + ": unknown " + std::string{key} + " \"" + text + "\"");
}

Check read_string(const json& object, std::string_view key, std::string& out, bool required, std::string_view where) {
  const auto it = object.find(key);
  if (it == object.end()) {
    return required ? Check{schema_problem(std::string{where} + ": \"" + std::string{key} + "\" is missing")}
                    : std::nullopt;
  }
  if (!it->is_string()) {
    return schema_problem(std::string{where} + ": \"" + std::string{key} + "\" is not a string");
  }
  out = it->get<std::string>();
  return std::nullopt;
}

Check read_number(const json& object, std::string_view key, std::optional<double>& out, std::string_view where) {
  const auto it = object.find(key);
  if (it == object.end()) {
    return std::nullopt;
  }
  if (!it->is_number()) {
    return schema_problem(std::string{where} + ": \"" + std::string{key} + "\" is not a number");
  }
  out = it->get<double>();
  return std::nullopt;
}

Check read_flag(const json& object, std::string_view key, bool& out, std::string_view where) {
  const auto it = object.find(key);
  if (it == object.end()) {
    return std::nullopt;
  }
  if (!it->is_boolean()) {
    return schema_problem(std::string{where} + ": \"" + std::string{key} + "\" is not a boolean");
  }
  out = it->get<bool>();
  return std::nullopt;
}

Check first_of(std::initializer_list<Check> checks) {
  for (const Check& c : checks) {
    if (c) {
      return c;
    }
  }
  return std::nullopt;
}

Check read_source(const json& doc, RuleSource& out) {
  const auto it = doc.find("source");
  if (it == doc.end() || !it->is_object()) {
    return schema_problem("\"source\" is missing or not an object");
  }
  const json& s = *it;
  return first_of({only_members(s, {"document", "revision", "section", "url", "commit"}, "source"),
                   read_string(s, "document", out.document, true, "source"),
                   read_string(s, "revision", out.revision, false, "source"),
                   read_string(s, "section", out.section, false, "source"),
                   read_string(s, "url", out.url, false, "source"),
                   read_string(s, "commit", out.commit, false, "source")});
}

Check read_basis(const json& doc, RuleBasis& out) {
  const auto it = doc.find("basis");
  if (it == doc.end()) {
    return std::nullopt;
  }
  if (!it->is_object()) {
    return schema_problem("\"basis\" is not an object");
  }
  const json& b = *it;
  return first_of({only_members(b, {"lifetimeHours", "failureFraction", "temperatureC"}, "basis"),
                   read_number(b, "lifetimeHours", out.lifetime_hours, "basis"),
                   read_number(b, "failureFraction", out.failure_fraction, "basis"),
                   read_number(b, "temperatureC", out.temperature_c, "basis")});
}

Check read_types(const json& rule, std::vector<std::string>& out, std::string_view where) {
  const auto it = rule.find("types");
  if (it == rule.end() || !it->is_array() || it->empty()) {
    return schema_problem(std::string{where} + ": \"types\" is missing, empty or not an array");
  }
  for (const json& t : *it) {
    if (!t.is_string()) {
      return schema_problem(std::string{where} + ": a type name is not a string");
    }
    out.push_back(t.get<std::string>());
  }
  return std::nullopt;
}

Check read_point(const json& p, std::vector<TempPoint>& out, std::string_view where) {
  if (!p.is_object()) {
    return schema_problem(std::string{where} + ": a limit point is not an object");
  }
  std::optional<double> t;
  std::optional<double> v;
  if (Check c = first_of({only_members(p, {"tC", "value"}, where), read_number(p, "tC", t, where),
                          read_number(p, "value", v, where)})) {
    return c;
  }
  if (!t || !v) {
    return schema_problem(std::string{where} + ": a limit point needs \"tC\" and \"value\"");
  }
  out.push_back(TempPoint{*t, *v});
  return std::nullopt;
}

Check read_limit(const json& rule, Rule& out, std::string_view where) {
  const auto it = rule.find("limit");
  if (it == rule.end() || !it->is_object()) {
    return schema_problem(std::string{where} + ": \"limit\" is missing or not an object");
  }
  const json& l = *it;
  if (Check c = first_of({only_members(l, {"type", "values"}, where),
                          read_enum<LimitType>(l, "type",
                                               {{"perWidth", LimitType::per_width},
                                                {"perArea", LimitType::per_area},
                                                {"perCut", LimitType::per_cut},
                                                {"absolute", LimitType::absolute}},
                                               out.limit_type, where)})) {
    return c;
  }
  const auto values = l.find("values");
  if (values == l.end() || !values->is_array()) {
    return schema_problem(std::string{where} + ": \"limit.values\" is missing or not an array");
  }
  for (const json& p : *values) {
    if (Check c = read_point(p, out.values, where)) {
      return c;
    }
  }
  return std::nullopt;
}

Check read_width(const json& rule, Rule& out, std::string_view where) {
  const auto it = rule.find("width");
  if (it == rule.end()) {
    return std::nullopt;
  }
  if (!it->is_object()) {
    return schema_problem(std::string{where} + ": \"width\" is not an object");
  }
  const json& w = *it;
  std::optional<double> min;
  std::optional<double> max;
  if (Check c = first_of({only_members(w, {"min", "minInclusive", "max", "maxInclusive"}, where),
                          read_number(w, "min", min, where), read_number(w, "max", max, where),
                          read_flag(w, "minInclusive", out.width.min_inclusive, where),
                          read_flag(w, "maxInclusive", out.width.max_inclusive, where)})) {
    return c;
  }
  out.width.min = min.value_or(0.0);
  out.width.max = max.value_or(std::numeric_limits<double>::infinity());
  return std::nullopt;
}

Check read_rule_fields(const json& r, Rule& out, std::string_view where) {
  return first_of(
      {only_members(r, {"id", "types", "kind", "metric", "direction", "limit", "width", "widthAdjust", "thickness",
                        "note"},
                    where),
       read_string(r, "id", out.id, true, where), read_types(r, out.types, where),
       read_enum<Kind>(r, "kind", {{"wire", Kind::wire}, {"via", Kind::via}, {"contact", Kind::contact}}, out.kind,
                       where),
       read_enum<Metric>(r, "metric",
                         {{"avg", Metric::avg},
                          {"absavg", Metric::absavg},
                          {"rms", Metric::rms},
                          {"peak", Metric::peak},
                          {"peakdir", Metric::peakdir}},
                         out.metric, where),
       read_enum<Direction>(r, "direction", {{"uni", Direction::uni}, {"bi", Direction::bi}, {"any", Direction::any}},
                            out.direction, where),
       read_limit(r, out, where), read_width(r, out, where), read_string(r, "note", out.note, false, where)});
}

Check read_rule(const json& r, std::size_t index, Rule& out) {
  const std::string where = "rule " + std::to_string(index + 1);
  if (!r.is_object()) {
    return schema_problem(where + " is not an object");
  }
  if (Check c = read_rule_fields(r, out, where)) {
    return c;
  }
  std::optional<double> adjust;
  if (Check c = first_of({read_number(r, "widthAdjust", adjust, where), read_number(r, "thickness", out.thickness, where)})) {
    return c;
  }
  out.width_adjust = adjust.value_or(0.0);
  const bool wire_only = r.contains("width") || r.contains("widthAdjust");
  if (wire_only && out.kind != Kind::wire) {
    return schema_problem(where + " (" + out.id + "): \"width\" and \"widthAdjust\" apply to wire rules only");
  }
  return std::nullopt;
}

Check read_header(const json& doc, RuleFile& out) {
  const auto schema = doc.find("schema");
  if (schema == doc.end() || !schema->is_number_integer() || schema->get<long long>() != 1) {
    return Problem{codes::kRuleMalformed, "unsupported or missing \"schema\" (expected 1)"};
  }
  return first_of({only_members(doc, {"schema", "pdk", "status", "source", "basis", "rules"}, "the file"),
                   read_string(doc, "pdk", out.pdk, true, "the file"),
                   read_enum<RuleStatus>(doc, "status",
                                         {{"published", RuleStatus::published},
                                          {"user", RuleStatus::user},
                                          {"unavailable", RuleStatus::unavailable}},
                                         out.status, "the file"),
                   read_source(doc, out.source), read_basis(doc, out.basis)});
}

Check read_rules(const json& doc, RuleFile& out, const Limits& limits) {
  const auto rules = doc.find("rules");
  if (rules == doc.end() || !rules->is_array()) {
    return schema_problem("\"rules\" is missing or not an array");
  }
  if (rules->size() > limits.rule_count) {
    return Problem{codes::kLimitRuleFile, "EM rule file has " + std::to_string(rules->size()) +
                                              " rules; the limit is " + std::to_string(limits.rule_count) + " rules"};
  }
  for (std::size_t i = 0; i < rules->size(); ++i) {
    Rule rule;
    if (Check c = read_rule((*rules)[i], i, rule)) {
      return c;
    }
    out.rules.push_back(std::move(rule));
  }
  return std::nullopt;
}

Check check_values(const Rule& r) {
  if (r.values.empty()) {
    return Problem{codes::kRuleValue, "rule " + r.id + " has no limit values"};
  }
  for (const TempPoint& p : r.values) {
    if (!std::isfinite(p.value) || p.value <= 0.0 || !std::isfinite(p.t_c)) {
      return Problem{codes::kRuleValue, "rule " + r.id + " has a limit value that is not finite and positive"};
    }
  }
  return std::nullopt;
}

Check check_order(const Rule& r) {
  for (std::size_t i = 1; i < r.values.size(); ++i) {
    if (!(r.values[i].t_c > r.values[i - 1].t_c)) {
      return Problem{codes::kRuleTempOrder, "rule " + r.id + ": the tC values are not strictly ascending"};
    }
  }
  return std::nullopt;
}

Check check_thickness(const Rule& r) {
  const bool bad = !r.thickness || !std::isfinite(*r.thickness) || *r.thickness <= 0.0;
  if (r.limit_type == LimitType::per_area && bad) {
    return Problem{codes::kRuleThickness, "perArea rule " + r.id + " has no positive thickness"};
  }
  return std::nullopt;
}

/// REL-EMR-003, -004, -005 in that order over every rule, then -007.
Check check_rules(const RuleFile& file) {
  for (auto* check : {&check_values, &check_order, &check_thickness}) {
    for (const Rule& r : file.rules) {
      if (Check c = check(r)) {
        return c;
      }
    }
  }
  if (file.status == RuleStatus::unavailable && !file.rules.empty()) {
    return Problem{codes::kRuleUnavailable, "status is \"unavailable\" but the file lists rules"};
  }
  return std::nullopt;
}

diag::Diagnostic rejected(std::string_view name, const Problem& p) {
  return diag::make_native(p.code, "EM rule file " + std::string{name} + " rejected: " + p.text);
}

}  // namespace

diag::Outcome<RuleFile> parse_rule_file(std::string_view text, std::string_view name, const Limits& limits) {
  if (text.size() > limits.rule_file_bytes) {
    return rejected(name, Problem{codes::kLimitRuleFile, "the file is larger than the limit of " +
                                                             std::to_string(limits.rule_file_bytes) + " bytes"});
  }
  const json doc = json::parse(text, nullptr, false);
  if (doc.is_discarded() || !doc.is_object()) {
    return rejected(name, Problem{codes::kRuleMalformed, "malformed JSON or not an object"});
  }
  RuleFile file;
  if (Check c = read_header(doc, file)) {
    return rejected(name, *c);
  }
  if (Check c = read_rules(doc, file, limits)) {
    return rejected(name, *c);
  }
  if (Check c = check_rules(file)) {
    return rejected(name, *c);
  }
  return file;
}

}  // namespace hefesto::reliability
