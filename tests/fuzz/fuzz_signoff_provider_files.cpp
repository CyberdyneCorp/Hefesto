// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fuzz target of the LVS JSON result reader of the LVS provider
// (tapeout-signoff-checklist "LVS item", "Sign-off input safety and
// limits"; m13-tapeout-signoff design D13).
//
// Owner: PROVIDERS.

#include <cstddef>
#include <cstdint>

#include "fuzz_common.hpp"
#include "hefesto/tapeout/signoff/providers/evaluators.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace so = hefesto::tapeout::signoff;
  auto pairs = so::read_lvs_json(hefesto::fuzz::as_text(data, size));
  if (pairs.ok()) {
    (void)so::lvs_outcome(pairs.value(), so::ItemSpec{});
  }
  return 0;
}
