// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Static solve, memory estimate and transient stepping (capability
// reliability-ir-drop, "Grid solver", "Dynamic analysis", "Performance and
// memory"; design D7). The budget check runs on counts before the matrix is
// assembled, so a grid that cannot fit fails with REL-IR-020 before any
// large allocation.
//
// Owner: SOLVER.

#include <cstring>
#include <optional>
#include <string>
#include <utility>

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/solver/solver.hpp"
#include "reliability/solver/numeric.hpp"
#include "reliability/solver/system.hpp"

namespace hefesto::reliability {

using namespace solver_detail;

std::uint64_t default_memory_budget(std::uint64_t physical_bytes, bool ipados) noexcept {
  constexpr std::uint64_t kIpadBudget = std::uint64_t{3} << 29;  // 1.5 GiB
  return ipados ? kIpadBudget : physical_bytes / 2;
}

namespace {

/// map_nodes, the count-only budget check, then the assembly.
diag::Outcome<System> prepared(const Grid& grid, const SolverOptions& options) {
  auto map = map_nodes(grid);
  if (!map.ok()) {
    return map.error();
  }
  const std::uint64_t n = map.value().unknowns;
  if (auto st = check_budget(cg_bytes(n, nonzero_bound(grid, map.value())), options, grid.net); !st.ok()) {
    return st.error();
  }
  return assemble(grid, std::move(map).value());
}

Vector to_vector(const std::vector<double>& v) {
  return Eigen::Map<const Vector>(v.data(), static_cast<Eigen::Index>(v.size()));
}

std::span<const double> as_span(const Vector& v) {
  return {v.data(), static_cast<std::size_t>(v.size())};
}

}  // namespace

diag::Outcome<MemoryEstimate> estimate_bytes(const Grid& grid) {
  auto map = map_nodes(grid);
  if (!map.ok()) {
    return map.error();
  }
  MemoryEstimate e;
  e.cg = cg_bytes(map.value().unknowns, nonzero_bound(grid, map.value()));
  const System s = assemble(grid, std::move(map).value());
  e.cholesky = cholesky_bytes(to_matrix(s.map.unknowns, s.g));
  return e;
}

diag::Outcome<SolveResult> solve_static(const Grid& grid, std::span<const double> loads_a, const SolverOptions& options,
                                        diag::DiagnosticSink& sink) {
  auto system = prepared(grid, options);
  if (!system.ok()) {
    return system.error();
  }
  const System& s = system.value();
  const Matrix a = to_matrix(s.map.unknowns, s.g);
  auto solved = solve_with(a, to_vector(rhs(s, loads_a)), choose_method(a, options), grid.net);
  if (!solved.ok()) {
    return solved.error();
  }
  SolveResult r;
  r.v = expand(s, as_span(solved.value().x));
  r.method = solved.value().method;
  r.iterations = solved.value().iterations;
  r.floating = report_floating(grid, s.map, loads_a, sink);
  return r;
}

struct TransientSolver::Impl {
  System system;
  Matrix g;
  Vector cap;  // per unknown
  Integration integration = Integration::backward_euler;
  SolverOptions options;
  std::string net;
  Vector x;
  Vector b_prev;  // the load and source terms at the previous time point
  std::vector<double> v;
  std::optional<double> factored_h;
  Cholesky llt;
  ConjugateGradient cg;
  Method method = Method::cholesky;
  std::size_t factorisations = 0;

  [[nodiscard]] Matrix step_matrix(double h) const {
    const double scale = integration == Integration::trapezoidal ? 2.0 / h : 1.0 / h;
    Matrix m = g;
    for (Eigen::Index i = 0; i < cap.size(); ++i) {
      m.coeffRef(i, i) += scale * cap[i];
    }
    return m;
  }

  /// Factorises G + C/h (or G + 2C/h) unless h equals the last one bit for bit.
  diag::Status factor(double h) {
    if (factored_h && std::memcmp(&*factored_h, &h, sizeof h) == 0) {
      return diag::Done{};
    }
    const Matrix m = step_matrix(h);
    method = choose_method(m, options);
    if (method == Method::cholesky) {
      llt.compute(m);
      method = llt.info() == Eigen::Success ? Method::cholesky : Method::cg;
    }
    if (method == Method::cg) {
      cg.setTolerance(1e-10);
      cg.setMaxIterations(10 * m.cols());
      cg.compute(m);
    }
    factored_h = h;
    ++factorisations;
    return diag::Done{};
  }

  diag::Outcome<Vector> solve(const Vector& rhs_vector) {
    if (method == Method::cholesky) {
      return Vector{llt.solve(rhs_vector)};
    }
    Vector out = cg.solve(rhs_vector);
    if (cg.info() != Eigen::Success) {
      return diag::make_native(codes::kIrNoConvergence, "net " + net + ": conjugate gradients did not converge");
    }
    return out;
  }
};

TransientSolver::TransientSolver(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
TransientSolver::TransientSolver(TransientSolver&&) noexcept = default;
TransientSolver& TransientSolver::operator=(TransientSolver&&) noexcept = default;
TransientSolver::~TransientSolver() = default;

diag::Outcome<TransientSolver> TransientSolver::create(const Grid& grid, Integration integration,
                                                       const SolverOptions& options, diag::DiagnosticSink& sink) {
  auto system = prepared(grid, options);
  if (!system.ok()) {
    return system.error();
  }
  auto impl = std::make_unique<Impl>();
  impl->system = std::move(system).value();
  impl->g = to_matrix(impl->system.map.unknowns, impl->system.g);
  impl->cap = to_vector(impl->system.cap);
  impl->integration = integration;
  impl->options = options;
  impl->net = grid.net;
  (void)report_floating(grid, impl->system.map, {}, sink);
  return TransientSolver(std::move(impl));
}

diag::Status TransientSolver::start(std::span<const double> loads_a) {
  Impl& m = *impl_;
  const Vector b = to_vector(rhs(m.system, loads_a));
  auto solved = solve_with(m.g, b, choose_method(m.g, m.options), m.net);
  if (!solved.ok()) {
    return solved.error();
  }
  m.x = std::move(solved.value().x);
  m.b_prev = b;
  m.v = expand(m.system, as_span(m.x));
  return diag::Done{};
}

diag::Status TransientSolver::step(double h, std::span<const double> loads_a) {
  Impl& m = *impl_;
  if (auto st = m.factor(h); !st.ok()) {
    return st;
  }
  const Vector b = to_vector(rhs(m.system, loads_a));
  Vector r;
  if (m.integration == Integration::trapezoidal) {
    // (G + 2C/h) v1 = (2C/h - G) v0 + b0 + b1
    r = (2.0 / h) * m.cap.cwiseProduct(m.x) - m.g * m.x + m.b_prev + b;
  } else {
    // (G + C/h) v1 = (C/h) v0 + b1
    r = (1.0 / h) * m.cap.cwiseProduct(m.x) + b;
  }
  auto x = m.solve(r);
  if (!x.ok()) {
    return x.error();
  }
  m.x = std::move(x).value();
  m.b_prev = b;
  m.v = expand(m.system, as_span(m.x));
  return diag::Done{};
}

const std::vector<double>& TransientSolver::voltages() const noexcept {
  return impl_->v;
}

std::size_t TransientSolver::factorisations() const noexcept {
  return impl_->factorisations;
}

}  // namespace hefesto::reliability
