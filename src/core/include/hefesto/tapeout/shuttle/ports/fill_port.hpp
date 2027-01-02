// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// FillPort: how shuttle export makes sure the assembled top carries
// up-to-date fill (capability tapeout-shuttle-packages "Final layout
// assembly", step 3; openspec/changes/m13-tapeout-shuttle/design.md D4, D7;
// Q-TAPEOUT-26).
//
// FillSessionPort (fill_adapter.hpp) generates it with m13-tapeout-fill in
// the running command's session. StubFillPort, used without a session, is
// unavailable: the export then accepts a fill cell already in the layout
// (the profile's `fill_cell` patterns), or stops with TAPEOUT-SHUTTLE-002
// unless `-draft` is given, and a draft package is never ready.
//
// Owner: SCAFFOLD (port and stub); INTEGRATION (adapter).

#pragma once

#include <cstdint>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::tapeout::shuttle {

/// What `FillPort::ensure` did: the fill was up to date, or it was
/// regenerated because it was stale or missing.
enum class FillState : std::uint8_t { fresh, regenerated };

class FillPort {
 public:
  FillPort() = default;
  FillPort(const FillPort&) = delete;
  FillPort& operator=(const FillPort&) = delete;
  virtual ~FillPort() = default;

  /// True when this build can generate fill.
  [[nodiscard]] virtual bool available() const = 0;

  /// Makes sure `top` (the assembled top) carries fresh fill for `profile`.
  [[nodiscard]] virtual diag::Outcome<FillState> ensure(db::CellDef& top, const ProgramProfile& profile) = 0;
};

/// Unavailable; `ensure` answers TAPEOUT-SHUTTLE-002 naming the profile and
/// its `fill_cell` patterns.
class StubFillPort final : public FillPort {
 public:
  [[nodiscard]] bool available() const override { return false; }
  [[nodiscard]] diag::Outcome<FillState> ensure(db::CellDef& top, const ProgramProfile& profile) override;
};

}  // namespace hefesto::tapeout::shuttle
