// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for stored reliability runs (capability reliability-ir-drop
// "Reliability run storage", "Reliability input limits";
// hefesto-testing-strategy "Parser fuzzing"; m10-reliability design D16, task
// 15.1). The input is a run folder's `run.json`: it is read back as a view
// reads it (the CSV readers join with the views in round 3).
//
// Owner: VIS (reader).

#include <cstddef>
#include <cstdint>

#include "fuzz_common.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/store/store.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace rel = hefesto::reliability;
  hefesto::platform::MemoryFileSystem fs;
  if (!fs.write_atomic("/run/run.json", hefesto::fuzz::as_text(data, size)).ok()) {
    return 0;
  }
  auto run = rel::read_run(fs, "/run");
  if (run.ok()) {
    (void)rel::to_json(run.value().staleness);
    (void)rel::is_stale(run.value().staleness, rel::StalenessRecord{}, false);
  }
  return 0;
}
