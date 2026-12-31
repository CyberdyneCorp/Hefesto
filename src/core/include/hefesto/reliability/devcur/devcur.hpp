// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Device-current maps (capability reliability-ir-drop, "Load current
// sources", Q-RELIABILITY-15; design D8): the reader of
// `hefesto/reliability/device-currents.json` with its limit
// (REL-LIMIT-002), the lookup by model, the simulator vectors of one
// device instance, and the vector list "save currents" saves. Pure: no
// session, no files beyond the text it is handed.
//
// File format (schema 1; unknown members are refused):
//
//   { "schema": 1, "pdk": "sky130A",
//     "devices": {
//       "sky130_fd_pr__nfet_01v8": {
//         "element": "msky130_fd_pr__nfet_01v8",
//         "terminals": {
//           "d": { "vector": "@m.{inst}.{element}[id]", "sign": "into" },
//           "s": { "vector": "@m.{inst}.{element}[is]", "sign": "into" } } } } }
//
// `{inst}` is the device instance name in lower case (the simulator's
// vector names are lower case), `{element}` the entry's element path inside
// the PDK's wrapper subcircuit. `sign` `into`: the vector is the current
// flowing into the device at that terminal (the load convention of "Load
// current sources"); `out`: the current flowing out of it.
//
// Owner: DEVCUR.

#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/reliability/common.hpp"

namespace hefesto::reliability {

/// One terminal's current vector: a name template and the factor that turns
/// the vector into the current flowing into the device (+1 or -1).
struct TerminalVector {
  std::string vector;
  double sign = 1.0;
};

/// One device model of the map.
struct DeviceCurrentEntry {
  std::string element;
  std::map<std::string, TerminalVector, std::less<>> terminals;  // terminal name (`d`, `s`, ...) -> vector
};

struct DeviceCurrentMap {
  std::string pdk;
  std::map<std::string, DeviceCurrentEntry, std::less<>> devices;  // model name -> entry

  /// The entry of `model` (exact name), or nullptr: a device whose model is
  /// not in the map has no saved current.
  [[nodiscard]] const DeviceCurrentEntry* find(std::string_view model) const;
};

/// Reads `device-currents.json`: REL-LIMIT-002 above the size limit (nothing
/// is read), REL-DEVCUR-001 for malformed JSON or a schema problem.
[[nodiscard]] diag::Outcome<DeviceCurrentMap> parse_device_current_map(std::string_view text,
                                                                       const Limits& limits = {});

/// Added in R4 (task 7.2): the bundled map of a PDK, by technology name
/// (assets/reliability/<pdk>/device-currents.json: sky130A/B, sg13g2,
/// gf180mcuA-D); nullopt when there is none. MOS devices only: each
/// terminal is read from the model's drain current, whose sign ngspice
/// reports for an n-channel device (a conducting p-channel device has a
/// positive `[id]` too), so `d` is `into` and `s` is `out` for n-channel
/// devices and the reverse for p-channel ones.
[[nodiscard]] std::optional<std::string_view> bundled_device_map(std::string_view pdk) noexcept;
/// The PDKs with a bundled map, sorted.
[[nodiscard]] std::vector<std::string_view> bundled_device_map_pdks();

/// The simulator vector of terminal `terminal` of instance `instance` of a
/// device of entry `entry` (lower case), or nullopt when the entry has no
/// such terminal.
[[nodiscard]] std::optional<std::string> terminal_vector(const DeviceCurrentEntry& entry, std::string_view terminal,
                                                         std::string_view instance);

/// One device instance of the cell: its name and model.
struct DeviceInstance {
  std::string name;
  std::string model;
};

/// "save currents": exactly the vectors the map names for these devices,
/// sorted and without duplicates (devices whose model is not mapped add
/// nothing).
[[nodiscard]] std::vector<std::string> saved_current_vectors(const DeviceCurrentMap& map,
                                                             const std::vector<DeviceInstance>& devices);

}  // namespace hefesto::reliability
