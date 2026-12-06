// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for OpenROAD's antenna.rpt and the lvs.netgen.json of a
// run (capability digital-flow-results "Antenna report", "LVS report",
// "Results input limits"; openspec/changes/m10-digital-flow design.md D17,
// tasks.md 11.10, 14.3). The first byte picks the reader; the antenna
// violations must be sorted by decreasing ratio and within the limit, and
// mapping without a final DEF must list them without a location. Seeds:
// corpus/fuzz_antenna_rpt/.
//
// Owner: RESULTS.

#include <cstddef>
#include <cstdint>
#include <cstdlib>

#include "fuzz_common.hpp"
#include "hefesto/digital/reports/mapping.hpp"
#include "hefesto/digital/reports/reports.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace reports = hefesto::digital::reports;
  if (size == 0) {
    return 0;
  }
  reports::ResultLimits limits;
  limits.antenna_violations = 1000;
  limits.netgen_json_depth = 16;
  const std::string_view text = hefesto::fuzz::as_text(data + 1, size - 1);
  if ((data[0] & 1U) != 0) {
    (void)reports::read_lvs_report(text, limits);
    return 0;
  }
  const reports::Report r = reports::read_antenna(text, limits);
  if (r.violations.size() > limits.antenna_violations) {
    std::abort();
  }
  for (std::size_t i = 1; i < r.violations.size(); ++i) {
    if (r.violations[i - 1].ratio < r.violations[i].ratio) {
      std::abort();
    }
  }
  const reports::MappedReport mapped = reports::map_violations(r, reports::InternalScale{5, 1});
  for (const reports::MappedViolation& m : mapped.items) {
    if (m.area) {
      std::abort();
    }
  }
  return 0;
}
