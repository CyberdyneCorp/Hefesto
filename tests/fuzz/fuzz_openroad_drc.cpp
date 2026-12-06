// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for OpenROAD's detailed-routing `.drc` report and the
// KLayout report database adapter that shares its violation model
// (capability digital-flow-results "OpenROAD routing DRC report", "KLayout
// report databases", "Results input limits"; openspec/changes/
// m10-digital-flow design.md D17, tasks.md 11.10, 14.3). The first byte
// picks the reader; limits hold, every OpenROAD violation is a box with a
// layer, and mapping does not crash. Seeds: corpus/fuzz_openroad_drc/.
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
  limits.openroad_drc_records = 1000;
  limits.lyrdb_items = 1000;
  limits.lyrdb_categories = 1000;
  limits.lyrdb_depth = 16;
  const std::string_view text = hefesto::fuzz::as_text(data + 1, size - 1);
  const bool klayout = (data[0] & 1U) != 0;
  const reports::Report r = klayout ? reports::read_klayout_report(text, limits) : reports::read_openroad_drc(text, limits);
  if (!klayout) {
    if (r.violations.size() > limits.openroad_drc_records) {
      std::abort();
    }
    for (const reports::Violation& v : r.violations) {
      if (v.points.size() != 2 || v.layer.empty() || v.category.empty()) {
        std::abort();
      }
    }
  }
  (void)reports::map_violations(r, reports::InternalScale{5, 1});
  return 0;
}
