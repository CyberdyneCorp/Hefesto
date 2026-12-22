// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Layout views of a package, written in memory (design D7; Q-TAPEOUT-162).
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/views/layout.hpp"

#include <algorithm>
#include <map>
#include <utility>

#include "hefesto/cell/mag_io.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/def/write/write.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/gds/write/write.hpp"
#include "hefesto/lef/write/write.hpp"
#include "hefesto/oasis/write/write.hpp"
#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/shuttle/package/codes.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace codes = package_codes;

const platform::Path kRoot{"/hefesto-shuttle-views"};

diag::Diagnostic view_error(std::string_view view, const db::CellDef& cell, const std::vector<diag::Diagnostic>& from) {
  std::string text = "cannot write the " + std::string{view} + " of " + cell.name();
  for (const diag::Diagnostic& d : from) {
    if (d.severity == diag::Severity::error) {
      text += ": " + d.code + " " + d.text;
      break;
    }
  }
  return diag::make(codes::kViewFailed, text);
}

std::vector<diag::Diagnostic> warnings_of(const std::vector<diag::Diagnostic>& from) {
  std::vector<diag::Diagnostic> out;
  std::copy_if(from.begin(), from.end(), std::back_inserter(out),
               [](const diag::Diagnostic& d) { return d.severity == diag::Severity::warning; });
  return out;
}

/// The one file the writer left in `fs` under kRoot.
diag::Outcome<std::string> only_file(platform::MemoryFileSystem& fs) {
  auto listed = fs.list(kRoot);
  if (!listed || listed.value().size() != 1) {
    return diag::make(codes::kViewFailed, "the writer did not produce exactly one file");
  }
  return fs.read(listed.value().front());
}

diag::Outcome<ViewBytes> finish(const cmd::CommandResult& result, platform::MemoryFileSystem& fs,
                                std::string_view view, const db::CellDef& cell) {
  if (!result.ok()) {
    return view_error(view, cell, result.diagnostics);
  }
  auto bytes = only_file(fs);
  if (!bytes) {
    return view_error(view, cell, {bytes.error()});
  }
  return ViewBytes{std::move(bytes).value(), warnings_of(result.diagnostics)};
}

gds::GdsWriteOptions stream_options(platform::MemoryFileSystem& fs, const std::string& name,
                                    const gds::SubtreeLoader& subtree) {
  gds::GdsWriteOptions options;
  options.loader = subtree;
  options.typed_name = name;
  options.files = &fs;
  options.time_zone = "UTC0";
  options.now = 0;
  options.settings.datestamp = 0;
  return options;
}

diag::Outcome<ViewBytes> write_stream(editor::EditorState& editor, db::CellDef& cell, Generator generator,
                                      const gds::SubtreeLoader& subtree) {
  platform::MemoryFileSystem fs;
  if (generator == Generator::oas) {
    const std::string name = cell.name() + ".oas";
    oasis::OasisWriteOptions options;
    options.prepare = stream_options(fs, name, subtree);
    return finish(oasis::write(editor, cell, kRoot / name, options), fs, "OASIS", cell);
  }
  const std::string name = cell.name() + ".gds";
  gds::GdsWriteOptions options = stream_options(fs, name, subtree);
  options.settings.compress = generator == Generator::gds_gz ? 6 : 0;
  return finish(gds::write(editor, cell, kRoot / name, options), fs, "GDS", cell);
}

diag::Outcome<ViewBytes> write_lef(editor::EditorState& editor, db::CellDef& cell, const ProgramProfile& profile,
                                   const gds::SubtreeLoader& subtree) {
  platform::MemoryFileSystem fs;
  lef::LefWriteOptions options;
  options.loader = subtree;
  options.typed_name = cell.name();
  options.files = &fs;
  auto view = finish(lef::write(editor, cell, kRoot / cell.name(), options), fs, "LEF", cell);
  if (view) {
    view.value().bytes = mark_power_pins(view.value().bytes, profile.layers.power_pins);
  }
  return view;
}

diag::Outcome<ViewBytes> write_def(editor::EditorState& editor, db::CellDef& cell) {
  platform::MemoryFileSystem fs;
  def::DefWriteOptions options;
  options.typed_name = cell.name();
  options.files = &fs;
  return finish(def::write(editor, cell, kRoot / cell.name(), options), fs, "DEF", cell);
}

diag::Outcome<ViewBytes> write_mag_view(editor::EditorState& editor, db::CellDef& cell) {
  platform::MemoryFileSystem fs;
  platform::FixedClock clock;
  diag::CollectingSink sink;
  cell::CellIoContext ctx{fs,
                          clock,
                          editor.cells,
                          editor.technology.get(),
                          editor.grid,
                          editor.search_paths,
                          editor.path_variables,
                          sink,
                          editor.cell_session.file_host(),
                          editor.cell_session.stamps,
                          nullptr,
                          &editor.fonts,
                          editor.drc.compat_settings().magic_compat,
                          editor.property_compat,
                          nullptr,
                          {},
                          {},
                          {}};
  cell::WriteOptions options;
  options.target_file = cell.name() + ".mag";
  return ViewBytes{cell::write_mag(ctx, cell, options), warnings_of(sink.snapshot())};
}

/// The LEF `USE` word of `pin`.
std::string_view use_word(const PowerPin& pin) {
  return pin.use == PinUse::ground ? "GROUND" : "POWER";
}

std::string_view trim_left(std::string_view line) {
  const std::size_t at = line.find_first_not_of(" \t");
  return at == std::string_view::npos ? std::string_view{} : line.substr(at);
}

/// The start of the first line at or after `at` (a line start) whose first
/// word is PIN; lef.size() when there is none.
std::size_t next_pin_line(std::string_view lef, std::size_t at) {
  for (std::size_t hit = lef.find("PIN ", at); hit != std::string_view::npos; hit = lef.find("PIN ", hit + 1)) {
    const std::size_t newline = lef.rfind('\n', hit);
    const std::size_t start = newline == std::string_view::npos || newline < at ? at : newline + 1;
    if (lef.substr(start, hit - start).find_first_not_of(" \t") == std::string_view::npos) {
      return start;
    }
  }
  return lef.size();
}

/// mark_power_pins' state: the power pin being marked, if any.
struct PinMarker {
  std::map<std::string, const PowerPin*, std::less<>> by_name;
  const PowerPin* current = nullptr;
  std::string_view pin_indent;

  [[nodiscard]] std::string use_line() const {
    return std::string{pin_indent} + "  USE " + std::string{use_word(*current)} + " ;";
  }

  /// Appends `line` (without its newline) as marked.
  void append_line(std::string_view line, std::string& out) {
    const std::string_view body = trim_left(line);
    if (body.starts_with("PIN ")) {
      const auto it = by_name.find(body.substr(4));
      current = it == by_name.end() ? nullptr : it->second;
      pin_indent = line.substr(0, line.size() - body.size());
      out.append(line);
    } else if (current != nullptr && body.starts_with("USE ")) {
      out += use_line();
      current = nullptr;  // done with this pin
    } else if (current != nullptr && !body.starts_with("DIRECTION ")) {
      out += use_line() + "\n";
      out.append(line);
      current = nullptr;
    } else {
      out.append(line);
    }
  }
};

db::PortClass class_of(const db::Label& label) {
  return label.port_class;
}

std::optional<PortDirection> direction_of(db::PortClass port_class) {
  switch (port_class) {
    case db::PortClass::input:
      return PortDirection::input;
    case db::PortClass::output:
      return PortDirection::output;
    case db::PortClass::tristate:
    case db::PortClass::bidirectional:
    case db::PortClass::feedthrough:
      return PortDirection::inout;
    case db::PortClass::default_class:
      break;
  }
  return std::nullopt;
}

}  // namespace

std::string mark_power_pins(std::string_view lef, std::span<const PowerPin> pins) {
  PinMarker marker;
  for (const PowerPin& pin : pins) {
    marker.by_name[pin.name] = &pin;
  }
  // A power pin's USE line is replaced where the writer put it (after
  // DIRECTION, as Magic's lef write orders a pin); a pin without one gets it
  // before its first other statement (regression: TAPEOUT-SHUTTLE-06 LEF
  // replay, where USE came before DIRECTION). Outside a power pin the text up
  // to the next PIN line is copied whole (D15: a LEF of 500 000 obstruction
  // rectangles was rebuilt line by line).
  std::string out;
  out.reserve(lef.size());
  std::size_t at = 0;
  while (at < lef.size()) {
    if (marker.current == nullptr) {
      const std::size_t pin = next_pin_line(lef, at);
      out.append(lef.substr(at, pin - at));
      at = pin;
      if (at == lef.size()) {
        break;
      }
    }
    const std::size_t end = std::min(lef.find('\n', at), lef.size());
    marker.append_line(lef.substr(at, end - at), out);
    if (end < lef.size()) {
      out += '\n';
    }
    at = end + 1;
  }
  return out;
}

std::vector<LayoutPort> layout_ports(const db::CellDef& cell, std::span<const PowerPin> pins) {
  std::vector<LayoutPort> ports;
  std::map<std::string, bool> seen;
  for (const db::Label& label : cell.labels()) {
    if (!label.is_port() || seen.contains(label.text)) {
      continue;
    }
    seen[label.text] = true;
    const bool named_power = std::any_of(pins.begin(), pins.end(), [&label](const PowerPin& p) { return p.name == label.text; });
    const bool used_power = label.port_use == db::PortUse::power || label.port_use == db::PortUse::ground;
    LayoutPort port{label.text, direction_of(class_of(label)), named_power || used_power};
    if (port.power && !port.direction) {
      port.direction = PortDirection::inout;  // supplies need no class
    }
    ports.push_back(std::move(port));
  }
  return ports;
}

diag::Outcome<ViewBytes> write_view(editor::EditorState& editor, db::CellDef& cell, Generator generator,
                                    const ProgramProfile& profile, const gds::SubtreeLoader& subtree) {
  switch (generator) {
    case Generator::gds:
    case Generator::gds_gz:
    case Generator::oas:
      return write_stream(editor, cell, generator, subtree);
    case Generator::lef:
      return write_lef(editor, cell, profile, subtree);
    case Generator::def:
      return write_def(editor, cell);
    case Generator::mag:
      return write_mag_view(editor, cell);
    default:
      break;
  }
  return diag::make(codes::kViewFailed, "generator is not a layout view");
}

}  // namespace hefesto::tapeout::shuttle
