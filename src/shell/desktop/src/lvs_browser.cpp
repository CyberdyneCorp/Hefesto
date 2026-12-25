// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The LVS result browser's rows (see lvs_browser.hpp).
//
// Owner: SHELL (M9 R9, task 17.2).

#include "hefesto/shell/lvs_browser.hpp"

#include <algorithm>
#include <array>
#include <sstream>
#include <utility>

#include "hefesto/shell/lvs_probe.hpp"

namespace hefesto::shell {

namespace {

constexpr std::array<LvsSection, 4> kSections{LvsSection::nets, LvsSection::devices, LvsSection::pins,
                                              LvsSection::properties};

std::string_view section_title(LvsSection section) noexcept {
  switch (section) {
    case LvsSection::nets:
      return "Nets";
    case LvsSection::devices:
      return "Devices";
    case LvsSection::pins:
      return "Pins";
    case LvsSection::properties:
      return "Property errors";
  }
  return "Nets";
}

bool is_match(std::string_view status) noexcept {
  return status == "match" || status == "black-box";
}

template <typename Fragment>
const std::vector<Fragment>& side(const lvs::MismatchClass<Fragment>& group, int circuit) {
  return circuit == 1 ? group.first : group.second;
}

std::string plural(std::size_t n, std::string_view one, std::string_view many) {
  return std::to_string(n) + " " + std::string{n == 1 ? one : many};
}

std::string counts(const lvs::BrowserPair& p) {
  return std::to_string(p.devices1) + "/" + std::to_string(p.devices2) + " devices · " + std::to_string(p.nets1) +
         "/" + std::to_string(p.nets2) + " nets";
}

std::string markers(const lvs::BrowserPair& p) {
  std::string out;
  if (p.flattened) out += " · flattened";
  if (p.black_boxed) out += " · black-boxed";
  return out;
}

std::string pin_text(const std::string& name) {
  return name.empty() ? std::string{"(no pin)"} : name;
}

std::string property_values(const std::vector<lvs::PropertyValue>& values) {
  std::string out;
  for (const lvs::PropertyValue& v : values) {
    if (!out.empty()) out += ", ";
    out += v.key + "=" + v.value;
  }
  return out;
}

}  // namespace

StatusKind lvs_pair_kind(std::string_view status) noexcept {
  if (status == "match") return StatusKind::success;
  if (status == "black-box") return StatusKind::info;
  if (status == "mismatch") return StatusKind::error;
  return StatusKind::warning;  // property or port errors, symmetric
}

LvsBrowserState lvs_browser_state(bool has_result, bool running, lvs::ChipState chip) noexcept {
  if (running) return LvsBrowserState::running;
  if (!has_result) return LvsBrowserState::not_run;
  return chip == lvs::ChipState::stale ? LvsBrowserState::stale : LvsBrowserState::populated;
}

std::vector<std::string> lvs_log_lines(std::string_view comp_out, const std::vector<std::string>& evidence) {
  std::vector<std::string> out;
  std::istringstream in{std::string{comp_out}};
  for (std::string line; std::getline(in, line);) out.push_back(line);
  if (evidence.empty()) return out;
  if (!out.empty()) out.emplace_back();
  out.insert(out.end(), evidence.begin(), evidence.end());
  return out;
}

std::optional<LvsBrowserNotice> lvs_browser_notice(LvsBrowserState state, std::string_view document) {
  const std::string doc{document};
  switch (state) {
    case LvsBrowserState::not_run:
      return LvsBrowserNotice{StatusKind::info, "LVS not run",
                              "Run lvs, or Run LVS from the Schematic tab, to compare a layout with its schematic"};
    case LvsBrowserState::running:
      return LvsBrowserNotice{StatusKind::info, "LVS running", "The result of " + doc + " shows when the run ends"};
    case LvsBrowserState::stale:
      return LvsBrowserNotice{StatusKind::warning, "LVS stale",
                              "An input of " + doc + " changed after this run; run lvs again to update it"};
    case LvsBrowserState::populated:
      break;
  }
  return std::nullopt;
}

// --- LvsBrowser ------------------------------------------------------------------------

void LvsBrowser::set_result(std::string document, lvs::BrowserModel model) {
  std::vector<bool> open(model.pairs.size(), false);
  bool kept = false;
  for (std::size_t i = 0; i < model.pairs.size(); ++i) {
    for (std::size_t j = 0; j < model_.pairs.size() && j < pair_open_.size(); ++j) {
      const bool same = model_.pairs[j].cell1 == model.pairs[i].cell1 && model_.pairs[j].cell2 == model.pairs[i].cell2;
      if (same && pair_open_[j]) {
        open[i] = true;
        kept = true;
      }
    }
  }
  if (!kept) {  // "Navigate to failing cell": the first failing pair is open
    const auto failing = std::find_if(model.pairs.begin(), model.pairs.end(),
                                      [](const lvs::BrowserPair& p) { return !is_match(p.status); });
    if (failing != model.pairs.end()) open[static_cast<std::size_t>(failing - model.pairs.begin())] = true;
  }
  if (document != document_) open_sections_.clear();
  document_ = std::move(document);
  model_ = std::move(model);
  pair_open_ = std::move(open);
  has_result_ = true;
  rebuild();
}

void LvsBrowser::clear() {
  document_.clear();
  model_ = lvs::BrowserModel{};
  has_result_ = false;
  pair_open_.clear();
  open_sections_.clear();
  rows_.clear();
}

std::size_t LvsBrowser::section_count(std::size_t pair, LvsSection section) const {
  const lvs::BrowserPair& p = model_.pairs[pair];
  std::size_t n = 0;
  switch (section) {
    case LvsSection::nets:
      for (const auto& g : p.net_fragments) n += g.first.size() + g.second.size();
      return n;
    case LvsSection::devices:
      for (const auto& g : p.device_fragments) n += g.first.size() + g.second.size();
      return n;
    case LvsSection::pins:
      return p.pins.size();
    case LvsSection::properties:
      return p.properties.size();
  }
  return 0;
}

bool LvsBrowser::section_open(std::size_t pair, LvsSection section) const {
  const SectionKey key{pair, section};
  const bool listed = std::find(open_sections_.begin(), open_sections_.end(), key) != open_sections_.end();
  // Mismatch groups start open, the pin table and property errors closed:
  // a listed key flips the default.
  const bool by_default = section == LvsSection::nets || section == LvsSection::devices;
  return listed != by_default;
}

void LvsBrowser::rebuild() {
  rows_.clear();
  for (std::size_t pair = 0; pair < model_.pairs.size(); ++pair) {
    rows_.push_back(LvsRow{LvsRowKind::pair, pair, LvsSection::nets, 0, 0, 0});
    if (pair < pair_open_.size() && pair_open_[pair]) add_pair_rows(pair);
  }
}

void LvsBrowser::add_pair_rows(std::size_t pair) {
  for (const LvsSection section : kSections) {
    const std::size_t n = section_count(pair, section);
    if (n > 0) add_section(pair, section, n);
  }
}

void LvsBrowser::add_section(std::size_t pair, LvsSection section, std::size_t count) {
  rows_.push_back(LvsRow{LvsRowKind::section, pair, section, 0, 0, 0});
  if (!section_open(pair, section)) return;
  if (section == LvsSection::nets || section == LvsSection::devices) {
    add_group_rows(pair, section);
    return;
  }
  const LvsRowKind kind = section == LvsSection::pins ? LvsRowKind::pin : LvsRowKind::property;
  for (std::size_t i = 0; i < count; ++i) rows_.push_back(LvsRow{kind, pair, section, 0, 1, i});
}

void LvsBrowser::add_group_rows(std::size_t pair, LvsSection section) {
  const lvs::BrowserPair& p = model_.pairs[pair];
  const bool nets = section == LvsSection::nets;
  const std::size_t groups = nets ? p.net_fragments.size() : p.device_fragments.size();
  const LvsRowKind kind = nets ? LvsRowKind::net : LvsRowKind::device;
  for (std::size_t g = 0; g < groups; ++g) {
    for (int circuit = 1; circuit <= 2; ++circuit) {
      const std::size_t n =
          nets ? side(p.net_fragments[g], circuit).size() : side(p.device_fragments[g], circuit).size();
      for (std::size_t i = 0; i < n; ++i) rows_.push_back(LvsRow{kind, pair, section, g, circuit, i});
    }
  }
}

bool LvsBrowser::toggle(std::size_t index) {
  if (index >= rows_.size()) return false;
  const LvsRow r = rows_[index];
  if (r.kind == LvsRowKind::pair) {
    pair_open_[r.pair] = !pair_open_[r.pair];
  } else if (r.kind == LvsRowKind::section) {
    const SectionKey key{r.pair, r.section};
    const auto it = std::find(open_sections_.begin(), open_sections_.end(), key);
    if (it == open_sections_.end()) {
      open_sections_.push_back(key);
    } else {
      open_sections_.erase(it);
    }
  } else {
    return false;
  }
  rebuild();
  return true;
}

bool LvsBrowser::expanded(std::size_t index) const {
  if (index >= rows_.size()) return false;
  const LvsRow& r = rows_[index];
  if (r.kind == LvsRowKind::pair) return pair_open_[r.pair];
  return r.kind == LvsRowKind::section && section_open(r.pair, r.section);
}

std::size_t LvsBrowser::pair_row(std::size_t pair) const {
  const auto it = std::find_if(rows_.begin(), rows_.end(),
                               [pair](const LvsRow& r) { return r.kind == LvsRowKind::pair && r.pair == pair; });
  return static_cast<std::size_t>(it - rows_.begin());
}

std::optional<lvs::ObjectRef> LvsBrowser::object(std::size_t index) const {
  if (index >= rows_.size()) return std::nullopt;
  const LvsRow& r = rows_[index];
  const lvs::BrowserPair& p = model_.pairs[r.pair];
  lvs::ObjectRef ref;
  ref.pair = r.pair;
  ref.circuit = r.circuit;
  switch (r.kind) {
    case LvsRowKind::net:
      ref.kind = lvs::ObjectRef::Kind::net;
      ref.name = side(p.net_fragments[r.group], r.circuit)[r.item].name;
      return ref;
    case LvsRowKind::device:
      ref.kind = lvs::ObjectRef::Kind::device;
      ref.name = side(p.device_fragments[r.group], r.circuit)[r.item].name;
      return ref;
    case LvsRowKind::pin: {
      const auto& [left, right] = p.pins[r.item];
      ref.kind = lvs::ObjectRef::Kind::pin;
      ref.circuit = left.empty() ? 2 : 1;
      ref.name = left.empty() ? right : left;
      return ref;
    }
    case LvsRowKind::property:
      ref.kind = lvs::ObjectRef::Kind::device;
      ref.name = p.properties[r.item].device1;
      return ref;
    case LvsRowKind::pair:
    case LvsRowKind::section:
      break;
  }
  return std::nullopt;
}

std::optional<std::string> LvsBrowser::command(std::size_t index) const {
  const std::optional<lvs::ObjectRef> ref = object(index);
  if (!ref) return std::nullopt;
  // The top pair (the last one compared) needs no cell; a subcell pair
  // names its cell in the probed circuit (lvs::find_pair).
  const bool top = ref->pair + 1 == model_.pairs.size();
  const lvs::BrowserPair& p = model_.pairs[ref->pair];
  return lvs_probe_command(ref->kind, ref->circuit, ref->name, top ? "" : (ref->circuit == 1 ? p.cell1 : p.cell2));
}

// --- texts ---------------------------------------------------------------------------------

std::string LvsBrowser::name_text(const LvsRow& r) const {
  const lvs::BrowserPair& p = model_.pairs[r.pair];
  switch (r.kind) {
    case LvsRowKind::pair:
      return p.cell1 + " vs " + p.cell2;
    case LvsRowKind::section:
      return "  " + std::string{section_title(r.section)};
    case LvsRowKind::net:
      return "    Net: " + side(p.net_fragments[r.group], r.circuit)[r.item].name;
    case LvsRowKind::device:
      return "    Device: " + side(p.device_fragments[r.group], r.circuit)[r.item].name;
    case LvsRowKind::pin:
      return "    " + pin_text(p.pins[r.item].first) + " = " + pin_text(p.pins[r.item].second);
    case LvsRowKind::property:
      return "    " + p.properties[r.item].device1 + " vs " + p.properties[r.item].device2;
  }
  return {};
}

std::string LvsBrowser::status_text(const LvsRow& r) const {
  const lvs::BrowserPair& p = model_.pairs[r.pair];
  switch (r.kind) {
    case LvsRowKind::pair:
      return StatusChip{lvs_pair_kind(p.status), p.status}.label();
    case LvsRowKind::section:
      return std::to_string(section_count(r.pair, r.section));
    case LvsRowKind::net:
    case LvsRowKind::device:
      return "circuit " + std::to_string(r.circuit) + " · group " + std::to_string(r.group + 1);
    case LvsRowKind::pin: {
      const auto& [left, right] = p.pins[r.item];
      const bool paired = !left.empty() && !right.empty();
      return StatusChip{paired ? StatusKind::success : StatusKind::error, paired ? "paired" : "unpaired"}.label();
    }
    case LvsRowKind::property:
      return StatusChip{StatusKind::warning, "property error"}.label();
  }
  return {};
}

std::string LvsBrowser::detail_text(const LvsRow& r) const {
  const lvs::BrowserPair& p = model_.pairs[r.pair];
  switch (r.kind) {
    case LvsRowKind::pair:
      return counts(p) + markers(p);
    case LvsRowKind::net:
      return plural(side(p.net_fragments[r.group], r.circuit)[r.item].entries.size(), "connection", "connections");
    case LvsRowKind::device:
      return plural(side(p.device_fragments[r.group], r.circuit)[r.item].pins.size(), "pin group", "pin groups");
    case LvsRowKind::property: {
      const lvs::PropertyPair& pp = p.properties[r.item];
      return property_values(pp.values1) + " | " + property_values(pp.values2);
    }
    case LvsRowKind::section:
    case LvsRowKind::pin:
      break;
  }
  return {};
}

std::string LvsBrowser::cell_text(std::size_t index, int column) const {
  if (index >= rows_.size()) return {};
  const LvsRow& r = rows_[index];
  switch (column) {
    case 0:
      return name_text(r);
    case 1:
      return status_text(r);
    case 2:
      return detail_text(r);
    default:
      return {};
  }
}

StatusKind LvsBrowser::row_kind(std::size_t index) const {
  if (index >= rows_.size()) return StatusKind::info;
  const LvsRow& r = rows_[index];
  if (r.kind == LvsRowKind::pair) return lvs_pair_kind(model_.pairs[r.pair].status);
  if (r.kind == LvsRowKind::net || r.kind == LvsRowKind::device) return StatusKind::error;
  return r.kind == LvsRowKind::property ? StatusKind::warning : StatusKind::info;
}

std::string LvsBrowser::row_accessible_name(std::size_t index) const {
  if (index >= rows_.size()) return {};
  const LvsRow& r = rows_[index];
  std::string name = cell_text(index, 0);
  name.erase(0, name.find_first_not_of(' '));
  std::string out = name + ", " + cell_text(index, 1);
  const std::string detail = cell_text(index, 2);
  if (!detail.empty()) out += ", " + detail;
  if (r.kind == LvsRowKind::pair || r.kind == LvsRowKind::section) {
    out += expanded(index) ? ", expanded" : ", collapsed";
  } else {
    out += ". Activate to show it in the layout";
  }
  return out;
}

std::string LvsBrowser::summary() const {
  if (!has_result_) return StatusChip{StatusKind::info, "LVS not run"}.label();
  const auto failing = static_cast<std::size_t>(std::count_if(
      model_.pairs.begin(), model_.pairs.end(), [](const lvs::BrowserPair& p) { return !is_match(p.status); }));
  std::string text = model_.overall + " · ";
  text += failing > 0 ? std::to_string(failing) + " of " + plural(model_.pairs.size(), "pair", "pairs") + " mismatched"
                      : plural(model_.pairs.size(), "pair", "pairs");
  if (model_.top_pin_mismatch) text += " · top pins differ";
  if (!model_.failed_subcells.empty()) text += " · " + plural(model_.failed_subcells.size(), "failed subcell", "failed subcells");
  return StatusChip{summary_kind(), text}.label();
}

StatusKind LvsBrowser::summary_kind() const noexcept {
  if (!has_result_) return StatusKind::info;
  if (model_.overall == "clean") return StatusKind::success;
  if (model_.overall == "cancelled") return StatusKind::warning;
  return StatusKind::error;
}

}  // namespace hefesto::shell
