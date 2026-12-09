// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fuzz target of the sign-off pin reader: a LEF and a DEF read for their
// PIN / PINS statements, then compared (tapeout-signoff-checklist "Pin and
// power-pin checks", "Sign-off input safety and limits"; m13-tapeout-signoff
// design D13, Q-TAPEOUT-249). The input is split in two at the first NUL:
// the LEF before it, the template DEF after it.
//
// Owner: PINS.

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "fuzz_common.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/pins/pins.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace so = hefesto::tapeout::signoff;
  const std::string_view text = hefesto::fuzz::as_text(data, size);
  const std::size_t nul = text.find('\0');
  hefesto::platform::MemoryFileSystem files;
  if (!files.write_atomic("/in.lef", text.substr(0, nul)).ok() ||
      !files.write_atomic("/template.def", nul == std::string_view::npos ? text : text.substr(nul + 1)).ok()) {
    return 0;
  }
  so::ChecklistProfile profile;
  profile.pin_template = "/template.def";
  profile.layers.pin_layers = {"met4"};
  profile.layers.power_pins = {"VGND", "VDPWR"};
  so::PinInputs inputs;
  inputs.lef = "/in.lef";
  inputs.template_def = "/template.def";
  (void)so::check_pins(files, profile, inputs);
  (void)so::read_lef_pins(files, "/in.lef");
  return 0;
}
