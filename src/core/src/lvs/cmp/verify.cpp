// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Match verification and the property checks of matched pairs
// (lvs-comparison-algorithm "Match verification"; lvs-property-matching
// "When properties are checked", "Property error results"; Q-LVS-10).
//
// Owner: LVSALG.

#include <algorithm>
#include <map>
#include <set>

#include "hefesto/lvs/net/names.hpp"
#include "lvs/cmp/state.hpp"

namespace hefesto::lvs {

namespace {

PropertySettings property_settings(const Comparison::State& state) {
  PropertySettings settings;
  settings.netgen_compat = state.options.netgen_compat;
  settings.strict_topology = state.options.strict_topology;
  settings.case_insensitive = state.case_insensitive;
  return settings;
}

/// The net class of each pin of device `d` (kNoPinKey for no net).
std::vector<std::uint32_t> pin_keys(const Comparison::State& state, std::uint32_t d) {
  std::vector<std::uint32_t> keys;
  for (std::uint32_t p = state.graph.dev_offset[d]; p < state.graph.dev_offset[d + 1]; ++p) {
    const auto n = state.graph.dev_net[p];
    keys.push_back(n == cmp::kNoVertex ? kNoPinKey : state.nets.class_of[n]);
  }
  return keys;
}

/// The pin-connection rule of a check (R16-LVS-1, R16-LVS-2): netgen-compat
/// OFF reads both sides' flags; ON, a matched pair reads circuit 1's.
PropertySettings::OpenPinRule matched_pair_rule(const Comparison::State& state) {
  return state.options.netgen_compat ? PropertySettings::OpenPinRule::first : PropertySettings::OpenPinRule::both;
}

PairCheck check_pair(const Comparison::State& state, std::uint32_t a, std::uint32_t b,
                     PropertySettings::OpenPinRule rule) {
  const auto keys_a = pin_keys(state, a);
  const auto keys_b = pin_keys(state, b);
  const Instance& ia = state.instance_of(a);
  const Instance& ib = state.instance_of(b);
  const DeviceSide first{ia.name, &state.class_of_device(a), &ia, keys_a, &state.cell_of_device(a)};
  const DeviceSide second{ib.name, &state.class_of_device(b), &ib, keys_b, &state.cell_of_device(b)};
  PropertySettings settings = property_settings(state);
  settings.open_pin_rule = rule;
  if (!state.options.netgen_compat) {
    return check_device_pair(first, second, settings);
  }
  // R6-4 (A), approved 2026-12-01 (NG-PROP-06): with netgen-compat ON the
  // check made during verification compares pin-associated properties
  // without exchanging them on a flipped device, while the report check
  // ("When properties are checked", "Report check") applies the exchange
  // and prints only what it finds. A pair that fails only without the
  // exchange keeps the property-error result and prints no line. OFF
  // compares with the exchange in both checks.
  // R6-5 (A) ON (M9 R10): the same check folds a series/parallel network
  // against one record by the parallel rule (NG-RED-04, -08).
  settings.swap_associated = false;
  settings.fold_series_parallel = true;
  PairCheck verification = check_device_pair(first, second, settings);
  if (verification.outcome != PropertyOutcome::mismatch) {
    return verification;
  }
  settings.swap_associated = true;
  settings.fold_series_parallel = false;
  PairCheck report = check_device_pair(first, second, settings);
  report.outcome = verification.outcome;
  return report;
}

/// Folds one pair's remembered check into the comparison's property state.
void record_check(Comparison::State& s, const PairCheck& check) {
  if (check.outcome == PropertyOutcome::failure) {
    // Q-LVS-10 (replicate): netgen's texts and codes are kept; the
    // structured result carries the detail property-check-failed.
    if (s.property_state == PropertyState::none) {
      s.property_state = PropertyState::failure;
    }
  } else if (check.outcome == PropertyOutcome::mismatch) {
    s.property_state = PropertyState::errors;
  }
  s.property_report.insert(s.property_report.end(), check.report.begin(), check.report.end());
  s.property_errors.insert(s.property_errors.end(), check.errors.begin(), check.errors.end());
}

}  // namespace

bool Comparison::State::properties_match(std::uint32_t a, std::uint32_t b) const {
  // R16-LVS-2 (netgen-compat ON; NG-PIN-08, -09 and the round-16 probes):
  // the property stage compares two devices of circuit 1 by their values
  // only, and a circuit-1 reference with a circuit-2 candidate by the
  // candidate's pin-connection flags.
  auto rule = matched_pair_rule(*this);
  if (options.netgen_compat) {
    rule = graph.first_device(b) ? PropertySettings::OpenPinRule::none : PropertySettings::OpenPinRule::second;
  }
  return check_pair(*this, a, b, rule).outcome == PropertyOutcome::match;
}

void Comparison::State::check_properties() {
  for (std::size_t c = 0; c < devices.classes.size(); ++c) {
    if (!devices.matched_pair(c)) {
      continue;
    }
    const auto a = devices.classes[c].members[0];
    const auto b = devices.classes[c].members[1];
    const auto [it, added] = checked.try_emplace(a);
    const bool same_partner = !added && it->second.partner == b;
    if (same_partner && it->second.check.outcome == PropertyOutcome::match) {
      continue;  // only a pair that passed is skipped (R3-7 a)
    }
    if (added) {
      checked_order.push_back(a);
    }
    PairCheck check = check_pair(*this, a, b, matched_pair_rule(*this));
    if (!same_partner) {
      // Console lines are printed when the pair is first checked; checking a
      // failed pair again prints nothing new (the NG-* captures show one
      // block per pair).
      for (const auto& line : check.console) {
        log.push_back(LogLine{line, true});
      }
    }
    it->second = CheckedPair{b, std::move(check)};
  }
  collect_properties();
}

void Comparison::State::collect_properties() {
  property_state = PropertyState::none;
  property_report.clear();
  property_errors.clear();
  for (const auto a : checked_order) {
    record_check(*this, checked.at(a).check);
  }
}

std::size_t Comparison::State::symmetry_count() const {
  std::size_t k = 0;
  for (std::size_t c = 0; c < devices.classes.size(); ++c) {
    k += devices.symmetric(c) ? 1U : 0U;
  }
  for (std::size_t c = 0; c < nets.classes.size(); ++c) {
    k += nets.symmetric(c) ? 1U : 0U;
  }
  return k;
}

namespace {

std::size_t real_ports(const Cell& cell) {
  return static_cast<std::size_t>(
      std::count_if(cell.ports.begin(), cell.ports.end(), [](const Port& port) { return !port.proxy; }));
}

/// Ports of `cell` whose net reaches no device pin.
std::vector<std::string> disconnected_ports(const Cell& cell, const std::set<NetId>& vertex_nets) {
  std::vector<std::string> names;
  for (const auto& port : cell.ports) {
    if (!port.proxy && (port.net == kNoNet || vertex_nets.count(port.net) == 0)) {
      names.push_back(port.name);
    }
  }
  return names;
}

/// True when a net class holds unequally many ports of the two circuits.
bool port_counts_differ(const cmp::Partition& nets, const cmp::Graph& graph) {
  for (const cmp::Class& cls : nets.classes) {
    std::size_t ports1 = 0;
    std::size_t ports2 = 0;
    for (const auto n : cls.members) {
      if (graph.net_port[n]) {
        (graph.first_net(n) ? ports1 : ports2) += 1;
      }
    }
    if (ports1 != ports2) {
      return true;
    }
  }
  return false;
}

/// True when a disconnected port of circuit 1 has no same-named
/// disconnected port in circuit 2.
bool unpaired_disconnected_port(const Comparison::State& s) {
  std::set<NetId> nets1;
  std::set<NetId> nets2;
  for (std::uint32_t n = 0; n < s.graph.nets; ++n) {
    (s.graph.first_net(n) ? nets1 : nets2).insert(s.graph.net_id[n]);
  }
  const auto open2 = disconnected_ports(*s.cell2, nets2);
  const auto has_partner = [&](const std::string& name) {
    return std::any_of(open2.begin(), open2.end(),
                       [&](const std::string& other) { return names_equal(name, other, s.case_insensitive); });
  };
  const auto open1 = disconnected_ports(*s.cell1, nets1);
  return !std::all_of(open1.begin(), open1.end(), has_partner);
}

}  // namespace

bool Comparison::State::port_errors() const {
  return port_counts_differ(nets, graph) || real_ports(*cell1) != real_ports(*cell2) ||
         unpaired_disconnected_port(*this);
}

int Comparison::State::classify() {
  bool unequal = false;
  for (std::size_t c = 0; c < devices.classes.size() && !unequal; ++c) {
    unequal = !devices.legal(c);
  }
  for (std::size_t c = 0; c < nets.classes.size() && !unequal; ++c) {
    unequal = !nets.legal(c);
  }
  if (bad_match || unequal) {
    return -1;
  }
  check_properties();
  const std::size_t k = symmetry_count();
  if (k > 0) {
    return static_cast<int>(k);
  }
  return port_errors() ? -2 : 0;
}

bool Comparison::State::mismatched() const {
  const auto any_illegal = [](const cmp::Partition& partition) {
    for (std::size_t c = 0; c < partition.classes.size(); ++c) {
      if (partition.classes[c].illegal || !partition.legal(c)) {
        return true;
      }
    }
    return false;
  };
  return bad_match || any_illegal(devices) || any_illegal(nets);
}

Matching Comparison::State::matching() const {
  Matching result;
  for (std::size_t c = 0; c < devices.classes.size(); ++c) {
    if (devices.matched_pair(c)) {
      const auto& m = devices.classes[c].members;
      result.devices.emplace_back(graph.dev_instance[m[0]], graph.dev_instance[m[1]]);
    }
  }
  for (std::size_t c = 0; c < nets.classes.size(); ++c) {
    if (nets.matched_pair(c)) {
      const auto& m = nets.classes[c].members;
      result.nets.emplace_back(graph.net_id[m[0]], graph.net_id[m[1]]);
    }
  }
  std::sort(result.devices.begin(), result.devices.end());
  std::sort(result.nets.begin(), result.nets.end());
  return result;
}

PairResult Comparison::State::make_result(int value) const {
  PairResult result;
  result.cell1 = cell1->name;
  result.cell2 = cell2->name;
  result.verify = value;
  result.cancelled = cancelled;
  result.property_state = property_state;
  result.property_errors = property_errors;
  result.log = log;
  result.diagnostics = diagnostics;
  result.matching = matching();
  const bool errors = property_state == PropertyState::errors;
  if (!initialized || value == -1) {
    result.status = PairStatus::mismatch;
  } else if (value == -2) {
    result.status = errors ? PairStatus::match_port_property_errors : PairStatus::match_port_errors;
  } else if (value > 0) {
    result.status = PairStatus::symmetric;
  } else {
    result.status = errors ? PairStatus::match_property_errors : PairStatus::match;
  }
  return result;
}

// ------------------------------------------------------------ verify

bool symmetry_verdict_in_log(bool netgen_compat) noexcept {
  return !netgen_compat;
}

std::optional<VerifyOption> parse_verify_option(std::string_view word) {
  static constexpr std::pair<std::string_view, VerifyOption> kOptions[] = {
      {"nodes", VerifyOption::nodes},           {"elements", VerifyOption::elements},
      {"properties", VerifyOption::properties}, {"only", VerifyOption::only},
      {"all", VerifyOption::all},               {"equivalent", VerifyOption::equivalent},
      {"unique", VerifyOption::unique},
  };
  std::optional<VerifyOption> found;
  for (const auto& [name, option] : kOptions) {
    if (name == word) {
      return option;
    }
    if (!word.empty() && name.starts_with(word)) {
      if (found) {
        return std::nullopt;  // ambiguous
      }
      found = option;
    }
  }
  return found;
}

namespace {

bool returns_value(VerifyOption option) {
  return option == VerifyOption::equivalent || option == VerifyOption::unique;
}

bool prints_verdict(VerifyOption option) {
  return option == VerifyOption::only || option == VerifyOption::all || option == VerifyOption::properties;
}

void verify_mismatch(VerifyOption option, VerifyOutput& out) {
  const bool none = option == VerifyOption::none;
  out.net_report = none || option == VerifyOption::nodes || option == VerifyOption::all;
  out.device_report = none || option == VerifyOption::elements || option == VerifyOption::all;
  if (returns_value(option)) {
    out.value = 0;
    return;
  }
  if (option != VerifyOption::only && option != VerifyOption::properties) {
    return;
  }
  out.lines.push_back(LogLine{"Netlists do not match.", false});
  // R6-18 (both modes).
  out.lines.push_back(LogLine{"Port matching may fail to disambiguate symmetries.", false});
}

void verify_port_errors(VerifyOption option, bool property_errors, VerifyOutput& out) {
  if (option == VerifyOption::equivalent) {
    out.value = 1;
  } else if (option == VerifyOption::unique) {
    out.value = property_errors ? -4 : -2;
  } else if (prints_verdict(option)) {
    out.lines.push_back(LogLine{"Circuits match uniquely with port errors.", false});
  }
}

void verify_symmetries(VerifyOption option, int k, bool netgen_compat, VerifyOutput& out) {
  if (option == VerifyOption::equivalent) {
    out.value = k;
  } else if (option == VerifyOption::unique) {
    out.value = 0;
  } else if (prints_verdict(option)) {
    const std::string text =
        "Circuits match with " + std::to_string(k) + (k == 1 ? " symmetry." : " symmetries.");
    out.lines.push_back(LogLine{text, !symmetry_verdict_in_log(netgen_compat)});
  }
}

void verify_unique(VerifyOption option, const Comparison::State& s, VerifyOutput& out) {
  const bool errors = s.property_state == PropertyState::errors;
  if (returns_value(option)) {
    out.value = errors ? -3 : 1;
    return;
  }
  if (!prints_verdict(option)) {
    return;
  }
  // Q-LVS-21 (replicate, both modes): the extra "." line after a unique
  // match without property errors.
  out.lines.push_back(LogLine{"Circuits match uniquely.", false});
  out.lines.push_back(LogLine{errors ? "Property errors were found." : ".", false});
  if (option == VerifyOption::properties && errors) {
    for (const auto& line : s.property_report) {
      out.lines.push_back(LogLine{line, false});
    }
  }
}

/// The names of the vertices of illegal classes (`-list`).
template <typename NameOf>
std::vector<std::string> bad_names(const cmp::Partition& partition, const NameOf& name_of) {
  std::vector<std::string> names;
  for (std::size_t c = 0; c < partition.classes.size(); ++c) {
    if (partition.legal(c) && !partition.classes[c].illegal) {
      continue;
    }
    for (const auto v : partition.classes[c].members) {
      names.push_back(name_of(v));
    }
  }
  return names;
}

void verify_uninitialized(VerifyOption option, const Comparison::State& s, VerifyOutput& out) {
  if (returns_value(option)) {
    out.value = -1;
  } else if (s.cell1 == nullptr) {
    out.lines.push_back(LogLine{"Verify:  no current cell to verify.", false});
  } else {
    out.lines.push_back(
        LogLine{"Verify:  cell " + s.cell1->name + " has no elements and/or nodes.  Not checked.", false});
  }
}

}  // namespace

VerifyOutput Comparison::verify(VerifyOption option, bool list) {
  VerifyOutput out;
  State& s = *state_;
  if (!s.initialized) {
    verify_uninitialized(option, s, out);
    return out;
  }
  const int value = s.classify();
  if (value == -1) {
    verify_mismatch(option, out);
  } else if (value == -2) {
    verify_port_errors(option, s.property_state == PropertyState::errors, out);
  } else if (value > 0) {
    verify_symmetries(option, value, s.options.netgen_compat, out);
  } else {
    verify_unique(option, s, out);
  }
  if (list) {
    out.bad_nets = bad_names(s.nets, [&s](std::uint32_t n) { return s.net_name(n); });
    out.bad_elements = bad_names(s.devices, [&s](std::uint32_t d) { return s.device_name(d); });
    out.bad_net_classes = illegal_net_classes();
    out.bad_element_classes = illegal_device_classes();
  }
  return out;
}

}  // namespace hefesto::lvs
