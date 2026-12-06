// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Pin and power-pin items (capability tapeout-signoff-checklist "Pin and
// power-pin checks", "Results from other capabilities"; openspec/changes/
// m13-tapeout-signoff/design.md D10, Q-TAPEOUT-69).
//
// The template DEF and the submitted LEF are tokenized with Hefesto's
// LEF/DEF lexer (lef/lex/lexer.hpp), token by token as they are parsed,
// and their PINS / PIN statements read into PinRecords (a LEF `RECT MASK n`
// skips the mask number). Limits (Q-TAPEOUT-244, TAPEOUT-SIGNOFF-460): a
// file of at most kMaxPinFileBytes as read (a gzip file inflates within
// the gds reader's cap), and at most kMaxPinRecords pins and pin shapes.
// PinRecords (rectangles in integer nm; DEF shapes moved by their
// PLACED point and orientation). The Verilog top-module ports come from the
// M9 netlist reader (lvs/read/reader.hpp), read-only.
//
// check_pins: no template in the profile: `not-applicable`
// (TAPEOUT-SIGNOFF-450); a template and no LEF: `fail`, "required file not
// provided" (451). Otherwise every template pin must be in the LEF (453,
// tt's "Pin <n> not found in <lef>"), on the same layer with the same
// rectangle (454, "Port <n> has different dimensions in <lef> and
// <template>"), no other non-power pin may be present (455), and every pin
// shape must be on an allowed pin layer of the profile (456).
//
// check_power_pins: no power pins in the profile: `not-applicable`; a
// missing LEF or Verilog: `fail` (451). Each power pin must be a port of
// the Verilog top module (457) and a LEF pin (458) declared `USE GROUND ;`
// for names holding GND or VSS and `USE POWER ;` otherwise (459, tt's
// "<pin> does not have a corresponding 'USE GROUND ;'").
//
// Owner: PINS.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/model/types.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"

namespace hefesto::tapeout::signoff {

class SignoffSession;  // session/session.hpp

/// The files the pin items read (Q-TAPEOUT-69).
struct PinInputs {
  std::optional<platform::Path> template_def;  // from the profile
  std::optional<platform::Path> lef;           // from the request
  std::optional<platform::Path> verilog;       // from the request
};

/// One pin shape: a layer and a rectangle in integer nm.
struct PinShape {
  std::string layer;
  std::int64_t x1 = 0;
  std::int64_t y1 = 0;
  std::int64_t x2 = 0;
  std::int64_t y2 = 0;
  friend bool operator==(const PinShape&, const PinShape&) = default;
};

inline constexpr std::uint64_t kMaxPinFileBytes = std::uint64_t{256} << 20U;
inline constexpr std::size_t kMaxPinRecords = std::size_t{1} << 20U;

struct PinRecord {
  std::string name;
  std::string use;  // SIGNAL, POWER, GROUND, ... (upper case), empty when not given
  std::vector<PinShape> shapes;
};

/// The PIN statements of a LEF text (every macro).
[[nodiscard]] diag::Outcome<std::vector<PinRecord>> read_lef_pins(platform::FileSystem& files, const platform::Path& path);
/// The PINS section of a DEF text.
[[nodiscard]] diag::Outcome<std::vector<PinRecord>> read_def_pins(platform::FileSystem& files, const platform::Path& path);

[[nodiscard]] ItemResult check_pins(platform::FileSystem& files, const ChecklistProfile& profile,
                                    const PinInputs& inputs);
[[nodiscard]] ItemResult check_power_pins(platform::FileSystem& files, const ChecklistProfile& profile,
                                          const PinInputs& inputs);

/// The pin inputs of a request: the profile's template (absolute, else
/// relative to the PDK variant directory when it exists there, else as
/// given) and the request's LEF and Verilog.
[[nodiscard]] PinInputs pin_inputs_for(platform::FileSystem& files, const RunRequest& request);

void add_pin_evaluators(RunContext& context);

}  // namespace hefesto::tapeout::signoff
