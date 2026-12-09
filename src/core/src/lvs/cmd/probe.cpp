// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cross-probing from an LVS result (see probe.hpp; lvs-command
// "Cross-probing").
//
// Names. The LVS databases keep a device as `<model>:<name without its
// first letter>` (`nfet:0` for `M0`) or, when the name starts with the
// class, `/<name without its first letter>`; flattening prefixes a copied
// net or device with `<instance>/`. The name maps keep the netlist's own
// words (`M0`, `X1`). A database device name matches a map entry whose
// name equals it, or whose name without its first letter equals the part
// after the last `:` (or the leading `/`). An instance prefix is resolved
// through the map's call entry of that instance: its use path is appended
// and the rest of the name is looked up in the called subcircuit's section
// (the class before `:`, or the longest section name that starts the
// instance name).
//
// Owner: LVSCMD (M9 R9).

#include "hefesto/lvs/cmd/probe.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <utility>

#include "hefesto/diag/codes.hpp"
#include "hefesto/lvs/cmd/codes.hpp"
#include "hefesto/lvs/hier/run.hpp"

namespace hefesto::lvs {

namespace {

bool iequal(std::string_view a, std::string_view b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
           return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
         });
}

bool istarts_with(std::string_view text, std::string_view prefix) {
  return text.size() >= prefix.size() && iequal(text.substr(0, prefix.size()), prefix);
}

std::string_view without_slash(std::string_view name) {
  return name.starts_with('/') ? name.substr(1) : name;
}

/// The index of `name` in `names`: exact first, then without case.
template <typename Get>
std::optional<std::size_t> index_of(std::size_t count, std::string_view name, Get get) {
  for (std::size_t i = 0; i < count; ++i) {
    if (get(i) == name) {
      return i;
    }
  }
  for (std::size_t i = 0; i < count; ++i) {
    if (iequal(get(i), name)) {
      return i;
    }
  }
  return std::nullopt;
}

const std::string& side(const std::pair<std::string, std::string>& pair, int circuit) {
  return circuit == 1 ? pair.first : pair.second;
}

const std::string& other(const std::pair<std::string, std::string>& pair, int circuit) {
  return circuit == 1 ? pair.second : pair.first;
}

std::optional<std::string> pin_partner(const PairReport& report, int circuit, std::string_view name) {
  if (!report.pins) {
    return std::nullopt;
  }
  const auto& [pins1, pins2] = *report.pins;
  const auto& mine = circuit == 1 ? pins1 : pins2;
  const auto& theirs = circuit == 1 ? pins2 : pins1;
  const auto k = index_of(std::min(mine.size(), theirs.size()), name, [&](std::size_t i) -> std::string_view {
    return mine[i];
  });
  if (!k || theirs[*k].empty() || theirs[*k].starts_with("(no")) {
    return std::nullopt;
  }
  return theirs[*k];
}

std::optional<std::string> net_partner(const PairReport& report, int circuit, std::string_view name) {
  const auto k = index_of(report.net_pairs.size(), name,
                          [&](std::size_t i) -> std::string_view { return side(report.net_pairs[i], circuit); });
  if (k) {
    return other(report.net_pairs[*k], circuit);
  }
  return pin_partner(report, circuit, name);
}

/// The device_pairs entry of `name`: the device itself, else a device
/// merged into it.
std::optional<std::size_t> device_entry(const PairReport& report, int circuit, std::string_view name) {
  const std::string_view bare = without_slash(name);
  if (const auto k = index_of(report.device_pairs.size(), bare, [&](std::size_t i) -> std::string_view {
        return side(report.device_pairs[i], circuit);
      })) {
    return k;
  }
  for (std::size_t i = 0; i < report.device_members.size(); ++i) {
    const auto& members = circuit == 1 ? report.device_members[i].first : report.device_members[i].second;
    if (index_of(members.size(), bare, [&](std::size_t j) -> std::string_view { return members[j]; })) {
      return i;
    }
  }
  return std::nullopt;
}

}  // namespace

bool device_name_matches(std::string_view map_name, std::string_view db_name) {
  db_name = without_slash(db_name);
  if (map_name == db_name || iequal(map_name, db_name)) {
    return true;
  }
  const auto colon = db_name.rfind(':');
  const std::string_view suffix = colon == std::string_view::npos ? db_name : db_name.substr(colon + 1);
  return map_name.size() > 1 && !suffix.empty() && iequal(map_name.substr(1), suffix);
}

namespace {

// ---- Name maps ---------------------------------------------------------------

bool device_matches(std::string_view entry, std::string_view name) {
  return device_name_matches(entry, name);
}

std::vector<const netlist::DeviceEntry*> devices_in(const netlist::NameMap& map, std::string_view section,
                                                   std::string_view name) {
  std::vector<const netlist::DeviceEntry*> exact;
  std::vector<const netlist::DeviceEntry*> loose;
  for (const auto& entry : map.devices) {
    if (entry.hier_path != section || !device_matches(entry.netlist_name, name)) {
      continue;
    }
    (entry.netlist_name == without_slash(name) ? exact : loose).push_back(&entry);
  }
  return exact.empty() ? loose : exact;
}

const netlist::NetEntry* net_in(const netlist::NameMap& map, std::string_view section, std::string_view name) {
  if (const auto* entry = map.find_net(name, section)) {
    return entry;
  }
  for (const auto& entry : map.nets) {
    if (entry.hier_path == section && iequal(entry.netlist_name, name)) {
      return &entry;
    }
  }
  return nullptr;
}

/// Every section of `map`, sorted and unique (built once per probe).
std::vector<std::string> all_sections(const netlist::NameMap& map) {
  std::set<std::string> sections;
  for (const auto& entry : map.nets) {
    sections.insert(entry.hier_path);
  }
  for (const auto& entry : map.devices) {
    sections.insert(entry.hier_path);
  }
  return {sections.begin(), sections.end()};
}

/// The sections (of `sections`) the instance `instance` may call, most
/// specific first.
std::vector<std::string> called_sections(const std::vector<std::string>& sections, std::string_view instance) {
  const auto colon = instance.find(':');
  std::vector<std::string> out;
  for (const auto& section : sections) {
    const bool by_class = colon != std::string_view::npos && iequal(section, instance.substr(0, colon));
    const bool by_prefix = colon == std::string_view::npos && !section.empty() && istarts_with(instance, section);
    if (by_class || by_prefix) {
      out.push_back(section);
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
  return out;
}

/// One hierarchy level of a lookup: the section, the use path from the
/// pair's cell and the remaining name.
struct Level {
  std::string section;
  std::vector<std::string> use_path;
};

class Resolver {
 public:
  Resolver(const netlist::NameMap& map, std::string cell, ProbeResult& out)
      : map_(map), sections_(all_sections(map)), cell_(std::move(cell)), out_(out) {}

  /// The places of the probed `name` (kind `kind`) from `level`; true
  /// when one was found.
  bool resolve_name(ObjectRef::Kind kind, const Level& level, std::string_view name) {
    failed_.clear();
    return resolve(kind, level, name, 0);
  }

 private:
  /// One level of resolve_name; `name` is a suffix of the probed name.
  /// Whether a lookup succeeds depends only on the section and the suffix
  /// (its length, which also fixes the depth), and a failed one adds no
  /// place, so failures are remembered: a name whose instances each match
  /// several calls and sections resolves in polynomial time (M9 R9 review).
  bool resolve(ObjectRef::Kind kind, const Level& level, std::string_view name, std::size_t depth) {
    if (direct(kind, level, name)) {
      return true;
    }
    const auto slash = name.find('/', 1);
    if (slash == std::string_view::npos || depth >= kMaxProbeLevels) {
      return false;
    }
    auto key = std::make_pair(level.section, name.size());
    if (failed_.contains(key)) {
      return false;
    }
    const std::string_view instance = without_slash(name.substr(0, slash));
    if (through_instance(kind, level, instance, name.substr(slash + 1), depth)) {
      return true;
    }
    failed_.insert(std::move(key));
    return false;
  }

  bool direct(ObjectRef::Kind kind, const Level& level, std::string_view name) {
    if (kind == ObjectRef::Kind::device) {
      bool found = false;
      for (const auto* entry : devices_in(map_, level.section, name)) {
        found = add(entry->origin, level) || found;
      }
      return found;
    }
    const auto* entry = net_in(map_, level.section, name);
    return entry != nullptr && add(entry->origin, level);
  }

  bool through_instance(ObjectRef::Kind kind, const Level& level, std::string_view instance, std::string_view rest,
                        std::size_t depth) {
    for (const auto* call : devices_in(map_, level.section, instance)) {
      for (const auto& section : called_sections(sections_, instance)) {
        Level inner{section, level.use_path};
        inner.use_path.insert(inner.use_path.end(), call->use_path.begin(), call->use_path.end());
        if (resolve(kind, inner, rest, depth + 1)) {
          return true;
        }
      }
    }
    return false;
  }

  bool add(const netlist::Origin& origin, const Level& level) {
    if (const auto* point = std::get_if<netlist::LayoutPoint>(&origin)) {
      LayoutRef ref{level.use_path, point->point, cell_, point->type};
      ref.use_path.insert(ref.use_path.end(), point->use_path.begin(), point->use_path.end());
      if (std::find(out_.layout.begin(), out_.layout.end(), ref) == out_.layout.end()) {
        out_.layout.push_back(std::move(ref));
      }
      return true;
    }
    if (const auto* wire = std::get_if<netlist::SchematicRef>(&origin)) {
      if (std::find(out_.schematic.begin(), out_.schematic.end(), *wire) == out_.schematic.end()) {
        out_.schematic.push_back(*wire);
      }
      return true;
    }
    return false;
  }

  const netlist::NameMap& map_;
  std::vector<std::string> sections_;
  std::string cell_;
  ProbeResult& out_;
  std::set<std::pair<std::string, std::size_t>> failed_;  // (section, suffix length)
};

template <typename Origin>
bool holds_origin(const netlist::NameMap* map) {
  if (map == nullptr) {
    return false;
  }
  const auto is_one = [](const auto& e) { return std::holds_alternative<Origin>(e.origin); };
  return std::any_of(map->nets.begin(), map->nets.end(), is_one) ||
         std::any_of(map->devices.begin(), map->devices.end(), is_one);
}

bool schematic_map(const netlist::NameMap* map) {
  return holds_origin<netlist::SchematicRef>(map);
}

/// ProbeResult::layout_top: the probed circuit's top cell when its side is
/// a layout, else the other circuit's.
std::string layout_top(const LvsResult& result, const ProbeMaps& maps, int circuit) {
  const PairReport& top = result.reports.back();
  const auto* own = circuit == 1 ? maps.first : maps.second;
  const auto* other_map = circuit == 1 ? maps.second : maps.first;
  if (holds_origin<netlist::LayoutPoint>(own)) {
    return circuit == 1 ? top.cell1 : top.cell2;
  }
  if (holds_origin<netlist::LayoutPoint>(other_map)) {
    return circuit == 1 ? top.cell2 : top.cell1;
  }
  return {};
}

/// The section of `cell` in a side's map: empty for the top pair's cell.
std::string section_of(const LvsResult& result, int circuit, const std::string& cell) {
  const PairReport& top = result.reports.back();
  return cell == (circuit == 1 ? top.cell1 : top.cell2) ? std::string{} : cell;
}

void resolve_names(const LvsResult& result, const netlist::NameMap* map, int circuit, const std::string& cell,
                   const ProbeRequest& request, const std::vector<std::string>& names, ProbeResult& out) {
  if (map == nullptr) {
    return;
  }
  const std::string section = section_of(result, circuit, cell);
  Resolver resolver{*map, section, out};  // a place starts from the pair's cell
  const ObjectRef::Kind kind = request.kind == ObjectRef::Kind::device ? request.kind : ObjectRef::Kind::net;
  for (const auto& name : names) {
    // M9 R10: a top cell written as a subcircuit of its own (the LVS-mode
    // netlist of a `.sch` side) keeps its entries in the section of its
    // name, so a top-pair name that the top level does not hold is looked up
    // there too.
    if (!resolver.resolve_name(kind, Level{section, {}}, name) && section.empty()) {
      (void)resolver.resolve_name(kind, Level{cell, {}}, name);
    }
  }
}

/// The partner's original devices (a merged partner lists all of them).
std::vector<std::string> partner_names(const PairReport& report, const ProbeRequest& request, const Partner& partner) {
  if (request.kind == ObjectRef::Kind::device) {
    if (const auto k = device_entry(report, request.circuit, request.name); k && *k < report.device_members.size()) {
      return request.circuit == 1 ? report.device_members[*k].second : report.device_members[*k].first;
    }
  }
  return {partner.name};
}

std::vector<std::string> own_names(const PairReport& report, const ProbeRequest& request) {
  if (request.kind == ObjectRef::Kind::device) {
    if (const auto k = device_entry(report, request.circuit, request.name); k && *k < report.device_members.size()) {
      return request.circuit == 1 ? report.device_members[*k].first : report.device_members[*k].second;
    }
  }
  return {request.name};
}

diag::Diagnostic no_counterpart(std::string_view what) {
  return diag::make(cmd_codes::kNoCounterpart, "no " + std::string{what} + " counterpart");
}

}  // namespace

std::optional<std::size_t> find_pair(const LvsResult& result, int circuit, std::string_view cell) {
  if (result.reports.empty() || (circuit != 1 && circuit != 2)) {
    return std::nullopt;
  }
  if (cell.empty()) {
    return result.reports.size() - 1;
  }
  // Later pairs first: a cell compared again after flattening is its last pair.
  const std::size_t last = result.reports.size() - 1;
  const auto k = index_of(result.reports.size(), cell, [&](std::size_t i) -> std::string_view {
    const PairReport& report = result.reports[last - i];
    return circuit == 1 ? report.cell1 : report.cell2;
  });
  return k ? std::optional<std::size_t>{last - *k} : std::nullopt;
}

std::optional<Partner> find_partner(const LvsResult& result, int circuit, ObjectRef::Kind kind, std::string_view cell,
                                    std::string_view name) {
  const auto index = find_pair(result, circuit, cell);
  if (!index) {
    return std::nullopt;
  }
  const PairReport& report = result.reports[*index];
  const std::string& other_cell = circuit == 1 ? report.cell2 : report.cell1;
  if (kind != ObjectRef::Kind::device) {
    auto found = kind == ObjectRef::Kind::pin ? pin_partner(report, circuit, name) : std::nullopt;
    if (!found) {
      found = net_partner(report, circuit, name);
    }
    return found ? std::optional<Partner>{Partner{other_cell, *found}} : std::nullopt;
  }
  const auto k = device_entry(report, circuit, name);
  if (!k) {
    return std::nullopt;
  }
  return Partner{other_cell, other(report.device_pairs[*k], circuit)};
}

diag::Outcome<ProbeResult> probe(const LvsResult& result, const ProbeMaps& maps, const ProbeRequest& request) {
  const auto index = find_pair(result, request.circuit, request.cell);
  if (!index) {
    return diag::make(cmd_codes::kUsage, request.circuit != 1 && request.circuit != 2
                                             ? "lvs probe: the circuit must be 1 or 2"
                                             : "lvs probe: no compared pair for cell " + request.cell);
  }
  const PairReport& report = result.reports[*index];
  ProbeResult out;
  out.request = request;
  out.members = own_names(report, request);
  const int other_circuit = request.circuit == 1 ? 2 : 1;
  const auto* own_map = request.circuit == 1 ? maps.first : maps.second;
  const auto* other_map = request.circuit == 1 ? maps.second : maps.first;
  const std::string& own_cell = request.circuit == 1 ? report.cell1 : report.cell2;
  resolve_names(result, own_map, request.circuit, own_cell, request, out.members, out);
  out.partner = find_partner(result, request.circuit, request.kind, own_cell, request.name);
  if (out.partner) {
    resolve_names(result, other_map, other_circuit, out.partner->cell, request,
                  partner_names(report, request, *out.partner), out);
  }
  if (out.layout.empty() && out.schematic.empty()) {
    return no_counterpart("layout");
  }
  if (out.layout.empty()) {
    // M9 R10 (proposed row R10-LVS-6): a schematic object without a layout
    // partner still shows its own schematic place; `no layout counterpart`
    // becomes the note (lvs-command "Cross-probing": "SHALL show `no layout
    // counterpart`").
    out.note = "no layout counterpart";
    return out;
  }
  out.layout_top = layout_top(result, maps, request.circuit);
  if ((schematic_map(maps.first) || schematic_map(maps.second)) && out.schematic.empty()) {
    out.note = "no schematic counterpart";
  }
  return out;
}

}  // namespace hefesto::lvs
