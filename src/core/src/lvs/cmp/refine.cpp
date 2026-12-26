// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Initial partition, legality and iterative refinement
// (lvs-comparison-algorithm "Initial partition", "Partition legality",
// "Iterative refinement", "Long-running comparisons"; Q-LVS-4 fix).
//
// A class is split by the new keys of its vertices; within each group of
// equal keys the structural signatures (the sorted (pin label, neighbour
// class) pairs the key was hashed from) are compared, and a group whose
// signatures differ is split by signature. So a key collision never joins
// two vertices whose neighbourhoods differ (Q-LVS-4), in both modes.
//
// M9 R6 (netgen-compat ON, row R6-15): a pin whose
// neighbour is in an illegal class adds nothing to a key or a signature, so
// a class reached only through illegal classes is not split (NG-PIN-02,
// NG-REP-04, NG-RED-03 keep their 2:2 net class whole; NG-PIN-05 still
// refines through its legal devices). OFF refines to the coarsest equitable
// partition as the spec states. M9 R15 (row R15-LVS-1, ON): a net's key
// carries over from round to round (its fanout at first), so the nets of
// the combined illegal class stay apart by what told them apart before
// (NG-HIER-11: A pairs, B, Y and VDD stay one class).
//
// M9 R12 (`flat50k`, task 19.1): the same partitions in less work per round.
// A signature is compared only for a vertex whose neighbour changed group
// since its class was last split (every group of a split but the largest
// counts as changed, Hopcroft's rule); the other members of a class share
// one signature by induction. Every vertex is checked again after classes
// were merged or while a neighbour class is left out. Net keys are summed
// only for the classes that split (they do not carry over to the next
// round), and the majority key of a class is found without sorting it. The
// class order, the labels drawn and so the results are unchanged.
//
// Owner: LVSALG.

#include <algorithm>
#include <numeric>
#include <utility>

#include "hefesto/lvs/cmp/codes.hpp"
#include "lvs/cmp/state.hpp"

namespace hefesto::lvs {

namespace cmp {

std::pair<std::size_t, std::size_t> Partition::counts(std::size_t c) const {
  // Members are kept in increasing vertex order, so circuit 1's come first.
  const auto& members = classes[c].members;
  const auto first =
      static_cast<std::size_t>(std::lower_bound(members.begin(), members.end(), boundary) - members.begin());
  return {first, members.size() - first};
}

bool Partition::legal(std::size_t c) const {
  // As many members of each circuit: the middle of the (sorted) members is
  // the boundary between the circuits. Constant time, as each round asks it
  // of every class.
  const auto& members = classes[c].members;
  const std::size_t half = members.size() / 2;
  return members.size() % 2 == 0 && (half == 0 || (members[half - 1] < boundary && members[half] >= boundary));
}

bool Partition::matched_pair(std::size_t c) const {
  const auto& members = classes[c].members;
  return members.size() == 2 && members[0] < boundary && members[1] >= boundary;
}

bool Partition::symmetric(std::size_t c) const {
  const auto [a, b] = counts(c);
  return a == b && a > 1;
}

void Partition::rebuild_class_of() {
  for (std::uint32_t c = 0; c < classes.size(); ++c) {
    for (const auto v : classes[c].members) {
      class_of[v] = c;
    }
  }
  moved.clear();
  all_moved = true;
  all_stale = true;  // classes were merged: their members' signatures may differ
}

bool Partition::split_out(const std::vector<std::uint32_t>& vertices, std::uint64_t label) {
  if (vertices.empty()) {
    return false;
  }
  const std::uint32_t c = class_of[vertices.front()];
  auto& members = classes[c].members;
  if (vertices.size() >= members.size()) {
    return false;
  }
  std::vector<std::uint32_t> taken = vertices;
  std::sort(taken.begin(), taken.end());
  std::vector<std::uint32_t> rest;
  std::set_difference(members.begin(), members.end(), taken.begin(), taken.end(), std::back_inserter(rest));
  members = std::move(rest);
  const auto index = static_cast<std::uint32_t>(classes.size());
  for (const auto v : taken) {
    class_of[v] = index;
  }
  moved.insert(moved.end(), taken.begin(), taken.end());
  classes.push_back(Class{std::move(taken), label, false});
  return true;
}

bool Partition::combine_illegal() {
  bool all_legal = true;
  for (std::size_t c = 0; c < classes.size() && all_legal; ++c) {
    all_legal = legal(c);
  }
  if (all_legal) {  // nothing to combine: the classes stay where they are
    for (auto& cls : classes) {
      cls.illegal = false;
    }
    return false;
  }
  std::vector<std::uint32_t> merged;
  std::vector<Class> kept;
  for (std::size_t c = 0; c < classes.size(); ++c) {
    if (legal(c)) {
      kept.push_back(std::move(classes[c]));
      kept.back().illegal = false;
    } else {
      merged.insert(merged.end(), classes[c].members.begin(), classes[c].members.end());
    }
  }
  if (merged.empty()) {
    classes = std::move(kept);
    return false;
  }
  std::sort(merged.begin(), merged.end());
  classes.clear();
  classes.push_back(Class{std::move(merged), 0, true});
  std::move(kept.begin(), kept.end(), std::back_inserter(classes));
  rebuild_class_of();
  return true;
}

}  // namespace cmp

namespace {

using cmp::Partition;
using Signature = std::vector<std::pair<std::uint64_t, std::uint32_t>>;
using Group = std::vector<std::uint32_t>;

/// Groups `vertices` (in vertex order) into classes by `group_key`, classes
/// ordered by their first vertex.
void build_classes(Partition& partition, const std::vector<std::uint64_t>& group_key, std::uint32_t count) {
  std::vector<std::uint32_t> order(count);
  std::iota(order.begin(), order.end(), 0U);
  std::stable_sort(order.begin(), order.end(),
                   [&group_key](std::uint32_t a, std::uint32_t b) { return group_key[a] < group_key[b]; });
  partition.classes.clear();
  for (std::size_t i = 0; i < order.size(); ++i) {
    if (i == 0 || group_key[order[i]] != group_key[order[i - 1]]) {
      partition.classes.emplace_back();
    }
    partition.classes.back().members.push_back(order[i]);
  }
  std::sort(partition.classes.begin(), partition.classes.end(),
            [](const cmp::Class& a, const cmp::Class& b) { return a.members.front() < b.members.front(); });
  partition.class_of.assign(count, 0);
  partition.rebuild_class_of();
}

/// Buffers reused by every signature comparison of one partition's split, so
/// that comparing a run allocates nothing (M9 R12, `flat50k`).
struct SignatureScratch {
  Signature first;
  Signature other;
};

/// True when every vertex of `run` (one run of equal keys of one class) has
/// one signature. The fresh members of a class share a signature
/// (Partition::stale), so only the stale ones are compared, against a fresh
/// member when there is one.
template <typename SignatureOf>
bool same_signatures(const Group& run, const std::vector<std::uint8_t>& stale, const SignatureOf& signature_of,
                     SignatureScratch& scratch) {
  const auto fresh = std::find_if(run.begin(), run.end(), [&stale](std::uint32_t v) { return stale[v] == 0; });
  const std::uint32_t reference = fresh != run.end() ? *fresh : run.front();
  bool computed = false;
  return std::all_of(run.begin(), run.end(), [&](std::uint32_t v) {
    if (v == reference || stale[v] == 0) {
      return true;
    }
    if (!computed) {
      signature_of(reference, scratch.first);
      computed = true;
    }
    signature_of(v, scratch.other);
    return scratch.other == scratch.first;
  });
}

/// Appends the groups of equal signatures of `run` (a key collision).
template <typename SignatureOf>
void split_by_signature(const Group& run, const SignatureOf& signature_of, std::vector<Group>& groups) {
  std::vector<std::pair<Signature, std::uint32_t>> signed_run(run.size());
  for (std::size_t i = 0; i < run.size(); ++i) {
    signature_of(run[i], signed_run[i].first);
    signed_run[i].second = run[i];
  }
  std::sort(signed_run.begin(), signed_run.end());
  for (std::size_t i = 0; i < signed_run.size(); ++i) {
    if (i == 0 || signed_run[i].first != signed_run[i - 1].first) {
      groups.emplace_back();
    }
    groups.back().push_back(signed_run[i].second);
  }
}

/// Splits a run of equal keys by structural signature (Q-LVS-4); appends
/// the resulting groups.
template <typename SignatureOf>
void split_run(Group run, const std::vector<std::uint8_t>& stale, const SignatureOf& signature_of,
               SignatureScratch& scratch, std::vector<Group>& groups) {
  if (run.size() < 2 || same_signatures(run, stale, signature_of, scratch)) {
    groups.push_back(std::move(run));
    return;
  }
  split_by_signature(run, signature_of, groups);
}

/// The most frequent key of `members` when one key holds a majority (a
/// majority vote), else one of the keys.
std::uint64_t majority_key(const Group& members, const std::vector<std::uint64_t>& key) {
  std::uint64_t candidate = key[members.front()];
  std::size_t votes = 0;
  for (const auto v : members) {
    if (votes == 0) {
      candidate = key[v];
    }
    votes = key[v] == candidate ? votes + 1 : votes - 1;
  }
  return candidate;
}

/// The runs of equal keys of `members` (in vertex order), each in vertex
/// order; the order of the runs is not significant. Only the vertices
/// without the majority key are sorted: a long chain's class loses a few
/// vertices per round and is not sorted each round (M9 R12, `flat50k`).
std::vector<Group> key_runs(const Group& members, const std::vector<std::uint64_t>& key, std::uint64_t majority) {
  std::vector<Group> runs(1);
  Group rest;
  runs.front().reserve(members.size());
  for (const auto v : members) {
    (key[v] == majority ? runs.front() : rest).push_back(v);
  }
  std::stable_sort(rest.begin(), rest.end(), [&key](std::uint32_t a, std::uint32_t b) { return key[a] < key[b]; });
  for (std::size_t i = 0; i < rest.size(); ++i) {
    if (i == 0 || key[rest[i]] != key[rest[i - 1]]) {
      runs.emplace_back();
    }
    runs.back().push_back(rest[i]);
  }
  return runs;
}

/// The groups class `c` splits into (one group when it does not split).
template <typename SignatureOf>
std::vector<Group> class_groups(const Partition& partition, std::size_t c, const std::vector<std::uint64_t>& key,
                                const SignatureOf& signature_of, SignatureScratch& scratch) {
  const Group& members = partition.classes[c].members;
  const std::uint64_t majority = majority_key(members, key);
  std::vector<Group> groups;
  const bool one_key = std::all_of(members.begin(), members.end(), [&](std::uint32_t v) { return key[v] == majority; });
  if (one_key) {  // the common case: check the signatures in place
    if (same_signatures(members, partition.stale, signature_of, scratch)) {
      groups.emplace_back();
    } else {
      split_by_signature(members, signature_of, groups);
    }
    return groups;
  }
  for (auto& run : key_runs(members, key, majority)) {
    split_run(std::move(run), partition.stale, signature_of, scratch, groups);
  }
  return groups;
}

template <typename SignatureOf>
void split_class(Partition& partition, std::size_t c, const std::vector<std::uint64_t>& key,
                 const SignatureOf& signature_of, SignatureScratch& scratch, cmp::SplitMix64& rng) {
  std::vector<Group> groups = class_groups(partition, c, key, signature_of, scratch);
  for (const auto v : partition.classes[c].members) {
    partition.stale[v] = 0;  // each group now has one signature
  }
  if (groups.size() < 2) {
    return;
  }
  for (auto& group : groups) {
    if (!std::is_sorted(group.begin(), group.end())) {
      std::sort(group.begin(), group.end());
    }
  }
  std::sort(groups.begin(), groups.end(), [](const auto& a, const auto& b) { return a.front() < b.front(); });
  // Every group but the largest is recorded as moved: a neighbour of none
  // of them sees the class's vertices in one group, as before the split.
  const auto largest = std::max_element(groups.begin(), groups.end(),
                                        [](const auto& a, const auto& b) { return a.size() < b.size(); });
  for (auto group = groups.begin(); group != groups.end(); ++group) {
    if (group != largest) {
      partition.moved.insert(partition.moved.end(), group->begin(), group->end());
    }
  }
  partition.classes[c].members = std::move(groups.front());
  for (std::size_t g = 1; g < groups.size(); ++g) {
    const auto index = static_cast<std::uint32_t>(partition.classes.size());
    for (const auto v : groups[g]) {
      partition.class_of[v] = index;
    }
    partition.classes.push_back(cmp::Class{std::move(groups[g]), rng.next(), false});
  }
}

/// True when a round splits class `c` by its keys: a class of one vertex
/// cannot split, and a matched pair is kept unless `exhaustive`.
bool splits(const Partition& partition, std::size_t c, bool exhaustive) {
  return partition.classes[c].members.size() > 1 && (exhaustive || !partition.matched_pair(c));
}

template <typename SignatureOf>
void split_partition(Partition& partition, std::vector<std::uint64_t> key, const SignatureOf& signature_of,
                     bool exhaustive, cmp::SplitMix64& rng) {
  const std::size_t count = partition.classes.size();
  SignatureScratch scratch;
  for (std::size_t c = 0; c < count; ++c) {
    if (splits(partition, c, exhaustive)) {
      split_class(partition, c, key, signature_of, scratch, rng);
    }
  }
  partition.key = std::move(key);
}

/// Marks the vertices of `partition` whose signature may have changed since
/// their class was last split: the neighbours (`for_neighbours(v, mark)`) of
/// the vertices of `other` that changed class, or every vertex when the
/// classes of `other` were rebuilt, or when a class of `other` is left out
/// now (`excluding`) or was at the last split.
template <typename ForNeighbours>
void mark_stale(Partition& partition, Partition& other, bool excluding, const ForNeighbours& for_neighbours) {
  if (other.all_moved || excluding || partition.checked_with_exclusion) {
    partition.all_stale = true;
  }
  partition.checked_with_exclusion = excluding;
  if (partition.all_stale) {
    partition.stale.assign(partition.class_of.size(), 1);
    partition.all_stale = false;
  } else {
    for (const auto v : other.moved) {
      for_neighbours(v, [&partition](std::uint32_t u) { partition.stale[u] = 1; });
    }
  }
  other.moved.clear();
  other.all_moved = false;
}

}  // namespace

void Comparison::State::initial_partition() {
  devices.boundary = graph.devices1;
  nets.boundary = graph.nets1;
  devices.key = graph.dev_identity;
  std::vector<std::uint64_t> kinds(graph.dev_kind.begin(), graph.dev_kind.end());
  build_classes(devices, kinds, graph.devices);
  nets.key.assign(graph.nets, 0);
  for (std::uint32_t n = 0; n < graph.nets; ++n) {
    nets.key[n] = graph.net_offset[n + 1] - graph.net_offset[n];  // fanout
  }
  build_classes(nets, nets.key, graph.nets);
  bad_match = false;
  const bool illegal_devices = devices.combine_illegal();
  const bool illegal_nets = nets.combine_illegal();
  bad_match = illegal_devices || illegal_nets;
}

namespace {

/// Per class of `partition`: true when its vertices are left out of their
/// neighbours' keys and signatures (netgen-compat ON: the class is illegal).
/// Empty when nothing is left out.
std::vector<bool> excluded_classes(const Partition& partition, bool netgen_compat) {
  if (!netgen_compat) {
    return {};
  }
  std::vector<bool> excluded(partition.classes.size(), false);
  bool any = false;
  for (std::size_t c = 0; c < partition.classes.size(); ++c) {
    excluded[c] = partition.classes[c].illegal || !partition.legal(c);
    any = any || excluded[c];
  }
  return any ? excluded : std::vector<bool>{};
}

/// True when the class of vertex `v` of `partition` is left out.
bool left_out(const Partition& partition, const std::vector<bool>& excluded, std::uint32_t v) {
  return !excluded.empty() && excluded[partition.class_of[v]];
}

/// Per vertex of a partition: its class's label and whether its class is
/// left out, laid out by vertex so the key sums read them in one load.
struct VertexLabels {
  std::vector<std::uint64_t> label;
  std::vector<std::uint8_t> out;
};

VertexLabels vertex_labels(const Partition& partition, const std::vector<bool>& excluded) {
  VertexLabels result{std::vector<std::uint64_t>(partition.class_of.size(), 0),
                      std::vector<std::uint8_t>(partition.class_of.size(), 0)};
  for (std::size_t c = 0; c < partition.classes.size(); ++c) {
    const auto label = partition.classes[c].label;
    const std::uint8_t out = !excluded.empty() && excluded[c] ? 1U : 0U;
    for (const auto v : partition.classes[c].members) {
      result.label[v] = label;
      result.out[v] = out;
    }
  }
  return result;
}

/// "Device keys": previous key XOR the sum of (pin label XOR net-class label).
std::vector<std::uint64_t> device_keys(const cmp::Graph& graph, const Partition& devices, const Partition& nets,
                                       const std::vector<bool>& excluded, std::uint64_t mask) {
  const VertexLabels net_at = vertex_labels(nets, excluded);
  std::vector<std::uint64_t> keys(graph.devices);
  for (std::uint32_t d = 0; d < graph.devices; ++d) {
    std::uint64_t sum = 0;
    for (std::uint32_t p = graph.dev_offset[d]; p < graph.dev_offset[d + 1]; ++p) {
      const auto n = graph.dev_net[p];
      if (n != cmp::kNoVertex && net_at.out[n] == 0) {
        sum += graph.dev_label[p] ^ net_at.label[n];
      }
    }
    keys[d] = (devices.key[d] ^ sum) & mask;
  }
  return keys;
}

/// "Net keys": the sum of (pin label XOR new device key XOR device-class label).
/// A net key is read only to split the net's class in this round (net keys,
/// unlike device keys, do not carry over), so only the nets of classes that
/// split get one; the others stay 0 (M9 R12, `flat50k`: the supply nets'
/// tens of thousands of pins are not summed each round).
///
/// With `carry` (netgen-compat ON, row R15-LVS-1) a net's key is its previous
/// key (its fanout at first) XOR that sum, as a device's is, so the nets of
/// the combined illegal class keep apart what told them apart before
/// (NG-HIER-11: B, Y and VDD stay one class while A pairs with A).
std::vector<std::uint64_t> net_keys(const cmp::Graph& graph, const Partition& devices, const Partition& nets,
                                    const std::vector<bool>& excluded, std::uint64_t mask, bool exhaustive,
                                    bool carry) {
  std::vector<std::uint64_t> keys = carry ? nets.key : std::vector<std::uint64_t>(graph.nets, 0);
  for (std::size_t c = 0; c < nets.classes.size(); ++c) {
    if (!splits(nets, c, exhaustive)) {
      continue;
    }
    for (const auto n : nets.classes[c].members) {
      std::uint64_t sum = 0;
      for (std::uint32_t p = graph.net_offset[n]; p < graph.net_offset[n + 1]; ++p) {
        const auto d = graph.net_dev[p];
        if (!left_out(devices, excluded, d)) {
          sum += graph.net_label[p] ^ devices.key[d] ^ devices.classes[devices.class_of[d]].label;
        }
      }
      keys[n] = ((carry ? keys[n] : 0U) ^ sum) & mask;
    }
  }
  return keys;
}

/// The signature of device `d` into `signature` (its storage is reused).
void device_signature(const cmp::Graph& graph, const Partition& nets, const std::vector<bool>& excluded,
                      std::uint32_t d, Signature& signature) {
  signature.clear();
  for (std::uint32_t p = graph.dev_offset[d]; p < graph.dev_offset[d + 1]; ++p) {
    const auto n = graph.dev_net[p];
    if (n != cmp::kNoVertex && !left_out(nets, excluded, n)) {
      signature.emplace_back(graph.dev_label[p], nets.class_of[n]);
    }
  }
  std::sort(signature.begin(), signature.end());
}

/// The signature of net `n` into `signature` (its storage is reused).
void net_signature(const cmp::Graph& graph, const Partition& devices, const std::vector<bool>& excluded,
                   std::uint32_t n, Signature& signature) {
  signature.clear();
  for (std::uint32_t p = graph.net_offset[n]; p < graph.net_offset[n + 1]; ++p) {
    const auto d = graph.net_dev[p];
    if (!left_out(devices, excluded, d)) {
      signature.emplace_back(graph.net_label[p], devices.class_of[d]);
    }
  }
  std::sort(signature.begin(), signature.end());
}

void relabel(Partition& partition, cmp::SplitMix64& rng) {
  for (auto& c : partition.classes) {
    c.label = rng.next();
  }
}

}  // namespace

bool Comparison::State::round() {
  const auto before = std::make_pair(devices.classes.size(), nets.classes.size());
  relabel(devices, rng);
  relabel(nets, rng);
  const bool compat = options.netgen_compat;
  const auto nets_out = excluded_classes(nets, compat);
  mark_stale(devices, nets, !nets_out.empty(), [this](std::uint32_t n, const auto& mark) {
    for (std::uint32_t p = graph.net_offset[n]; p < graph.net_offset[n + 1]; ++p) {
      mark(graph.net_dev[p]);
    }
  });
  split_partition(
      devices, device_keys(graph, devices, nets, nets_out, options.key_mask),
      [&](std::uint32_t d, Signature& out) { device_signature(graph, nets, nets_out, d, out); }, exhaustive, rng);
  const auto devices_out = excluded_classes(devices, compat);
  mark_stale(nets, devices, !devices_out.empty(), [this](std::uint32_t d, const auto& mark) {
    for (std::uint32_t p = graph.dev_offset[d]; p < graph.dev_offset[d + 1]; ++p) {
      if (graph.dev_net[p] != cmp::kNoVertex) {
        mark(graph.dev_net[p]);
      }
    }
  });
  split_partition(
      nets, net_keys(graph, devices, nets, devices_out, options.key_mask, exhaustive, compat),
      [&](std::uint32_t n, Signature& out) { net_signature(graph, devices, devices_out, n, out); }, exhaustive, rng);
  const bool illegal_devices = devices.combine_illegal();
  const bool illegal_nets = nets.combine_illegal();
  bad_match = bad_match || illegal_devices || illegal_nets;
  return std::make_pair(devices.classes.size(), nets.classes.size()) == before;
}

bool Comparison::State::refine(bool stop_on_mismatch) {
  if (!initialized) {
    return false;
  }
  // A guard against a partition that cycles: every non-converging round
  // that does not cycle adds a class, so 2 x vertices rounds are plenty.
  const std::size_t limit = 2U * (static_cast<std::size_t>(graph.devices) + graph.nets) + 16U;
  for (std::size_t rounds = 0;; ++rounds) {
    if (options.cancel.requested()) {
      cancelled = true;
      diagnostics.push_back(diag::make(cmp_codes::kCancelled, "LVS comparison cancelled between refinement rounds"));
      return false;
    }
    if (round() || (stop_on_mismatch && bad_match)) {
      return true;
    }
    if (rounds >= limit) {
      if (!round_limit_reported) {
        round_limit_reported = true;
        diagnostics.push_back(diag::make(cmp_codes::kRoundLimit, "refinement stopped after " +
                                                                    std::to_string(rounds + 1) + " rounds"));
      }
      return true;
    }
  }
}

void Comparison::State::converge() {
  exhaustive = false;
  if (!refine(false)) {
    return;
  }
  exhaustive = true;
  refine(false);
}

}  // namespace hefesto::lvs
