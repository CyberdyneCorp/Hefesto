// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Deck preparation (task 13.1): the `spice` and `raw` sources, testbench
// composition and stimuli; M9 R5 (task 13.4): the `layout` source
// (sim/deck/layout_dut.cpp); M9 R5 (task 16.1): the schematic source
// (sim/deck/schematic_source.cpp). M9 R7 (task 13.2): the descriptor of the
// testbench's PDK goes with the prepared deck (sim/deck/descriptor.cpp), and
// file references resolve by "Model library resolution" (deck_text.cpp).
//
// Owner: SIMDECK.

#include "hefesto/sim/deck/deck.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <iterator>
#include <optional>
#include <tuple>
#include <utility>

#include "hefesto/pdk/sha256.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/sim/deck/spice_text.hpp"
#include "sim/deck/compose.hpp"
#include "sim/deck/deck_text.hpp"
#include "sim/deck/layout_dut.hpp"
#include "sim/deck/schematic_source.hpp"

namespace hefesto::sim {

namespace {

// --- stimuli ---------------------------------------------------------------------

std::string numbers(const std::vector<double>& values) {
  std::string out;
  for (const double v : values) {
    out += (out.empty() ? "" : " ") + format_g12(v);
  }
  return out;
}

diag::Diagnostic bad_source(const Stimulus& s, const std::string& why) {
  return diag::make("SIM-DECK-010", "Source " + s.name + ": " + why);
}

std::optional<diag::Diagnostic> check_counts(const Stimulus& s) {
  const std::size_t n = s.values.size();
  switch (s.kind) {
    case Stimulus::Kind::dc: return n == 1 ? std::nullopt : std::optional{bad_source(s, "DC needs one value")};
    case Stimulus::Kind::pulse: return n == 7 ? std::nullopt : std::optional{bad_source(s, "PULSE needs 7 values")};
    case Stimulus::Kind::sin:
      return n >= 3 && n <= 6 ? std::nullopt : std::optional{bad_source(s, "SIN needs 3 to 6 values")};
    case Stimulus::Kind::pwl:
      return n >= 2 && n % 2 == 0 ? std::nullopt : std::optional{bad_source(s, "PWL needs (t, v) pairs")};
  }
  return std::nullopt;
}

std::optional<diag::Diagnostic> check_values(const Stimulus& s) {
  if (s.kind == Stimulus::Kind::pulse) {
    static constexpr std::array<std::pair<std::size_t, const char*>, 3> kTimes = {
        {{3, "tr"}, {4, "tf"}, {5, "pw"}}};
    for (const auto& [index, name] : kTimes) {
      if (s.values[index] < 0.0) {
        return bad_source(s, std::string{"PULSE "} + name + " must not be negative");
      }
    }
  }
  if (s.kind == Stimulus::Kind::pwl) {
    for (std::size_t i = 2; i < s.values.size(); i += 2) {
      if (s.values[i] < s.values[i - 2]) {
        return bad_source(s, "PWL time values must be non-decreasing");
      }
    }
  }
  return std::nullopt;
}

std::string waveform(const Stimulus& s) {
  switch (s.kind) {
    case Stimulus::Kind::dc: return format_g12(s.values.front());
    case Stimulus::Kind::pulse: return "PULSE(" + numbers(s.values) + ")";
    case Stimulus::Kind::sin: return "SIN(" + numbers(s.values) + ")";
    case Stimulus::Kind::pwl: return "PWL(" + numbers(s.values) + ")";
  }
  return {};
}

diag::Status check_unique(const std::vector<Stimulus>& stimuli) {
  std::vector<std::string> seen;
  for (const Stimulus& s : stimuli) {
    std::string name = ascii_lower(s.name);
    if (std::find(seen.begin(), seen.end(), name) != seen.end()) {
      return bad_source(s, "the name is used twice");
    }
    seen.push_back(std::move(name));
  }
  return diag::Done{};
}

// --- composition -------------------------------------------------------------------

/// The ports of `.subckt <name>` in `lines` (case-insensitive name).
std::optional<std::vector<std::string>> subckt_ports(const std::vector<std::string>& lines, const std::string& name) {
  for (const deck::LogicalLine& line : deck::logical_lines(lines, 0)) {
    if (deck::card_of(line.text) != ".subckt") {
      continue;
    }
    std::vector<std::string> tokens = spice_tokens(line.text);
    if (tokens.size() < 2 || ascii_lower(tokens[1]) != ascii_lower(name)) {
      continue;
    }
    std::vector<std::string> ports;
    for (std::size_t i = 2; i < tokens.size() && ascii_lower(tokens[i]) != "params:"; ++i) {
      if (line.text.find(tokens[i] + "=") == std::string::npos) {
        ports.push_back(tokens[i]);
      }
    }
    return ports;
  }
  return std::nullopt;
}

struct Composer {
  const Testbench& tb;
  PreparedDeck& out;
  std::vector<std::string> lines;

  diag::Status header() {
    lines.push_back("* hefesto testbench " + tb.name + " corner " + tb.corner);
    for (const std::string& option : tb.options) {
      lines.push_back(".option " + option);
    }
    if (tb.temperature) {
      lines.push_back(".temp " + format_g12(*tb.temperature));
    }
    std::vector<std::pair<std::string, double>> params = tb.params;
    std::sort(params.begin(), params.end());
    for (const auto& [ident, value] : params) {
      lines.push_back(".param " + ident + " = " + format_g12(value));
    }
    lines.insert(lines.end(), tb.model_lines.begin(), tb.model_lines.end());
    return diag::Done{};
  }

  /// `ports`: the names bindings refer to; `nodes`: the names the `nc_`
  /// nodes are made from (M9 R5: a layout DUT's case-collision renames;
  /// empty: `ports`).
  diag::Status instance(const std::vector<std::string>& ports, const std::vector<std::string>& nodes) {
    for (const PortBinding& b : tb.bindings) {
      if (std::find(ports.begin(), ports.end(), b.port) == ports.end()) {
        return diag::make("SIM-DECK-011", "Unknown DUT port " + b.port);
      }
    }
    std::string line = "Xdut";
    std::vector<std::string> extra;
    for (std::size_t i = 0; i < ports.size(); ++i) {
      const std::string& port = ports[i];
      const auto bound = std::find_if(tb.bindings.begin(), tb.bindings.end(),
                                      [&](const PortBinding& b) { return b.port == port; });
      if (bound != tb.bindings.end()) {
        line += " " + bound->node;
        continue;
      }
      const std::string& node = i < nodes.size() ? nodes[i] : port;
      line += " nc_" + node;
      extra.push_back("Rnc_" + node + " nc_" + node + " 0 1e+12");
      out.diagnostics.push_back(diag::make("SIM-DECK-012", "Port " + port + " left unconnected"));
    }
    lines.push_back(line + " " + tb.subckt);
    return trailer(std::move(extra));
  }

  diag::Status trailer(std::vector<std::string> extra) {
    if (diag::Status unique = check_unique(tb.stimuli); !unique.ok()) {
      return unique;
    }
    for (const Stimulus& s : tb.stimuli) {
      auto line = stimulus_line(s);
      if (!line.ok()) {
        return line.error();
      }
      lines.push_back(std::move(line.value()));
    }
    lines.insert(lines.end(), extra.begin(), extra.end());
    lines.insert(lines.end(), tb.extra_lines.begin(), tb.extra_lines.end());
    if (!tb.saves.empty()) {
      std::string save = ".save";
      for (const std::string& v : tb.saves) {
        save += " " + v;
      }
      lines.push_back(std::move(save));
    }
    lines.insert(lines.end(), tb.lines.begin(), tb.lines.end());
    lines.emplace_back(".end");
    return diag::Done{};
  }
};

/// The bundled descriptor of `pdk`, or nullopt (no PDK, or one without a
/// bundled descriptor).
std::optional<ModelDescriptor> descriptor_of(std::string_view pdk) {
  if (pdk.empty()) {
    return std::nullopt;
  }
  auto loaded = ModelDescriptor::load(pdk);
  return loaded.ok() ? std::optional{std::move(loaded.value())} : std::nullopt;
}

constexpr std::array<std::string_view, 5> kBundledPdks{"sky130A", "sky130B", "gf180mcuC", "gf180mcuD", "sg13g2"};

/// "Model library resolution" rules 5 and 6 (M9 R7): the model folder of
/// the testbench's descriptor below the PDK store (without a PDK: of every
/// bundled descriptor present there), then the project folder.
std::vector<std::string> search_dirs(const Testbench& tb, const DeckContext& context) {
  std::vector<std::string> dirs;
  if (!context.pdk_store.empty()) {
    if (const auto d = descriptor_of(tb.pdk)) {
      dirs.push_back(model_dir(*d, context.pdk_store));
    } else if (tb.pdk.empty()) {
      for (const std::string_view pdk : kBundledPdks) {
        const std::string dir = model_dir(*descriptor_of(pdk), context.pdk_store);
        if (context.files->exists(dir)) {
          dirs.push_back(dir);
        }
      }
    }
  }
  if (!context.project_dir.empty()) {
    dirs.push_back(context.project_dir);
  }
  return dirs;
}

/// The include context of a raw deck (its first line a title, itself the
/// first level) or of a spice source's DUT include line (not a file: the
/// DUT file is the first level). Warnings go to `warnings`.
deck::IncludeContext include_context(const Testbench& tb, const DeckContext& context, std::string source, bool raw,
                                     std::vector<diag::Diagnostic>& warnings) {
  deck::IncludeContext out;
  out.files = context.files;
  out.base_dir = context.base_dir;
  out.limits = context.limits;
  out.source = std::move(source);
  out.pdk_store = context.pdk_store;
  out.title = raw;
  out.depth = raw ? std::size_t{1} : std::size_t{0};
  out.search_dirs = search_dirs(tb, context);
  if (const auto d = descriptor_of(tb.pdk); d && !context.pdk_store.empty()) {
    out.pdk_path = (std::filesystem::path{context.pdk_store} / d->variant).lexically_normal().generic_string();
  }
  out.comment_unresolved = context.schematic_source;
  out.warnings = &warnings;
  return out;
}

/// Sanitises, validates and delivers `lines` into `out`.
diag::Outcome<PreparedDeck> finish(std::vector<std::string> lines, bool raw, bool allow_control, PreparedDeck out,
                                   const DeckLimits& limits) {
  // M9 R2 review: a line holding a line break would pass sanitisation as
  // one line and still be hashed like the lines it holds.
  if (diag::Status breaks = deck::check_line_breaks(lines); !breaks.ok()) {
    return breaks.error();
  }
  if (diag::Status clean = deck::sanitise(lines, allow_control, out.diagnostics); !clean.ok()) {
    return clean.error();
  }
  if (diag::Status valid = deck::validate(lines, raw); !valid.ok()) {
    return valid.error();
  }
  out.lines = deck::split_long_lines(lines);
  if (deck::deck_bytes(out.lines) > limits.max_deck_bytes) {
    return diag::make("SIM-DECK-003", "prepared deck larger than the limit of " + std::to_string(limits.max_deck_bytes) +
                                          " bytes");
  }
  pdk::Sha256 hash;
  for (const std::string& line : out.lines) {
    hash.update(line);
    hash.update("\n");
  }
  out.sha256 = hash.finish_hex();
  return out;
}

diag::Outcome<PreparedDeck> prepare_raw(const Testbench& tb, const DeckContext& context) {
  std::vector<std::string> deck_lines = tb.lines;
  if (!tb.model_lines.empty()) {
    // M9 R4: the descriptor's model lines follow the title line.
    const auto at = deck_lines.empty() ? deck_lines.end() : deck_lines.begin() + 1;
    deck_lines.insert(at, tb.model_lines.begin(), tb.model_lines.end());
  }
  PreparedDeck out;
  auto lines = deck::inline_includes(deck_lines, include_context(tb, context, "raw deck", true, out.diagnostics));
  if (!lines.ok()) {
    return lines.error();
  }
  return finish(std::move(lines.value()), true, tb.allow_control, std::move(out), context.limits);
}

diag::Outcome<PreparedDeck> prepare_spice(const Testbench& tb, const DeckContext& context) {
  std::filesystem::path file{tb.dut.name};
  if (file.is_relative()) {
    file = std::filesystem::path{context.base_dir} / file;
  }
  const std::string include = ".include \"" + file.lexically_normal().generic_string() + "\"";
  PreparedDeck out;
  auto dut = deck::inline_includes({include}, include_context(tb, context, tb.name, false, out.diagnostics));
  if (!dut.ok()) {
    return dut.error();
  }
  const auto ports = subckt_ports(dut.value(), tb.subckt);
  if (!ports) {
    return diag::make("SIM-DECK-013", "subcircuit " + tb.subckt + " is not defined in " + tb.dut.name);
  }
  return deck::compose_dut(tb, deck::DutText{std::move(dut.value()), *ports, {}}, std::move(out), context.limits);
}

}  // namespace

namespace deck {

diag::Outcome<PreparedDeck> compose_dut(const Testbench& tb, DutText dut, PreparedDeck out, const DeckLimits& limits) {
  Composer composer{tb, out, {}};
  (void)composer.header();
  composer.lines.insert(composer.lines.end(), std::make_move_iterator(dut.lines.begin()),
                        std::make_move_iterator(dut.lines.end()));
  if (diag::Status s = composer.instance(dut.ports, dut.port_nodes); !s.ok()) {
    return s.error();
  }
  return finish(std::move(composer.lines), false, tb.allow_control, std::move(out), limits);
}

}  // namespace deck

diag::Status check_limits(const DeckLimits& limits) {
  const DeckLimits defaults;
  const std::array<std::tuple<const char*, std::size_t, std::size_t>, 4> settings = {{
      {"deck size", limits.max_deck_bytes, defaults.max_deck_bytes},
      {"include depth", limits.max_include_depth, defaults.max_include_depth},
      {"include count", limits.max_includes, defaults.max_includes},
      {"net map", limits.max_map_entries, defaults.max_map_entries},
  }};
  for (const auto& [name, value, fallback] : settings) {
    if (value == 0 || value > 2 * fallback) {
      return diag::make("SIM-DECK-017", std::string{name} + " limit " + std::to_string(value) +
                                            " is zero or above twice its default " + std::to_string(fallback));
    }
  }
  return diag::Done{};
}

diag::Outcome<std::string> stimulus_line(const Stimulus& s) {
  const char type = s.name.empty() ? '\0' : static_cast<char>(s.name.front() & ~0x20);
  if (type != 'V' && type != 'I') {
    return bad_source(s, "the name must start with V or I");
  }
  if (s.plus.empty() || s.minus.empty()) {
    return bad_source(s, "a node is missing");
  }
  if (auto error = check_counts(s)) {
    return *error;
  }
  if (auto error = check_values(s)) {
    return *error;
  }
  std::string line = s.name + " " + s.plus + " " + s.minus + " " + waveform(s);
  if (s.ac_magnitude) {
    line += " AC " + format_g12(*s.ac_magnitude);
    if (s.ac_phase) {
      line += " " + format_g12(*s.ac_phase);
    }
  }
  return line;
}

namespace {

diag::Outcome<PreparedDeck> prepare_source(const Testbench& testbench, const DeckContext& context) {
  using Kind = CircuitSource::Kind;
  if (testbench.dut.kind == Kind::layout) {
    return prepare_layout(testbench, context);
  }
  if (testbench.dut.kind == Kind::schematic) {
    // M9 R5 (SCHEMSIM, task 16.1); M9 R7: its deck's unresolved file
    // references are commented out (R7-SIMCORE-2).
    DeckContext schematic = context;
    schematic.schematic_source = true;
    return prepare_schematic(testbench, schematic);
  }
  if (context.files == nullptr) {
    return diag::make("SIM-DECK-013", "deck preparation needs a file system");
  }
  if (diag::Status limits = check_limits(context.limits); !limits.ok()) {
    return limits.error();
  }
  return testbench.dut.kind == Kind::raw ? prepare_raw(testbench, context) : prepare_spice(testbench, context);
}

}  // namespace

diag::Outcome<PreparedDeck> prepare(const Testbench& testbench, const DeckContext& context) {
  auto out = prepare_source(testbench, context);
  if (out.ok()) {
    // M9 R7 (task 13.2): the descriptor in use (init commands, job.json).
    if (auto descriptor = descriptor_of(testbench.pdk)) {
      out.value().descriptor = std::move(*descriptor);
    } else {
      out.value().descriptor.pdk = testbench.pdk;
    }
  }
  return out;
}

}  // namespace hefesto::sim
