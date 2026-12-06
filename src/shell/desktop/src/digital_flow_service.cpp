// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Text helpers of the digital-flow run services (digital_flow_service.hpp).
// Owner: SHELL.

#include "hefesto/shell/digital_flow_service.hpp"

namespace hefesto::shell::digital {

std::string run_state_text(RunState state) {
  switch (state) {
    case RunState::running:
      return "running";
    case RunState::succeeded:
      return "succeeded";
    case RunState::completed_with_errors:
      return "completed with errors";
    case RunState::failed:
      return "failed";
    case RunState::cancelled:
      return "cancelled";
    case RunState::lost:
      break;
  }
  return "lost";
}

std::string run_state_mark(RunState state) {
  switch (state) {
    case RunState::succeeded:
      return "●";
    case RunState::completed_with_errors:
      return "▲";
    case RunState::failed:
      return "■";
    default:
      return "◆";
  }
}

}  // namespace hefesto::shell::digital
