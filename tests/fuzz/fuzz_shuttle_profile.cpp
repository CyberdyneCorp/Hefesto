// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for program profiles (capability tapeout-shuttle-packages
// "Program profile format", "Package input limits"; openspec/changes/
// m13-tapeout-shuttle design D14): read_profile under the Q-TAPEOUT-24 limits,
// then validate_profile, diff_profiles against a built-in profile and the
// Tiny Tapeout template selection on whatever was read. Seeds: the built-in
// profiles.

#include <cstddef>
#include <cstdint>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/tapeout/shuttle/profile/diff.hpp"
#include "hefesto/tapeout/shuttle/profile/reader.hpp"
#include "hefesto/tapeout/shuttle/profile/tt_template.hpp"
#include "hefesto/tapeout/shuttle/profile/validate.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace shuttle = hefesto::tapeout::shuttle;
  static const shuttle::ProgramProfile kBase = [] {
    shuttle::ProgramProfile profile;
    profile.id = "base";
    profile.version = 1;
    return profile;
  }();
  const auto profile = shuttle::read_profile(hefesto::fuzz::as_text(data, size));
  if (!profile) {
    return 0;
  }
  (void)shuttle::validate_profile(profile.value());
  (void)shuttle::diff_profiles(kBase, profile.value()).summary();
  for (const char* tiles : {"1x1", "2x2"}) {
    (void)shuttle::select_tt_template(profile.value(), shuttle::TtTemplateQuery{"", 1, true, tiles});
    (void)shuttle::select_tt_template(profile.value(), shuttle::TtTemplateQuery{"", 0, false, tiles});
  }
  return 0;
}
