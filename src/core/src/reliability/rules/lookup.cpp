// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "Limit lookup" and "Temperature dependence" (capability
// reliability-em-rules; design D5), the `emrules show` line format of
// "Rule file authoring and inspection", and the enum names.
//
// Owner: RULES.

#include <array>
#include <charconv>
#include <cmath>
#include <string>

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/rules/rules.hpp"

namespace hefesto::reliability {

std::string_view to_string(Kind kind) noexcept {
  constexpr std::array<std::string_view, 3> kNames{"wire", "via", "contact"};
  return kNames[static_cast<std::size_t>(kind)];
}

std::string_view to_string(Metric metric) noexcept {
  constexpr std::array<std::string_view, 5> kNames{"avg", "absavg", "rms", "peak", "peakdir"};
  return kNames[static_cast<std::size_t>(metric)];
}

std::string_view to_string(Direction direction) noexcept {
  constexpr std::array<std::string_view, 3> kNames{"uni", "bi", "any"};
  return kNames[static_cast<std::size_t>(direction)];
}

std::string_view to_string(LimitType type) noexcept {
  constexpr std::array<std::string_view, 4> kNames{"perWidth", "perArea", "perCut", "absolute"};
  return kNames[static_cast<std::size_t>(type)];
}

std::string_view to_string(RuleStatus status) noexcept {
  constexpr std::array<std::string_view, 3> kNames{"published", "user", "unavailable"};
  return kNames[static_cast<std::size_t>(status)];
}

bool WidthRange::contains(double w) const noexcept {
  const bool above_min = min_inclusive ? w >= min : w > min;
  const bool below_max = max_inclusive ? w <= max : w < max;
  return above_min && below_max;
}

std::optional<double> limit_at(const std::vector<TempPoint>& points, double temp_c) noexcept {
  if (points.empty() || temp_c > points.back().t_c) {
    return std::nullopt;
  }
  if (temp_c <= points.front().t_c) {
    return points.front().value;
  }
  std::size_t i = 0;
  while (points[i + 1].t_c < temp_c) {
    ++i;
  }
  const TempPoint& a = points[i];
  const TempPoint& b = points[i + 1];
  if (temp_c == b.t_c) {
    return b.value;
  }
  // Linear in ln v against 1/T in kelvin (exact for Black's equation).
  const double x = 1.0 / (temp_c + 273.15);
  const double xa = 1.0 / (a.t_c + 273.15);
  const double xb = 1.0 / (b.t_c + 273.15);
  const double la = std::log(a.value);
  return std::exp(la + (std::log(b.value) - la) * (x - xa) / (xb - xa));
}

namespace {

std::string shortest(double v) {
  std::array<char, 64> buffer{};
  const auto [end, ec] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), v);
  return ec == std::errc{} ? std::string(buffer.data(), end) : std::string{"nan"};
}

/// "Limit lookup" step 2: the direction preference levels.
std::vector<Direction> preference(Direction d) {
  if (d == Direction::bi) {
    return {Direction::bi, Direction::any, Direction::uni};
  }
  return {Direction::uni, Direction::any};
}

double current_limit(const Rule& rule, double value, double effective_width) {
  switch (rule.limit_type) {
    case LimitType::per_width:
      return value * effective_width;
    case LimitType::per_area:
      return value * effective_width * rule.thickness.value_or(0.0);
    case LimitType::per_cut:
    case LimitType::absolute:
      break;
  }
  return value;
}

LimitResult unchecked(Unchecked why, const Rule* rule = nullptr) {
  LimitResult r;
  r.unchecked = why;
  if (rule != nullptr) {
    r.rule_id = rule->id;
    r.type = rule->limit_type;
  }
  return r;
}

}  // namespace

tech::TileType RuleSet::rule_type(tech::TileType type) const {
  if (by_type_.contains(type)) {
    return type;
  }
  const auto parent = parents_.find(type);
  return parent == parents_.end() ? type : parent->second;
}

std::vector<const Rule*> RuleSet::candidates(tech::TileType type, const LimitQuery& query) const {
  const auto it = by_type_.find(rule_type(type));
  if (it == by_type_.end()) {
    return {};
  }
  // Step 2: the first direction level with candidates; step 3: the width.
  std::vector<const Rule*> level;
  for (const Direction d : preference(query.direction)) {
    for (const std::size_t index : it->second) {
      const Rule& r = file_.rules[index];
      if (r.kind == query.kind && r.metric == query.metric && r.direction == d) {
        level.push_back(&r);
      }
    }
    if (!level.empty()) {
      break;
    }
  }
  std::erase_if(level, [&](const Rule* r) {
    return r->kind == Kind::wire && !(query.width_um && r->width.contains(*query.width_um));
  });
  return level;
}

LimitResult RuleSet::lookup(const LimitQuery& query, diag::DiagnosticSink& sink) const {
  if (!has_rules()) {
    return unchecked(Unchecked::no_rules);
  }
  const std::vector<const Rule*> found = candidates(query.type, query);
  if (found.empty()) {
    return unchecked(Unchecked::no_rule);
  }
  const Rule& rule = *found.front();
  const double temp = query.temp_c.value_or(file_.basis.temperature_c.value_or(rule.values.back().t_c));
  const std::optional<double> value = limit_at(rule.values, temp);
  if (!value) {
    const auto index = static_cast<std::size_t>(&rule - file_.rules.data());
    if (warned_above_.insert(index).second) {
      sink.emit(diag::make_native(codes::kRuleAboveTable,
                                  "EM rule " + rule.id + " has no limit above its tabulated range (" +
                                      shortest(rule.values.front().t_c) + " to " +
                                      shortest(rule.values.back().t_c) + " C); its items are unchecked"));
    }
    return unchecked(Unchecked::above_table, &rule);
  }
  const double effective = query.width_um.value_or(0.0) - rule.width_adjust;
  if (rule.kind == Kind::wire && effective <= 0.0) {
    sink.emit(diag::make_native(codes::kRuleWidthAdjust, "EM rule " + rule.id + ": the width minus widthAdjust is not "
                                                                               "positive; the item is unchecked"));
    return unchecked(Unchecked::width_adjust, &rule);
  }
  LimitResult r;
  r.limit_ma = current_limit(rule, *value, effective);
  r.rule_id = rule.id;
  r.type = rule.limit_type;
  return r;
}

std::vector<std::string> show_lines(const RuleFile& file) {
  std::vector<std::string> lines;
  for (const Rule& r : file.rules) {
    std::string line = r.id + " " + std::string{to_string(r.kind)} + " ";
    for (std::size_t i = 0; i < r.types.size(); ++i) {
      line += (i == 0 ? "" : ",") + r.types[i];
    }
    line += " " + std::string{to_string(r.metric)} + "/" + std::string{to_string(r.direction)} + " " +
            std::string{to_string(r.limit_type)};
    for (const TempPoint& p : r.values) {
      line += " " + shortest(p.value) + "@" + shortest(p.t_c);
    }
    lines.push_back(std::move(line));
  }
  return lines;
}

}  // namespace hefesto::reliability
