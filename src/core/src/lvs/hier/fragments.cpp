// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Mismatch fragments and property values of a compared pair (lvs-reports
// "Net mismatch report", "Device mismatch report", "Structured list
// result"; Q-LVS-19). Entries are listed in a deterministic order: nets in
// net order, devices in instance order, fanout entries in order of first
// appearance (Q-LVS-2).
//
// Owner: LVSHIER.

#include "lvs/hier/fragments.hpp"

#include <algorithm>
#include <optional>
#include <string>

#include "hefesto/lvs/net/expression.hpp"
#include "hefesto/lvs/net/permute.hpp"
#include "hefesto/lvs/net/si_value.hpp"
#include "hefesto/lvs/prop/properties.hpp"

namespace hefesto::lvs::hier_detail {

namespace {

std::string strip_slash(const std::string& name) {
  return name.starts_with('/') ? name.substr(1) : name;
}

/// Device pins per net of `cell`.
std::vector<std::uint64_t> fanouts(const Cell& cell) {
  std::vector<std::uint64_t> counts(cell.nets.size() + 1, 0);
  for (const auto& instance : cell.instances) {
    for (const NetId net : instance.connections) {
      if (net != kNoNet && net < counts.size()) {
        ++counts[net];
      }
    }
  }
  return counts;
}

}  // namespace

std::string pin_label(const Cell& klass, std::size_t pin) {
  const auto groups = permute_groups(klass);
  if (pin >= groups.size()) {
    return pin < klass.ports.size() ? klass.ports[pin].name : std::string{};
  }
  std::vector<std::size_t> members;
  for (std::size_t p = 0; p < groups.size(); ++p) {
    if (groups[p] == groups[pin]) {
      members.push_back(p);
    }
  }
  if (members.size() < 2) {
    return klass.ports[pin].name;
  }
  std::string label = "(";
  for (const auto p : members) {
    label += (label.size() > 1 ? "|" : "") + klass.ports[p].name;
  }
  return label + ")";
}

NetFragment net_fragment(const NetlistDb& db, const Cell& cell, NetId net) {
  NetFragment fragment;
  fragment.name = cell.net(net).name;
  for (const auto& instance : cell.instances) {
    const Cell& klass = db.cells[instance.cell];
    for (std::size_t p = 0; p < instance.connections.size(); ++p) {
      if (instance.connections[p] != net) {
        continue;
      }
      const std::string label = pin_label(klass, p);
      auto it = std::find_if(fragment.entries.begin(), fragment.entries.end(), [&](const FanoutEntry& e) {
        return e.device_class == klass.name && e.pin == label;
      });
      if (it == fragment.entries.end()) {
        fragment.entries.push_back(FanoutEntry{klass.name, label, 0});
        it = std::prev(fragment.entries.end());
      }
      ++it->count;
    }
  }
  return fragment;
}

namespace {

/// The row of pin `p` and the later pins of its permutation group, each
/// marked done.
PinFanout group_row(const Cell& klass, const Instance& instance, const std::vector<std::uint64_t>& counts,
                    const std::vector<std::uint32_t>& groups, std::size_t p, std::vector<bool>& done) {
  PinFanout row;
  const std::size_t pins = std::min(instance.connections.size(), klass.ports.size());
  for (std::size_t q = p; q < pins; ++q) {
    const bool same_group = q < groups.size() && p < groups.size() && groups[q] == groups[p];
    if (q != p && !same_group) {
      continue;
    }
    done[q] = true;
    const NetId net = instance.connections[q];
    row.pins.push_back(klass.ports[q].name);
    row.fanouts.push_back(net == kNoNet || net >= counts.size() ? 0 : counts[net]);
  }
  return row;
}

}  // namespace

InstanceFragment instance_fragment(const NetlistDb& db, const Cell& cell, const Instance& instance) {
  InstanceFragment fragment;
  fragment.name = strip_slash(instance.name);
  const Cell& klass = db.cells[instance.cell];
  const auto counts = fanouts(cell);
  const auto groups = permute_groups(klass);
  std::vector<bool> done(instance.connections.size(), false);
  for (std::size_t p = 0; p < instance.connections.size() && p < klass.ports.size(); ++p) {
    if (!done[p]) {
      fragment.pins.push_back(group_row(klass, instance, counts, groups, p, done));
    }
  }
  return fragment;
}

namespace {

/// One mismatch class per partition class (R3-9, M9 R6): each side's
/// fragments in vertex order; a class with no fragment on either side is
/// dropped.
template <typename Fragment, typename MakeFragment>
std::vector<MismatchClass<Fragment>> classes_of(const std::vector<PartitionClass>& partition,
                                                const MakeFragment& make) {
  std::vector<MismatchClass<Fragment>> result;
  for (const auto& cls : partition) {
    MismatchClass<Fragment> out;
    for (const auto id : cls.first) {
      out.first.push_back(make(0, id));
    }
    for (const auto id : cls.second) {
      out.second.push_back(make(1, id));
    }
    if (!out.first.empty() || !out.second.empty()) {
      result.push_back(std::move(out));
    }
  }
  return result;
}

}  // namespace

std::vector<MismatchClass<NetFragment>> net_classes(const PairCells& cells, const VerifyOutput& bad,
                                                    const Matching& /*matching*/) {
  return classes_of<NetFragment>(bad.bad_net_classes, [&cells](int side, std::uint32_t net) {
    return side == 0 ? net_fragment(*cells.db1, cells.first(), net) : net_fragment(*cells.db2, cells.second(), net);
  });
}

std::vector<MismatchClass<InstanceFragment>> device_classes(const PairCells& cells, const VerifyOutput& bad,
                                                            const Matching& /*matching*/) {
  return classes_of<InstanceFragment>(bad.bad_element_classes, [&cells](int side, std::uint32_t index) {
    const Cell& cell = side == 0 ? cells.first() : cells.second();
    return instance_fragment(side == 0 ? *cells.db1 : *cells.db2, cell, cell.instances.at(index));
  });
}

namespace {

const Instance* find_instance(const Cell& cell, const std::string& name) {
  for (const auto& instance : cell.instances) {
    if (instance.name == name || strip_slash(instance.name) == name) {
      return &instance;
    }
  }
  return nullptr;
}

bool numeric_type(PropertyType type) noexcept {
  return type == PropertyType::value || type == PropertyType::expression || type == PropertyType::real ||
         type == PropertyType::integer;
}

/// A number as the structured outputs write it: `%g` with no leading zeros
/// in the exponent (`1e-6`, where comp.out writes `1e-06`; lvs-reports
/// "JSON file", NG-REP-03).
std::string structured_number(double value) {
  std::string text = format_g(value);
  const auto e = text.find('e');
  if (e == std::string::npos) {
    return text;
  }
  std::size_t digits = e + 1;
  if (digits < text.size() && (text[digits] == '+' || text[digits] == '-')) {
    ++digits;
  }
  std::size_t end = digits;
  while (end + 1 < text.size() && text[end] == '0') {
    ++end;
  }
  text.erase(digits, end - digits);
  return text;
}

/// Whether `record` joins the record before it in series: one of its
/// `_tag` values holds the series marker (`+`, or the `S` that a series
/// merge prepends to an existing `_tag`; lvs-device-reduction "Series
/// combination", topology marker).
bool joins_in_series(const PropertyRecord& record) {
  return std::any_of(record.begin(), record.end(), [](const Property& p) {
    return p.key == "_tag" && p.value.find_first_of("+S") != std::string::npos;
  });
}

/// The multiplier of a (possibly merged) device: the sum of its records'
/// `M`, each record without one counting its default (NG-REP-02: two merged
/// devices give `2`), 1 when the class declares no `M`; nullopt when a
/// record's `M` is not a number. R6-28
/// (approved 2026-12-01, option (C)): a series chain counts once, so a
/// record that joins its predecessor in series adds nothing. Both modes:
/// NG-REP-08 (two series 1k against one 3k) reports no `M` error, where
/// NG-REP-02 shows netgen reporting a parallel pair's `M` of 2 against 1.
std::optional<double> merged_multiplier(const Cell& klass, const Instance& instance, const std::string& key,
                                        const PropertyDef* def) {
  const double fallback = def != nullptr ? parse_si_value(def->default_value).value_or(1.0) : 1.0;
  double total = 0.0;
  for (const auto& record : instance.properties) {
    if (joins_in_series(record)) {
      continue;
    }
    const Property* m = find_property(record, key);
    if (m == nullptr) {
      total += fallback;
      continue;
    }
    const auto resolved = resolve_value(m->value, ParameterScope{&record, &klass, nullptr});
    if (resolved.type != PropertyType::value) {
      return std::nullopt;
    }
    total += resolved.number;
  }
  return total;
}

/// The value of `key` on `instance` for the structured outputs: as written,
/// or for a numeric property its number, else `(unresolved expression)`
/// (Q-LVS-19); `M` is the device's merged count, its default when unset
/// (NG-REP-02).
PropertyValue value_of(const NetlistDb& db, const Instance* instance, const std::string& key) {
  if (instance == nullptr || instance->properties.empty()) {
    return PropertyValue{"(no matching parameter)", "(no value)"};
  }
  const Cell& klass = db.cells[instance->cell];
  const PropertyDef* def = klass.find_property_def(key);
  // `M` is implicit on every class (lvs-property-matching): a class that
  // does not declare it still reports the merged count, as the text report
  // does (R8-11; it was `(no matching parameter)`).
  if (key == "M") {
    if (const auto total = merged_multiplier(klass, *instance, key, def)) {
      return PropertyValue{key, structured_number(*total)};
    }
  }
  const Property* property = find_property(instance->properties.front(), key);
  if (property == nullptr) {
    return PropertyValue{"(no matching parameter)", "(no value)"};
  }
  if (def == nullptr || !numeric_type(def->type)) {
    return PropertyValue{key, property->value};
  }
  const auto resolved = resolve_value(property->value, ParameterScope{&instance->properties.front(), &klass, nullptr});
  return PropertyValue{key, resolved.type == PropertyType::value ? structured_number(resolved.number)
                                                                 : std::string{"(unresolved expression)"}};
}

/// R14-LVS-4: a compared double as the JSON file writes it, the structured
/// number with `.0` when it has no fraction or exponent (NG-REP-08's
/// `2000.0` against `3000.0`; NG-REP-03's `1e-6` unchanged); an integer as
/// the structured number (NG-REP-02's `M` `2`).
std::string compared_number(double value, bool integer) {
  std::string text = structured_number(value);
  if (!integer && text.find_first_of(".eni") == std::string::npos) {
    text += ".0";
  }
  return text;
}

/// The values of one error's key: the numbers the check compared when it
/// compared numbers (R14-LVS-4: a series-merged device reports its merged
/// value), else the values as `value_of` reads them from the instances.
std::pair<PropertyValue, PropertyValue> error_values(const PairCells& cells, const PropertyError& error) {
  if (error.compared1 && error.compared2) {
    return {PropertyValue{error.property, compared_number(*error.compared1, error.compared_integer)},
            PropertyValue{error.property, compared_number(*error.compared2, error.compared_integer)}};
  }
  const Instance* one = find_instance(cells.first(), error.device1);
  const Instance* two = find_instance(cells.second(), error.device2);
  return {value_of(*cells.db1, one, error.property), value_of(*cells.db2, two, error.property)};
}

}  // namespace

std::vector<PropertyPair> property_pairs(const PairCells& cells, const std::vector<PropertyError>& errors) {
  std::vector<PropertyPair> pairs;
  for (const auto& error : errors) {
    auto it = std::find_if(pairs.begin(), pairs.end(), [&](const PropertyPair& p) {
      return p.device1 == error.device1 && p.device2 == error.device2;
    });
    if (it == pairs.end()) {
      pairs.push_back(PropertyPair{error.device1, error.device2, {}, {}});
      it = std::prev(pairs.end());
    }
    if (error.property.empty()) {
      continue;
    }
    auto [value1, value2] = error_values(cells, error);
    it->values1.push_back(std::move(value1));
    it->values2.push_back(std::move(value2));
  }
  return pairs;
}

}  // namespace hefesto::lvs::hier_detail
