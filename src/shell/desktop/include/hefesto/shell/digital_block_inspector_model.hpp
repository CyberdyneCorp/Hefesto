// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Block Inspector's view model (board docs/design/mockups/
// DigitalBlocks.dc.html pin 2; openspec/changes/m10-digital-flow task 7.2,
// design D14; capability digital-flow-block-import, requirements "Attached
// views", "Pin mapping", "Name and geometry consistency checks"). Built
// from `block info <name>`: the header with the representation chip, the
// detail rows, the Views tab (view id, corner key, size, shortened SHA-256,
// ▲ on a hash mismatch), the Pins tab in LEF order, the supply pins listed
// apart, the Checks tab and the Metrics tab.
//
// Toolkit-free and unit-tested. Owner: SHELL.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/shell/digital_block_service.hpp"
#include "hefesto/shell/digital_blocks_model.hpp"

namespace hefesto::shell::digital {

struct InspectorField {
  std::string label;
  std::string value;

  friend bool operator==(const InspectorField&, const InspectorField&) = default;
};

struct InspectorViewRow {
  std::string view;
  std::string corner;  // "–" when none
  std::string size;    // "4.2 MiB"
  std::string hash;    // "9f3c…a1e0", "▲ 03d9…e7a2" on a mismatch
  std::string path;    // the file Reveal opens (relative to the block folder)
  bool attachment = false;
  bool hash_mismatch = false;
};

struct InspectorPinRow {
  std::string name;
  std::string direction;
  std::string use;

  friend bool operator==(const InspectorPinRow&, const InspectorPinRow&) = default;
};

struct InspectorView {
  std::string title;  // "Block spm"
  BlockChip chip;
  std::vector<InspectorField> fields;  // PDK, Source, LibreLane, Halo, Extraction
  std::vector<InspectorViewRow> views;
  std::vector<InspectorPinRow> pins;          // signal pins, LEF order
  std::vector<InspectorPinRow> supply_pins;   // USE POWER / GROUND, LEF order
  std::vector<std::string> checks;            // "● 1 …", "▲ 3 …"
  std::vector<InspectorField> metrics;
  std::vector<std::string> warnings;          // finding lines (hash mismatch, PDK version)
  bool has_def = false;                       // Open DEF view enabled
};

/// "512 B", "38 KiB", "4.2 MiB", "1.5 GiB" (binary units, one decimal below 10).
[[nodiscard]] std::string size_text(std::uint64_t bytes);
/// The first and last four hex digits: "9f3c…a1e0".
[[nodiscard]] std::string short_hash(const std::string& sha256);
/// True for views the inspector lists as attachments (spec "Attached views").
[[nodiscard]] bool is_attachment(const std::string& view);

/// The inspector for one block.
[[nodiscard]] InspectorView inspector_view(const BlockDetail& detail);

class DigitalBlockInspectorModel {
 public:
  explicit DigitalBlockInspectorModel(DigitalBlockService& service) : service_(service) {}

  /// Shows `block` (nullopt clears the inspector); false when the block is unknown.
  bool show(const std::optional<std::string>& block);
  [[nodiscard]] const std::optional<InspectorView>& view() const noexcept { return view_; }

  // Round 3 (task 4.8 desktop part): the inspector's buttons.
  /// Reveal file: the stored file of view row `row` as an absolute path ("" when none).
  [[nodiscard]] std::string reveal_path(std::size_t row) const;
  /// Open DEF view: the read-only `<block>__def` cell in the layout window;
  /// refused when the block has no DEF view.
  ServiceResult open_def();

 private:
  DigitalBlockService& service_;
  std::optional<std::string> block_;
  std::optional<InspectorView> view_;
};

}  // namespace hefesto::shell::digital
