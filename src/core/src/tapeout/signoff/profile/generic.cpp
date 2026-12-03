// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The generic profiles (spec "Checklist profiles"; Q-TAPEOUT-65), read from
// the embedded data with the same reader as a profile file.
//
// Owner: MODEL.

#include <algorithm>
#include <string>

#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "tapeout/signoff/profile/generic_data.hpp"

namespace hefesto::tapeout::signoff {

std::optional<ChecklistProfile> generic_profile(std::string_view family) {
  for (const auto& entry : detail::generic_profile_texts()) {
    if (entry.family == family) {
      auto profile = parse_profile(entry.json);
      // The embedded data is validated by the unit tests; a broken file is a
      // build defect, reported as "no generic profile" rather than a crash.
      return profile.ok() ? std::optional{std::move(profile).value()} : std::nullopt;
    }
  }
  return std::nullopt;
}

std::vector<std::string> generic_profile_ids() {
  std::vector<std::string> ids;
  for (const auto& entry : detail::generic_profile_texts()) {
    ids.push_back("generic-" + std::string{entry.family});
  }
  std::sort(ids.begin(), ids.end());
  return ids;
}

}  // namespace hefesto::tapeout::signoff
