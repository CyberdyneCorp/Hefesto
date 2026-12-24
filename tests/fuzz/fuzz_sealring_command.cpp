// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fuzz target of the `sealring` command (tapeout-seal-ring "Seal ring
// command", "Seal ring input limits"; openspec/changes/m13-tapeout-sealring
// design D15): the input is split into words at NUL bytes and newlines and
// run as `sealring <words...>` in a sky130A or an ihp-sg13g2 session (the
// first byte picks it) on an in-memory file system. The PDK folders hold no
// templates or scripts, so every generation stops at validation, at the
// limits or at TAPEOUT-SEALRING-010/-011; the target aborts if any file
// appears (no write after an error, nothing outside the scratch folder).
// Words are quoted with braces for Tcl, braces in them dropped.
//
// Owner: FUZZ.

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <string_view>

#include "fuzz_common.hpp"
#include "fuzz_sealring_common.hpp"

namespace {

std::string command_line(std::string_view text) {
  std::string line = "sealring";
  std::string word;
  const auto flush = [&] {
    line += " {" + word + "}";
    word.clear();
  };
  for (const char c : text) {
    if (c == '\n' || c == '\0') {
      flush();
    } else if (c != '{' && c != '}' && c != '\\') {
      word.push_back(c);
    }
  }
  flush();
  return line;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto split = hefesto::fuzz::split_mode(hefesto::fuzz::as_text(data, size));
  const std::string_view tech = (split.mode & 1U) != 0 ? "ihp-sg13g2" : "sky130A";
  hefesto::fuzz::sealring::Session session{tech};
  const std::set<std::string> before = session.files_under("/");
  session.run(command_line(split.rest));
  hefesto::fuzz::sealring::require(session.files_under("/") == before);
  return 0;
}
