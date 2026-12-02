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
#include <utility>

#include "hefesto/diag/diagnostic.hpp"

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

// Which circuit (1 or 2) is the schematic `file`; 0 when neither, or when
// the other side is no layout.
int schematic_circuit(const lvs::Session& session, const std::string& file) {
  const auto is_pair = [&file](const auto& schematic, const auto& layout) {
    return schematic && layout && made_from(*schematic, file) && from_layout(*layout);
  };
  if (is_pair(session.names2, session.names1)) return 2;
  if (is_pair(session.names1, session.names2)) return 1;
  return 0;
}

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

LvsPartnerLookup lvs_partners(const lvs::LvsResult& result) {
  return pin_partners(result);
}

std::optional<SchematicLvsView> schematic_lvs_view(const lvs::Session& session, const platform::Path& schematic) {
  const std::string file = normal_file(schematic.generic_string());
  const int circuit = schematic_circuit(session, file);
  if (circuit == 0 || !session.last_document) return std::nullopt;
  const auto run = session.last_results.find(*session.last_document);
  if (run == session.last_results.end()) return std::nullopt;
  const auto cells = top_pair(run->second);
  if (!cells) return std::nullopt;
  SchematicLvsView view;
  view.schematic_names = circuit == 2 ? session.names2 : session.names1;
  view.layout_names = circuit == 2 ? session.names1 : session.names2;
  view.document = run->first;
  view.sides.schematic = view.schematic_names.get();
  view.sides.layout = view.layout_names.get();
  view.sides.schematic_circuit = circuit;
  view.sides.schematic_top = circuit == 2 ? cells->second : cells->first;
  view.sides.layout_top = circuit == 2 ? cells->first : cells->second;
  view.partners = lvs_partners(run->second);
  return view;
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
