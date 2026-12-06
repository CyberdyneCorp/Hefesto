// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for SemVer versions and npm-subset ranges (capability
// plugin-packaging-and-distribution "Manifest format"; m13-plugins design
// D14, task 5.4). The input is `<range>\n<version>`: a version prints and
// reads back equal, a range intersected with itself keeps its verdict, and
// the canonical text of a range gives the same verdict for a release.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "fuzz_common.hpp"
#include "hefesto/plugin/manifest/semver.hpp"

namespace {

void require(bool condition) {
  if (!condition) {
    std::abort();
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  using namespace hefesto::plugin::manifest;
  const std::string_view text = hefesto::fuzz::as_text(data, size);
  const auto newline = text.find('\n');
  const std::string_view range_text = text.substr(0, newline);
  const std::string_view version_text = newline == std::string_view::npos ? text : text.substr(newline + 1);
  const auto version = SemVer::parse(version_text);
  if (version) {
    const auto again = SemVer::parse(version->to_string());
    require(again && *again == *version && again->build == version->build);
  }
  const auto range = Range::parse(range_text);
  if (!range || !version) {
    return 0;
  }
  const bool verdict = range->contains(*version);
  // `^`/`~` bounds print as plain comparators, which treat pre-releases
  // differently; for releases the canonical text means the same range.
  if (const auto canonical = Range::parse(range->to_string()); canonical && !version->is_prerelease()) {
    require(canonical->contains(*version) == verdict);
  }
  if (const auto both = Range::intersect(*range, *range)) {
    require(both->contains(*version) == verdict);
  }
  return 0;
}
