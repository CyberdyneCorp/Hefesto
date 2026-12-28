// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The grid solver (capability reliability-ir-drop "Grid solver", "Static
// analysis", "Dynamic analysis", "Performance and memory"; openspec/changes/
// m10-reliability tasks 5.2-5.5) on hand-built grids.
//
// Owner: SOLVER.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "fixture.hpp"
#include "hefesto/reliability/solver/solver.hpp"

namespace rel = hefesto::reliability;
namespace diag = hefesto::diag;
using Catch::Approx;
using hefesto::test::rel::codes_of;

#define SOLVER "[cap:reliability-ir-drop][req:Grid solver]"
#define STATIC "[cap:reliability-ir-drop][req:Static analysis]"
#define DYNAMIC "[cap:reliability-ir-drop][req:Dynamic analysis]"
#define MEMORY "[cap:reliability-ir-drop][req:Performance and memory]"

namespace {

/// LAD: source at node 0, 1 Ω 0-1 and 1-2.
rel::Grid ladder(double rs = 0.0) {
  rel::Grid g;
  g.net = "VPWR";
  g.node_names = {"VPWR.n0", "VPWR.n1", "VPWR.n2"};
  g.resistors = {{0, 1, 1.0}, {1, 2, 1.0}};
  g.sources = {{0, 1.8, rs}};
  return g;
}

/// MESH10: 10 x 10 nodes, 0.1 Ω between neighbours, 1.2 V at node (0, 0).
rel::Grid mesh(std::size_t side = 10) {
  rel::Grid g;
  g.net = "VDD";
  for (std::size_t y = 0; y < side; ++y) {
    for (std::size_t x = 0; x < side; ++x) {
      g.node_names.push_back("VDD.n" + std::to_string(y * side + x));
      g.positions.push_back({static_cast<double>(x), static_cast<double>(y)});
      if (x > 0) {
        g.resistors.push_back({y * side + x - 1, y * side + x, 0.1});
      }
      if (y > 0) {
        g.resistors.push_back({(y - 1) * side + x, y * side + x, 0.1});
      }
    }
  }
  g.sources = {{0, 1.2, 0.0}};
  return g;
}

rel::SolveResult solved(const rel::Grid& g, const std::vector<double>& loads, rel::SolverOptions options = {}) {
  diag::NullSink sink;
  auto r = rel::solve_static(g, loads, options, sink);
  REQUIRE(r.ok());
  return std::move(r).value();
}

bool same_bits(const std::vector<double>& a, const std::vector<double>& b) {
  return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(double)) == 0;
}

}  // namespace

TEST_CASE("Two-node ladder", STATIC SOLVER) {
  const rel::SolveResult r = solved(ladder(), {0.0, 0.010, 0.010});
  CHECK(r.v[0] == 1.8);
  CHECK(r.v[1] == Approx(1.780).margin(1e-12));
  CHECK(r.v[2] == Approx(1.770).margin(1e-12));
  CHECK(r.method == rel::Method::cholesky);
}

TEST_CASE("Ladder branch currents", "[cap:reliability-ir-drop][req:Branch currents]") {
  const rel::Grid g = ladder();
  const rel::SolveResult r = solved(g, {0.0, 0.010, 0.010});
  CHECK((r.v[0] - r.v[1]) / g.resistors[0].ohms == Approx(0.020).margin(1e-12));
  CHECK((r.v[1] - r.v[2]) / g.resistors[1].ohms == Approx(0.010).margin(1e-12));
}

TEST_CASE("Source resistance", SOLVER) {
  const rel::SolveResult r = solved(ladder(0.5), {0.0, 0.010, 0.010});
  CHECK(r.v[0] == Approx(1.790).margin(1e-12));
  CHECK(1.8 - r.v[2] == Approx(0.040).margin(1e-12));
}

TEST_CASE("Floating island", SOLVER) {
  rel::Grid g = ladder();
  g.node_names.insert(g.node_names.end(), {"VPWR.n3", "VPWR.n4"});
  g.resistors.push_back({3, 4, 2.0});
  g.positions = {{0, 0}, {1, 0}, {2, 0}, {10, 5}, {12, 6}};
  diag::CollectingSink sink;
  auto r = rel::solve_static(g, std::vector<double>{0, 0.010, 0.010, 0.001, 0.001}, {}, sink);
  REQUIRE(r.ok());
  const auto diagnostics = sink.take();
  REQUIRE(codes_of(diagnostics) == std::vector<std::string>{"REL-IR-003"});
  CHECK(diagnostics.front().severity == diag::Severity::warning);
  CHECK(diagnostics.front().text.find("2 nodes") != std::string::npos);
  CHECK(diagnostics.front().text.find("2 mA") != std::string::npos);
  CHECK(diagnostics.front().text.find("(10, 5)-(12, 6)") != std::string::npos);
  REQUIRE(r.value().floating.size() == 1);
  CHECK(r.value().floating.front().load_a == Approx(0.002));
  CHECK(std::isnan(r.value().v[3]));
  CHECK(std::isnan(r.value().v[4]));
  CHECK(r.value().v[2] == Approx(1.770).margin(1e-12));
}

TEST_CASE("zero resistors merge their end nodes", SOLVER) {
  rel::Grid g = ladder();
  g.node_names.push_back("VPWR.n3");
  g.resistors.push_back({2, 3, 0.0});
  const rel::SolveResult r = solved(g, {0.0, 0.010, 0.005, 0.005});
  CHECK(r.v[3] == r.v[2]);
  CHECK(r.v[2] == Approx(1.770).margin(1e-12));
}

TEST_CASE("a negative or non-finite resistance fails with REL-IR-002", SOLVER) {
  for (const double bad : {-1.0, std::nan(""), std::numeric_limits<double>::infinity()}) {
    rel::Grid g = ladder();
    g.resistors[1].ohms = bad;
    diag::NullSink sink;
    auto r = rel::solve_static(g, std::vector<double>{0, 0, 0}, {}, sink);
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().code == "REL-IR-002");
  }
}

TEST_CASE("assembly order does not depend on the input order", SOLVER) {
  const rel::Grid g = mesh();
  std::vector<double> loads(g.node_names.size(), 0.001);
  const rel::SolveResult a = solved(g, loads);
  // The same grid with nodes and resistors listed in another order.
  std::vector<std::size_t> perm(g.node_names.size());
  for (std::size_t i = 0; i < perm.size(); ++i) {
    perm[i] = perm.size() - 1 - i;
  }
  rel::Grid h;
  h.net = g.net;
  h.node_names.resize(g.node_names.size());
  std::vector<double> loads_h(loads.size());
  for (std::size_t i = 0; i < perm.size(); ++i) {
    h.node_names[perm[i]] = g.node_names[i];
    loads_h[perm[i]] = loads[i];
  }
  for (auto it = g.resistors.rbegin(); it != g.resistors.rend(); ++it) {
    h.resistors.push_back({perm[it->b], perm[it->a], it->ohms});
  }
  h.sources = {{perm[0], 1.2, 0.0}};
  const rel::SolveResult b = solved(h, loads_h);
  for (std::size_t i = 0; i < perm.size(); ++i) {
    INFO(i);
    CHECK(std::memcmp(&a.v[i], &b.v[perm[i]], sizeof(double)) == 0);
  }
}

TEST_CASE("repeated solves are bit-identical", SOLVER) {
  const rel::Grid g = mesh();
  const std::vector<double> loads(g.node_names.size(), 0.001);
  const rel::SolveResult a = solved(g, loads);
  for (int i = 0; i < 3; ++i) {
    CHECK(same_bits(a.v, solved(g, loads).v));
  }
}

TEST_CASE("forced conjugate gradients agree with Cholesky on MESH10", SOLVER) {
  const rel::Grid g = mesh();
  const std::vector<double> loads(g.node_names.size(), 0.001);
  const rel::SolveResult chol = solved(g, loads);
  rel::SolverOptions options;
  options.force = rel::Method::cg;
  const rel::SolveResult cg = solved(g, loads, options);
  CHECK(cg.method == rel::Method::cg);
  CHECK(cg.iterations > 0);
  double max_drop = 0.0;
  for (const double v : chol.v) {
    max_drop = std::max(max_drop, 1.2 - v);
  }
  CHECK(max_drop > 0.0);
  for (std::size_t i = 0; i < chol.v.size(); ++i) {
    CHECK(std::abs(cg.v[i] - chol.v[i]) <= std::max(1e-6, 1e-6 * max_drop));
  }
}

TEST_CASE("a budget below the Cholesky estimate selects conjugate gradients", SOLVER MEMORY) {
  const rel::Grid g = mesh(60);  // the factor's fill outgrows the CG estimate
  auto estimate = rel::estimate_bytes(g);
  REQUIRE(estimate.ok());
  CHECK(estimate.value().cholesky > 0);
  CHECK(estimate.value().cg > 0);
  rel::SolverOptions options;
  options.budget_bytes = std::max(estimate.value().cg, estimate.value().cholesky - 1);
  REQUIRE(estimate.value().cg < estimate.value().cholesky);
  CHECK(solved(g, std::vector<double>(g.node_names.size(), 0.001), options).method == rel::Method::cg);
}

TEST_CASE("an injected 64 MiB budget fails a 10^6-node grid with REL-IR-020 before assembly", MEMORY) {
  // The desktop stand-in for REL-IR-13 (iPadOS, Q-RELIABILITY-25).
  rel::Grid g;
  g.net = "VDD";
  constexpr std::size_t kNodes = 1'000'000;
  g.node_names.reserve(kNodes);
  g.resistors.reserve(kNodes - 1);
  for (std::size_t i = 0; i < kNodes; ++i) {
    g.node_names.push_back(std::to_string(i));
    if (i > 0) {
      g.resistors.push_back({i - 1, i, 0.01});
    }
  }
  g.sources = {{0, 1.8, 0.0}};
  rel::SolverOptions options;
  options.budget_bytes = std::uint64_t{64} << 20;
  diag::NullSink sink;
  auto r = rel::solve_static(g, {}, options, sink);
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == "REL-IR-020");
  CHECK(r.error().text.find(std::to_string(options.budget_bytes)) != std::string::npos);
  diag::NullSink sink2;
  auto t = rel::TransientSolver::create(g, rel::Integration::backward_euler, options, sink2);
  REQUIRE_FALSE(t.ok());
  CHECK(t.error().code == "REL-IR-020");
}

TEST_CASE("the default memory budget is half the memory, 1.5 GiB on iPadOS", MEMORY) {
  CHECK(rel::default_memory_budget(std::uint64_t{16} << 30, false) == std::uint64_t{8} << 30);
  CHECK(rel::default_memory_budget(std::uint64_t{16} << 30, true) == std::uint64_t{3} << 29);
}

namespace {

rel::Grid rc_node() {
  rel::Grid g;
  g.net = "VDD";
  g.node_names = {"VDD.n0", "VDD.n1"};
  g.resistors = {{0, 1, 1.0}};
  g.sources = {{0, 1.8, 0.0}};
  g.node_cap = {0.0, 1e-9};
  return g;
}

}  // namespace

TEST_CASE("RC step response with backward Euler", DYNAMIC) {
  diag::NullSink sink;
  auto t = rel::TransientSolver::create(rc_node(), rel::Integration::backward_euler, {}, sink);
  REQUIRE(t.ok());
  REQUIRE(t.value().start(std::vector<double>{0.0, 0.0}).ok());
  CHECK(t.value().voltages()[1] == 1.8);
  REQUIRE(t.value().step(1e-10, std::vector<double>{0.0, 0.010}).ok());
  const double drop_mv = (1.8 - t.value().voltages()[1]) * 1e3;
  CHECK(drop_mv == Approx(0.01 * 1e-10 / (1e-9 + 1e-10) * 1e3).margin(5e-7));
  CHECK(drop_mv == Approx(0.909091).margin(5e-7));
}

TEST_CASE("the factorisation is reused while the step is bit-equal", DYNAMIC) {
  for (const auto method : {rel::Integration::backward_euler, rel::Integration::trapezoidal}) {
    diag::NullSink sink;
    auto t = rel::TransientSolver::create(rc_node(), method, {}, sink);
    REQUIRE(t.ok());
    REQUIRE(t.value().start(std::vector<double>{0.0, 0.0}).ok());
    for (int i = 0; i < 50; ++i) {
      REQUIRE(t.value().step(1e-10, std::vector<double>{0.0, 0.010}).ok());
    }
    CHECK(t.value().factorisations() == 1);
    REQUIRE(t.value().step(2e-10, std::vector<double>{0.0, 0.010}).ok());
    CHECK(t.value().factorisations() == 2);
    // Settles to the static drop of 10 mV through 1 ohm.
    for (int i = 0; i < 2000; ++i) {
      REQUIRE(t.value().step(2e-10, std::vector<double>{0.0, 0.010}).ok());
    }
    CHECK(1.8 - t.value().voltages()[1] == Approx(0.010).margin(1e-9));
  }
}

TEST_CASE("the trapezoidal first step matches the closed form", DYNAMIC) {
  diag::NullSink sink;
  auto t = rel::TransientSolver::create(rc_node(), rel::Integration::trapezoidal, {}, sink);
  REQUIRE(t.ok());
  REQUIRE(t.value().start(std::vector<double>{0.0, 0.010}).ok());  // b0 holds the load already
  REQUIRE(t.value().step(1e-10, std::vector<double>{0.0, 0.010}).ok());
  // A steady state stays put.
  CHECK(1.8 - t.value().voltages()[1] == Approx(0.010).margin(1e-12));
  auto u = rel::TransientSolver::create(rc_node(), rel::Integration::trapezoidal, {}, sink);
  REQUIRE(u.ok());
  REQUIRE(u.value().start(std::vector<double>{0.0, 0.0}).ok());
  REQUIRE(u.value().step(1e-10, std::vector<double>{0.0, 0.010}).ok());
  // (G + 2C/h) dv = -(0 + 10 mA): dv = -0.01 / (1 + 20) V.
  CHECK(1.8 - u.value().voltages()[1] == Approx(0.01 / 21.0).margin(1e-12));
}
