// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fuzz target of the sign-off XML pull reader (tapeout-signoff-checklist
// "Sign-off input safety and limits"; m13-tapeout-signoff design D13):
// arbitrary bytes are read to the end or to the first refusal.
//
// Owner: LAYERS.

#include <cstddef>
#include <cstdint>

#include "fuzz_common.hpp"
#include "hefesto/tapeout/signoff/xml/pull_reader.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace xml = hefesto::tapeout::signoff::xml;
  xml::PullReader reader{hefesto::fuzz::as_text(data, size)};
  for (std::size_t i = 0; i <= size + 2; ++i) {
    auto event = reader.next();
    if (!event.ok() || event.value().kind == xml::EventKind::end_document) {
      break;
    }
  }
  return 0;
}
