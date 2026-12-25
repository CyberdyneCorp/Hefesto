// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal state of one comparison (lvs-comparison-algorithm): the
// bipartite graph, the device and net partitions, the seeded generator and
// the verification state. Vertex order is the spec's: devices of circuit 1
// then of circuit 2 in instance order; nets of circuit 1 then of circuit 2
// in increasing net number.
//
// Owner: LVSALG.

#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "hefesto/lvs/cmp/compare.hpp"

namespace hefesto::lvs::cmp {

inline constexpr std::uint32_t kNoVertex = 0xFFFF'FFFFU;

/// SplitMix64: the seeded deterministic generator of Q-LVS-4.
class SplitMix64 {
 public:
  explicit SplitMix64(std::uint64_t seed) : state_(seed) {}
  std::uint64_t next() noexcept {
    state_ += 0x9E37'79B9'7F4A'7C15ULL;
    return mix(state_);
  }
  static std::uint64_t mix(std::uint64_t z) noexcept {
    z = (z ^ (z >> 30U)) * 0xBF58'476D'1CE4'E5B9ULL;
    z = (z ^ (z >> 27U)) * 0x94D0'49BB'1331'11EBULL;
    return z ^ (z >> 31U);
  }

 private:
  std::uint64_t state_;
};

/// The comparison graph ("Comparison graph"). Device pins are stored per
/// pin position (kNoVertex for a pin on no net); net pins are the device
/// pins that are on a net.
struct Graph {
  std::uint32_t devices1 = 0;  // devices of circuit 1
  std::uint32_t devices = 0;
  std::uint32_t nets1 = 0;
  std::uint32_t nets = 0;

  std::vector<std::uint32_t> dev_offset;  // devices + 1
  std::vector<std::uint32_t> dev_net;     // net vertex per pin, or kNoVertex
  std::vector<std::uint64_t> dev_label;   // pin label per pin
  std::vector<std::uint32_t> dev_instance;
  std::vector<std::uint64_t> dev_identity;
  std::vector<std::uint32_t> dev_kind;  // interned canonical class name

  std::vector<std::uint32_t> net_offset;  // nets + 1
  std::vector<std::uint32_t> net_dev;     // device vertex per pin
  std::vector<std::uint64_t> net_label;   // the pin's label
  std::vector<NetId> net_id;
  std::vector<bool> net_port;

  [[nodiscard]] bool first_device(std::uint32_t d) const noexcept { return d < devices1; }
  [[nodiscard]] bool first_net(std::uint32_t n) const noexcept { return n < nets1; }
};

struct Class {
  std::vector<std::uint32_t> members;  // vertex order
  std::uint64_t label = 0;
  bool illegal = false;
};

struct Partition {
  std::vector<Class> classes;  // class order
  std::vector<std::uint32_t> class_of;
  std::vector<std::uint64_t> key;
  std::uint32_t boundary = 0;  // the first vertex of circuit 2

  // Incremental signature check (M9 R12, `flat50k`). Invariant: the
  // members of a class that are not `stale` have one signature. A vertex
  // becomes stale when a neighbour changes class (`moved` of the other
  // partition) and fresh when its class is split again.
  std::vector<std::uint32_t> moved;  // changed class; not yet seen by the other partition
  bool all_moved = true;             // every class index may have changed
  std::vector<std::uint8_t> stale;   // per vertex
  bool all_stale = true;
  bool checked_with_exclusion = false;  // a neighbour class was left out at the last split

  /// (vertices of circuit 1, vertices of circuit 2) in class `c`.
  [[nodiscard]] std::pair<std::size_t, std::size_t> counts(std::size_t c) const;
  [[nodiscard]] bool legal(std::size_t c) const;
  [[nodiscard]] bool matched_pair(std::size_t c) const;
  [[nodiscard]] bool symmetric(std::size_t c) const;
  /// Moves `vertices` (all of one class) into a new class at the end of
  /// class order; false (no change) when they are the whole class.
  bool split_out(const std::vector<std::uint32_t>& vertices, std::uint64_t label);
  /// Combines every illegal class into one class first in class order;
  /// true when there was one.
  bool combine_illegal();
  void rebuild_class_of();
};

}  // namespace hefesto::lvs::cmp

namespace hefesto::lvs {

struct Comparison::State {
  const NetlistDb* db1 = nullptr;
  const NetlistDb* db2 = nullptr;
  const Cell* cell1 = nullptr;
  const Cell* cell2 = nullptr;
  CompareOptions options;
  bool case_insensitive = true;

  cmp::Graph graph;
  cmp::Partition devices;
  cmp::Partition nets;
  cmp::SplitMix64 rng{0};
  bool initialized = false;
  bool exhaustive = false;
  bool bad_match = false;
  bool cancelled = false;
  bool round_limit_reported = false;

  /// The last property check of a device pair, keyed by its circuit-1
  /// vertex. A pair that passed is not checked again; one that failed is
  /// checked again at each verification and its entry replaced (R3-7 a).
  struct CheckedPair {
    std::uint32_t partner = 0;
    PairCheck check;
  };
  std::map<std::uint32_t, CheckedPair> checked;
  /// Circuit-1 vertices in the order their pair was first checked: the
  /// order of the property report.
  std::vector<std::uint32_t> checked_order;
  PropertyState property_state = PropertyState::none;
  std::vector<PropertyError> property_errors;
  std::vector<std::string> property_report;
  std::vector<LogLine> log;
  std::vector<diag::Diagnostic> diagnostics;

  // graph.cpp
  void build();
  [[nodiscard]] const Cell& cell_of_device(std::uint32_t d) const;
  [[nodiscard]] const Instance& instance_of(std::uint32_t d) const;
  [[nodiscard]] const Cell& class_of_device(std::uint32_t d) const;
  [[nodiscard]] std::string device_name(std::uint32_t d) const;
  [[nodiscard]] std::string net_name(std::uint32_t n) const;

  // refine.cpp
  void initial_partition();
  bool round();
  /// Refines until a round converges (or, with `stop_on_mismatch`, the
  /// bad-match condition is raised), polling the cancel token between
  /// rounds; false when cancelled.
  bool refine(bool stop_on_mismatch);
  void converge();

  // verify.cpp
  int classify();
  void check_properties();
  /// Rebuilds property_state, property_report and property_errors from the
  /// remembered checks.
  void collect_properties();
  [[nodiscard]] bool port_errors() const;
  [[nodiscard]] std::size_t symmetry_count() const;
  [[nodiscard]] bool properties_match(std::uint32_t a, std::uint32_t b) const;
  [[nodiscard]] PairResult make_result(int value) const;
  [[nodiscard]] Matching matching() const;
  /// True when the pair is a mismatch: the bad-match condition or an
  /// illegal class.
  [[nodiscard]] bool mismatched() const;
  /// True when a net of net class `c` is on a pin of a device whose class is
  /// illegal (a matched net pair next to a mismatched device, NG-HIER-07;
  /// row R6-17).
  [[nodiscard]] bool touches_illegal_device(std::size_t c) const;
  /// The classes of `partition` the mismatch reports list (see
  /// Comparison::illegal_net_classes), each vertex mapped by `id_of`; a
  /// matched pair is listed when `also_listed(c)` holds.
  template <typename IdOf, typename AlsoListed>
  [[nodiscard]] std::vector<PartitionClass> mismatch_classes(const cmp::Partition& partition, const IdOf& id_of,
                                                             const AlsoListed& also_listed) const {
    std::vector<PartitionClass> result;
    if (!initialized || !mismatched()) {
      return result;
    }
    for (std::size_t c = 0; c < partition.classes.size(); ++c) {
      const auto [a, b] = partition.counts(c);
      if (a == b && a < 2 && !partition.classes[c].illegal && !also_listed(c)) {
        continue;  // a matched pair
      }
      PartitionClass& out = result.emplace_back();
      for (const auto v : partition.classes[c].members) {
        (v < partition.boundary ? out.first : out.second).push_back(id_of(v));
      }
    }
    return result;
  }

  // resolve.cpp
  PairResult resolve();
};

}  // namespace hefesto::lvs
