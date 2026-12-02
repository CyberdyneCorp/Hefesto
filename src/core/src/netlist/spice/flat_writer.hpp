// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private: the state of one flat SPICE write (writer.hpp write_flat):
// ext2spice's counters, the per-node client records (nodeClient: SPICE
// name, visit mask or junction widths), the node capacitances the resistor
// pi split moves, the HSPICE prefix dictionary and the per-device merge
// multipliers (Q-NETLIST-6: keyed by device). The member functions are
// split by topic over flat_writer.cpp (names and nodes), device_lines.cpp
// (spcdevVisit), device_params.cpp (parameters, areas, substrate) and
// merge.cpp (devMergeVisit).
//
// Owner: SPICE.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "hefesto/netlist/name_map.hpp"
#include "hefesto/netlist/spice/writer.hpp"

namespace hefesto::netlist::spice::detail {

/// nodeClient of one flat node.
struct NodeClient {
  bool exists = false;                  // efnode_client allocated
  std::optional<std::string> spice_name;
  std::vector<bool> visited;            // visitMask: resist classes + the "used" bit
  std::vector<float> widths;            // -d: junction widths per class (+1)
  bool connected = false;               // magic-compat OFF: touched by a device or resistor
};

/// The terminals of a device as spcdevVisit picks them.
struct Terminals {
  std::size_t gate = 0;
  std::size_t source = 0;
  std::size_t drain = 0;
  bool has_source = false;
};

/// Added in M9 R5 (MAPS): the name-map entries a write collects
/// (render_with_map). Collecting never changes the text.
struct MapCollector {
  std::vector<NetEntry> nets;
  std::vector<DeviceEntry> devices;
  std::vector<ResistorEntry> resistors;  // M9 R7 (SIMLAYOUT): the overlay resistors
};

class FlatWriter {
 public:
  FlatWriter(const SpiceInput& input, const SpiceSettings& settings, const RunFlags& flags,
             const compat::CompatSettings& compat, extflat::NameFlags& names, NameConverter convert);

  WriteResult run();

  // --- hierarchical output: one section per definition (esHierVisit) ----
  /// The file header and scale card, and the run's EFOutputFlags.
  void write_file_header();
  /// topVisit: the `.subckt` line with the ports numbered; returns the
  /// port index of each name after the numbering, which the parent's
  /// calls read (Magic keeps it in the definition's names).
  std::map<std::string, int, std::less<>> write_subckt_line();
  /// The section's devices, resistors, couplings and node lines.
  void write_section_body();

  // --- flat_writer.cpp: names, nodes, parasitics -------------------------
  [[nodiscard]] std::optional<std::size_t> find_node(std::string_view alias) const;
  /// nodeSpiceName: the node's SPICE name, created on first use.
  const std::string& spice_name(std::size_t node);
  /// nodeSpiceName of an alias; `errGnd!` when it does not resolve.
  std::string spice_name_of(std::string_view alias);
  /// markVisited(…, efNumResistClasses), or update_w with -d.
  void mark_used(std::size_t node);
  void init_client(std::size_t node);
  /// spcdevOutNode: ` <name>`, marking the node used.
  void out_node(std::string_view alias);
  [[nodiscard]] std::string converted_name(std::size_t node);

  // --- device_lines.cpp ---------------------------------------------------
  void device(std::size_t index);
  void device_line(std::size_t index);
  /// With magic-compat ON a flat run's devices of one Dev (every instance
  /// of a definition) share their terminal attribute texts, as Magic's
  /// visits share dterm_attrs that spcnAP truncates in place.
  void adopt_shared_attrs(InputDevice& dev) const;
  void publish_shared_attrs(const InputDevice& dev, const std::vector<std::size_t>& sizes);

  // --- device_params.cpp --------------------------------------------------
  [[nodiscard]] const DeviceTypeInfo& type_info(const std::string& type) const;
  [[nodiscard]] const std::vector<ParamDecl>* declared(std::string_view key) const;
  /// spcdevSubstrate; returns the flat node when it was looked up.
  std::optional<std::size_t> substrate(const InputDevice& dev, bool print);
  void write_value(const InputDevice& dev);
  bool write_sub_param(const InputDevice& dev);
  void write_params(InputDevice& dev, std::int64_t l, std::int64_t w, float m, bool subdone);
  void terminal_ap(InputTerminal& term, std::optional<std::size_t> node, std::int32_t res_class, float scale,
                   std::string_view aname, std::string_view pname, float m, std::int64_t w);
  void substrate_ap(std::size_t node, std::int32_t res_class, float scale, float m);
  void geometry(std::int64_t l, std::int64_t w, float scale);
  void resistor_geometry(std::int64_t l, std::int64_t w, float scale, int dscale);

  // --- name_map_collect.cpp (M9 R5, MAPS) -----------------------------------
  /// One net entry per node the write named, in node order.
  void collect_nets();
  /// The device entries of the lines device `index` wrote from `start`.
  void collect_device(std::size_t index, std::size_t start);
  /// M9 R7 (SIMLAYOUT): the entry of the overlay resistor line just written.
  void collect_resistor(std::string name, std::string node1, std::string node2);

  // --- merge.cpp ------------------------------------------------------------
  void merge_devices();
  /// devDistJunctVisit: adds the device's width to its terminal nodes.
  void distribute_junction(const InputDevice& dev);

  // Shared state.
  const SpiceInput& in;
  const SpiceSettings& settings;
  const RunFlags& flags;
  const compat::CompatSettings& compat;
  extflat::NameFlags& names;
  NameConverter convert;

  std::string out;
  std::vector<WriteMessage> messages;
  std::vector<InputDevice> devices;      // a copy: spcdevVisit swaps and blanks
  std::unordered_map<std::uint64_t, std::vector<std::optional<std::string>>> shared_attrs;  // by Dev
  std::vector<float> node_caps;          // efnode_cap, changed by the pi split
  std::vector<NodeClient> clients;
  std::map<std::string, std::size_t, std::less<>> by_alias;
  std::vector<std::pair<std::string, int>> hspice_prefixes;  // dictionary in assignment order
  std::map<std::string, int, std::less<>> hspice_index;
  std::vector<float> mult;               // per device (Q-NETLIST-6)
  std::vector<bool> killed;
  std::size_t used_bit = 0;              // efNumResistClasses
  bool init_used = false;                // initMask has the used bit (device phase)
  float es_scale = 0.0F;                 // esScale: < 0 in scale mode
  bool hier = false;                     // a section of hierarchical output
  MapCollector* map = nullptr;           // M9 R5: render_with_map's entries; nullptr: none
  std::string map_scope;                 // M9 R5: the entries' hier_path

  int cap_num = 0;
  int volt_num = 0;
  int dev_num = 1000;
  int res_num = 0;
  int diode_num = 0;
  int sbck_num = 0;
  int node_num = 10;
  int merged = 0;

  [[nodiscard]] bool merging() const { return settings.merge != MergeMode::none; }
  void warn(std::string text) { messages.push_back({true, std::move(text)}); }
  void info(std::string text) { messages.push_back({false, std::move(text)}); }
};

/// Added in M9 R5 (MAPS): write_flat() collecting the name map.
[[nodiscard]] WriteResult write_flat_mapped(const SpiceInput& input, const SpiceSettings& settings,
                                            const RunFlags& flags, const compat::CompatSettings& compat,
                                            extflat::NameFlags& names, MapCollector& map);
/// Added in M9 R5 (MAPS): write_hier() collecting the name map (the root
/// section's entries have an empty hier_path, the others their cell's name).
[[nodiscard]] WriteResult write_hier_mapped(const HierHead& head, const std::vector<HierSection>& sections,
                                            const SpiceSettings& settings, const RunFlags& flags,
                                            const compat::CompatSettings& compat, extflat::NameFlags& names,
                                            MapCollector& map);

/// esFormatSubs: a global name with the run's conversions (only the last
/// character is trimmed).
[[nodiscard]] std::string format_subs(std::string name, const extflat::NameFlags& names);

/// extHierSDAttr: hierarchical source/drain areas for this terminal.
[[nodiscard]] bool hier_sd_attr(const InputTerminal& term, bool hier_ap);
/// Magic's Match() of `*ext:<kind>*`, case-insensitive.
[[nodiscard]] bool has_ext_attr(const std::optional<std::string>& attrs, std::string_view kind);

}  // namespace hefesto::netlist::spice::detail
