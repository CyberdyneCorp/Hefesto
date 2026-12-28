// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Eigen side of the grid solver (design D7): the sparse matrix type,
// the symbolic non-zero count of the AMD-ordered Cholesky factor (computed
// before any factor storage is allocated, for the memory estimate), and the
// two numeric paths. Only solver sources include this header (Eigen is
// compiled with EIGEN_MPL2_ONLY and EIGEN_DONT_PARALLELIZE, target
// hefesto::eigen).
//
// Owner: SOLVER.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <Eigen/IterativeLinearSolvers>
#include <Eigen/OrderingMethods>
#include <Eigen/SparseCholesky>
#include <Eigen/SparseCore>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/reliability/solver/solver.hpp"
#include "reliability/solver/system.hpp"

namespace hefesto::reliability::solver_detail {

using Index = std::int64_t;
using Matrix = Eigen::SparseMatrix<double, Eigen::ColMajor, Index>;
using Vector = Eigen::VectorXd;
using Cholesky = Eigen::SimplicialLLT<Matrix, Eigen::Lower, Eigen::AMDOrdering<Index>>;
using Preconditioner = Eigen::IncompleteCholesky<double, Eigen::Lower, Eigen::AMDOrdering<Index>>;
using ConjugateGradient = Eigen::ConjugateGradient<Matrix, Eigen::Lower | Eigen::Upper, Preconditioner>;

/// The matrix of `entries` (n x n), duplicates summed in entry order.
[[nodiscard]] Matrix to_matrix(std::size_t n, const std::vector<Entry>& entries);

/// The CG estimate from counts only (no assembly): (6 nnz + 8 n) doubles.
[[nodiscard]] std::uint64_t cg_bytes(std::uint64_t n, std::uint64_t nnz) noexcept;
/// The Cholesky estimate: the factor's symbolic non-zeros after the AMD
/// ordering (values and indices), the permuted copy and the work vectors.
[[nodiscard]] std::uint64_t cholesky_bytes(const Matrix& a);

/// Solves A x = b by the chosen method; REL-IR-005 when CG does not
/// converge within 10 n iterations.
struct Solved {
  Vector x;
  std::size_t iterations = 0;
  Method method = Method::cholesky;  // CG when the factorisation failed
};
[[nodiscard]] diag::Outcome<Solved> solve_with(const Matrix& a, const Vector& b, Method method,
                                               const std::string& net);

/// The method of "Grid solver" step 5 for a matrix whose CG estimate fits:
/// Cholesky when forced or when its estimate fits the budget, else CG.
[[nodiscard]] Method choose_method(const Matrix& a, const SolverOptions& options);

/// REL-IR-020 when even the CG estimate exceeds the budget.
[[nodiscard]] diag::Status check_budget(std::uint64_t cg_estimate, const SolverOptions& options,
                                        const std::string& net);

}  // namespace hefesto::reliability::solver_detail
