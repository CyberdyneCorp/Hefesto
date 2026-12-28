// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The reduced nodal system of "Grid solver" steps 1-4 (design D7), free of
// Eigen types: merging (union-find over R = 0), sources, floating parts and
// the canonical assembly into triplets. solve.cpp and transient.cpp turn it
// into Eigen matrices.
//
// Owner: SOLVER.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/reliability/solver/solver.hpp"

namespace hefesto::reliability::solver_detail {

inline constexpr std::int64_t kNone = -1;

struct Entry {
  std::int64_t row = 0;
  std::int64_t col = 0;
  double value = 0.0;
};

/// Node bookkeeping after merging: each node's representative, the
/// unknown index of each node (kNone when fixed or floating), the fixed
/// voltage of fixed nodes, and the floating components.
struct NodeMap {
  std::vector<std::size_t> rep;
  std::vector<std::int64_t> unknown;
  std::vector<double> fixed_v;  // NaN when the node is not fixed
  std::vector<bool> floating;
  std::vector<std::vector<std::size_t>> floating_parts;  // node lists, canonical order
  std::vector<std::size_t> canonical;                    // node indices in code-point order of names
  std::size_t unknowns = 0;
};

/// The assembled system: G (full symmetric triplets in canonical summation
/// order), the source part of b, and the diagonal capacitance.
struct System {
  NodeMap map;
  std::vector<Entry> g;
  std::vector<double> source_b;
  std::vector<double> cap;
};

/// Steps 1-3: REL-IR-002 for a negative or non-finite resistance or source
/// resistance, or a node index out of range; merging, fixing, floating.
[[nodiscard]] diag::Outcome<NodeMap> map_nodes(const Grid& grid);

/// The non-zero count of G after map_nodes (diagonal plus both triangles;
/// parallel resistors are counted once each, so this is an upper bound).
[[nodiscard]] std::uint64_t nonzero_bound(const Grid& grid, const NodeMap& map);

/// Step 4: the canonical assembly.
[[nodiscard]] System assemble(const Grid& grid, NodeMap map);

/// b = source part minus each node's load, per unknown.
[[nodiscard]] std::vector<double> rhs(const System& system, std::span<const double> loads_a);

/// Node voltages from the unknowns' values (NaN for floating nodes).
[[nodiscard]] std::vector<double> expand(const System& system, std::span<const double> x);

/// REL-IR-003, one warning per floating part, with its load current.
[[nodiscard]] std::vector<FloatingPart> report_floating(const Grid& grid, const NodeMap& map,
                                                        std::span<const double> loads_a, diag::DiagnosticSink& sink);

}  // namespace hefesto::reliability::solver_detail
