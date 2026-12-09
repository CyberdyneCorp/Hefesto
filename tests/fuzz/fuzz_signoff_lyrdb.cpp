// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fuzz target of the `.lyrdb` import and the report sidecar
// (tapeout-signoff-checklist "KLayout deck invocation and report import",
// "Sign-off input safety and limits"; m13-tapeout-signoff design D13).
//
// Owner: KLAYOUT.

#include <cstddef>
#include <cstdint>

#include "fuzz_common.hpp"
#include "hefesto/tapeout/signoff/klayout/klayout.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace so = hefesto::tapeout::signoff;
  const auto text = hefesto::fuzz::as_text(data, size);
  auto db = so::parse_lyrdb(text);
  if (db.ok()) {
    (void)so::classify(db.value(), {"info"});
    so::ItemResult item;
    so::apply_report(item, db.value(), {"info"}, 1000);
    (void)so::match_attached(db.value(), std::nullopt, 100, so::RunResult{});
  }
  (void)so::parse_sidecar(text);
  return 0;
}
