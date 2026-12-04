// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Blocks side panel's view model (digital_blocks_model.hpp). Owner: SHELL.

#include "hefesto/shell/digital_blocks_model.hpp"

#include <algorithm>

namespace hefesto::shell::digital {

namespace {

std::string_view representation_word(Representation r) { return r == Representation::full ? "full" : "abstract"; }

BlockRow make_row(const BlockSummary& b, const std::optional<std::string>& selected) {
  BlockRow row;
  row.name = b.name;
  row.chip = block_chip(b);
  row.pdk = b.other_pdk ? std::string{} : b.pdk;
  row.warnings = b.warnings == 0 ? std::string{} : "▲ " + std::to_string(b.warnings);
  row.selected = selected == b.name;
  row.placeable = !b.other_pdk;
  return row;
}

std::optional<std::string> banner(const BlockSummary& b) {
  if (b.other_pdk) {
    return finding_line({"DIGITAL-BLOCK-017", Severity::error, b.name + " is for " + b.pdk + "; it is not loaded or placed"});
  }
  if (!b.has_gds) {
    return finding_line({"DIGITAL-BLOCK-004", Severity::warning,
                         b.name + " has no GDS view: GDS and macro export are refused while it is placed"});
  }
  return std::nullopt;
}

}  // namespace

BlockChip block_chip(const BlockSummary& block) {
  if (block.other_pdk) return {"■ other PDK", ChipTone::error};
  if (!block.has_gds) return {"abstract only", ChipTone::warning};
  if (block.representation == Representation::full) return {"full", ChipTone::accent};
  return {"abstract", ChipTone::neutral};
}

std::string representation_command(const std::string& block, Representation representation) {
  return "block representation " + tcl_word(block) + " " + std::string{representation_word(representation)};
}

void DigitalBlocksModel::refresh() {
  blocks_ = service_.list_blocks();
  std::sort(blocks_.begin(), blocks_.end(), [](const BlockSummary& a, const BlockSummary& b) { return a.name < b.name; });
  if (selected_ && selected_block() == nullptr) selected_.reset();
  rows_.clear();
  banners_.clear();
  for (const BlockSummary& b : blocks_) {
    rows_.push_back(make_row(b, selected_));
    if (auto line = banner(b)) banners_.push_back(std::move(*line));
  }
}

std::string DigitalBlocksModel::title() const { return "Blocks"; }

void DigitalBlocksModel::select(const std::string& name) {
  const bool known = std::any_of(blocks_.begin(), blocks_.end(), [&name](const BlockSummary& b) { return b.name == name; });
  selected_ = known ? std::optional<std::string>{name} : std::nullopt;
  for (BlockRow& row : rows_) row.selected = selected_ == row.name;
}

std::optional<std::string> DigitalBlocksModel::selected() const { return selected_; }

const BlockSummary* DigitalBlocksModel::selected_block() const {
  if (!selected_) return nullptr;
  const auto it =
      std::find_if(blocks_.begin(), blocks_.end(), [this](const BlockSummary& b) { return b.name == *selected_; });
  return it == blocks_.end() ? nullptr : &*it;
}

bool DigitalBlocksModel::can_place() const {
  const BlockSummary* b = selected_block();
  return b != nullptr && !b->other_pdk;
}

std::vector<Representation> DigitalBlocksModel::representation_choices() const {
  const BlockSummary* b = selected_block();
  if (b == nullptr || b->other_pdk) return {};
  std::vector<Representation> out;
  if (b->representation != Representation::abstract) out.push_back(Representation::abstract);
  if (b->representation != Representation::full && b->has_gds) out.push_back(Representation::full);
  return out;
}

ServiceResult DigitalBlocksModel::switch_representation(Representation representation) {
  const std::vector<Representation> choices = representation_choices();
  if (std::find(choices.begin(), choices.end(), representation) == choices.end()) {
    return ServiceResult{false, {}};
  }
  last_command_ = representation_command(*selected_, representation);
  ServiceResult r = service_.set_representation(*selected_, representation);
  if (r.ok) refresh();
  return r;
}

}  // namespace hefesto::shell::digital
