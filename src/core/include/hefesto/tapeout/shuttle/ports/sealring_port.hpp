// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// SealRingPort: how shuttle export places the program's seal ring around
// the assembled top (capability tapeout-shuttle-packages "Final layout
// assembly", step 2; openspec/changes/m13-tapeout-shuttle/design.md D4, D7;
// Q-TAPEOUT-26).
//
// The generator is built in parallel by m13-tapeout-sealring. Until its API
// is on main, StubSealRingPort is unavailable: the export accepts a seal-ring
// cell already in the layout (the profile's `seal_ring_cell` patterns), or
// stops with TAPEOUT-SHUTTLE-001 unless `-draft` is given, and a draft
// package is never ready.
//
// Owner: SCAFFOLD (port and stub); INTEGRATION (adapter).

#pragma once

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::tapeout::shuttle {

class SealRingPort {
 public:
  SealRingPort() = default;
  SealRingPort(const SealRingPort&) = delete;
  SealRingPort& operator=(const SealRingPort&) = delete;
  virtual ~SealRingPort() = default;

  /// True when this build can generate a seal ring.
  [[nodiscard]] virtual bool available() const = 0;

  /// Places the seal ring of `profile` for `slot` in `top` (the assembled
  /// top, never the user's cell).
  [[nodiscard]] virtual diag::Outcome<diag::Done> place(db::CellDef& top, const ProgramProfile& profile,
                                                        const Slot& slot) = 0;
};

/// Unavailable; `place` answers TAPEOUT-SHUTTLE-001 naming the profile and
/// its `seal_ring_cell` patterns.
class StubSealRingPort final : public SealRingPort {
 public:
  [[nodiscard]] bool available() const override { return false; }
  [[nodiscard]] diag::Outcome<diag::Done> place(db::CellDef& top, const ProgramProfile& profile,
                                                const Slot& slot) override;
};

}  // namespace hefesto::tapeout::shuttle
