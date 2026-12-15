// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Flow designs and their configuration files (capability digital-flow-run
// "Design directory and configuration file", "Macros in the configuration";
// design D8; Q-DIGITAL-57, -58, -61, -64).
//
// A flow design is a directory with one configuration file: `config.json`,
// `config.yaml`, `config.yml` or the legacy `config.tcl` (read-only in the
// editor, launchable). With several the user picks one (DIGITAL-CONFIG-002
// lists them; a `config.tcl` next to a JSON or YAML file counts, Q-DIGITAL-61).
// "New flow design" writes a minimal configuration with `DESIGN_NAME`,
// `VERILOG_FILES` (with `dir::`), `CLOCK_PORT` and `CLOCK_PERIOD` and never
// overwrites one (DIGITAL-CONFIG-058). `MACROS` entries are written from a
// stored block with its fields in the spec's order (`instances` first, then
// gds, lef, vh, nl, pnl, spice, lib, spef, sdf, json_h; fields without files
// omitted), paths with `dir::` inside the design directory and absolute
// otherwise (judged on the normalized paths, without following links).
//
// Owner: CONFIG.

#pragma once

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/block/import/import.hpp"
#include "hefesto/digital/block/manifest/manifest.hpp"
#include "hefesto/digital/config/config.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::config {

/// The configuration file names of a design, in picker order.
inline constexpr std::array<std::string_view, 4> kConfigNames = {"config.json", "config.yaml", "config.yml",
                                                                 "config.tcl"};

struct DesignConfig {
  std::vector<platform::Path> candidates;  // the configuration files present, picker order
  std::optional<platform::Path> chosen;    // the only one; nullopt when the user must pick
  std::vector<diag::Diagnostic> notes;     // DIGITAL-CONFIG-002 (several), -028 (Tcl)
};

/// The configuration file of `design_dir`; DIGITAL-CONFIG-001 when it has none.
[[nodiscard]] diag::Outcome<DesignConfig> find_design_config(platform::FileSystem& fs,
                                                             const platform::Path& design_dir);

/// `file` as a configuration path: `dir::<relative>` when it lies inside
/// `design_dir` (a relative `file` is taken relative to it), else absolute.
[[nodiscard]] std::string design_path(const platform::Path& file, const platform::Path& design_dir);

struct NewDesignRequest {
  platform::Path dir;
  std::string name;                        // "" = the folder name
  std::vector<platform::Path> verilog;     // empty = src/<name>.v
  std::string clock_port = "clk";
  std::string clock_period = "10";         // ns, a JSON number
  ConfigFormat format = ConfigFormat::json;
};

/// Creates the design folder (when missing) and its configuration file;
/// returns the file. Refused with DIGITAL-CONFIG-058 when the folder already
/// holds a configuration file, DIGITAL-CONFIG-003 for a clock period that is
/// not a number; nothing is written then.
[[nodiscard]] diag::Outcome<platform::Path> new_design(platform::FileSystem& fs, const NewDesignRequest& request);

/// The `MACROS` entry value of a stored block (`block_dir` holds its views).
/// DIGITAL-CONFIG-003 when an instance location is not a number,
/// DIGITAL-PLACE-002 for an orientation other than N, S, E, W, FN, FS, FE, FW.
[[nodiscard]] diag::Outcome<ConfigNode> macros_entry_value(const Manifest& manifest, const platform::Path& block_dir,
                                                           const platform::Path& design_dir,
                                                           std::span<const MacroInstance> instances);
/// The entry as one line of JSON, `"<name>": {...}` (the spec's text form).
[[nodiscard]] diag::Outcome<std::string> macros_entry(const Manifest& manifest, const platform::Path& block_dir,
                                                      const platform::Path& design_dir,
                                                      std::span<const MacroInstance> instances);
/// Sets `MACROS.<name>` to `entry` (replacing an entry of that name in place;
/// creating `MACROS` at the end of the top level when it is missing or empty).
[[nodiscard]] diag::Status add_macro(ConfigDocument& doc, const std::string& name, const ConfigNode& entry);

/// `node` as one line of JSON with `", "` and `": "` separators.
[[nodiscard]] std::string compact_json(const ConfigNode& node);

}  // namespace hefesto::digital::config
