// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Helpers of the tapeout/shuttle/profile tests.

#pragma once

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"
#include "hefesto/tapeout/shuttle/profile/reader.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/source.hpp"

namespace hefesto::tapeout::shuttle::test {

inline std::filesystem::path data_dir() {
  return std::filesystem::path{HEFESTO_TEST_DATA_DIR};
}

inline std::string read_text(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

/// A minimal valid profile with `extra` spliced in as more top-level members.
inline std::string minimal_profile(std::string_view extra = {}) {
  std::string out = R"({"id": "test-minimal", "version": 1, "title": "Minimal", "url": "https://example.org/",
  "pdk": {"family": "sky130", "variants": ["sky130A"]}, "top": {"literal": "chip_top"},
  "package": [{"path": "gds/{top}.gds", "generator": "gds"}])";
  if (!extra.empty()) {
    out += ", ";
    out += extra;
  }
  out += "}";
  return out;
}

/// The JSON text of a built-in profile, by id.
inline std::string builtin_json(std::string_view id) {
  for (const EmbeddedProfile& asset : embedded_profiles()) {
    if (asset.name == std::string{id} + ".json") {
      return std::string{asset.json};
    }
  }
  return {};
}

/// A built-in profile, read (an empty profile when the id is unknown).
inline ProgramProfile builtin(std::string_view id) {
  auto profile = read_profile(builtin_json(id));
  return profile ? profile.value() : ProgramProfile{};
}

/// Runs `body(settings)` with magic-compat on, then off. This capability has
/// no magic-compat branch point (design "Context"): the profile code takes
/// no compatibility setting, so each test asserts the same result in both
/// modes, as Q-TAPEOUT-24 requires of every limit.
template <typename F>
void in_both_modes(F body) {
  for (const bool magic_compat : {true, false}) {
    compat::CompatSettings settings;
    settings.magic_compat = magic_compat;
    body(settings);
  }
}

}  // namespace hefesto::tapeout::shuttle::test
