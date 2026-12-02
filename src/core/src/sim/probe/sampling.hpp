// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Reading a completed job's stored vectors for the probes, the operating-
// point annotation and the 3D feed (design D13; simulation-ui-and-
// crossprobe "Data feed to 3D overlays"). Added in M9 R5. Internal to
// sim/probe.
//
// Vector names: a node's vector is the one whose name equals the node's
// `simName`, or `v(<simName>)`, case-insensitively ("Probing a layout net",
// step 4; ngspice's own vectors are bare node names, a raw file's read back
// as `v(<node>)`).
//
// Sampling: a plot whose first vector holds one point is an `op` result and
// is read at that point whatever the time. Otherwise the first vector is
// the plot scale, and a value at `time` is interpolated linearly between
// the two samples around it (the first such segment in scale order, which
// may run either way); a time outside the scale is SIM-PROBE-006, never
// clamped. Complex plots (`ac`, `noise`) are SIM-PROBE-012.
//
// Owner: SIMPROBE.

#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/sim/engine/job.hpp"

namespace hefesto::sim::probe_detail {

/// The vectors of a completed job; SIM-PROBE-005 otherwise.
[[nodiscard]] diag::Outcome<const std::vector<Vector>*> completed_vectors(const Job& job);

/// The job's net-name map; SIM-PROBE-007 when it has none (a raw or
/// imported deck, or a spice source).
[[nodiscard]] diag::Outcome<const NetNameMap*> name_map(const Job& job);

/// Added in M9 R7 (SIMLAYOUT): true for the entry that carries a layout
/// net's value: its net entry, or, for a net `extresist` killed (only rnode
/// entries), its first rnode entry by rnode name.
[[nodiscard]] bool net_value_entry(const NetNameMap& map, const NetNameEntry& entry);

/// Where `time` lies: sample `index`, and `fraction` of the way to the next.
struct SamplePoint {
  std::size_t index = 0;
  double fraction = 0.0;
};

/// The sample point of `time` in `vectors` (SIM-PROBE-006, SIM-PROBE-012).
[[nodiscard]] diag::Outcome<SamplePoint> locate(const std::vector<Vector>& vectors, double time);

/// The value of `v` at `at` (the real part).
[[nodiscard]] double value_at(const Vector& v, SamplePoint at) noexcept;

/// A case-insensitive index of node vectors by name; `v(<node>)` is also
/// found as `<node>`. The first vector of a name wins.
class VectorIndex {
 public:
  explicit VectorIndex(const std::vector<Vector>& vectors);
  /// The vector of node `name`, nullptr when none was saved.
  [[nodiscard]] const Vector* find(std::string_view name) const;

 private:
  const std::vector<Vector>* vectors_;
  std::unordered_map<std::string, std::size_t> by_name_;
};

/// `name` in ASCII lower case.
[[nodiscard]] std::string lower(std::string_view name);

}  // namespace hefesto::sim::probe_detail
