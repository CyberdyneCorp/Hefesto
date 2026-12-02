// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of the IHP generator (CORE-NOTIMPL-011 until tasks 6.1-6.4).
// Owner: IHP.

#include "hefesto/tapeout/sealring/ihp/ihp.hpp"

#include "hefesto/tapeout/sealring/codes.hpp"

namespace hefesto::tapeout::sealring::ihp {

diag::Outcome<CellSpec> ihp_side_cell(db::Coord /*length*/, std::string_view /*suffix*/) {
  return not_implemented("ihp_side_cell (IHP seal ring cells)");
}

diag::Outcome<CellSpec> ihp_corner_cell() {
  return not_implemented("ihp_corner_cell (IHP seal ring cells)");
}

bool native_matches(const PdkPaths& /*pdk*/) {
  return false;
}

diag::Outcome<GeneratedRing> generate_ihp(const RingRequest& /*request*/, const PdkPaths& /*pdk*/,
                                          GenerationHost& /*host*/, script::Interpreter* /*interpreter*/,
                                          const CancelToken& /*cancel*/) {
  return not_implemented("the ihp-sg13g2 seal ring (IHP seal ring assembly)");
}

}  // namespace hefesto::tapeout::sealring::ihp
