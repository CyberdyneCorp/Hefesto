// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for reliability setup files (capability reliability-ir-drop
// "Reliability run storage", "Reliability input limits";
// hefesto-testing-strategy "Parser fuzzing"; m10-reliability design D16, task
// 15.1). The input is a `reliability/setup/<cell>.json`: it is read, written
// back and read again, which must give the same setup.
//
// Owner: IR (store).

#include <cstddef>
#include <cstdint>
#include <cstdlib>

#include "fuzz_common.hpp"
#include "hefesto/reliability/store/store.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace rel = hefesto::reliability;
  auto setup = rel::parse_setup(hefesto::fuzz::as_text(data, size));
  if (!setup.ok()) {
    return 0;
  }
  auto again = rel::parse_setup(rel::render_setup(setup.value()));
  if (!again.ok() || !(again.value() == setup.value())) {
    std::abort();  // a setup file Hefesto writes must read back unchanged
  }
  return 0;
}
