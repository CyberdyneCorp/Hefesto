// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Regression (M9 R11, task 20.2): a job whose PDK descriptor names OSDI
// modules (sg13g2: psp103 and five more) never asked the engine to load
// them, so an engine with the modules built in still failed with `Unknown
// model type psp103va` (beta-e2e run 51055064989, IHP simulate and
// postlayout). The load now sends `set hefesto_osdi_static_only` and `osdi
// <module>.osdi` per module, which the engine resolves to its built-in
// module by basename (simulation-engine-embedding "OSDI compact models").
//
// Owner: SIMENG.

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <string>
#include <vector>

#include "hefesto/sim/engine/job_manager.hpp"

namespace sim = hefesto::sim;

#define OSDI_REQ "[cap:simulation-engine-embedding][req:OSDI compact models]"

TEST_CASE("A job's load asks for the descriptor's built-in OSDI modules", OSDI_REQ) {
  auto sg13g2 = sim::ModelDescriptor::load("sg13g2");
  REQUIRE(sg13g2.ok());
  const sim::LoadOptions options = sim::job_load_options(sg13g2.value(), 7);
  CHECK(options.seed == 7);
  const std::vector<std::string>& c = options.init_commands;
  REQUIRE(c.size() >= 8);
  CHECK(c[c.size() - 7] == "set hefesto_osdi_static_only");
  CHECK(std::vector<std::string>(c.end() - 6, c.end()) ==
        std::vector<std::string>{"osdi psp103.osdi", "osdi psp103_nqs.osdi", "osdi r3_cmc.osdi", "osdi mosvar.osdi",
                                 "osdi cap_cmomi.osdi", "osdi cap_cmomf.osdi"});
  // The PDK initialisation commands come first.
  const std::vector<std::string> init = sim::engine_init_commands(sg13g2.value());
  CHECK(std::vector<std::string>(c.begin(), c.begin() + static_cast<std::ptrdiff_t>(init.size())) == init);
  CHECK(c.size() == init.size() + 7);
}

TEST_CASE("A descriptor without OSDI modules loads none, and odd module names are left out", OSDI_REQ) {
  auto sky130 = sim::ModelDescriptor::load("sky130A");
  REQUIRE(sky130.ok());
  const sim::LoadOptions plain = sim::job_load_options(sky130.value(), 1);
  CHECK(plain.init_commands == sim::engine_init_commands(sky130.value()));
  sim::ModelDescriptor crafted = sky130.value();
  crafted.osdi = {"psp103", "x; shell rm", "../evil", ""};
  const sim::LoadOptions odd = sim::job_load_options(crafted, 1);
  CHECK(odd.init_commands.back() == "osdi psp103.osdi");
  CHECK(odd.init_commands.size() == plain.init_commands.size() + 2);
}
