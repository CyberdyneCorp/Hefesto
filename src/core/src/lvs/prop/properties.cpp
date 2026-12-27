// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The property check of one matched device pair (lvs-property-matching
// "Properties of interest", "Tolerance rules", "Missing properties", "When
// properties are checked", "Pin-associated properties", "Property error
// results").
//
// Owner: LVSPROP.

#include "hefesto/lvs/prop/properties.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

#include "hefesto/lvs/net/names.hpp"
#include "hefesto/lvs/net/permute.hpp"
#include "lvs/prop/records.hpp"

namespace hefesto::lvs {

namespace {

using prop::Key;
using prop::Keys;
using prop::Network;
using prop::Record;
using prop::Value;

std::string_view printed_name(std::string_view name) {
  return !name.empty() && name.front() == '/' ? name.substr(1) : name;
}

/// A pin without a flag (R16-LVS-1, netgen-compat ON) prints as netgen
/// prints its flag 0: `tied together (0)` (NG-PIN-09's circuit-2 pin Y).
std::string_view open_pin_text(OpenPin state) {
  return state == OpenPin::no_connects ? "no connects" : "tied together";
}

/// The `(<flag>)` of a pin-connection line (R3-7 d, approved 2026-11-28):
/// 0 for tied together (and, R16-LVS-1, no flag), 1 for no connects.
int open_pin_flag(OpenPin state) {
  return state == OpenPin::no_connects ? 1 : 0;
}

/// Whether the flags `a` (first device) and `b` (second device) disagree
/// under `rule`.
bool flags_disagree(OpenPin a, OpenPin b, PropertySettings::OpenPinRule rule) {
  using Rule = PropertySettings::OpenPinRule;
  switch (rule) {
    case Rule::both:
      return a != OpenPin::none && b != OpenPin::none && a != b;
    case Rule::first:
      return a != OpenPin::none && open_pin_flag(a) != open_pin_flag(b);
    case Rule::second:
      return b != OpenPin::none && open_pin_flag(a) != open_pin_flag(b);
    case Rule::none:
      break;
  }
  return false;
}

bool has_flags(const Instance& instance) {
  return std::any_of(instance.open_pins.begin(), instance.open_pins.end(),
                     [](OpenPin state) { return state != OpenPin::none; });
}

/// A value of a type-mismatch line: integer %d, double %g, a string in
/// double quotes (lvs-property-matching "Value types and promotion",
/// NG-READ-14), an expression as `(unresolved expression)`.
std::string typed_text(const Value& value) {
  if (value.type == PropertyType::expression) {
    return "(unresolved expression)";
  }
  return value.type == PropertyType::string ? "\"" + value.text + "\"" : prop::value_text(value);
}

OpenPin open_pin(const Instance& instance, std::size_t pin) {
  return pin < instance.open_pins.size() ? instance.open_pins[pin] : OpenPin::none;
}

class Checker {
 public:
  Checker(const DeviceSide& first, const DeviceSide& second, const PropertySettings& settings)
      : first_(first),
        second_(second),
        settings_(settings),
        keys_(prop::build_keys(*first.klass, *second.klass, settings.case_insensitive)) {}

  PairCheck run() {
    check_open_pins();
    Network one = prop::build_network(*first_.instance, keys_);
    Network two = prop::build_network(*second_.instance, keys_);
    // R8-3 (A): with netgen-compat ON a side whose partner is a series chain
    // is summed, so the partners are noted before any record merge.
    sum1_ = settings_.netgen_compat && prop::carries_series_marker(two);
    sum2_ = settings_.netgen_compat && prop::carries_series_marker(one);
    if (one.empty() || two.empty()) {
      check_missing_records(one, two);
      return std::move(out_);
    }
    if (fold_series_parallel(one, two)) {
      compare_with_retry(std::move(one), std::move(two));
      return std::move(out_);
    }
    if ((one.size() > 1 || two.size() > 1) && fold_as_circuits(one, two)) {
      compare_with_retry(std::move(one), std::move(two));
      return std::move(out_);
    }
    if (one.size() > 1 || two.size() > 1) {
      // netgen-compat ON prints the completion line only when both networks
      // held several records and one of them a series marker (the NG-*
      // captures: NG-HIER-08 and NG-PROP-19 to -23 print it; NG-RED-01 and
      // NG-PROP-12, parallel records only, and NG-REP-06, a chain against
      // one record, do not; proposed row R10-LVS-4). OFF: whenever more
      // than one round ran.
      const bool both = one.size() > 1 && two.size() > 1 && (sum1_ || sum2_);
      if (prop::reconcile(one, two, keys_, settings_) > 1 && (both || !settings_.netgen_compat)) {
        out_.console.emplace_back("No more changes can be made to series/parallel networks.");
      }
    }
    compare_with_retry(std::move(one), std::move(two));
    return std::move(out_);
  }

 private:
  /// Series chains joined in parallel: several records, at least one
  /// joined in series to the record before it (a series marker with no
  /// group marker) and at least two that start a chain.
  static bool series_parallel(const Network& network) {
    const auto joined = [](const Record& record) {
      return !record.tag.empty() && record.tag.find_first_of("()") == std::string::npos;
    };
    const auto chained = static_cast<std::size_t>(std::count_if(network.begin(), network.end(), joined));
    return chained > 0 && network.size() - chained > 1;
  }

  /// R6-5 (A) ON, verification-time check (PropertySettings::
  /// fold_series_parallel): a series/parallel network against one record is
  /// folded by the parallel rule, every record at once.
  bool fold_series_parallel(Network& one, Network& two) const {
    if (!settings_.fold_series_parallel) {
      return false;
    }
    if (two.size() == 1 && series_parallel(one)) {
      prop::fold(one, keys_, false, settings_);
      return true;
    }
    if (one.size() == 1 && series_parallel(two)) {
      prop::fold(two, keys_, false, settings_);
      return true;
    }
    return false;
  }

  /// R6-3 (A), approved 2026-12-01: with netgen-compat OFF each network is
  /// read as the circuit its markers describe (NG-HIER-08's circuit 2 is
  /// 1k + (2k || 1k), 1666.67) before any record is merged, and the folded
  /// records are compared. ON, and OFF when a network cannot be folded that
  /// way, reconcile the records as netgen does (NG-HIER-08: 4000).
  bool fold_as_circuits(Network& one, Network& two) const {
    if (settings_.netgen_compat) {
      return false;
    }
    Network a = one;
    Network b = two;
    prop::apply_defaults(a, keys_);
    prop::apply_defaults(b, keys_);
    if (!prop::fold_topology(a, keys_, settings_) || !prop::fold_topology(b, keys_, settings_)) {
      return false;
    }
    one = std::move(a);
    two = std::move(b);
    return true;
  }

  void mismatch(std::string text, const std::string& key, bool header = true) {
    if (header && !header_) {
      out_.report.push_back(std::string{printed_name(first_.name)} + " vs. " +
                            std::string{printed_name(second_.name)} + ":");
      header_ = true;
    }
    out_.errors.push_back(PropertyError{std::string{first_.name}, std::string{second_.name}, key, text, {}, {}, false});
    out_.report.push_back(std::move(text));
    out_.outcome = PropertyOutcome::mismatch;
  }

  // ---------------------------------------------------------- open pins

  /// Whether the open-pin states agree pin by pin, with the second side's
  /// pins `p` and `q` exchanged when `swap` is set.
  [[nodiscard]] std::optional<std::size_t> open_pin_disagreement(std::optional<std::pair<std::uint32_t, std::uint32_t>> swap) const {
    const std::size_t pins = std::min(first_.instance->connections.size(), second_.instance->connections.size());
    for (std::size_t i = 0; i < pins; ++i) {
      std::size_t j = i;
      if (swap && i == swap->first) {
        j = swap->second;
      } else if (swap && i == swap->second) {
        j = swap->first;
      }
      if (flags_disagree(open_pin(*first_.instance, i), open_pin(*second_.instance, j), settings_.open_pin_rule)) {
        return i;
      }
    }
    return std::nullopt;
  }

  void check_open_pins() {
    const auto straight = open_pin_disagreement(std::nullopt);
    if (!straight) {
      return;
    }
    const auto pairs = permute_pairs(*first_.klass).pairs;
    if (!pairs.empty() && !open_pin_disagreement(pairs.front())) {
      return;
    }
    const std::size_t pin = *straight;
    const std::size_t pin2 = second_pin(pin, pairs);
    const auto line = [&](int circuit, const DeviceSide& side, std::size_t at) {
      const OpenPin state = open_pin(*side.instance, at);
      return "    Circuit" + std::to_string(circuit) + " instance " + std::string{printed_name(side.name)} +
             " pin " + pin_label(side, at) + " connections are " + std::string{open_pin_text(state)} + " (" +
             std::to_string(open_pin_flag(state)) + ")";
    };
    // R8-9 (NG-PROP-12, NG-PROP-18): netgen-compat ON
    // writes these lines without the `<i1> vs. <i2>:` header and names each
    // pin by its net; OFF keeps the header and the class's pin name.
    const bool header = !settings_.netgen_compat;
    mismatch("  Parallelized instances disagree on pin connections.", pin_name(first_, pin), header);
    out_.report.push_back(line(1, first_, pin));
    out_.report.push_back(line(2, second_, pin2));
  }

  /// The circuit-2 pin a pin-connection line names for circuit 1's `pin`:
  /// the same pin, except (R16-LVS-1, netgen-compat ON) on a second device
  /// without flags, where it is the pin's partner in the first permutable
  /// pair (NG-PIN-09: circuit 1's r:2 pin n against circuit 2's r:2 pin Y;
  /// NG-PROP-12 and -18, merged devices, name the same pin).
  template <typename Pairs>
  [[nodiscard]] std::size_t second_pin(std::size_t pin, const Pairs& pairs) const {
    if (!settings_.netgen_compat || pairs.empty() || has_flags(*second_.instance)) {
      return pin;
    }
    const std::size_t p = pairs.front().first;
    const std::size_t q = pairs.front().second;
    return pin == p ? q : (pin == q ? p : pin);
  }

  static std::string pin_name(const DeviceSide& side, std::size_t i) {
    return i < side.klass->ports.size() ? side.klass->ports[i].name : std::to_string(i + 1);
  }

  /// The pin's name in a pin-connection line: its net with netgen-compat ON
  /// (when the side knows its parent cell), its class pin name otherwise.
  [[nodiscard]] std::string pin_label(const DeviceSide& side, std::size_t i) const {
    const auto& connections = side.instance->connections;
    if (settings_.netgen_compat && side.parent != nullptr && i < connections.size() && connections[i] != kNoNet &&
        connections[i] <= side.parent->nets.size()) {
      return side.parent->nets[connections[i] - 1].name;
    }
    return pin_name(side, i);
  }

  // ---------------------------------------------------- missing records

  void check_missing_records(const Network& one, const Network& two) {
    if (one.empty() && two.empty()) {
      return;
    }
    const bool first_has = !one.empty();
    const Network& present = first_has ? one : two;
    const DeviceSide& side = first_has ? first_ : second_;
    const std::string head = std::string{"Circuit "} + (first_has ? "1 " : "2 ") + side.klass->name + " instance " +
                             std::string{printed_name(side.name)} + " property \"";
    const std::string tail = std::string{"\" has no match in circuit "} + (first_has ? "2." : "1.");
    std::vector<bool> reported(keys_.list.size(), false);
    for (const auto& record : present) {
      for (std::size_t i = 0; i < keys_.list.size(); ++i) {
        if (!reported[i] && unmatched_value(record, i)) {
          reported[i] = true;
          mismatch(head + keys_.list[i].name + tail, keys_.list[i].name);
        }
      }
    }
  }

  /// A value of key `i` that a missing record cannot match: present, and
  /// for M and S other than 1.
  [[nodiscard]] static bool unmatched_value(const Record& record, std::size_t i) {
    const bool counts = i == Keys::kM || i == Keys::kS;
    return record.values[i].present && !(counts && prop::count_of(record, i) == 1);
  }

  // ------------------------------------------------------- one to one

  [[nodiscard]] bool swapped(const Key& key) const {
    const auto pin = key.pin.empty() ? std::nullopt : port_position(*first_.klass, key.pin);
    if (!settings_.swap_associated || !pin || !key.swap_partner) {
      return false;
    }
    const auto other = port_position(*first_.klass, keys_.list[*key.swap_partner].pin);
    const auto& k1 = first_.pin_keys;
    const auto& k2 = second_.pin_keys;
    if (!other || *pin >= k1.size() || *other >= k1.size() || *pin >= k2.size() || *other >= k2.size()) {
      return false;
    }
    return k1[*pin] != k1[*other] && k1[*pin] == k2[*other] && k1[*other] == k2[*pin];
  }

  /// The lines of one key's mismatch, by the promoted types.
  [[nodiscard]] std::string mismatch_line(const Key& key, const Value& a, const Value& b) const {
    if (a.type == PropertyType::expression && b.type == PropertyType::expression) {
      return " " + key.name + " (unresolved expressions.)";
    }
    if (prop::normal_type(a) != prop::normal_type(b)) {
      // R3-7 f (approved 2026-11-28; NG-PROP-08): each value as its type
      // prints it, an unresolved expression as `(unresolved expression)`.
      return " " + key.name + " circuit1: " + typed_text(a) + "   " + typed_text(b) + "  (property type mismatch)";
    }
    const std::string head = " " + key.name + " circuit1: ";
    if (a.type == PropertyType::string) {
      const long prefix = std::lround(key.tolerance);
      return head + "\"" + a.text + "\"   circuit2: \"" + b.text + "\"   " +
             (prefix <= 0 ? std::string{"(exact match req'd)"} : "(check to " + std::to_string(prefix) + " chars.)");
    }
    std::string line = head + prop::value_text(a) + "   circuit2: " + prop::value_text(b) + "   ";
    if (a.as_double() > 0 && b.as_double() > 0) {
      if (a.type == PropertyType::integer) {
        line += "(delta=" + std::to_string(std::llabs(a.integer - b.integer)) + ", cutoff=" + format_g(key.tolerance) + ")";
      } else {
        const double ratio = relative_delta(a.number, b.number, settings_.netgen_compat);
        line += "(delta=" + format_g(100.0 * ratio, 3) + "%, cutoff=" + format_g(100.0 * key.tolerance, 3) + "%)";
      }
    }
    return line;
  }

  /// One mismatch line of a comparison and, when both values were
  /// numbers, the numbers compared (R14-LVS-4).
  struct Line {
    std::string text;
    std::string key;
    const Value* a = nullptr;
    const Value* b = nullptr;
  };

  struct Outcome {
    std::vector<Line> lines;
    bool counts = false;  // an M or S mismatch, or a record-count mismatch
  };

  /// M and S: integers with tolerance 0, a missing one counting 1.
  void compare_count(std::size_t i, const Record& r1, const Record& r2, Outcome& result) const {
    if (prop::count_of(r1, i) == prop::count_of(r2, i)) {
      return;
    }
    const Key& key = keys_.list[i];
    const Value& a = r1.values[i].present ? r1.values[i] : key.fallback;
    const Value& b = r2.values[i].present ? r2.values[i] : key.fallback;
    result.lines.push_back(Line{mismatch_line(key, a, b), key.name, &a, &b});
    result.counts = true;
  }

  void compare_key(std::size_t i, const Record& r1, const Record& r2, Outcome& result) const {
    const Key& key = keys_.list[i];
    const bool counts = i == Keys::kM || i == Keys::kS;
    const Value& a = r1.values[i];
    const Value& b = swapped(key) ? r2.values[*key.swap_partner] : r2.values[i];
    if (counts) {
      compare_count(i, r1, r2, result);
      return;
    }
    if (!a.present && !b.present) {
      return;
    }
    if (!a.present || !b.present) {
      result.lines.push_back(Line{std::string{"Property "} + key.name + " in circuit" + (a.present ? "1" : "2") +
                                      " has no matching property in circuit" + (a.present ? "2" : "1"),
                                  key.name});
      return;
    }
    if (!prop::values_match(key, a, b, settings_)) {
      result.lines.push_back(Line{mismatch_line(key, a, b), key.name, &a, &b});
    }
  }

  [[nodiscard]] Outcome compare_networks(const Network& one, const Network& two) const {
    Outcome result;
    if (one.size() != two.size()) {
      result.counts = true;
      return result;
    }
    for (std::size_t r = 0; r < one.size(); ++r) {
      for (std::size_t i = 0; i < keys_.list.size(); ++i) {
        compare_key(i, one[r], two[r], result);
      }
    }
    return result;
  }

  /// The network dump (R3-7 e, approved 2026-11-28): a header naming the
  /// circuit and instance, then per record its series marker alone on a
  /// line and each present property as `  <key> = <value>`.
  void dump(int circuit, const DeviceSide& side, const Network& network) {
    out_.report.push_back("Circuit " + std::to_string(circuit) + " instance " + std::string{printed_name(side.name)} +
                          " network:");
    for (const auto& record : network) {
      if (!record.tag.empty()) {
        out_.report.push_back(record.tag);
      }
      for (std::size_t i = 0; i < keys_.list.size(); ++i) {
        if (record.values[i].present) {
          out_.report.push_back("  " + keys_.list[i].name + " = " + prop::value_text(record.values[i]));
        }
      }
    }
  }

  /// Folds M, then S, into the additive properties ("Retry"). With `sum`
  /// (R8-3 (A), netgen-compat ON, against a partner that is a series chain)
  /// every record counts M x S times in series and the add rule joins them
  /// all (NG-HIER-08: 1000 x 2 + 2000 = 4000).
  void fold_counts(Network& network, bool sum) const {
    for (auto& record : network) {
      const std::int64_t m = prop::count_of(record, Keys::kM);
      if (sum && m != 1) {
        prop::set_count(record, Keys::kS, prop::count_product(prop::count_of(record, Keys::kS), m));
        prop::set_count(record, Keys::kM, 1);
      }
    }
    prop::fold(network, keys_, sum, settings_);
    prop::fold(network, keys_, !sum, settings_);
  }

  void compare_with_retry(Network one, Network two) {
    Outcome outcome = compare_networks(one, two);
    if (outcome.counts) {
      // Fold M (then S) into the additive properties and compare again;
      // R8-3 (A), netgen-compat ON: a side whose partner is a series chain
      // folds S first, so all its records are summed (NG-HIER-08: 4000).
      fold_counts(one, sum1_);
      fold_counts(two, sum2_);
      outcome = compare_networks(one, two);
    }
    out_.folded1 = folded_records(*first_.instance, one);
    out_.folded2 = folded_records(*second_.instance, two);
    if (one.size() != two.size()) {
      const bool first_larger = one.size() > two.size();
      mismatch(first_larger ? "Circuit 1 parallel/series network does not match Circuit 2"
                            : "Circuit 2 parallel/series network does not match Circuit 1",
               "M");
      dump(1, first_, one);
      dump(2, second_, two);
      return;
    }
    for (auto& line : outcome.lines) {
      mismatch(std::move(line.text), line.key);
      note_compared(line);
    }
  }

  /// R16-LVS-3: the records `network` holds as instance records, when the
  /// check combined the instance's records into fewer; empty otherwise. Each
  /// is the instance's first record without its `_tag` markers, with every
  /// compared key set to the combined value (or removed when it has none).
  [[nodiscard]] std::vector<PropertyRecord> folded_records(const Instance& instance, const Network& network) const {
    std::vector<PropertyRecord> records;
    if (network.empty() || network.size() >= instance.properties.size()) {
      return records;
    }
    PropertyRecord base = instance.properties.front();
    std::erase_if(base, [](const Property& property) { return property.key == "_tag"; });
    for (const auto& record : network) {
      PropertyRecord raw = base;
      for (std::size_t i = 0; i < keys_.list.size(); ++i) {
        set_property(raw, keys_.list[i].name, record.values[i]);
      }
      records.push_back(std::move(raw));
    }
    return records;
  }

  void set_property(PropertyRecord& raw, const std::string& key, const Value& value) const {
    const auto same = [&](const Property& property) {
      return names_equal(property.key, key, settings_.case_insensitive);
    };
    const auto it = std::find_if(raw.begin(), raw.end(), same);
    if (!value.present) {
      if (it != raw.end()) {
        raw.erase(it);
      }
      return;
    }
    // Doubles keep every digit, so a value read back compares as computed.
    const bool real = value.numeric() && value.type != PropertyType::integer;
    const std::string text = real ? format_g(value.number, 17) : prop::value_text(value);
    if (it == raw.end()) {
      raw.push_back(Property{key, text});
    } else {
      it->value = text;
    }
  }

  /// R14-LVS-4: the numbers of a mismatch on the last error.
  void note_compared(const Line& line) {
    if (line.a == nullptr || line.b == nullptr || !line.a->numeric() || !line.b->numeric()) {
      return;
    }
    PropertyError& error = out_.errors.back();
    error.compared1 = line.a->as_double();
    error.compared2 = line.b->as_double();
    error.compared_integer = line.a->type == PropertyType::integer && line.b->type == PropertyType::integer;
  }

  const DeviceSide& first_;
  const DeviceSide& second_;
  const PropertySettings& settings_;
  Keys keys_;
  PairCheck out_;
  bool header_ = false;
  bool sum1_ = false;  // R8-3 (A): circuit 1's partner is a series chain
  bool sum2_ = false;
};

}  // namespace

PairCheck check_device_pair(const DeviceSide& first, const DeviceSide& second, const PropertySettings& settings) {
  if (first.klass == nullptr || second.klass == nullptr || first.instance == nullptr || second.instance == nullptr) {
    // Q-LVS-10 (replicate): a check that cannot compare is a failure; the
    // structured result carries the detail.
    PairCheck check;
    check.outcome = PropertyOutcome::failure;
    check.errors.push_back(PropertyError{std::string{first.name}, std::string{second.name}, {},
                                         std::string{kPropertyCheckFailed}, {}, {}, false});
    return check;
  }
  return Checker{first, second, settings}.run();
}

}  // namespace hefesto::lvs
