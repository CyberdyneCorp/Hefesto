// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for LibreLane's drc.magic.rpt (capability
// digital-flow-results "Magic DRC report", "Results input limits";
// openspec/changes/m10-digital-flow design.md D17, tasks.md 11.10, 14.3).
// Every input is read under small limits; the result must respect them,
// every box must have two points with merged multiplicities of at least
// one, and mapping the violations to internal units must not crash.
// Seeds: hand-made reports and the captured spm report
// (corpus/fuzz_magic_drc_rpt/).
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
  reports::ResultLimits limits;
  limits.magic_drc_boxes = 1000;
  const reports::Report r = reports::read_magic_drc(hefesto::fuzz::as_text(data, size), limits);
  std::size_t boxes = 0;
  for (const reports::Violation& v : r.violations) {
    if (v.points.size() != 2 || v.multiplicity == 0) {
      std::abort();
    }
    boxes += v.multiplicity;
  }
  if (boxes > limits.magic_drc_boxes) {
    std::abort();
  }
  (void)reports::map_violations(r, reports::InternalScale{5, 1});
  return 0;
}
