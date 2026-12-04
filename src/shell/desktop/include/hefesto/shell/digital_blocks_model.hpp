// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Blocks side panel's view model (board docs/design/mockups/
// DigitalBlocks.dc.html pin 1; openspec/changes/m10-digital-flow task 7.2,
// design D14, Q-DIGITAL-33; capability digital-flow-block-import). One row
// per indexed block with its representation chip, PDK and warning count;
// banner lines for abstract-only blocks (DIGITAL-BLOCK-004) and blocks of
// another PDK (DIGITAL-BLOCK-017); the selection, and the representation
// switch as `block representation <name> abstract|full` (one undo group in
// the core).
//
// Toolkit-free and unit-tested. Owner: SHELL.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/shell/digital_block_service.hpp"

namespace hefesto::shell::digital {

enum class ChipTone : std::uint8_t { accent, neutral, warning, error };

struct BlockChip {
  std::string text;  // "full", "abstract", "abstract only", "■ other PDK"
  ChipTone tone = ChipTone::neutral;

  friend bool operator==(const BlockChip&, const BlockChip&) = default;
};

struct BlockRow {
  std::string name;
  BlockChip chip;
  std::string pdk;       // shown for a block of the project's PDK
  std::string warnings;  // "▲ 2"; empty: none
  bool selected = false;
  bool placeable = true;  // false: another PDK (DIGITAL-BLOCK-017)
};

/// The representation chip of a block.
[[nodiscard]] BlockChip block_chip(const BlockSummary& block);

/// `block representation <name> abstract|full`.
[[nodiscard]] std::string representation_command(const std::string& block, Representation representation);

class DigitalBlocksModel {
 public:
  explicit DigitalBlocksModel(DigitalBlockService& service) : service_(service) {}

  /// Re-reads the index; keeps the selection when the block is still there.
  void refresh();

  [[nodiscard]] const std::vector<BlockRow>& rows() const noexcept { return rows_; }
  /// The banner lines under the list (abstract-only, other PDK).
  [[nodiscard]] const std::vector<std::string>& banners() const noexcept { return banners_; }
  [[nodiscard]] std::string title() const;  // "Blocks"
  [[nodiscard]] std::size_t count() const noexcept { return rows_.size(); }

  void select(const std::string& name);
  [[nodiscard]] std::optional<std::string> selected() const;

  /// Place… is enabled for a selected block of the project's PDK.
  [[nodiscard]] bool can_place() const;
  /// The representations the selected block can switch to (full needs a GDS view).
  [[nodiscard]] std::vector<Representation> representation_choices() const;
  /// Switches the selected block; refreshes on success. The echoed command
  /// line is `last_command()`.
  ServiceResult switch_representation(Representation representation);
  [[nodiscard]] const std::string& last_command() const noexcept { return last_command_; }

 private:
  [[nodiscard]] const BlockSummary* selected_block() const;

  DigitalBlockService& service_;
  std::vector<BlockSummary> blocks_;
  std::vector<BlockRow> rows_;
  std::vector<std::string> banners_;
  std::optional<std::string> selected_;
  std::string last_command_;
};

}  // namespace hefesto::shell::digital
