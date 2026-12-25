// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// lvs::NetlistDb: the netlist database the LVS readers fill and the
// comparison reads (openspec/changes/m9-lvs-simulation design.md D6, "Area
// contracts" LVSREAD; capability lvs-netlist-input "Netlist database model",
// "Device classes").
//
// A cell is identified by (name, file number). It holds its ports, its nets,
// its instances, its device class, the property definitions ("properties of
// interest"), the permutable pin pairs and the flags of the spec. Nets are
// numbered from 1 (NetId); kNoNet marks an unconnected port or connection.
// Cell and net lookups go through name_key() (the bracket-folding key of
// Q-LVS-3) and then names_equal() with the cell's case sensitivity.
//
// Owner: LVSREAD.

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "hefesto/lvs/net/device_class.hpp"

namespace hefesto::lvs {

/// Index of a cell in NetlistDb::cells.
using CellId = std::uint32_t;

/// A net of a cell: 1 + its index in Cell::nets; kNoNet is "no net".
using NetId = std::uint32_t;
inline constexpr NetId kNoNet = 0;

/// The number of one netlist read: 0, 1, ... in order of reading.
using FileNumber = std::int32_t;

/// Devices per run (design D18, Q-LVS-36): a setting may lower it and never
/// raise it past twice this value.
inline constexpr std::uint64_t kMaxDevicesPerRun = 50'000'000;

/// Property types of lvs-property-matching.
enum class PropertyType : std::uint8_t { string, integer, real, value, expression };

/// The merge rules of a property of interest (lvs-device-reduction
/// "Combination flags"): a bit set. "add" and "par" exclude each other
/// within one direction; the legacy critical bits come from the deprecated
/// `property <c> merge` forms. Added in M9 R2 (LVSRED, LVSPROP).
namespace merge_rule {
inline constexpr std::uint16_t kParallelAdd = 1U << 0U;
inline constexpr std::uint16_t kParallelPar = 1U << 1U;
inline constexpr std::uint16_t kParallelCritical = 1U << 2U;
inline constexpr std::uint16_t kSeriesAdd = 1U << 3U;
inline constexpr std::uint16_t kSeriesPar = 1U << 4U;
inline constexpr std::uint16_t kSeriesCritical = 1U << 5U;
inline constexpr std::uint16_t kLegacyParallelCritical = 1U << 6U;
inline constexpr std::uint16_t kLegacySeriesCritical = 1U << 7U;
}  // namespace merge_rule

/// One property of interest of a cell: its key, type, tolerance and default
/// as written (e.g. "1"); M9 R2 adds the merge rules and the pin of
/// `property <c> associate {key pin}` (empty: none).
struct PropertyDef {
  std::string key;
  PropertyType type = PropertyType::string;
  double tolerance = 0.0;
  std::string default_value;
  std::uint16_t merge = 0;  // merge_rule bits
  std::string pin{};

  friend bool operator==(const PropertyDef&, const PropertyDef&) = default;
};

/// One key/value pair of an instance, stored as read (unconverted).
struct Property {
  std::string key;
  std::string value;

  friend bool operator==(const Property&, const Property&) = default;
};

/// An ordered list of key/value pairs; an instance has zero or more.
using PropertyRecord = std::vector<Property>;

/// The value of `key` in `record` (first match by name_key), or nullptr.
[[nodiscard]] const Property* find_property(const PropertyRecord& record, std::string_view key) noexcept;

struct Net {
  std::string name;
  bool global = false;
};

struct Port {
  std::string name;  // empty for the proxy port of a port-less cell
  NetId net = kNoNet;
  bool proxy = false;
};

/// How the pins of a parallel-merged device were connected (lvs-property-
/// matching "When properties are checked"), per pin: not merged on a
/// single-connection net, merged from separate no-connect nets, or merged
/// from one net that the merge left with this pin only.
enum class OpenPin : std::uint8_t { none, no_connects, tied_together };

struct Instance {
  CellId cell = 0;   // the class: a cell of the same database
  std::string name;  // e.g. "sky130_fd_pr__nfet_01v8:1", "/inv_1"
  std::vector<NetId> connections;  // one per port of `cell`, in port order
  std::vector<PropertyRecord> properties;
  /// M9 R2 (LVSRED): the names of the instances reduction combined into
  /// this one, in instance order ("Reduction preserves pin order and names").
  std::vector<std::string> merged{};
  /// M9 R2 (LVSRED): one entry per pin once a parallel merge touched the
  /// device; empty otherwise.
  std::vector<OpenPin> open_pins{};
};

struct PinPair {
  std::string first;
  std::string second;
};

struct CellFlags {
  bool top = false;
  bool placeholder = false;
  bool case_insensitive = false;
  bool duplicate = false;
  bool matched = false;
  bool verilog = false;
  bool series_combinable = false;
  bool no_parallel = false;

  [[nodiscard]] bool any() const noexcept;
};

/// One cell definition. Add nets with add_net() so that find_net() sees them.
struct Cell {
  Cell() = default;
  explicit Cell(std::string cell_name, FileNumber cell_file = 0) : name(std::move(cell_name)), file(cell_file) {}

  std::string name;
  FileNumber file = 0;
  DeviceClass device_class = DeviceClass::undefined;
  std::vector<Port> ports;
  std::vector<Net> nets;  // every net, in order of creation
  std::vector<Instance> instances;
  std::vector<PropertyDef> properties;  // the properties of interest
  std::vector<PinPair> permutes;
  CellFlags flags;
  /// Added in M9 R8: the instances of this cell made while it was a
  /// placeholder, before a definition replaced it. With netgen-compat ON
  /// `cells` leaves them out of `instanced <k> times` (NG-READ-03: `res2`
  /// called before its .SUBCKT is `instanced 0 times`; R8-5).
  std::uint64_t calls_before_definition = 0;
  /// Added in M9 R11: the keys of call or card parameters given to this
  /// class after its definition that are not properties of interest (a
  /// MOSFET card's `AS`, a defined subcircuit's undeclared `v`), first
  /// spelling kept. netgen's class holds them as properties, so with
  /// netgen-compat ON `property add` of such a key prints `Device <c>
  /// already has property named "<k>"` and `property default`'s delete of
  /// one prints no `No property` line (NG-PROP-06, NG-HIER-13, NG-SET-05).
  std::vector<std::string> call_keys;

  /// The net named `net_name` under the cell's case sensitivity, or kNoNet.
  [[nodiscard]] NetId find_net(std::string_view net_name) const;
  /// Appends a net (no check for an existing one) and indexes it.
  NetId add_net(std::string net_name, bool global = false);
  /// find_net(), else add_net().
  NetId net_named(std::string_view net_name);
  [[nodiscard]] const Net& net(NetId id) const { return nets.at(id - 1); }
  [[nodiscard]] Net& net(NetId id) { return nets.at(id - 1); }
  /// The nets that are no port's net, in order.
  [[nodiscard]] std::vector<NetId> internal_nets() const;
  /// Keeps the nets for which keep[id - 1] is true, renumbers the rest and
  /// every port and instance connection (a dropped net becomes kNoNet).
  void compact_nets(const std::vector<bool>& keep);
  /// Drops every net and the net index (ports and instances are kept).
  void clear_nets();
  /// The property of interest named `key`, or nullptr.
  [[nodiscard]] const PropertyDef* find_property_def(std::string_view key) const noexcept;

 private:
  void reindex_nets();
  std::unordered_map<std::string, std::vector<NetId>> net_index_;
};

/// The .PARAM values of one file: keys by name_key(), values as written.
using ParameterTable = std::map<std::string, std::string, std::less<>>;

/// One file read into the database: its name, number and top cell.
struct LoadedFile {
  std::string name;
  FileNumber number = 0;
  CellId top = 0;
};

struct NetlistDb {
  std::vector<Cell> cells;
  /// The files read, in order (includes are part of their top file).
  std::vector<LoadedFile> files;
  /// The next file number a new read receives.
  FileNumber next_file = 0;
  /// A case-sensitive format (.sim, .ext, Verilog) was read into this
  /// database; later SPICE reads stay case-sensitive.
  bool case_sensitive_read = false;
  /// Added in M9 R6: a SPICE netlist was read case-insensitively into this
  /// database. With netgen-compat ON a later Verilog read follows it and is
  /// case-insensitive too (the NG-READ-01 capture; row R6-10).
  bool case_insensitive_read = false;
  /// .PARAM values per file number.
  std::map<FileNumber, ParameterTable> parameters;

  /// Appends `cell` and indexes it by name; returns its id.
  CellId add_cell(Cell cell);
  /// The cell named `name` in `file` (names_equal() with that cell's case
  /// sensitivity); the most recently added one if several match.
  [[nodiscard]] std::optional<CellId> find_cell(std::string_view name, FileNumber file) const;
  /// The cell named exactly `name` (byte equality) in `file`.
  [[nodiscard]] std::optional<CellId> find_cell_exact(std::string_view name, FileNumber file) const;
  /// Renames a cell and keeps the index current.
  void rename_cell(CellId id, std::string name);
  /// Added in M9 R1: drops the cells from `count` on and rebuilds the name
  /// index (the rollback of a failed read).
  void truncate_cells(std::size_t count);
  /// The number of instances in all cells.
  [[nodiscard]] std::uint64_t instance_count() const noexcept;

 private:
  std::unordered_map<std::string, std::vector<CellId>> cell_index_;
};

/// Matching between two compared top cells is case-insensitive only when
/// both were read case-insensitively ("Name matching and case sensitivity").
[[nodiscard]] bool compare_case_insensitive(const Cell& first, const Cell& second) noexcept;

/// Q-LVS-24 (`Resolution: compat`, design D5): whether the size-1-array
/// pin-name equivalence treats `cell` as a placeholder. netgen-compat ON
/// keeps netgen's logical test (any flag set); OFF tests only the
/// placeholder flag. The one branch point of Q-LVS-24.
[[nodiscard]] bool placeholder_pin_equivalence(const Cell& cell, bool netgen_compat) noexcept;

}  // namespace hefesto::lvs
