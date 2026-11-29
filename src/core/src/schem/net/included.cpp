// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "Included subcircuit pin order" (capability schematic-netlisting
// "Subcircuit definitions", steps 1-4; both modes of `xschem-compat`): an
// instance whose format has `@pinlist` and whose `spice_sym_def` is set takes
// the port order of the `.subckt` line the definition text (or the file it
// `.include`s) gives for the cell. The included file is resolved as a symbol
// reference from the schematic's folder and read only up to
// kMaxIncludedSubcktBytes (input limit). A failure writes the symbol's pin
// order with a SCHEM-NET-022 warning and, with xschem-compat ON, the line
// xschem prints on stdout (NetlistResult::stdout_text).
//
// Owner: NETLIST.

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/schem/lib/reference.hpp"
#include "hefesto/schem/net/codes.hpp"
#include "netlist_run.hpp"

namespace hefesto::schem::detail {

namespace {

/// The largest included file read (input limit of "Included subcircuit pin
/// order", standing rule of 2026-11-25, recorded 2026-11-28).
constexpr std::size_t kMaxIncludedSubcktBytes = 268'435'456;

bool is_blank_or_lf(char c) noexcept {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

bool is_word_separator(char c) noexcept {
  return c == ' ' || c == '\t' || c == '\r';
}

std::string lower(std::string_view text) {
  std::string out{text};
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

std::string_view trim(std::string_view text) {
  while (!text.empty() && is_blank_or_lf(text.front())) text.remove_prefix(1);
  while (!text.empty() && is_blank_or_lf(text.back())) text.remove_suffix(1);
  return text;
}

/// Step 1: the file name of a definition text starting with `.include`
/// (any letter case, after blanks and LFs), its LFs and surrounding double
/// quotes removed; nullopt for any other text.
std::optional<std::string> include_name(std::string_view text) {
  text = trim(text);
  constexpr std::string_view kInclude = ".include";
  if (text.size() < kInclude.size() || lower(text.substr(0, kInclude.size())) != kInclude) return std::nullopt;
  std::string name;
  for (const char c : text.substr(kInclude.size())) {
    if (c != '\n' && c != '\r') name += c;
  }
  std::string_view view = trim(name);
  if (view.size() >= 2 && view.front() == '"' && view.back() == '"') view = view.substr(1, view.size() - 2);
  return std::string{view};
}

/// Step 2: every LF followed by `+` becomes a space, and the spaces around
/// `=` are removed.
std::string joined_text(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (c == '\n' && i + 1 < text.size() && text[i + 1] == '+') {
      out += ' ';
      ++i;
    } else if (c == '=') {
      while (!out.empty() && is_word_separator(out.back())) out.pop_back();
      out += c;
      while (i + 1 < text.size() && is_word_separator(text[i + 1])) ++i;
    } else {
      out += c;
    }
  }
  return out;
}

std::vector<std::string_view> line_words(std::string_view line) {
  std::vector<std::string_view> out;
  std::size_t i = 0;
  while (i < line.size()) {
    while (i < line.size() && is_word_separator(line[i])) ++i;
    const std::size_t start = i;
    while (i < line.size() && !is_word_separator(line[i])) ++i;
    if (i > start) out.push_back(line.substr(start, i - start));
  }
  return out;
}

/// The ports of the first `.subckt <cell>` line (the name lowercased equal
/// to `cell`): the words after the name up to the first word holding `=` or
/// `param:`, lowercased; nullopt when no line matches.
std::optional<std::vector<std::string>> subckt_ports(std::string_view text, std::string_view cell) {
  const std::string joined = joined_text(text);
  std::string_view rest = joined;
  while (!rest.empty()) {
    const std::size_t lf = std::min(rest.find('\n'), rest.size());
    const auto words = line_words(rest.substr(0, lf));
    rest.remove_prefix(std::min(lf + 1, rest.size()));
    if (words.size() < 2 || lower(words[0]) != ".subckt" || lower(words[1]) != cell) continue;
    std::vector<std::string> ports;
    for (std::size_t i = 2; i < words.size(); ++i) {
      if (words[i].find('=') != std::string_view::npos || lower(words[i]).find("param:") != std::string::npos) break;
      ports.push_back(lower(words[i]));
    }
    return ports;
  }
  return std::nullopt;
}

/// Tcl's reason text for a file that cannot be opened (`no such file or
/// directory`), from the platform error (`...: Permission denied`).
std::string open_reason(const diag::Diagnostic& error) {
  const std::size_t colon = error.text.rfind(": ");
  return colon == std::string::npos ? std::string{"cannot read the file"} : lower(error.text.substr(colon + 2));
}

/// The included file's text, or why it cannot be opened.
struct IncludedFile {
  std::optional<std::string> text;
  std::string reason;
};

IncludedFile read_included(platform::FileSystem& fs, const platform::Path& file) {
  const std::string too_large = "the file is larger than " + std::to_string(kMaxIncludedSubcktBytes) + " bytes";
  if (file.empty() || !fs.exists(file)) return {std::nullopt, "no such file or directory"};
  if (const auto size = fs.size(file); size.ok() && size.value() > kMaxIncludedSubcktBytes) {
    return {std::nullopt, too_large};
  }
  auto read = fs.read_at_most(file, kMaxIncludedSubcktBytes + 1);
  if (!read.ok()) return {std::nullopt, open_reason(read.error())};
  if (read.value().size() > kMaxIncludedSubcktBytes) return {std::nullopt, too_large};
  return {std::move(read).value(), {}};
}

}  // namespace

std::optional<IncludedPorts> NetlistRun::included_ports(const Level& level, const Placed& p, const ElementContext& ctx) {
  const auto format = select_format(ctx, options_.lvs_netlist);
  if (!format || format->find("@pinlist") == std::string::npos) return std::nullopt;
  auto def = p.instance.get("spice_sym_def", ValueForm::decoded);
  if (!def || def->empty()) def = p.symprops.get("spice_sym_def", ValueForm::decoded);
  if (!def || def->empty()) return std::nullopt;
  const std::string cell = cell_of(p.record->symbol);
  const std::string text = sym_def_text(*def, ctx.symname.value_or(cell), p.templ);
  const platform::Path folder = level.document->path.parent_path();
  const std::string key = folder.generic_string() + '\n' + cell + '\n' + text;
  auto [it, inserted] = included_.try_emplace(key);
  if (inserted) it->second = lookup_included(text, cell, folder);
  if (!it->second) return std::nullopt;
  return IncludedPorts{cell, *it->second};
}

/// Steps 1, 2 and 4: the ports, or nullopt after the failure is reported.
std::optional<std::vector<std::string>> NetlistRun::lookup_included(const std::string& text, const std::string& cell,
                                                                    const platform::Path& folder) {
  std::string definition = text;
  if (const auto name = include_name(text)) {
    const ResolvedReference resolved = resolve_reference(*name, folder, env_.search_path, env_.fs);
    IncludedFile file = read_included(env_.fs, resolved.file);
    if (!file.text) {
      const std::string path = resolved.file.empty() ? *name : resolved.file.generic_string();
      included_failure("has_included_subcircuit: error opening file " + path + ": couldn't open \"" + path +
                           "\": " + file.reason,
                       cell + ": spice_sym_def: error opening file " + path + ": " + file.reason +
                           "; symbol port order used");
      return std::nullopt;
    }
    definition = std::move(*file.text);
  }
  auto ports = subckt_ports(definition, cell);
  if (!ports) {
    included_failure("has_included_subcircuit: " + cell + ": no matching .subckt found in spice_sym_def. Ignore",
                     cell + ": no matching .subckt found in spice_sym_def; symbol port order used");
  }
  return ports;
}

void NetlistRun::included_failure(std::string stdout_line, std::string warning) {
  if (compat_) result_.stdout_text += stdout_line + "\n";
  warn(diag::make(net_codes::kIncludedSubckt, std::move(warning)));
}

}  // namespace hefesto::schem::detail
