// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Type resolution and the technology checks of "Rule file validation"
// (REL-EMR-006, -008, -009), the resistor-terminal parents of
// "Resistor-terminal and fill types" (Q-RELIABILITY-4, Q-RELIABILITY-30),
// and "Rule source precedence" (REL-EMR-020). Design D5.
//
// Owner: RULES.

#include <algorithm>
#include <string>
#include <utility>

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/rules/rules.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::reliability {

namespace {

bool has_name(const tech::Technology& technology, tech::TileType type, std::string_view name) {
  const std::vector<std::string> names = technology.type_names(type, true);
  return std::find(names.begin(), names.end(), name) != names.end();
}

/// The canonical types a rule's type entry names: one type by its exact
/// name or single-type alias, or every type of a multi-type alias; empty
/// when the technology does not define the name (REL-EMR-008).
std::vector<tech::TileType> resolve_name(const tech::Technology& technology, std::string_view name) {
  const auto found = technology.find_type(name);
  if (found.ok() && has_name(technology, *found.id, name)) {
    return {*found.id};
  }
  std::vector<tech::TileType> out;
  for (const auto& [alias, mask] : technology.aliases()) {
    if (alias != name) {
      continue;
    }
    for (std::size_t t = 0; t < technology.type_count(); ++t) {
      if (mask.test(static_cast<tech::TileType>(t))) {
        out.push_back(static_cast<tech::TileType>(t));
      }
    }
  }
  return out;
}

std::vector<tech::TileType> resolve_types(const tech::Technology& technology, const Rule& rule,
                                          diag::DiagnosticSink& sink) {
  std::vector<tech::TileType> out;
  for (const std::string& name : rule.types) {
    const std::vector<tech::TileType> types = resolve_name(technology, name);
    if (types.empty()) {
      sink.emit(diag::make_native(codes::kRuleUnknownType, "EM rule " + rule.id + ": layer type \"" + name +
                                                               "\" is not defined by technology " +
                                                               technology.name() + "; ignored for this rule"));
    }
    for (const tech::TileType t : types) {
      if (std::find(out.begin(), out.end(), t) == out.end()) {
        out.push_back(t);
      }
    }
  }
  return out;
}

bool below(double a, bool a_inclusive, double b, bool b_inclusive) {
  return a < b || (a == b && !(a_inclusive && b_inclusive));
}

bool overlaps(const WidthRange& a, const WidthRange& b) {
  return !below(a.max, a.max_inclusive, b.min, b.min_inclusive) && !below(b.max, b.max_inclusive, a.min, a.min_inclusive);
}

bool same_class(const Rule& a, const Rule& b) {
  return a.kind == b.kind && a.metric == b.metric && a.direction == b.direction;
}

std::optional<diag::Diagnostic> overlap_in(const RuleFile& file, const std::vector<std::size_t>& rules) {
  for (std::size_t i = 0; i < rules.size(); ++i) {
    for (std::size_t j = i + 1; j < rules.size(); ++j) {
      const Rule& a = file.rules[rules[i]];
      const Rule& b = file.rules[rules[j]];
      if (same_class(a, b) && overlaps(a.width, b.width)) {
        return diag::make_native(codes::kRuleOverlap, "EM rule file rejected: rules " + a.id + " and " + b.id +
                                                          " have overlapping width ranges for one type");
      }
    }
  }
  return std::nullopt;
}

std::optional<diag::Diagnostic> via_and_contact(const tech::Technology& technology, const RuleFile& file,
                                                tech::TileType type, const std::vector<std::size_t>& rules) {
  const auto kind_of = [&](Kind k) {
    return std::any_of(rules.begin(), rules.end(), [&](std::size_t r) { return file.rules[r].kind == k; });
  };
  if (kind_of(Kind::via) && kind_of(Kind::contact)) {
    return diag::make_native(codes::kRuleViaContact, "EM rule file rejected: type " +
                                                         std::string{technology.type_name(type)} +
                                                         " is in both a via rule and a contact rule");
  }
  return std::nullopt;
}

bool has_wire_rule(const RuleFile& file, const std::map<tech::TileType, std::vector<std::size_t>>& by_type,
                   tech::TileType type) {
  const auto it = by_type.find(type);
  return it != by_type.end() &&
         std::any_of(it->second.begin(), it->second.end(), [&](std::size_t r) { return file.rules[r].kind == Kind::wire; });
}

/// Q-RELIABILITY-30: a non-contact type with no rule of its own whose home
/// plane holds exactly one connected type with wire rules takes that type's
/// rules (the resistor-terminal metals `rmetal*` of the bundled PDKs).
std::optional<tech::TileType> parent_of(const tech::Technology& technology, const RuleFile& file,
                                        const std::map<tech::TileType, std::vector<std::size_t>>& by_type,
                                        tech::TileType type) {
  const auto plane = technology.home_plane(type);
  if (!plane || technology.is_contact(type) || by_type.contains(type)) {
    return std::nullopt;
  }
  std::optional<tech::TileType> parent;
  for (const auto& [candidate, rules] : by_type) {
    const bool same_plane = technology.home_plane(candidate) == plane;
    if (!same_plane || !technology.connects_to(type).test(candidate) || !has_wire_rule(file, by_type, candidate)) {
      continue;
    }
    if (parent) {
      return std::nullopt;  // ambiguous: no parent
    }
    parent = candidate;
  }
  return parent;
}

}  // namespace

diag::Outcome<RuleSet> resolve_rules(RuleFile file, const tech::Technology& technology, diag::DiagnosticSink& sink) {
  RuleSet set;
  for (std::size_t i = 0; i < file.rules.size(); ++i) {
    ResolvedRule resolved{i, resolve_types(technology, file.rules[i], sink)};
    for (const tech::TileType t : resolved.types) {
      set.by_type_[t].push_back(i);
    }
    set.resolved_.push_back(std::move(resolved));
  }
  for (const auto& [type, rules] : set.by_type_) {
    if (auto d = overlap_in(file, rules)) {
      return *d;
    }
  }
  for (const auto& [type, rules] : set.by_type_) {
    if (auto d = via_and_contact(technology, file, type, rules)) {
      return *d;
    }
  }
  for (std::size_t t = tech::kFirstUserType; t < technology.user_type_end(); ++t) {
    const auto type = static_cast<tech::TileType>(t);
    if (const auto parent = parent_of(technology, file, set.by_type_, type)) {
      set.parents_.emplace(type, *parent);
    }
  }
  set.file_ = std::move(file);
  return set;
}

RuleSet with_origin(RuleSet set, RuleOrigin origin, std::string path) {
  set.origin_ = origin;
  set.source_path_ = std::move(path);
  return set;
}

namespace {

/// A candidate that applies: parsed, resolved; nullopt when it does not
/// apply (a PDK-store file with status `unavailable`).
diag::Outcome<std::optional<RuleSet>> try_candidate(const RuleCandidate& c, const tech::Technology& technology,
                                                    diag::DiagnosticSink& sink, const Limits& limits) {
  auto parsed = parse_rule_file(c.text, c.path, limits);
  if (!parsed.ok()) {
    return parsed.error();
  }
  if (c.origin == RuleOrigin::pdk_store && parsed.value().status == RuleStatus::unavailable) {
    return std::optional<RuleSet>{};
  }
  auto resolved = resolve_rules(std::move(parsed).value(), technology, sink);
  if (!resolved.ok()) {
    return resolved.error();
  }
  return std::optional<RuleSet>{with_origin(std::move(resolved).value(), c.origin, c.path)};
}

std::vector<const RuleCandidate*> in_precedence_order(const RuleSources& sources) {
  std::vector<const RuleCandidate*> order;
  for (const auto* c : {&sources.project, &sources.selected_adapter, &sources.pdk_store}) {
    if (c->has_value()) {
      order.push_back(&**c);
    }
  }
  std::vector<const RuleCandidate*> others;
  for (const RuleCandidate& c : sources.other_adapters) {
    others.push_back(&c);
  }
  std::stable_sort(others.begin(), others.end(),
                   [](const RuleCandidate* a, const RuleCandidate* b) { return a->plugin_id < b->plugin_id; });
  order.insert(order.end(), others.begin(), others.end());
  return order;
}

}  // namespace

diag::Outcome<RuleSet> select_rules(const RuleSources& sources, std::string_view pdk, const tech::Technology& technology,
                                    diag::DiagnosticSink& sink, const Limits& limits) {
  for (const RuleCandidate* c : in_precedence_order(sources)) {
    auto tried = try_candidate(*c, technology, sink, limits);
    if (!tried.ok()) {
      return tried.error();
    }
    if (tried.value().has_value()) {
      return std::move(*tried.value());
    }
  }
  sink.emit(diag::make_native(codes::kRuleNone, "no EM limits are available for " + std::string{pdk} +
                                                    ": every EM item is unchecked (import a rule file to check them)"));
  return RuleSet{};
}

}  // namespace hefesto::reliability
