// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The message texts of the structural items (see
// hefesto/tapeout/signoff/structure/messages.hpp).
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D5).

#include "hefesto/tapeout/signoff/structure/messages.hpp"

#include <array>
#include <cstdio>

namespace hefesto::tapeout::signoff::structure::messages {

namespace {

std::string number(double v) {
  std::array<char, 64> buffer{};
  std::snprintf(buffer.data(), buffer.size(), "%g", v);
  return buffer.data();
}

std::string at(double x_um, double y_um) {
  return "(" + micrometres(x_um) + ", " + micrometres(y_um) + ")";
}

}  // namespace

std::string micrometres(double v) {
  std::array<char, 64> buffer{};
  std::snprintf(buffer.data(), buffer.size(), "%.3f", v);
  return buffer.data();
}

std::string layer_text(std::uint64_t layer, std::uint64_t type) {
  return std::to_string(layer) + "/" + std::to_string(type);
}

std::string several_top_cells(std::span<const std::string> names) {
  std::string text = "Found " + std::to_string(names.size()) + " top-level structures:";
  for (const std::string& n : names) {
    text += " " + n;
  }
  return text;
}

std::string undefined_structure(std::string_view name) {
  return "Structure " + std::string(name) + " is referenced but not defined";
}

std::string wrong_top_name(std::string_view expected, std::string_view got) {
  return "expected " + std::string(expected) + ", got " + std::string(got);
}

std::string top_not_file_stem(std::string_view top, std::string_view stem) {
  return "Top cell " + std::string(top) + " does not match the file name " + std::string(stem);
}

std::string wrong_units(double user, double db) {
  return "Database unit is " + number(user) + " user units (" + number(db) +
         " m), expected 0.001 user units (1e-09 m)";
}

std::string origin_not_zero(double x_um, double y_um) {
  return "Top cell lower-left corner is at " + at(x_um, y_um) + ", expected (0.000, 0.000)";
}

std::string no_boundary_rectangle(std::string_view layer, std::string_view top) {
  return "No rectangle on " + std::string(layer) + " in " + std::string(top) + " equals the project area";
}

std::string invalid_character(std::string_view name, char c) {
  return "Cell name " + std::string(name) + " contains invalid character '" + std::string(1, c) + "'";
}

std::string name_too_long(std::string_view name, std::size_t limit) {
  return "Cell name " + std::string(name) + " is longer than " + std::to_string(limit) + " characters";
}

std::string duplicate_name(std::string_view name, std::uint32_t count) {
  return "Cell name " + std::string(name) + " is defined " + std::to_string(count) + " times";
}

std::string case_collision(std::string_view a, std::string_view b) {
  return "Cell names " + std::string(a) + " and " + std::string(b) +
         " differ only in case and have different content";
}

std::string missing_prefix(std::string_view name, std::string_view prefix) {
  return std::string(name) + " does not start with " + std::string(prefix) + "; rename it to " +
         std::string(prefix) + std::string(name);
}

std::string zero_area(std::string_view element, std::string_view cell, std::string_view layer, double x_um,
                      double y_um) {
  return std::string(element) + " in " + std::string(cell) + " on " + std::string(layer) + " at " + at(x_um, y_um);
}

std::string off_grid(std::string_view cell, std::string_view layer, double x_um, double y_um, double grid_nm) {
  return "Off-grid vertex in " + std::string(cell) + " on " + std::string(layer) + " at " + at(x_um, y_um) +
         " (grid " + number(grid_nm) + " nm)";
}

std::string more_offenders(std::uint64_t unlisted, std::uint64_t listed) {
  return std::to_string(unlisted) + " more offenders not listed (" + std::to_string(listed) + " listed)";
}

std::string no_fill_cell(std::string_view top) {
  return "The program requires fill, but neither " + std::string(top) + "_fill_pattern nor " + std::string(top) +
         "_fill is placed in " + std::string(top);
}

std::string fill_found(std::string_view cell) {
  return "Fill cell " + std::string(cell) + " is placed in the top cell";
}

std::string no_seal_ring(std::string_view top) {
  return "The program requires a seal ring, but none was found in " + std::string(top);
}

std::string seal_ring_cell(std::string_view cell) {
  return "Seal ring found: an instance of " + std::string(cell);
}

std::string seal_ring_marker(std::string_view cell) {
  return "Seal ring found: GUARD_RING_MK 167/5 shapes in " + std::string(cell);
}

}  // namespace hefesto::tapeout::signoff::structure::messages
