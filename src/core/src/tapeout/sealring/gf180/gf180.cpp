// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub of the gf180mcu generator (CORE-NOTIMPL-011 until task 7.1).
// Owner: GF.

#include "hefesto/tapeout/sealring/gf180/gf180.hpp"

#include "hefesto/tapeout/sealring/codes.hpp"

namespace hefesto::tapeout::sealring::gf180 {

diag::Outcome<GeneratedRing> generate_gf180(const RingRequest& /*request*/, const tech::Technology& /*technology*/,
                                            sky130::GenerationHost& /*host*/, const CancelToken& /*cancel*/) {
  return not_implemented("the gf180mcu seal ring (Native gf180mcu seal ring)");
}

}  // namespace hefesto::tapeout::sealring::gf180
