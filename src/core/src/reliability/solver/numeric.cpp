// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Eigen numeric work of the grid solver (capability reliability-ir-drop,
// "Grid solver" step 5, "Performance and memory"; design D7).
//
// Owner: SOLVER.

#include "reliability/solver/numeric.hpp"

#include <string>

#include "hefesto/reliability/codes.hpp"

namespace hefesto::reliability::solver_detail {

Matrix to_matrix(std::size_t n, const std::vector<Entry>& entries) {
  std::vector<Eigen::Triplet<double, Index>> triplets;
  triplets.reserve(entries.size());
  for (const Entry& e : entries) {
    triplets.emplace_back(e.row, e.col, e.value);
  }
  Matrix a(static_cast<Index>(n), static_cast<Index>(n));
  a.setFromTriplets(triplets.begin(), triplets.end());
  a.makeCompressed();
  return a;
}

std::uint64_t cg_bytes(std::uint64_t n, std::uint64_t nnz) noexcept {
  return (6 * nnz + 8 * n) * sizeof(double);
}

namespace {

/// Eigen's SimplicialCholesky analyzePattern count (elimination tree and
/// row subtrees) on the permuted matrix, without allocating the factor.
std::uint64_t factor_nonzeros(const Matrix& permuted) {
  const Index n = permuted.cols();
  std::vector<Index> parent(static_cast<std::size_t>(n), -1);
  std::vector<Index> tags(static_cast<std::size_t>(n), -1);
  std::uint64_t count = static_cast<std::uint64_t>(n);  // the diagonal
  for (Index k = 0; k < n; ++k) {
    tags[static_cast<std::size_t>(k)] = k;
    for (Matrix::InnerIterator it(permuted, k); it; ++it) {
      for (Index i = it.index(); i < k && tags[static_cast<std::size_t>(i)] != k;
           i = parent[static_cast<std::size_t>(i)]) {
        if (parent[static_cast<std::size_t>(i)] == -1) {
          parent[static_cast<std::size_t>(i)] = k;
        }
        ++count;
        tags[static_cast<std::size_t>(i)] = k;
      }
    }
  }
  return count;
}

}  // namespace

std::uint64_t cholesky_bytes(const Matrix& a) {
  Eigen::PermutationMatrix<Eigen::Dynamic, Eigen::Dynamic, Index> perm;
  Eigen::AMDOrdering<Index> amd;
  amd(a, perm);
  Matrix permuted(a.rows(), a.cols());
  permuted = a.twistedBy(perm.inverse());
  const auto n = static_cast<std::uint64_t>(a.cols());
  const std::uint64_t nnz_l = factor_nonzeros(permuted);
  const auto nnz_a = static_cast<std::uint64_t>(a.nonZeros());
  return nnz_l * (sizeof(double) + sizeof(Index)) + nnz_a * (sizeof(double) + sizeof(Index)) +
         n * (4 * sizeof(Index) + 2 * sizeof(double));
}

diag::Status check_budget(std::uint64_t cg_estimate, const SolverOptions& options, const std::string& net) {
  if (cg_estimate <= options.budget_bytes) {
    return diag::Done{};
  }
  return diag::make_native(codes::kIrMemory, "net " + net + ": the solver needs an estimated " +
                                                 std::to_string(cg_estimate) + " bytes, above the analysis memory "
                                                                               "budget of " +
                                                 std::to_string(options.budget_bytes) + " bytes");
}

Method choose_method(const Matrix& a, const SolverOptions& options) {
  if (options.force) {
    return *options.force;
  }
  return cholesky_bytes(a) <= options.budget_bytes ? Method::cholesky : Method::cg;
}

diag::Outcome<Solved> solve_with(const Matrix& a, const Vector& b, Method method, const std::string& net) {
  if (a.cols() == 0) {
    return Solved{Vector{}, 0, method};
  }
  if (method == Method::cholesky) {
    Cholesky llt(a);
    if (llt.info() == Eigen::Success) {
      return Solved{llt.solve(b), 0, Method::cholesky};
    }
  }
  ConjugateGradient cg;
  const Index n = a.cols();
  cg.setTolerance(1e-10);
  cg.setMaxIterations(10 * n);
  cg.compute(a);
  Vector x = cg.solve(b);
  if (cg.info() != Eigen::Success) {
    return diag::make_native(codes::kIrNoConvergence, "net " + net + ": conjugate gradients did not converge within " +
                                                          std::to_string(10 * n) + " iterations");
  }
  return Solved{std::move(x), static_cast<std::size_t>(cg.iterations()), Method::cg};
}

}  // namespace hefesto::reliability::solver_detail
