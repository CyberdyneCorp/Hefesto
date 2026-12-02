// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `schematic <file>` circuit source (schematic_source.hpp).
//
// Added in M9 R5 (SCHEMSIM, task 16.1). Owner: SCHEMSIM.

#include "sim/deck/schematic_source.hpp"

#include <optional>
#include <string_view>
#include <utility>

#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/schem/file/save.hpp"
#include "hefesto/schem/lib/symbol_cache.hpp"
#include "hefesto/schem/net/netlist.hpp"
#include "hefesto/schem/session.hpp"

namespace hefesto::sim {

namespace {

platform::Path schematic_file(const Testbench& testbench, const DeckContext& context) {
  platform::Path file{testbench.dut.name};
  if (file.is_relative() && !context.base_dir.empty()) file = platform::Path{context.base_dir} / file;
  return file.lexically_normal();
}

// The open document of `file`, or nullptr.
const schem::Document* open_document(const schem::Session& session, const platform::Path& file) {
  for (const schem::OpenDocument& open : session.documents) {
    if (!open.document.path.empty() && open.document.path.lexically_normal() == file) return &open.document;
  }
  return nullptr;
}

// The deck of `top` (in `folder`), in the session's netlist environment when
// the context has one (Tcl bridge, PDK root, Interrupt: the deck `schematic
// deck` gives; fix pass, review of PR #155), else a bare one.
diag::Outcome<schem::Deck> build(schem::Session& session, const DeckContext& context, const schem::Document& top,
                                 const platform::Path& folder) {
  const compat::CompatSettings compat = session.compat != nullptr ? *session.compat : compat::CompatSettings{};
  schem::SymbolCache symbols;  // the session's cache is left untouched
  if (!context.schematic_environment) {
    const schem::NetlistEnvironment environment{symbols, session.search_path, *context.files, nullptr, {}, 4};
    return schem::build_deck(environment, top, schem::DeckOptions{}, compat);
  }
  std::optional<diag::Outcome<schem::Deck>> deck;
  context.schematic_environment(symbols, folder, [&](const schem::NetlistEnvironment& environment) {
    deck.emplace(schem::build_deck(environment, top, schem::DeckOptions{}, compat));
  });
  return std::move(*deck);
}

}  // namespace

std::vector<std::string> deck_lines(std::string_view text) {
  std::vector<std::string> lines;
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    lines.emplace_back(text.substr(0, end));
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
  }
  return lines;
}

Testbench schematic_raw_testbench(const Testbench& testbench, const schem::Deck& deck) {
  Testbench raw;
  raw.name = testbench.name;
  raw.dut = CircuitSource{CircuitSource::Kind::raw, {}, ParasiticMode::none};
  raw.pdk = testbench.pdk;
  raw.corner = testbench.corner;
  raw.lines = deck_lines(deck.text);
  raw.model_lines = testbench.model_lines;
  // "Control block translation": `.control` blocks are allowed for a
  // schematic source without allowControl.
  raw.allow_control = true;
  raw.extras = testbench.extras;
  return raw;
}

diag::Outcome<PreparedDeck> prepare_schematic_deck(const Testbench& testbench, const schem::Deck& deck,
                                                   const DeckContext& context) {
  // M9 R7 integration: `schematic simulate` comes here directly, so its
  // deck's unresolved file references are commented out too (R7-SIMCORE-2).
  DeckContext schematic = context;
  schematic.schematic_source = true;
  auto prepared = prepare(schematic_raw_testbench(testbench, deck), schematic);
  if (!prepared.ok()) return prepared.error();
  PreparedDeck out = std::move(prepared).value();
  out.diagnostics.insert(out.diagnostics.begin(), deck.diagnostics.begin(), deck.diagnostics.end());
  // M9 R7 (task 16.2): the job runner acts on `echo hefesto-capture <n>`
  // lines through these (R5 open item: they were dropped here).
  out.captures = deck.captures;
  return out;
}

diag::Outcome<PreparedDeck> prepare_schematic(const Testbench& testbench, const DeckContext& context) {
  if (context.files == nullptr || context.editor == nullptr) {
    return diag::make("SIM-DECK-013", "deck preparation of a schematic source needs the editor and a file system");
  }
  schem::Session& session = context.editor->schem;
  const platform::Path file = schematic_file(testbench, context);
  std::optional<schem::Document> loaded;
  const schem::Document* top = open_document(session, file);
  if (top == nullptr) {
    schem::ReadOptions options;
    options.xschem_compat = session.compat == nullptr || session.compat->xschem_compat;
    auto read = schem::load_document(*context.files, file, std::move(options));
    if (!read.ok()) {
      return diag::make("SIM-DECK-001", "cannot read schematic " + file.generic_string() + ": " + read.error().text);
    }
    loaded = std::move(read).value();
    top = &*loaded;
  }
  auto deck = build(session, context, *top, file.parent_path());
  if (!deck.ok()) return deck.error();
  DeckContext raw_context = context;
  raw_context.base_dir = file.parent_path().generic_string();
  return prepare_schematic_deck(testbench, deck.value(), raw_context);
}

}  // namespace hefesto::sim
