// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for device-current maps (capability reliability-ir-drop
// "Load current sources", "Reliability input limits"; hefesto-testing-strategy
// "Parser fuzzing"; m10-reliability design D16, task 15.1). The input is a
// `device-currents.json`: it is read, every entry's terminal vectors are
// expanded for an instance, and the "save currents" list is built.
//
// Owner: DEVCUR.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "fuzz_common.hpp"
#include "hefesto/reliability/devcur/devcur.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace rel = hefesto::reliability;
  auto map = rel::parse_device_current_map(hefesto::fuzz::as_text(data, size));
  if (!map.ok()) {
    return 0;
  }
  std::vector<rel::DeviceInstance> devices;
  for (const auto& [model, entry] : map.value().devices) {
    for (const auto& [terminal, vector] : entry.terminals) {
      (void)rel::terminal_vector(entry, terminal, "xdut.X0");
    }
    devices.push_back(rel::DeviceInstance{"xdut.m1", model});
  }
  (void)rel::saved_current_vectors(map.value(), devices);
  return 0;
}
