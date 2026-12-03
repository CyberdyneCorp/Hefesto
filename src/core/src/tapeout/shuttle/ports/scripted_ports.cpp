// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SCAFFOLD.

#include "hefesto/tapeout/shuttle/ports/scripted_ports.hpp"

namespace hefesto::tapeout::shuttle {

diag::Outcome<SignoffSummary> ScriptedSignoffPort::run(const SignoffRequest& request, const CancelToken& /*cancel*/) {
  ++calls_;
  last_ = request;
  if (error_) {
    return *error_;
  }
  return summary_;
}

diag::Outcome<diag::Done> ScriptedSealRingPort::place(db::CellDef& /*top*/, const ProgramProfile& /*profile*/,
                                                      const Slot& slot) {
  slots_.push_back(slot.name);
  if (error_) {
    return *error_;
  }
  return diag::Done{};
}

diag::Outcome<FillState> ScriptedFillPort::ensure(db::CellDef& /*top*/, const ProgramProfile& /*profile*/) {
  ++calls_;
  if (error_) {
    return *error_;
  }
  return state_;
}

}  // namespace hefesto::tapeout::shuttle
