// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Place Block dialog's view model (board docs/design/mockups/
// DigitalBlocks.dc.html pins 7, 8; openspec/changes/m10-digital-flow task
// 7.3, design D7, D14; capability digital-flow-mixed-signal, requirement
// "Placing block instances"):
//
//   - the position in microns as typed (exact decimal text: the dialog
//     never goes through a double), checked for decimal syntax before the
//     core sees it;
//   - the orientation picker of the eight DEF orientations (N S E W FN FS
//     FE FW); the MACROS aliases (R0 MY R90 MXR90 R180 MX R270 MYR90) are
//     accepted when typed or pasted and shown as their DEF name;
//   - the default instance name from the core (`u_<block>`, `u_<block>_<n>`);
//   - Place calls the core's placement once (one undo group); an off-grid
//     position is refused with DIGITAL-PLACE-001, whose nearest positions
//     below and above become buttons that fill the fields;
//   - command() is the `block place` line the dialog echoes.
//
// Toolkit-free and unit-tested. Owner: SHELL.

#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/shell/digital_block_service.hpp"

namespace hefesto::shell::digital {

/// The picker's orientations, in board order.
inline constexpr std::array<std::string_view, kOrientationCount> kDefOrientations{"N",  "S",  "E",  "W",
                                                                                    "FN", "FS", "FE", "FW"};

/// The DEF name of a DEF orientation or a LibreLane MACROS alias; nullopt otherwise.
[[nodiscard]] std::optional<std::string_view> def_orientation(std::string_view name);

/// True for an exact non-negative or negative decimal: digits, optional
/// fraction ("100", "-2.5", "10.0025"); no exponent, no spaces.
[[nodiscard]] bool is_decimal(std::string_view text);

struct NearestButton {
  std::string label;  // "Use (10.000, 0)"
  std::string x;
  std::string y;
};

class DigitalPlaceModel {
 public:
  explicit DigitalPlaceModel(DigitalBlockService& service) : service_(service) {}

  /// Opens the dialog for `block` with the default instance name.
  void open(const std::string& block);
  void set_x(std::string x);
  void set_y(std::string y);
  /// False (no change) for a name that is neither a DEF orientation nor an alias.
  bool set_orientation(std::string_view name);
  void set_instance(std::string name);

  [[nodiscard]] const PlacementRequest& request() const noexcept { return request_; }
  /// The picker: the eight orientations with the chosen one marked.
  [[nodiscard]] std::vector<std::pair<std::string, bool>> orientation_options() const;
  /// `block place <block> <x> <y> <orientation> -name <instance>`.
  [[nodiscard]] std::string command() const;
  /// The fields' own error (not a decimal, empty instance); "" when none.
  [[nodiscard]] std::string field_error() const;
  /// Place is enabled: fields valid and no refusal for the current position.
  [[nodiscard]] bool can_place() const;

  /// Places through the core (one undo group).
  ServiceResult place();
  /// The refusal text ("■ DIGITAL-PLACE-001 …"), "" when none.
  [[nodiscard]] const std::string& refusal() const noexcept { return refusal_; }
  [[nodiscard]] const std::vector<NearestButton>& nearest() const noexcept { return nearest_; }
  /// Fills the position from the refusal's button `index`.
  bool use_nearest(std::size_t index);

 private:
  void clear_refusal();

  DigitalBlockService& service_;
  PlacementRequest request_;
  std::string refusal_;
  std::vector<NearestButton> nearest_;
};

}  // namespace hefesto::shell::digital
