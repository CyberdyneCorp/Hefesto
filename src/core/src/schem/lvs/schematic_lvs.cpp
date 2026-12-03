// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Schematic-driven LVS (hefesto/schem/lvs/schematic_lvs.hpp).
//
// Added in M9 R9 (SCHEM workstream, task 16.3; no netgen reader).
// Owner: SCHEM (M9 R9).

#include "hefesto/schem/lvs/schematic_lvs.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <memory>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/lvs/cmd/probe.hpp"

namespace hefesto::schem {

namespace {

constexpr std::string_view kNoCounterpart = "SCHEM-SIM-007";

// The options `lvs` takes without a value; `-noflatten=` carries its value.
constexpr std::array<std::string_view, 3> kPlainOptions{"-list", "-json", "-blackbox"};
constexpr std::string_view kNoflatten = "-noflatten=";

bool pass_through_option(std::string_view word) {
  return std::ranges::find(kPlainOptions, word) != kPlainOptions.end() || word.starts_with(kNoflatten);
}

std::string normal_file(std::string_view file) {
  return platform::Path{std::string{file}}.lexically_normal().generic_string();
}

// Whether `map` holds a top-level entry made from schematic file `file`.
bool made_from(const netlist::NameMap& map, const std::string& file) {
  const auto same = [&file](const netlist::SchematicRef* ref) {
    return ref != nullptr && normal_file(ref->schematic) == file;
  };
  return std::ranges::any_of(map.nets, [&](const netlist::NetEntry& e) { return e.hier_path.empty() && same(e.wire()); }) ||
         std::ranges::any_of(map.devices,
                             [&](const netlist::DeviceEntry& e) { return e.hier_path.empty() && same(e.instance()); });
}

// Whether `map` was made from a layout (an entry with a layout point).
bool from_layout(const netlist::NameMap& map) {
  return std::ranges::any_of(map.nets, [](const netlist::NetEntry& e) { return e.layout() != nullptr; }) ||
         std::ranges::any_of(map.devices, [](const netlist::DeviceEntry& e) { return e.location() != nullptr; });
}

// The compared cells of the top pair (the last of the compare queue).
std::optional<std::pair<std::string, std::string>> top_pair(const lvs::LvsResult& result) {
  if (!result.reports.empty()) return std::pair{result.reports.back().cell1, result.reports.back().cell2};
  if (!result.queue.empty()) return result.queue.back();
  return std::nullopt;
}

diag::Diagnostic no_counterpart(std::string_view side) {
  return diag::make(kNoCounterpart, "no " + std::string{side} + " counterpart");
}

// Which circuit (1 or 2) is the schematic `file` in a run whose sides
// have the maps `first` and `second`; 0 when neither, or when the other
// side is no layout.
int schematic_circuit(const lvs::Session::NameMaps& maps, const std::string& file) {
  const auto is_pair = [&file](const auto& schematic, const auto& layout) {
    return schematic && layout && made_from(*schematic, file) && from_layout(*layout);
  };
  if (is_pair(maps.second, maps.first)) return 2;
  if (is_pair(maps.first, maps.second)) return 1;
  return 0;
}

// The view of the run of `document` (its maps and result) when it compared
// schematic `file` against a layout.
std::optional<SchematicLvsView> view_of(const lvs::Session& session, const std::string& document,
                                        const lvs::Session::NameMaps& maps, const std::string& file) {
  const int circuit = schematic_circuit(maps, file);
  const auto run = session.last_results.find(document);
  if (circuit == 0 || run == session.last_results.end()) return std::nullopt;
  const auto cells = top_pair(run->second);
  if (!cells) return std::nullopt;
  SchematicLvsView view;
  view.schematic_names = circuit == 2 ? maps.second : maps.first;
  view.layout_names = circuit == 2 ? maps.first : maps.second;
  view.document = document;
  view.sides.schematic = view.schematic_names.get();
  view.sides.layout = view.layout_names.get();
  view.sides.schematic_circuit = circuit;
  view.sides.schematic_top = circuit == 2 ? cells->second : cells->first;
  view.sides.layout_top = circuit == 2 ? cells->first : cells->second;
  view.partners = lvs_partners(run->second, LvsNameMaps{maps.first, maps.second, cells->first, cells->second});
  return view;
}

bool same_letters(std::string_view a, std::string_view b) {
  return a.size() == b.size() && std::ranges::equal(a, b, [](char x, char y) {
    return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
  });
}

// Whether the result's device name `name` (`M1`, or `<class>:<n>` as the
// comparison names a device) is the name map's `entry` (`M1`): the same
// name, any case, or an entry whose text after its first letter is `<n>`.
// The rule of lvs/cmd/probe.cpp (LVSCMD), which keeps it private.
bool device_matches(std::string_view entry, std::string_view name) {
  if (name.starts_with('/')) name.remove_prefix(1);
  if (same_letters(entry, name)) return true;
  const auto colon = name.rfind(':');
  const std::string_view suffix = colon == std::string_view::npos ? name : name.substr(colon + 1);
  return entry.size() > 1 && !suffix.empty() && same_letters(entry.substr(1), suffix);
}

// Translates device names between the two name maps and the result.
class DeviceNames {
 public:
  DeviceNames(std::shared_ptr<const lvs::LvsResult> result, LvsNameMaps maps)
      : result_(std::move(result)), maps_(std::move(maps)) {}

  // The result's name of map device `name` of `cell` in `circuit`.
  [[nodiscard]] std::string to_result(int circuit, std::string_view cell, std::string_view name) const {
    const auto pair = lvs::find_pair(*result_, circuit, cell);
    if (!pair) return std::string{name};
    const lvs::PairReport& report = result_->reports[*pair];
    for (const auto& [first, second] : report.device_pairs) {
      const std::string& own = circuit == 1 ? first : second;
      if (own == name) return own;
    }
    for (const auto& [first, second] : report.device_pairs) {
      const std::string& own = circuit == 1 ? first : second;
      if (device_matches(name, own)) return own;
    }
    return std::string{name};
  }

  // The map name of the result's device `name` of `cell` in `circuit`.
  [[nodiscard]] std::string to_map(int circuit, const std::string& cell, const std::string& name) const {
    const netlist::NameMap* map = circuit == 1 ? maps_.first.get() : maps_.second.get();
    if (map == nullptr) return name;
    const std::string section = cell == (circuit == 1 ? maps_.top1 : maps_.top2) ? std::string{} : cell;
    if (map->find_device(name, section) != nullptr) return name;
    for (const netlist::DeviceEntry& entry : map->devices) {
      if (entry.hier_path == section && device_matches(entry.netlist_name, name)) return entry.netlist_name;
    }
    return name;
  }

  [[nodiscard]] std::optional<LvsPartner> partner(const LvsPartnerLookup& pins, int circuit,
                                                  lvs::ObjectRef::Kind kind, std::string_view cell,
                                                  std::string_view name) const {
    if (kind != lvs::ObjectRef::Kind::device) {
      if (auto found = lvs::find_partner(*result_, circuit, kind, cell, name)) {
        return LvsPartner{std::move(found->cell), std::move(found->name)};
      }
      return pins(circuit, kind, cell, name);
    }
    const auto found = lvs::find_partner(*result_, circuit, kind, cell, to_result(circuit, cell, name));
    if (!found) return std::nullopt;
    return LvsPartner{found->cell, to_map(circuit == 1 ? 2 : 1, found->cell, found->name)};
  }

 private:
  std::shared_ptr<const lvs::LvsResult> result_;
  LvsNameMaps maps_;
};

}  // namespace

std::optional<SchematicLvsArguments> parse_schematic_lvs(std::span<const std::string> words) {
  SchematicLvsArguments out;
  for (std::size_t i = 0; i < words.size(); ++i) {
    const std::string& word = words[i];
    if (word == "-layout") {
      if (out.layout || i + 1 >= words.size()) return std::nullopt;
      out.layout = words[++i];
    } else if (pass_through_option(word)) {
      out.options.push_back(word);
    } else if (word.starts_with('-') && word.size() > 1) {
      return std::nullopt;
    } else {
      out.positional.push_back(word);
    }
  }
  if (out.positional.size() > 2) return std::nullopt;
  return out;
}

std::string default_layout_cell(const platform::Path& schematic) {
  return schematic.stem().string();
}

std::vector<std::string> schematic_lvs_words(const SchematicLvsArguments& arguments, const platform::Path& schematic,
                                             std::string_view default_setup) {
  std::vector<std::string> words{"-layout", arguments.layout.value_or(default_layout_cell(schematic)),
                                 schematic.string()};
  if (arguments.positional.empty() && !default_setup.empty()) {
    words.emplace_back(default_setup);
  }
  words.insert(words.end(), arguments.positional.begin(), arguments.positional.end());
  words.insert(words.end(), arguments.options.begin(), arguments.options.end());
  return words;
}

LvsPartnerLookup lvs_partners(const lvs::LvsResult& result, LvsNameMaps maps) {
  auto names = std::make_shared<const DeviceNames>(std::make_shared<const lvs::LvsResult>(result), std::move(maps));
  LvsPartnerLookup pins = pin_partners(result);
  return [names, pins = std::move(pins)](int circuit, lvs::ObjectRef::Kind kind, std::string_view cell,
                                         std::string_view name) { return names->partner(pins, circuit, kind, cell, name); };
}

std::optional<SchematicLvsView> schematic_lvs_view(const lvs::Session& session, const platform::Path& schematic) {
  const std::string file = normal_file(schematic.generic_string());
  // The last run first, then the other documents' last runs. Each result
  // is paired with the maps recorded with it: names1/names2 are those of
  // the latest input read, which may belong to a run that failed or is in
  // progress (M9 R9 review), as `lvs probe` does.
  if (session.last_document) {
    const auto last = session.name_maps.find(*session.last_document);
    if (last != session.name_maps.end()) {
      if (auto view = view_of(session, last->first, last->second, file)) return view;
    }
  }
  for (const auto& [document, maps] : session.name_maps) {
    if (auto view = view_of(session, document, maps, file)) return view;
  }
  return std::nullopt;
}

diag::Outcome<std::vector<netlist::LayoutPoint>> show_in_layout(const lvs::Session& session, const platform::Path& top,
                                                                const SchematicObject& object) {
  const auto view = schematic_lvs_view(session, top);
  if (!view) return no_counterpart("layout");
  return schematic_to_layout(view->sides, view->partners, object);
}

diag::Outcome<netlist::SchematicRef> show_in_schematic(const lvs::Session& session, const platform::Path& top,
                                                       const LayoutObject& object) {
  const auto view = schematic_lvs_view(session, top);
  if (!view) return no_counterpart("schematic");
  return layout_to_schematic(view->sides, view->partners, object);
}

}  // namespace hefesto::schem
