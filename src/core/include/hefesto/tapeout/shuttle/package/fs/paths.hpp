// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Package path templates (capability tapeout-shuttle-packages "Package
// layout templates", "Package input limits"; design D9, D12; Q-TAPEOUT-24):
// a profile's `package` entries with `{top}`, `{pdk}` and `{slot}` and the
// profile-defined `{version}`, `{trl_kind}` and `{netlist_ext}`
// (Q-TAPEOUT-102) expanded, the layout format option applied (Q-TAPEOUT-107)
// and every result checked against the path rules. A placeholder value fills
// part of one segment: a value holding `/` is refused (Q-TAPEOUT-159).
//
// Owner: PACKAGE.

#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle {

/// The values of the path placeholders.
struct Placeholders {
  std::string top;
  std::string pdk;
  std::string slot;
  /// The profile-defined placeholders (Q-TAPEOUT-102): "version",
  /// "trl_kind", "netlist_ext". A path naming one with no value here is
  /// refused (TAPEOUT-SHUTTLE-301).
  std::map<std::string, std::string, std::less<>> extra;
  /// The export's layout format ("gds", "gds.gz" or "oas"); when set, the
  /// profile's layout entry (generator gds, gds.gz or oas) takes this
  /// generator and its file extension (Q-TAPEOUT-107).
  std::optional<std::string> layout_format;
};

/// The generator of a layout format name ("gds", "gds.gz", "oas"); nullopt
/// for any other name.
[[nodiscard]] std::optional<Generator> layout_generator(std::string_view format) noexcept;

/// True for the generators that write the package layout (gds, gds.gz, oas).
[[nodiscard]] bool is_layout_generator(Generator generator) noexcept;

/// One package file to write, its path expanded and checked.
struct PlannedFile {
  std::string path;  // relative, '/'-separated
  Generator generator = Generator::copy;
  bool required = true;
  std::optional<std::string> source;

  friend bool operator==(const PlannedFile&, const PlannedFile&) = default;
};

/// Expands every `package` entry of `profile`, in profile order; an error
/// names the first path that breaks a rule of Q-TAPEOUT-24
/// (TAPEOUT-SHUTTLE-300), an unknown or unset placeholder (-301) or a format
/// option that cannot apply (-329). Copy sources are expanded the same way.
[[nodiscard]] diag::Outcome<std::vector<PlannedFile>> expand_paths(const ProgramProfile& profile,
                                                                   const Placeholders& values);

/// Expands one template string; the errors of expand_paths.
[[nodiscard]] diag::Outcome<std::string> expand_template(std::string_view text, const Placeholders& values);

}  // namespace hefesto::tapeout::shuttle
