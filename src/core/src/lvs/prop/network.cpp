// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Series/parallel network reconciliation (lvs-property-matching
// "Series/parallel network reconciliation", "Strict and relaxed topology").
// Sorting uses a three-way comparator on exact values and std::stable_sort,
// so the order is one total preorder on every platform (Q-LVS-8 fix).
//
// Owner: LVSPROP.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

#include "lvs/prop/records.hpp"

namespace hefesto::lvs::prop {

namespace {

struct Direction {
  std::size_t count = Keys::kM;  // the multiplier summed by a merge
  std::size_t other = Keys::kS;  // the multiplier strict topology guards
  std::uint16_t add = merge_rule::kParallelAdd;
  std::uint16_t par = merge_rule::kParallelPar;
  std::uint16_t critical = merge_rule::kParallelCritical | merge_rule::kLegacyParallelCritical;
};

Direction direction(bool series) {
  if (!series) {
    return {};
  }
  return Direction{Keys::kS, Keys::kM, merge_rule::kSeriesAdd, merge_rule::kSeriesPar,
                   merge_rule::kSeriesCritical | merge_rule::kLegacySeriesCritical};
}

bool is_count(std::size_t key) noexcept {
  return key == Keys::kM || key == Keys::kS;
}

/// Whether a record's marker joins it in series to the record before: a
/// series marker with no group-open or group-close marker.
bool joins_in_series(const std::string& tag) noexcept {
  return !tag.empty() && tag.find_first_of("()") == std::string::npos;
}

/// The maximal run of records joined in parallel (each record after the
/// first has no marker) or in series (each has a series marker); the first
/// longest. A group-open or group-close marker starts a new run.
std::pair<std::size_t, std::size_t> longest_group(const Network& network, bool series) {
  std::pair<std::size_t, std::size_t> best{0, 0};
  std::size_t begin = 0;
  for (std::size_t i = 1; i <= network.size(); ++i) {
    const bool joins = i < network.size() && (series ? joins_in_series(network[i].tag) : network[i].tag.empty());
    if (joins) {
      continue;
    }
    if (i - begin > best.second - best.first) {
      best = {begin, i};
    }
    begin = i;
  }
  return best;
}

int compare_numbers(double a, double b) noexcept {
  return a < b ? -1 : (b < a ? 1 : 0);
}

/// Three-way order of two values: missing first, then numbers, then text.
int compare_values(const Value& a, const Value& b) {
  if (a.present != b.present) {
    return a.present ? 1 : -1;
  }
  if (a.numeric() != b.numeric()) {
    return a.numeric() ? -1 : 1;
  }
  if (a.numeric()) {
    return compare_numbers(a.as_double(), b.as_double());
  }
  return a.text.compare(b.text) < 0 ? -1 : (a.text == b.text ? 0 : 1);
}

/// The sort keys of "Sort rule" for one record, with the tolerance of the
/// primary key.
struct SortKeys {
  Value primary;
  Value secondary;
  double tolerance = 0.0;
};

/// Whether two primary keys are equal within tolerance t ("Sort rule"):
/// |a − b| ≤ t for integers, |a − b| / |a + b| ≤ t for reals, exact
/// equality otherwise.
bool equal_within(const Value& a, const Value& b, double t) {
  if (!a.present || !b.present || !a.numeric() || !b.numeric()) {
    return compare_values(a, b) == 0;
  }
  const double x = a.as_double();
  const double y = b.as_double();
  if (a.type == PropertyType::integer && b.type == PropertyType::integer) {
    return std::fabs(x - y) <= t;
  }
  const double sum = std::fabs(x + y);
  return x == y || (sum > 0.0 && std::fabs(x - y) / sum <= t);
}

std::optional<std::size_t> first_key_with(const Keys& keys, std::uint16_t bits) {
  for (std::size_t i = 2; i < keys.list.size(); ++i) {
    if ((keys.list[i].merge & bits) != 0) {
      return i;
    }
  }
  return std::nullopt;
}

Value scaled(const Value& value, std::int64_t multiplier, bool divide) {
  if (!value.numeric()) {
    return value;
  }
  Value result = value;
  result.type = PropertyType::real;
  const auto m = static_cast<double>(multiplier);
  result.number = divide ? value.as_double() / m : value.as_double() * m;
  return result;
}

Value count_value(std::int64_t count) {
  Value value;
  value.present = true;
  value.type = PropertyType::integer;
  value.integer = count;
  return value;
}

SortKeys sort_keys(const Record& record, const Keys& keys, const Direction& dir) {
  const auto critical = first_key_with(keys, dir.critical);
  const auto additive = first_key_with(keys, static_cast<std::uint16_t>(dir.add | dir.par));
  const std::int64_t m = count_of(record, dir.count);
  if (critical) {
    const double t = keys.list[*critical].tolerance;
    if (!additive) {
      return {record.values[*critical], count_value(m), t};
    }
    const bool par = (keys.list[*additive].merge & dir.par) != 0;
    return {record.values[*critical], scaled(record.values[*additive], m, par), t};
  }
  if (additive) {
    return {record.values[*additive], count_value(m), keys.list[*additive].tolerance};
  }
  Value other;
  if (keys.list.size() > 2) {
    other = record.values[2];
  }
  return {count_value(m), other, 0.0};
}

/// Sorts a group by the primary key, then each run of primary keys equal
/// within tolerance of the run's first by the secondary key (R3-7 g,
/// approved 2026-11-28). Both sorts are stable over exact three-way orders,
/// so the result is the same on every platform (Q-LVS-8).
void sort_group(Network& network, std::pair<std::size_t, std::size_t> group, const Keys& keys,
                const Direction& dir) {
  struct Item {
    SortKeys keys;
    Record record;
  };
  std::vector<Item> items;
  items.reserve(group.second - group.first);
  for (std::size_t i = group.first; i < group.second; ++i) {
    items.push_back(Item{sort_keys(network[i], keys, dir), std::move(network[i])});
  }
  std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
    return compare_values(a.keys.primary, b.keys.primary) < 0;
  });
  for (std::size_t begin = 0; begin < items.size();) {
    std::size_t end = begin + 1;
    while (end < items.size() &&
           equal_within(items[begin].keys.primary, items[end].keys.primary, items[begin].keys.tolerance)) {
      ++end;
    }
    std::stable_sort(items.begin() + static_cast<std::ptrdiff_t>(begin),
                     items.begin() + static_cast<std::ptrdiff_t>(end), [](const Item& a, const Item& b) {
                       return compare_values(a.keys.secondary, b.keys.secondary) < 0;
                     });
    begin = end;
  }
  for (std::size_t i = 0; i < items.size(); ++i) {
    network[group.first + i] = std::move(items[i].record);
  }
}

bool same_value(const Key& key, const Value& a, const Value& b, const PropertySettings& settings) {
  if (!a.present || !b.present) {
    return a.present == b.present;
  }
  return values_match(key, a, b, settings);
}

/// Whether b can merge into a by summing the direction's multiplier.
bool mergeable(const Record& a, const Record& b, const Keys& keys, const Direction& dir,
               const PropertySettings& settings) {
  if (settings.strict_topology && (count_of(a, dir.other) > 1 || count_of(b, dir.other) > 1)) {
    return false;  // the merge would need M > 1 and S > 1 together
  }
  for (std::size_t i = 0; i < keys.list.size(); ++i) {
    if (i != dir.count && !same_value(keys.list[i], a.values[i], b.values[i], settings)) {
      return false;
    }
  }
  return true;
}

bool merge_step(Network& network, const Keys& keys, bool series, const PropertySettings& settings) {
  const auto group = longest_group(network, series);
  if (group.second - group.first < 2) {
    return false;
  }
  const Direction dir = direction(series);
  sort_group(network, group, keys, dir);
  bool changed = false;
  std::size_t keep = group.first;
  std::vector<bool> removed(network.size(), false);
  for (std::size_t j = group.first + 1; j < group.second; ++j) {
    if (mergeable(network[keep], network[j], keys, dir, settings)) {
      set_count(network[keep], dir.count, count_sum(count_of(network[keep], dir.count), count_of(network[j], dir.count)));
      removed[j] = true;
      changed = true;
    } else {
      keep = j;
    }
  }
  // Compact without moving a record onto itself (a self-move empties it).
  std::size_t out = 0;
  for (std::size_t i = 0; i < network.size(); ++i) {
    if (removed[i]) {
      continue;
    }
    if (out != i) {
      network[out] = std::move(network[i]);
    }
    ++out;
  }
  network.resize(out);
  return changed;
}

bool foldable(const Key& key, const Direction& dir) {
  return (key.merge & (dir.add | dir.par)) != 0 && (key.merge & dir.critical) == 0;
}

Value combine(const Value& a, const Value& b, bool par) {
  if (!a.numeric() || !b.numeric()) {
    return a;
  }
  Value result = a;
  result.type = PropertyType::real;
  const double x = a.as_double();
  const double y = b.as_double();
  result.number = par ? x * y / (x + y) : x + y;
  return result;
}

bool collapsible(const Record& a, const Record& b, const Keys& keys, const Direction& dir,
                 const PropertySettings& settings) {
  for (std::size_t i = 0; i < keys.list.size(); ++i) {
    if (!is_count(i) && !foldable(keys.list[i], dir) &&
        !same_value(keys.list[i], a.values[i], b.values[i], settings)) {
      return false;
    }
  }
  return true;
}

/// Folds the record's multiplier into its additive values. A record with
/// no additive value to absorb the multiplier keeps it, so an M (or S)
/// difference stays a difference (Hefesto choice where the spec is silent).
void absorb_count(Record& record, const Keys& keys, const Direction& dir) {
  bool absorbed = false;
  const std::int64_t m = count_of(record, dir.count);
  for (std::size_t i = 2; i < keys.list.size(); ++i) {
    if (foldable(keys.list[i], dir) && record.values[i].numeric()) {
      record.values[i] = scaled(record.values[i], m, (keys.list[i].merge & dir.par) != 0);
      absorbed = true;
    }
  }
  if (absorbed) {
    set_count(record, dir.count, 1);
  }
}

/// Combines the additive values of `record` into `into`.
void combine_into(Record& into, const Record& record, const Keys& keys, const Direction& dir) {
  for (std::size_t i = 2; i < keys.list.size(); ++i) {
    if (foldable(keys.list[i], dir)) {
      into.values[i] = combine(into.values[i], record.values[i], (keys.list[i].merge & dir.par) != 0);
    }
  }
}

}  // namespace

bool carries_series_marker(const Network& network) noexcept {
  return std::any_of(network.begin(), network.end(), [](const Record& record) { return joins_in_series(record.tag); });
}

void fold(Network& network, const Keys& keys, bool series, const PropertySettings& settings) {
  const Direction dir = direction(series);
  for (auto& record : network) {
    absorb_count(record, keys, dir);
  }
  Network out;
  for (auto& record : network) {
    if (out.empty() || !collapsible(out.back(), record, keys, dir, settings)) {
      out.push_back(std::move(record));
    } else {
      combine_into(out.back(), record, keys, dir);
    }
  }
  network = std::move(out);
}

namespace {

/// Joins two values of `key` in one direction: combined by the direction's
/// add or par rule, else kept when they match, else no value.
std::optional<Value> join(const Key& key, const Value& a, const Value& b, bool series,
                          const PropertySettings& settings) {
  const Direction dir = direction(series);
  if (foldable(key, dir)) {
    return combine(a, b, (key.merge & dir.par) != 0);
  }
  if (same_value(key, a, b, settings)) {
    return a;
  }
  return std::nullopt;
}

// GCC 13 to 15 report a bogus -Wmaybe-uninitialized at -O2 for the
// optional<Value> members of TopologyValue once inlined into fold_topology
// (not Clang).
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
/// Reads a network as a circuit for one key: a record without a marker is
/// in parallel with the record before it, a series marker starts a new term
/// of the current branch, and a group-open marker starts a new branch in
/// parallel with the branches before it.
class TopologyValue {
 public:
  TopologyValue(const Key& key, const PropertySettings& settings) : key_(key), settings_(settings) {}

  /// Adds one record's value; false when two values cannot be joined.
  bool add(const Record& record, const Value& value) {
    if (!term_) {
      term_ = value;
      return true;
    }
    if (record.tag.find('(') != std::string::npos) {
      if (!close_branch()) {
        return false;
      }
      term_ = value;
      return true;
    }
    if (joins_in_series(record.tag)) {
      if (!close_term()) {
        return false;
      }
      term_ = value;
      return true;
    }
    term_ = join(key_, *term_, value, false, settings_);
    return term_.has_value();
  }

  [[nodiscard]] std::optional<Value> finish() {
    if (!close_branch()) {
      return std::nullopt;
    }
    return branches_;
  }

 private:
  bool close_term() {
    branch_ = branch_ ? join(key_, *branch_, *term_, true, settings_) : term_;
    term_.reset();
    return branch_.has_value();
  }

  bool close_branch() {
    if (!close_term()) {
      return false;
    }
    branches_ = branches_ ? join(key_, *branches_, *branch_, false, settings_) : branch_;
    branch_.reset();
    return branches_.has_value();
  }

  const Key& key_;
  const PropertySettings& settings_;
  std::optional<Value> term_;
  std::optional<Value> branch_;
  std::optional<Value> branches_;
};

/// Folds M and S into each record's foldable values; false when a record
/// keeps a multiplier no property absorbs.
bool absorb_all_counts(Network& network, const Keys& keys) {
  for (auto& record : network) {
    absorb_count(record, keys, direction(false));
    absorb_count(record, keys, direction(true));
    if (count_of(record, Keys::kM) != 1 || count_of(record, Keys::kS) != 1) {
      return false;
    }
  }
  return true;
}

}  // namespace

bool fold_topology(Network& network, const Keys& keys, const PropertySettings& settings) {
  if (network.empty() || !absorb_all_counts(network, keys)) {
    return false;
  }
  Record result = network.front();
  result.tag.clear();
  for (std::size_t i = 2; i < keys.list.size(); ++i) {
    TopologyValue value{keys.list[i], settings};
    for (const auto& record : network) {
      if (!value.add(record, record.values[i])) {
        return false;
      }
    }
    auto folded = value.finish();
    if (!folded) {
      return false;
    }
    result.values[i] = std::move(*folded);
  }
  network.assign(1, std::move(result));
  return true;
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace {

void erase_first(std::string& tag, char marker) {
  if (const auto at = tag.find(marker); at != std::string::npos) {
    tag.erase(at, 1);
  }
}

/// The first record after `open` that holds a group-close marker (the size
/// when none), scanning on from `close`; counts in `joins` the records it
/// passes that join in series.
std::size_t next_close(const Network& network, std::size_t open, std::size_t close, std::vector<std::size_t>& joins) {
  for (; close < network.size() && (close <= open || network[close].tag.find(')') == std::string::npos); ++close) {
    joins[close + 1] = joins[close] + (joins_in_series(network[close].tag) ? 1 : 0);
  }
  return close;
}

/// Step 1 of a round: a leading series marker joins nothing, and a group
/// whose records no longer join in series loses its group-open marker and
/// the group-close marker that ends it (R3-7 b).
void remove_stale_markers(Network& network) {
  if (network.empty()) {
    return;
  }
  std::string& front = network.front().tag;
  std::erase_if(front, [](char c) { return c != '('; });
  // One forward pass: the group-close marker that ends the group opened at
  // `i` is the first `)` after it, so `close` only moves forward, and
  // `joins[k]` counts the records before `k` that join in series as `close`
  // passed them (a record is passed only once it holds no `)`, and its own
  // `(` is erased only after every group opened before it is decided).
  const std::size_t n = network.size();
  std::vector<std::size_t> joins(n + 1, 0);
  std::size_t close = 0;
  for (std::size_t i = 0; i < n; ++i) {
    if (network[i].tag.find('(') == std::string::npos) {
      continue;
    }
    close = next_close(network, i, close, joins);
    if (joins[close] == joins[i + 1]) {
      erase_first(network[i].tag, '(');
      if (close < n) {
        erase_first(network[close].tag, ')');
      }
    }
  }
}

}  // namespace

std::size_t reconcile(Network& first, Network& second, const Keys& keys, const PropertySettings& settings) {
  apply_defaults(first, keys);
  apply_defaults(second, keys);
  std::size_t rounds = 0;
  for (;;) {
    ++rounds;
    remove_stale_markers(first);
    remove_stale_markers(second);
    if (first.size() < 2 && second.size() < 2) {
      break;
    }
    const bool parallel1 = merge_step(first, keys, false, settings);
    const bool parallel2 = merge_step(second, keys, false, settings);
    if (parallel1 || parallel2) {
      continue;
    }
    const bool series1 = merge_step(first, keys, true, settings);
    const bool series2 = merge_step(second, keys, true, settings);
    if (!series1 && !series2) {
      break;
    }
  }
  return rounds;
}

}  // namespace hefesto::lvs::prop
