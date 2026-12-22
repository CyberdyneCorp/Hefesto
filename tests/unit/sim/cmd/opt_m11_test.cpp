// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `sim opt` before M11 (m9-lvs-simulation round 11, decision R11-DEC-2): the
// optimisation sessions of simulation-optimization-hooks arrive in M11, so
// every `sim opt` call fails with SIM-CMD-016. It answered the scaffold code
// CORE-NOTIMPL-009 until that code was retired. The same in both compat
// modes.
//
// Owner: HOUSEKEEPING (M9 R11).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/diag/codes.hpp"
#include "hefesto/sim/cmd/codes.hpp"
#include "sim_fixture.hpp"

namespace {

using hefesto::test::simcmd::Console;
namespace codes = hefesto::sim::cmd_codes;
namespace diag = hefesto::diag;

}  // namespace

TEST_CASE("sim opt answers SIM-CMD-016 before M11, never CORE-NOTIMPL-009, in both compat modes",
          "[cap:simulation-command][req:Subcommand table]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    Console c;
    c.project.compat.magic_compat = compat;
    for (const std::vector<std::string>& args : std::vector<std::vector<std::string>>{
             {"opt"}, {"opt", "eval", "nominal", "wn=1"}, {"OPT", "describe"}}) {
      const auto result = c.sim(args);
      REQUIRE_FALSE(result.ok());
      REQUIRE(result.diagnostics.size() == 1);
      CHECK(result.diagnostics.front().code == codes::kOptBeforeM11);
      CHECK(result.diagnostics.front().code != "CORE-NOTIMPL-009");
      CHECK(result.diagnostics.front().text == "sim opt: not available before M11 (simulation-optimization-hooks)");
    }
  }
}

TEST_CASE("CORE-NOTIMPL-009 is retired in M9 and SIM-CMD-016 is declared",
          "[cap:hefesto-diagnostics][req:Structured diagnostic records]") {
  const auto retired = diag::find_code("CORE-NOTIMPL-009");
  REQUIRE(retired.has_value());
  CHECK(retired->summary.starts_with("Retired in M9, never reused. Was: "));
  const auto opt = diag::find_code(codes::kOptBeforeM11);
  REQUIRE(opt.has_value());
  CHECK(opt->severity == diag::Severity::error);
}
