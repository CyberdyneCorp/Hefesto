// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of placement and recognition (until tasks 8.1, 8.2).
// Owner: WRAP.

#include "hefesto/tapeout/sealring/place/place.hpp"

#include "hefesto/tapeout/sealring/codes.hpp"

namespace hefesto::tapeout::sealring::place {

diag::Outcome<SealRingInfo> seal_into(db::CellDef& /*top*/, const Recipe& /*recipe*/,
                                      const RingRequest& /*request*/, sky130::GenerationHost& /*host*/) {
  return not_implemented("seal_into (Wrap chip for every recipe)");
}

diag::Outcome<WrapResult> wrap_chip(editor::EditorState& /*editor*/, const Recipe& /*recipe*/,
                                    const RingRequest& /*request*/) {
  return not_implemented("sealring wrap (Wrap chip for every recipe)");
}

std::optional<SealRingInfo> find_seal_ring(const db::CellDef& /*top*/, const tech::Technology& /*technology*/) {
  return std::nullopt;
}

}  // namespace hefesto::tapeout::sealring::place
