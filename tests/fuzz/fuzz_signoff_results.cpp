// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the sign-off read-back (capability
// tapeout-signoff-checklist "Run folders and report details", "Sign-off
// input safety and limits"; hefesto-testing-strategy "Parser fuzzing";
// m13-tapeout-signoff design D13). The first byte selects the reader:
// even, results.json (an accepted file is written again in all three
// formats); odd, latest.json.
//
// Owner: REPORT.

#include <cstddef>
#include <cstdint>
#include <sstream>

#include "fuzz_common.hpp"
#include "hefesto/tapeout/signoff/report/report.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace so = hefesto::tapeout::signoff;
  const auto split = hefesto::fuzz::split_mode(hefesto::fuzz::as_text(data, size));
  if ((split.mode & 1U) != 0) {
    (void)so::read_latest_json(split.rest);
    return 0;
  }
  const auto results = so::read_results_json(split.rest);
  if (results.ok()) {
    std::ostringstream out;
    const so::ChecklistProfile profile;
    const so::WaiverEvaluation waivers;
    so::write_results_json(results.value().run, profile, waivers, out);
    so::write_results_md(results.value().run, profile, waivers, out);
    so::write_results_xml(results.value().run, profile, waivers, out);
  }
  return 0;
}
