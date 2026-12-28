// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The grid solver (capability reliability-ir-drop, "Grid solver",
// "Dynamic analysis", "Performance and memory"; openspec/changes/
// m10-reliability design D4, D7): merging of zero resistors, sources,
// floating parts (REL-IR-002, -003), canonical assembly, sparse Cholesky
// with an approximate-minimum-degree ordering or conjugate gradients with an
// incomplete-Cholesky preconditioner (REL-IR-005), the memory estimate and
// budget (REL-IR-020), and backward-Euler or trapezoidal stepping with the
// factorisation reused while the step is bit-equal. Eigen 3.4.0 in
// MPL-2.0-only mode does the numeric work on one thread (D-39,
// Q-RELIABILITY-20); no Eigen type appears in this header. Pure: no
// session, no files (design "Area contracts").
//
// Units: Ω, V, A, F, s. A load current is positive when it flows from the
// grid into the device ("Load current sources").
//
// Owner: SOLVER.

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/reliability/common.hpp"

namespace hefesto::reliability {

struct GridResistor {
  std::size_t a = 0;
  std::size_t b = 0;
  double ohms = 0.0;
};

/// A supply source point: R_s = 0 fixes the node at `volts`; R_s > 0 adds
/// 1/R_s from the node to an ideal `volts`.
struct GridSource {
  std::size_t node = 0;
  double volts = 0.0;
  double series_ohms = 0.0;
};

struct GridPoint {
  double x_um = 0.0;
  double y_um = 0.0;
};

/// One supply net's analysis network as the solver sees it.
struct Grid {
  std::string net;
  /// Node names; the canonical order is code-point order of these names.
  std::vector<std::string> node_names;
  std::vector<GridResistor> resistors;
  std::vector<GridSource> sources;
  /// Node capacitance in F (dynamic runs); empty means 0 everywhere.
  std::vector<double> node_cap;
  /// Node positions for the REL-IR-003 bounding box; may be empty.
  std::vector<GridPoint> positions;
};

enum class Method : std::uint8_t { cholesky, cg };
enum class Integration : std::uint8_t { backward_euler, trapezoidal };

/// The analysis memory budget of "Performance and memory": 1.5 GiB on
/// iPadOS, otherwise half of the physical memory.
[[nodiscard]] std::uint64_t default_memory_budget(std::uint64_t physical_bytes, bool ipados) noexcept;

struct SolverOptions {
  /// The analysis memory budget in bytes (injectable for tests).
  std::uint64_t budget_bytes = std::uint64_t{1} << 31;
  /// Force a method (tests); nullopt: Cholesky when its estimate fits.
  std::optional<Method> force;
  CancelToken cancel;
};

/// A connected part with no source (REL-IR-003).
struct FloatingPart {
  std::size_t nodes = 0;
  double load_a = 0.0;
  std::optional<GridPoint> lo;
  std::optional<GridPoint> hi;
};

struct SolveResult {
  /// Node voltages in V, in the Grid's node order; NaN for floating nodes
  /// ("its nodes SHALL have no drop value").
  std::vector<double> v;
  Method method = Method::cholesky;
  std::size_t iterations = 0;
  std::vector<FloatingPart> floating;
};

/// The memory the factorisation or the iteration needs, in bytes
/// (Cholesky: from the symbolic non-zero count of the AMD-ordered factor;
/// CG: 6 nnz + 8 n doubles), for the grid after merging and elimination.
struct MemoryEstimate {
  std::uint64_t cholesky = 0;
  std::uint64_t cg = 0;
};
[[nodiscard]] diag::Outcome<MemoryEstimate> estimate_bytes(const Grid& grid);

/// A static solve of G v = b with `loads_a` (one per node, A).
[[nodiscard]] diag::Outcome<SolveResult> solve_static(const Grid& grid, std::span<const double> loads_a,
                                                      const SolverOptions& options, diag::DiagnosticSink& sink);

/// Time stepping of "Dynamic analysis": C dv/dt + G v = b. The initial
/// state is the static solution with the first loads; each step solves
/// (G + C/h) (backward Euler) or (G + 2C/h) (trapezoidal), factorising
/// again only when h differs bit for bit from the previous step's.
class TransientSolver {
 public:
  [[nodiscard]] static diag::Outcome<TransientSolver> create(const Grid& grid, Integration integration,
                                                             const SolverOptions& options, diag::DiagnosticSink& sink);
  TransientSolver(TransientSolver&&) noexcept;
  TransientSolver& operator=(TransientSolver&&) noexcept;
  ~TransientSolver();

  /// The static solution with `loads_a` as the state at t1.
  [[nodiscard]] diag::Status start(std::span<const double> loads_a);
  /// One step of length h to the loads `loads_a` at the next time point.
  [[nodiscard]] diag::Status step(double h, std::span<const double> loads_a);
  /// Node voltages after the last start() or step(); NaN for floating nodes.
  [[nodiscard]] const std::vector<double>& voltages() const noexcept;
  /// How many numeric factorisations were done (factor reuse is tested).
  [[nodiscard]] std::size_t factorisations() const noexcept;

 private:
  struct Impl;
  explicit TransientSolver(std::unique_ptr<Impl> impl);
  std::unique_ptr<Impl> impl_;
};

}  // namespace hefesto::reliability
