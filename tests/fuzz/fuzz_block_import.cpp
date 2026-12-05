// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for block import planning (capability
// digital-flow-block-import "Import sources", "Name and geometry
// consistency checks", "Pin mapping", "Block import input limits";
// openspec/changes/m10-digital-flow design.md D17, tasks.md 14.1). The input
// is a crafted LEF + GDS pair: two bytes give the LEF length, the LEF text
// follows, the rest is the GDS stream. Both go into an in-memory run
// `final/` folder and through plan_import with small Q-DIGITAL-18 limits;
// planning must never write, and a successful plan must name block `blk`
// with a manifest the writer and reader agree on. The pin mapping of the
// scanned LEF is exercised too. Seeds: corpus/fuzz_block_import/.
//
// Owner: IMPORT.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/digital/block/import/import.hpp"
#include "hefesto/digital/block/pins/pins.hpp"
#include "hefesto/platform/file_system.hpp"

namespace {

void check(bool condition) {
  if (!condition) {
    std::abort();
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace digital = hefesto::digital;
  if (size < 2) {
    return 0;
  }
  const std::size_t lef_size = std::min<std::size_t>((std::size_t{data[0]} << 8U) | data[1], size - 2);
  const std::string_view lef = hefesto::fuzz::as_text(data + 2, lef_size);
  const std::string_view gds = hefesto::fuzz::as_text(data + 2 + lef_size, size - 2 - lef_size);
  digital::Limits limits;
  limits.view_file_bytes = 1U << 20U;
  limits.block_bytes = 4U << 20U;
  limits.lef_pins = 1024;
  if (auto summary = digital::scan_lef(lef, limits); summary.ok()) {
    for (const auto& macro : summary.value().macros) {
      (void)digital::map_pins(macro, {{"a", 0, 0, 68}}, true);
    }
  }
  hefesto::platform::MemoryFileSystem fs;
  check(fs.write_atomic("/final/lef/blk.lef", lef).ok());
  if (!gds.empty()) {
    check(fs.write_atomic("/final/gds/blk.gds", gds).ok());
  }
  digital::ImportSource source;
  source.kind = digital::ImportKind::run_final;
  source.path = "/final";
  const digital::ProjectView project{fs, "/project", "sky130A", "1", 5, digital::HostPlatform::desktop};
  auto plan = digital::plan_import(source, project, limits);
  check(!fs.exists("/project/blocks"));
  if (plan.ok()) {
    check(plan.value().name == "blk");
    auto again = digital::parse_manifest(digital::write_manifest(plan.value().manifest), digital::ManifestLimits{});
    check(again.ok());
  }
  return 0;
}
