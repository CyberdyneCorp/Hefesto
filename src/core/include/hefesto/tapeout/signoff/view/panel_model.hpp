// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Sign-off panel's toolkit-free view model (capability
// tapeout-signoff-checklist "Sign-off panel"; openspec/changes/
// m13-tapeout-signoff/design.md D15, Q-TAPEOUT-68). Area contract published
// by the round-1 scaffold: an empty model until SHELL (round 3).
//
// Owner: SHELL (scaffold stub: SCAFFOLD).

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/tapeout/signoff/model/types.hpp"

namespace hefesto::tapeout::signoff {

struct PanelRow {
  std::string item;
  std::string title;
  Result result = Result::not_run;
  Severity severity = Severity::blocking;
  bool stale = false;
};

class SignoffPanelModel {
 public:
  [[nodiscard]] const std::vector<PanelRow>& rows() const noexcept { return rows_; }
  void select(std::string item) { selected_ = std::move(item); }
  [[nodiscard]] const std::optional<std::string>& selected() const noexcept { return selected_; }
  /// The banner text ("The open layout differs from the signed-off file"), if any.
  [[nodiscard]] std::optional<std::string> banner() const;

 private:
  std::vector<PanelRow> rows_;
  std::optional<std::string> selected_;
};

}  // namespace hefesto::tapeout::signoff
