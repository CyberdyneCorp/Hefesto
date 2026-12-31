// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for review notes (capability reliability-visualization
// "Review notes"; reliability-ir-drop "Reliability input limits";
// hefesto-testing-strategy "Parser fuzzing"; m10-reliability design D16, task
// 15.1). The input is a `review.json`: what parses is written and read again,
// and the second text must equal the first.
//
// Owner: VIS.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/reliability/vis/notes.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace rel = hefesto::reliability;
  auto notes = rel::parse_notes(hefesto::fuzz::as_text(data, size));
  if (!notes.ok()) {
    return 0;
  }
  const std::string text = rel::render_notes(notes.value());
  auto again = rel::parse_notes(text);
  if (!again.ok() || rel::render_notes(again.value()) != text) {
    std::abort();
  }
  return 0;
}
