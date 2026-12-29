// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for IR-drop current tables (capability reliability-ir-drop
// "Load current sources", "Reliability input limits"; hefesto-testing-strategy
// "Parser fuzzing"; m10-reliability design D16, task 15.1). The input is a
// `device,current_A` CSV: it is read under a lowered row limit and applied to
// a two-load network.
//
// Owner: IR.

#include <cstddef>
#include <cstdint>

#include "fuzz_common.hpp"
#include "hefesto/reliability/ir/loads.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace rel = hefesto::reliability;
  rel::Limits limits;
  limits.current_table_rows = 1000;
  auto table = rel::parse_current_table(hefesto::fuzz::as_text(data, size), "/fuzz/table.csv", limits);
  if (!table.ok()) {
    return 0;
  }
  rel::AnalysisNetwork network;
  network.net = "VDD";
  network.nodes = {rel::AnalysisNode{"VDD.n0", 0.0, 0.0}, rel::AnalysisNode{"VDD.n1", 1.0, 0.0}};
  for (const char* device : {"M1", "X0"}) {
    rel::LoadPoint load;
    load.device = device;
    load.node = 1;
    network.loads.push_back(load);
  }
  (void)rel::table_loads(network, table.value());
  return 0;
}
