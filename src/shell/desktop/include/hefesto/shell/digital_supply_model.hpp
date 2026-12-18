// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Supply panel's view model (board docs/design/mockups/
// DigitalBlocks.dc.html pin 9; openspec/changes/m10-digital-flow task 7.3,
// design D7, D14, Q-DIGITAL-15, Q-DIGITAL-34; capability
// digital-flow-mixed-signal, requirement "Supply hookup"):
//
//   - the instance picker and the per-instance map (pin, use, net picker);
//     net edits are staged and Apply sends them as ONE set_supply_map
//     request (one undo group in the core, stored in the parent's
//     HEFESTO_BLOCK_SUPPLY); an edit back to the current net is dropped, so
//     Apply with nothing changed sends nothing;
//   - Run check shows the supply check's findings (DIGITAL-PLACE-004, -005,
//     -006, -031) as "■/▲ <code> <message>" lines;
//   - the strap action (pin, layer, rail point in µm) as one draw_strap
//     request (one paint edit plus `drc check` of the strap box), refused
//     with DIGITAL-PLACE-034 when a bend is needed;
//   - the command lines the panel echoes: `block supply map <instance>
//     <pin> <net> ...` and `block supply strap <instance> <pin> <layer> <x> <y>`.
//
// Toolkit-free and unit-tested. Owner: SHELL.

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "hefesto/shell/digital_block_service.hpp"

namespace hefesto::shell::digital {

struct SupplyRow {
  std::string pin;
  std::string use;
  std::string net;        // the staged net, else the current one
  bool edited = false;    // staged, not applied yet
  bool is_default = true; // the current mapping is the default (same-named net)
};

class DigitalSupplyModel {
 public:
  explicit DigitalSupplyModel(DigitalBlockService& service) : service_(service) {}

  /// Re-reads the instances and the selected instance's map; staged edits are dropped.
  void refresh();
  [[nodiscard]] const std::vector<std::string>& instances() const noexcept { return instances_; }
  void select_instance(const std::string& instance);
  [[nodiscard]] const std::optional<std::string>& instance() const noexcept { return instance_; }

  [[nodiscard]] std::vector<SupplyRow> rows() const;
  [[nodiscard]] const std::vector<std::string>& nets() const noexcept { return nets_; }
  /// Stages `pin` -> `net`; false for an unknown pin.
  bool edit(const std::string& pin, const std::string& net);
  [[nodiscard]] bool has_edits() const noexcept { return !staged_.pins.empty(); }
  /// The `block supply map` line of the staged edits ("" when none).
  [[nodiscard]] std::string map_command() const;
  /// Sends the staged edits as one request; nothing when none.
  ServiceResult apply();

  void run_check();
  [[nodiscard]] const std::vector<std::string>& check_lines() const noexcept { return check_lines_; }

  // --- strap ---
  void set_strap_pin(std::string pin);
  void set_strap_layer(std::string layer);
  void set_strap_point(std::string x_um, std::string y_um);
  [[nodiscard]] bool can_draw_strap() const;
  [[nodiscard]] std::string strap_command() const;
  ServiceResult draw_strap();
  /// The strap's last refusal or warning lines.
  [[nodiscard]] const std::vector<std::string>& strap_lines() const noexcept { return strap_lines_; }
  [[nodiscard]] const StrapRequest& strap() const noexcept { return strap_; }

  // --- round 3 (task 7.3): Copy PDN entries and the canvas picks ---
  /// The edit cell's PDN_MACRO_CONNECTIONS entries (`block pdn`), one per
  /// line, for the clipboard; "" when none. The DIGITAL-PLACE-031 warnings
  /// and a "copied" line go to pdn_lines().
  [[nodiscard]] std::string pdn_text();
  [[nodiscard]] const std::vector<std::string>& pdn_lines() const noexcept { return pdn_lines_; }
  /// Canvas pick: selects the block instance of the layout selection; false
  /// when the selection holds none (a hint line in pdn_lines()).
  bool use_selection();
  /// Canvas pick of the rail point: the box centre in microns; false without a box.
  bool use_box_point();

 private:
  [[nodiscard]] const SupplyEntry* entry(const std::string& pin) const;

  DigitalBlockService& service_;
  std::vector<std::string> instances_;
  std::optional<std::string> instance_;
  std::vector<SupplyEntry> map_;
  std::vector<std::string> nets_;
  SupplyEdit staged_;
  std::vector<std::string> check_lines_;
  StrapRequest strap_;
  std::vector<std::string> strap_lines_;
  std::vector<std::string> pdn_lines_;
};

}  // namespace hefesto::shell::digital
