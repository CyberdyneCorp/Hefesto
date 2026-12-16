// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fuzz target of the waiver store (tapeout-signoff-checklist "Waiver
// store", "Sign-off input safety and limits"; m13-tapeout-signoff design
// D13): parse, evaluate against a small run, write back and re-read.
//
// Owner: WAIVE.

#include <cstddef>
#include <cstdint>

#include "fuzz_common.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "hefesto/tapeout/signoff/waivers/waivers.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace so = hefesto::tapeout::signoff;
  auto store = so::WaiverStore::parse(hefesto::fuzz::as_text(data, size));
  if (!store.ok()) {
    return 0;
  }
  so::RunResult run;
  so::ItemResult item;
  item.id = "magic-drc";
  item.result = so::Result::fail;
  item.markers.push_back(so::Marker{"met1.1", "top", std::nullopt, so::Geometry{}});
  run.items.push_back(item);
  (void)so::evaluate(store.value(), run, so::ChecklistProfile{});
  (void)so::WaiverStore::parse(store.value().to_json());
  return 0;
}
