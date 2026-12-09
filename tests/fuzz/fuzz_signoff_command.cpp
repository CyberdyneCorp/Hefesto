// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fuzz target of the `signoff` argument parser (tapeout-signoff-checklist
// "Sign-off command and headless mode", "Sign-off input safety and
// limits"; m13-tapeout-signoff design D13): the input is split into words
// at NUL bytes and newlines.
//
// Owner: CMD.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "fuzz_common.hpp"
#include "hefesto/tapeout/signoff/cmd/command.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto text = hefesto::fuzz::as_text(data, size);
  std::vector<std::string> words(1);
  for (const char c : text) {
    if (c == '\n' || c == '\0') {
      words.emplace_back();
    } else {
      words.back().push_back(c);
    }
  }
  (void)hefesto::tapeout::signoff::parse_signoff_arguments(words);
  return 0;
}
