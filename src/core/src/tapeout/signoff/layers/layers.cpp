// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `.lyp` reader, grid and path table, layer item and export-dependent
// findings (see hefesto/tapeout/signoff/layers/layers.hpp; design D9,
// Q-TAPEOUT-59, -60, -63).
//
// Owner: LAYERS.

#include "hefesto/tapeout/signoff/layers/layers.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <set>
#include <string>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"
#include "hefesto/tapeout/signoff/structure/items.hpp"
#include "hefesto/tapeout/signoff/structure/table.hpp"
#include "hefesto/tapeout/signoff/xml/pull_reader.hpp"
#include "tapeout/signoff/layers/codes.hpp"
#include "tapeout/signoff/model/json_text.hpp"

namespace hefesto::tapeout::signoff {

namespace {

std::string_view trim(std::string_view text) noexcept {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\n' || text.front() == '\r')) {
    text.remove_prefix(1);
  }
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\n' || text.back() == '\r')) {
    text.remove_suffix(1);
  }
  return text;
}

std::optional<std::int32_t> int32_of(std::string_view text) noexcept {
  std::int32_t value = 0;
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (ec != std::errc{} || end != text.data() + text.size() || value < 0) {
    return std::nullopt;
  }
  return value;
}

// "<name> <l>/<d>@<n>" or "<l>/<d>@<n>": the name (may be empty) and the pair.
std::optional<LypEntry> parse_source(std::string_view text) {
  text = trim(text);
  const std::size_t space = text.find_last_of(" \t");
  const std::string_view spec = space == std::string_view::npos ? text : text.substr(space + 1);
  const std::string_view name = space == std::string_view::npos ? std::string_view{} : trim(text.substr(0, space));
  const std::size_t at = spec.find('@');
  const std::string_view pair_text = spec.substr(0, at);
  const std::size_t slash = pair_text.find('/');
  if (slash == std::string_view::npos) {
    return std::nullopt;
  }
  const auto layer = int32_of(pair_text.substr(0, slash));
  const auto type = int32_of(pair_text.substr(slash + 1));
  if (!layer || !type) {
    return std::nullopt;  // wildcard or symbolic source
  }
  return LypEntry{std::string{name}, LayerPair{*layer, *type}};
}

std::string first_word(std::string_view text) {
  text = trim(text);
  return std::string{text.substr(0, text.find_first_of(" \t"))};
}

// One open `<properties>` element.
struct PropertiesFrame {
  std::string name;
  std::optional<LypEntry> source;
};

class LypCollector {
 public:
  explicit LypCollector(const LypLimits& limits) : limits_(limits) {}

  diag::Status on(const xml::Event& event) {
    switch (event.kind) {
      case xml::EventKind::start_element:
        element_ = event.name;
        if (is_entry(event.name)) {
          frames_.emplace_back();
        }
        return diag::Done{};
      case xml::EventKind::end_element:
        element_.clear();
        return is_entry(event.name) ? close() : diag::Status{diag::Done{}};
      case xml::EventKind::text:
        text(event.text);
        return diag::Done{};
      case xml::EventKind::end_document:
        break;
    }
    return diag::Done{};
  }

  std::vector<LypEntry> take() { return std::move(entries_); }

 private:
  // A layer entry: `<properties>`, or a `<group-members>` element of a group.
  static bool is_entry(std::string_view name) noexcept { return name == "properties" || name == "group-members"; }

  void text(const std::string& value) {
    if (frames_.empty()) {
      return;
    }
    if (element_ == "source") {
      frames_.back().source = parse_source(value);
    } else if (element_ == "name") {
      frames_.back().name = first_word(value);
    }
  }

  diag::Status close() {
    if (frames_.empty()) {
      return diag::Done{};
    }
    PropertiesFrame frame = std::move(frames_.back());
    frames_.pop_back();
    if (!frame.source) {
      return diag::Done{};
    }
    if (entries_.size() >= limits_.max_entries) {
      return diag::make(layers_codes::kTooManyEntries,
                        ".lyp file has more than " + std::to_string(limits_.max_entries) + " layer entries");
    }
    if (frame.source->name.empty()) {
      frame.source->name = std::move(frame.name);
    }
    entries_.push_back(std::move(*frame.source));
    return diag::Done{};
  }

  LypLimits limits_;
  std::string element_;
  std::vector<PropertiesFrame> frames_;
  std::vector<LypEntry> entries_;
};

bool name_matches(std::string_view pattern, std::string_view name) noexcept {
  if (structure::glob_match(pattern, name)) {
    return true;
  }
  const std::size_t dot = name.find('.');
  return dot != std::string_view::npos && structure::glob_match(pattern, name.substr(0, dot));
}

std::string pair_text(structure::LayerPair pair) {
  return "(" + std::to_string(pair.layer) + ", " + std::to_string(pair.type) + ")";
}

// The int32 pair of a record pair; nullopt when it does not fit (never valid).
std::optional<LayerPair> narrow(structure::LayerPair pair) noexcept {
  constexpr std::uint64_t kMax = 0x7FFFFFFF;
  if (pair.layer > kMax || pair.type > kMax) {
    return std::nullopt;
  }
  return LayerPair{static_cast<std::int32_t>(pair.layer), static_cast<std::int32_t>(pair.type)};
}

bool contains(const std::vector<LayerPair>& sorted, const std::optional<LayerPair>& pair) {
  return pair && std::binary_search(sorted.begin(), sorted.end(), *pair);
}

std::string display_name(const LayerLists& lists, const std::optional<LayerPair>& pair) {
  const auto it = std::find_if(lists.names.begin(), lists.names.end(), [&pair](const LypEntry& e) { return e.pair == pair; });
  return it == lists.names.end() || it->name.empty() ? std::string{} : it->name + " ";
}

std::set<structure::LayerPair> used_pairs(const structure::StructureTable& records) {
  std::set<structure::LayerPair> used;
  for (const auto& s : records.structures) {
    used.insert(s.layers.begin(), s.layers.end());
    used.insert(s.text_layers.begin(), s.text_layers.end());
  }
  return used;
}

std::string top_name(const structure::StructureTable& records) {
  return records.tops.size() == 1 ? records.structures[records.tops.front()].name : std::string{};
}

Marker layer_marker(std::string_view rule, std::string cell, const std::optional<LayerPair>& pair) {
  Marker marker;
  marker.rule = std::string{rule};
  marker.cell = std::move(cell);
  marker.layer = pair;
  return marker;
}

ItemResult finding(std::string id, Result result, Message message) {
  ItemResult item;
  item.id = std::move(id);
  item.severity = Severity::warning;
  item.result = result;
  item.messages.push_back(std::move(message));
  return item;
}

ItemResult not_applicable(std::string id, std::string_view what, std::string_view reason) {
  return finding(std::move(id), Result::not_applicable,
                 Message{std::string{layers_codes::kFindingNotApplicable},
                         std::string{what} + ": not-applicable (" + std::string{reason} + ")", std::nullopt});
}

ItemResult list_finding(std::string id, std::string_view code, std::string_view what,
                        const std::vector<std::string>& names) {
  ItemResult item = finding(std::move(id), names.empty() ? Result::pass : Result::warning,
                            Message{std::string{code}, std::string{what} + ": " + std::to_string(names.size()),
                                    std::nullopt});
  for (const auto& n : names) {
    item.messages.push_back(Message{std::string{code}, std::string{what} + ": " + n, std::nullopt});
  }
  return item;
}

ItemResult dropped_types_finding(const ExportContext& context) {
  constexpr std::string_view kWhat = "Types dropped on export";
  if (context.export_record == nullptr) {
    return not_applicable("layers:dropped-types", kWhat, kNotExportedHere);
  }
  if (!context.top_cell_loaded) {
    return not_applicable("layers:dropped-types", kWhat, kNoLayoutLoaded);
  }
  return list_finding("layers:dropped-types", layers_codes::kDroppedType, kWhat, context.dropped_types);
}

ItemResult renamed_finding(const ExportContext& context) {
  constexpr std::string_view kWhat = "Cells renamed on export";
  if (context.export_record == nullptr) {
    return not_applicable("cell-names:renamed", kWhat, kNotExportedHere);
  }
  return list_finding("cell-names:renamed", layers_codes::kRenamed, kWhat, context.export_record->renamed_names);
}

ItemResult unread_finding(const ExportContext& context) {
  constexpr std::string_view kWhat = "Input layers not read";
  if (!context.read_back) {
    return not_applicable("magic-drc:unread-layers", kWhat, kNoReadBack);
  }
  return list_finding("magic-drc:unread-layers", layers_codes::kUnreadLayer, kWhat, context.unread_layers);
}

}  // namespace

diag::Outcome<std::vector<LypEntry>> parse_lyp(std::string_view text, const LypLimits& limits) {
  if (text.size() > limits.max_bytes) {
    return diag::make(layers_codes::kTooLarge, ".lyp file is larger than " + std::to_string(limits.max_bytes) + " bytes");
  }
  xml::PullReader reader{text};
  LypCollector collector{limits};
  while (true) {
    auto event = reader.next();
    if (!event.ok()) {
      return event.error();
    }
    if (event.value().kind == xml::EventKind::end_document) {
      return collector.take();
    }
    if (auto s = collector.on(event.value()); !s.ok()) {
      return s.error();
    }
  }
}

diag::Outcome<std::vector<LypEntry>> read_lyp_entries(gds::ByteSource& source, const LypLimits& limits) {
  auto read = detail::read_capped(source, limits.max_bytes);
  if (!read.ok()) {
    return read.error();
  }
  if (read.value().over_cap) {
    return diag::make(layers_codes::kTooLarge, ".lyp file is larger than " + std::to_string(limits.max_bytes) + " bytes");
  }
  return parse_lyp(read.value().bytes, limits);
}

diag::Outcome<std::vector<LayerPair>> read_lyp(gds::ByteSource& source, const LypLimits& limits) {
  auto entries = read_lyp_entries(source, limits);
  if (!entries.ok()) {
    return entries.error();
  }
  std::vector<LayerPair> pairs;
  pairs.reserve(entries.value().size());
  for (const auto& e : entries.value()) {
    pairs.push_back(e.pair);
  }
  std::sort(pairs.begin(), pairs.end());
  pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());
  return pairs;
}

std::optional<std::int64_t> grid_for(std::string_view family) noexcept {
  constexpr std::array<std::string_view, 4> kFamilies = {"sky130", "gf180mcu", "ihp-sg13g2", "sg13cmos5l"};
  for (const auto known : kFamilies) {
    if (family == known) {
      return 5;
    }
  }
  return std::nullopt;
}

std::optional<std::string> lyp_path_for(std::string_view family, std::string_view variant) {
  if (family == "sky130") {
    return "libs.tech/klayout/tech/" + std::string{variant.empty() ? "sky130A" : variant} + ".lyp";
  }
  if (family == "gf180mcu") {
    return std::string{"libs.tech/klayout/tech/gf180mcu.lyp"};
  }
  if (family == "ihp-sg13g2") {
    return std::string{"libs.tech/klayout/tech/sg13g2.lyp"};
  }
  if (family == "sg13cmos5l") {
    return std::string{"libs.tech/klayout/tech/sg13cmos5l.lyp"};
  }
  return std::nullopt;
}

std::vector<LypEntry> resolve_layer_text(std::string_view text, const std::vector<LypEntry>& entries) {
  if (const auto parsed = structure::parse_layer_pair(text)) {
    const auto pair = narrow(*parsed);
    if (!pair) {
      return {};
    }
    const auto it = std::find_if(entries.begin(), entries.end(), [&](const LypEntry& e) { return e.pair == *pair; });
    return {LypEntry{it == entries.end() ? std::string{} : it->name, *pair}};
  }
  std::vector<LypEntry> out;
  for (const auto& e : entries) {
    if (name_matches(text, e.name)) {
      out.push_back(e);
    }
  }
  return out;
}

LayerLists resolve_layer_lists(const std::vector<LypEntry>& entries, const LayerRules& rules) {
  LayerLists lists;
  lists.names = entries;
  for (const auto& e : entries) {
    lists.valid.push_back(e.pair);
  }
  for (const auto& text : rules.valid) {
    for (auto& e : resolve_layer_text(text, entries)) {
      lists.valid.push_back(e.pair);
      lists.names.push_back(std::move(e));
    }
  }
  for (const auto& text : rules.forbidden) {
    for (auto& e : resolve_layer_text(text, entries)) {
      lists.forbidden.push_back(e.pair);
      if (e.name.empty()) {
        e.name = text;
      }
      lists.names.push_back(std::move(e));
    }
  }
  for (auto* list : {&lists.valid, &lists.forbidden}) {
    std::sort(list->begin(), list->end());
    list->erase(std::unique(list->begin(), list->end()), list->end());
  }
  return lists;
}

ItemResult check_layers(const structure::StructureTable& records, const LayerLists& lists) {
  ItemResult item;
  item.id = "layers";
  const std::string top = top_name(records);
  std::vector<Message> forbidden;
  for (const structure::LayerPair used : used_pairs(records)) {
    const auto pair = narrow(used);
    if (contains(lists.forbidden, pair)) {
      forbidden.push_back(Message{std::string{layers_codes::kForbiddenLayer},
                                  "Forbidden layer " + display_name(lists, pair) + pair_text(used), std::nullopt});
      item.markers.push_back(layer_marker("forbidden-layer", top, pair));
    } else if (!contains(lists.valid, pair)) {
      item.messages.push_back(Message{std::string{layers_codes::kInvalidLayer},
                                      "Layer " + pair_text(used) + " is not a valid layer of the PDK", std::nullopt});
      item.markers.push_back(layer_marker("invalid-layer", top, pair));
    }
  }
  item.messages.insert(item.messages.end(), forbidden.begin(), forbidden.end());
  item.result = item.messages.empty() ? Result::pass : Result::fail;
  return item;
}

std::vector<ItemResult> export_findings(const ExportContext& context) {
  return {dropped_types_finding(context), renamed_finding(context), unread_finding(context)};
}

}  // namespace hefesto::tapeout::signoff
