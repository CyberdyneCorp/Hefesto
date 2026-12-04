// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// LEF summary and pin mapping of a block (capability
// digital-flow-block-import "Pin mapping", "Name and geometry consistency
// checks"; design D6; Q-DIGITAL-6, approved 2026-12-03). scan_lef reads the
// MACRO sections of a LEF view into a summary (name, ORIGIN, SIZE, pins with
// DIRECTION, USE and PORT rectangles, OBS rectangles) for the checks, the
// inspector and the update diff; the cells themselves are built by
// lef::read (block/rep). map_pins derives the block ports: LEF PIN order
// (index 1 first), the single `[]`/`<>` bracket swap of lef-read and escaped
// names compared without the escape; a GDS label inside the pin's port
// rectangle names the port, a LEF pin without one is reported
// (DIGITAL-BLOCK-015) and gets its port from the LEF geometry, and a label
// naming no pin stays a plain label.
//
// Lengths are integer picometres (1e-6 µm), exact for LEF decimals with up
// to six fractional digits.
//
// Owner: IMPORT.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/limits.hpp"

namespace hefesto::digital {

enum class PinDirection : std::uint8_t { none, input, output, inout, feedthru, output_tristate };
enum class PinUse : std::uint8_t { none, signal, power, ground, clock, analog };

[[nodiscard]] std::string_view direction_name(PinDirection d) noexcept;
[[nodiscard]] std::string_view use_name(PinUse u) noexcept;

/// An axis-aligned rectangle in picometres.
struct PicoRect {
  std::int64_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;

  [[nodiscard]] bool contains(std::int64_t x, std::int64_t y) const noexcept {
    return x >= x0 && x <= x1 && y >= y0 && y <= y1;
  }
  friend bool operator==(const PicoRect&, const PicoRect&) = default;
};

struct LefShape {
  std::string layer;
  PicoRect rect;

  friend bool operator==(const LefShape&, const LefShape&) = default;
};

struct LefPin {
  std::string name;
  PinDirection direction = PinDirection::none;
  PinUse use = PinUse::none;
  std::vector<LefShape> ports;

  friend bool operator==(const LefPin&, const LefPin&) = default;
};

struct LefMacro {
  std::string name;
  std::int64_t origin_x = 0, origin_y = 0;  // ORIGIN
  std::int64_t size_x = 0, size_y = 0;      // SIZE ... BY ...
  bool has_size = false;
  std::vector<LefPin> pins;
  std::vector<LefShape> obs;

  [[nodiscard]] const LefPin* pin(std::string_view pin_name) const;
  friend bool operator==(const LefMacro&, const LefMacro&) = default;
};

struct LefSummary {
  std::vector<LefMacro> macros;

  [[nodiscard]] const LefMacro* macro(std::string_view name) const;
};

/// Scans LEF text (already inflated). Refuses more than `limits.lef_pins`
/// pins with DIGITAL-BLOCK-018. Unknown statements are skipped.
[[nodiscard]] diag::Outcome<LefSummary> scan_lef(std::string_view text, const Limits& limits);

/// A GDS text label of the block's top structure, in picometres.
struct GdsLabel {
  std::string text;
  std::int64_t x = 0, y = 0;
  int layer = 0;

  friend bool operator==(const GdsLabel&, const GdsLabel&) = default;
};
using GdsLabels = std::vector<GdsLabel>;

/// The canonical form `name[i]` of a bus-bit name written `name[i]` or
/// `name<i>`, without a Verilog/DEF escape (a leading `\` and trailing
/// space) (Q-DIGITAL-6).
[[nodiscard]] std::string canonical_pin_name(std::string_view name);
/// Magic's LEF bracket substitution of a pin name: the single `[]` pair
/// swapped to `<>` and back.
[[nodiscard]] std::string swap_brackets(std::string_view name);

struct PinMapEntry {
  std::string lef_name;   // as in LEF
  std::string port_name;  // the label text that names the port (LEF name if none)
  int index = 0;          // 1-based LEF PIN order
  PinDirection direction = PinDirection::none;
  PinUse use = PinUse::none;
  bool labelled = false;  // a GDS label was found inside a port rectangle

  friend bool operator==(const PinMapEntry&, const PinMapEntry&) = default;
};

struct PinMap {
  std::vector<PinMapEntry> pins;          // LEF order
  std::vector<std::string> supply_pins;   // USE POWER / GROUND, LEF order
  std::vector<std::string> stray_labels;  // labels naming no LEF pin
  std::vector<diag::Diagnostic> warnings; // DIGITAL-BLOCK-015

  [[nodiscard]] const PinMapEntry* find(std::string_view lef_name) const;
};

/// The ports of `macro` with the labels of the full representation (empty
/// for the abstract representation: every pin is then from LEF geometry
/// without a warning).
[[nodiscard]] PinMap map_pins(const LefMacro& macro, const GdsLabels& labels, bool full);

}  // namespace hefesto::digital
