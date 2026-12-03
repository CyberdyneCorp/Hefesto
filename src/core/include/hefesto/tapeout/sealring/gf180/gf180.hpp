// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The native gf180mcu seal ring generator (capability tapeout-seal-ring
// "Native gf180mcu seal ring"; openspec/changes/m13-tapeout-sealring
// design.md D7, "Area contracts" GF). Round 1 declares the contract; it
// answers CORE-NOTIMPL-011 until GF (task 7.1, after gate G1-KL) lands it.
//
// Owner: GF (contract by SCAFFOLD).

#pragma once

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::tapeout::sealring::gf180 {

/// The ring for a validated request, on the gf180mcu layers including
/// GUARD_RING_MK 167/5.
[[nodiscard]] diag::Outcome<GeneratedRing> generate_gf180(const RingRequest& request,
                                                          const tech::Technology& technology,
                                                          sky130::GenerationHost& host, const CancelToken& cancel);

}  // namespace hefesto::tapeout::sealring::gf180
