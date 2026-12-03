// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The magic-paint-style flow: gf180mcu metfill evaluated over the top cell
// and painted back as fill types (capability tapeout-fill-and-density
// "gf180mcu metfill style"; Q-TAPEOUT-6; design D7 and "Area contracts"
// GFFILL). Scaffold declaration; answers CORE-NOTIMPL-011 until GFFILL
// lands.
//
// Owner: GFFILL.

#pragma once

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/fill/fill.hpp"

namespace hefesto::tapeout::fill {

[[nodiscard]] diag::Outcome<FillResult> generate_painted(const FillRequest& request);

}  // namespace hefesto::tapeout::fill
