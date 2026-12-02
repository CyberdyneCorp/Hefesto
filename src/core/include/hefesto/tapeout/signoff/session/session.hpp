// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sign-off session (capability tapeout-signoff-checklist "Sign-off run
// isolation and execution"; openspec/changes/m13-tapeout-signoff/design.md
// D7, Q-TAPEOUT-57): a fresh editor state with the pinned PDK's technology
// in which the input is read back. Area contract published by the round-1
// scaffold; open() answers CORE-NOTIMPL-011 until ENGINE (round 2).
//
// Owner: ENGINE (scaffold stub: SCAFFOLD).

#pragma once

#include <memory>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/services.hpp"

namespace hefesto::tapeout::signoff {

struct RunRequest;  // run/run.hpp

class SignoffSession {
 public:
  SignoffSession() = default;
  SignoffSession(const SignoffSession&) = delete;
  SignoffSession& operator=(const SignoffSession&) = delete;
  virtual ~SignoffSession() = default;

  /// Opens a session for `request` with its own editor state, command
  /// registry and task executor; never touches the user's session.
  [[nodiscard]] static diag::Outcome<std::unique_ptr<SignoffSession>> open(const RunRequest& request,
                                                                           platform::PlatformServices services);
};

}  // namespace hefesto::tapeout::signoff
