// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Tiny Tapeout `info.yaml` (yaml_version 6): the typed view of a read
// document and its validation with tt-support-tools' messages
// (capability tapeout-shuttle-packages, requirement "Tiny Tapeout
// metadata"; tt-support-tools @ 9d13ff3e project_info.py and
// precheck/precheck.py; openspec/changes/m13-tapeout-shuttle/design.md D6).
//
// The document is kept whole, so unknown keys, comments and key order are
// written back unchanged (yaml::write).
//
// Owner: META (openspec/changes/m13-tapeout-shuttle/design.md D3).

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/shuttle/meta/yaml/yaml.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle::tt {

/// tt-support-tools project_info.py YAML_VERSION.
inline constexpr std::int64_t kYamlVersion = 6;
/// Pins per digital group (ui, uo, uio) and analog pins (ua) of a tile.
inline constexpr std::int64_t kDigitalPins = 8;
inline constexpr std::int64_t kAnalogPins = 6;

struct InfoYaml {
  /// The file as read (and as edited through document.set()).
  yaml::Document document;

  /// `project.top_module`, or `tt_um_wokwi_<wokwi_id>` for a Wokwi
  /// project, as tt-support-tools derives it; empty when absent.
  std::string top_module;
  std::string tiles;
  std::string language;
  std::vector<std::string> source_files;
  /// `project.analog_pins` (0 when absent or not an integer).
  std::int64_t analog_pins = 0;
  /// `project.uses_vapwr`, or its legacy name `uses_3v3`.
  bool uses_vapwr = false;
  std::optional<std::int64_t> yaml_version;

  /// The typed view of `document`. Never fails: tt::validate reports
  /// missing and malformed fields.
  [[nodiscard]] static InfoYaml from(const yaml::Document& document);

  /// The inputs of PROFILE's select_tt_template. `pdk` is left empty: the
  /// profile (not info.yaml) names the PDK.
  [[nodiscard]] TtTemplateQuery template_query() const;
};

/// What tt::validate checks beyond the file itself.
struct ValidateOptions {
  /// The GDS file name (with or without directory and `.gds`/`.oas`/`.gds.gz`)
  /// whose stem must equal `top_module` (precheck.py); empty skips the check.
  std::string gds_file;
};

/// Every error tt-support-tools' ProjectInfo and precheck would raise for
/// this file, in their order and with their texts (TAPEOUT-SHUTTLE-230..236),
/// plus Hefesto's stricter rule that the six `ua[N]` keys are present when
/// `analog_pins > 0`. Tiles are checked against the profile's slot names
/// when the profile has slots. Empty when the file is valid.
[[nodiscard]] std::vector<diag::Diagnostic> validate(const InfoYaml& info, const ProgramProfile& profile,
                                                     const ValidateOptions& options = {});

}  // namespace hefesto::tapeout::shuttle::tt
