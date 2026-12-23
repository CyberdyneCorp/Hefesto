// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SIMDECK. See deck_text.hpp.

#include "sim/deck/deck_text.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <optional>
#include <utility>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/sim/deck/spice_text.hpp"

namespace hefesto::sim::deck {

namespace {

// Q-SIM-9's list, then R10-SEC-5's (approved 2026-12-05): ngspice's other
// commands that start a process or write a file. `set unixcom` is checked
// by forbidden_set, output redirections by outside_redirection.
constexpr std::array<std::string_view, 15> kForbidden = {
    "shell",  "cd",   "codemodel", "osdi",   "pre_osdi", "load",    "source",  "write",
    "wrdata", "quit", "edit",      "aspice", "rspice",   "gnuplot", "hardcopy"};
constexpr std::array<std::string_view, 10> kAnalysisCards = {".op", ".dc", ".ac",  ".tran", ".noise",
                                                             ".tf", ".pz", ".sp", ".pss",  ".disto"};

// M9 R7: the analysis cards as `.control` commands (`tran 1n 10n`).
bool is_control_analysis(std::string_view command) {
  return std::any_of(kAnalysisCards.begin(), kAnalysisCards.end(),
                     [command](std::string_view card) { return card.substr(1) == command; });
}

bool is_blank_or_comment(std::string_view line) {
  const std::size_t at = line.find_first_not_of(" \t\r");
  return at == std::string_view::npos || line[at] == '*';
}

bool is_continuation(std::string_view line) {
  const std::size_t at = line.find_first_not_of(" \t");
  return at != std::string_view::npos && line[at] == '+';
}

std::string where(std::string_view source, std::size_t index) {
  return std::string{source} + ":" + std::to_string(index + 1);
}

std::vector<std::string> split_text(const std::string& text) {
  std::vector<std::string> out;
  std::size_t start = 0;
  while (start < text.size()) {
    std::size_t end = text.find('\n', start);
    if (end == std::string::npos) {
      end = text.size();
    }
    std::string line = text.substr(start, end - start);
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    out.push_back(std::move(line));
    start = end + 1;
  }
  return out;
}

// The first argument after a line's card (a quoted path or a token) and
// the text after it.
std::pair<std::string, std::string_view> first_argument(std::string_view line) {
  const std::size_t start = line.find_first_not_of(" \t");
  const std::size_t card_end = start == std::string_view::npos ? start : line.find_first_of(" \t", start);
  if (card_end == std::string_view::npos) {
    return {};
  }
  std::string_view rest = line.substr(card_end);
  const std::size_t at = rest.find_first_not_of(" \t");
  if (at == std::string_view::npos) {
    return {};
  }
  rest.remove_prefix(at);
  const bool quoted = rest.front() == '"' || rest.front() == '\'';
  const std::size_t from = quoted ? 1 : 0;
  const std::size_t end = quoted ? rest.find(rest.front(), 1) : rest.find_first_of(" \t");
  if (end == std::string_view::npos) {
    return {std::string{rest.substr(from)}, {}};
  }
  return {std::string{rest.substr(from, end - from)}, rest.substr(end + from)};
}

// The file of an `.include` line: a quoted path, or the first token.
std::string include_path(std::string_view line) {
  return first_argument(line).first;
}

// `file` resolved against `dir` when relative, normalised.
std::filesystem::path resolved(const std::string& file, const std::filesystem::path& dir) {
  const std::filesystem::path given{file};
  return (given.is_relative() ? dir / given : given).lexically_normal();
}

// M9 R7: the variable a file reference starts with (`$NAME`), else empty.
std::string_view leading_variable(std::string_view file) {
  if (file.size() < 2 || file.front() != '$') {
    return {};
  }
  std::size_t end = 1;
  while (end < file.size() && (std::isalnum(static_cast<unsigned char>(file[end])) != 0 || file[end] == '_')) {
    ++end;
  }
  return file.substr(0, end);
}

// A file reference after "Model library resolution" (M9 R7): where it
// points and whether a file is there.
struct Reference {
  std::filesystem::path path;
  bool found = false;
};

class Inliner {
 public:
  explicit Inliner(const IncludeContext& context) : context_(context) {}

  /// Inlines `lines` of file `name` at level `depth`; the lines before
  /// `from` (a deck's title) are kept as they are.
  diag::Status walk(const std::vector<std::string>& lines, const std::filesystem::path& dir, std::string_view name,
                    std::size_t depth, std::size_t from) {
    for (std::size_t i = 0; i < lines.size(); ++i) {
      diag::Status status = i < from ? add(lines[i], name) : card(lines[i], dir, where(name, i), name, depth);
      if (!status.ok()) {
        return status;
      }
    }
    return diag::Done{};
  }

  std::vector<std::string> take() { return std::move(out_); }

 private:
  diag::Status card(const std::string& line, const std::filesystem::path& dir, const std::string& at,
                    std::string_view name, std::size_t depth) {
    const std::string kind = card_of(line);
    if (kind == ".include" || kind == ".inc") {
      return include(line, dir, at, name, depth);
    }
    if (kind != ".lib") {
      return add(line, name);
    }
    auto reference = library(line, dir, at, name);
    return reference.ok() ? add(std::move(reference.value()), name) : diag::Status{reference.error()};
  }

  /// A `.lib <file> <section>` line, its file made absolute; a `.lib
  /// <section>` line (a section of a library file) as it is.
  [[nodiscard]] diag::Outcome<std::string> library(const std::string& line, const std::filesystem::path& dir,
                                                   const std::string& at, std::string_view name) const {
    const auto [file, rest] = first_argument(line);
    if (file.empty() || rest.find_first_not_of(" \t") == std::string_view::npos) {
      return line;
    }
    auto reference = resolve(file, dir, name);
    if (!reference.ok()) {
      return reference.error();
    }
    if (!reference.value().found && context_.comment_unresolved) {
      return unresolved(line, file, name);
    }
    const std::filesystem::path& path = reference.value().path;
    if (!below_store(path)) {
      return diag::make("SIM-DECK-016", ".lib file " + path.generic_string() + " is outside the PDK store (" + at + ")");
    }
    if (std::filesystem::path{file}.is_absolute()) {
      return line;
    }
    return ".lib \"" + path.generic_string() + "\"" + std::string{rest};
  }

  /// "Model library resolution" (M9 R7): `$PDK_ROOT`/`$PDKPATH` from the PDK
  /// store, another `$VAR` refused; a relative file next to the including
  /// file, else in the search folders. Not found: the path next to the
  /// including file.
  [[nodiscard]] diag::Outcome<Reference> resolve(const std::string& file, const std::filesystem::path& dir,
                                                 std::string_view name) const {
    const std::string_view variable = leading_variable(file);
    if (!variable.empty()) {
      return expand(file, variable, name);
    }
    Reference first{resolved(file, dir), false};
    first.found = context_.files->exists(first.path);
    if (first.found || std::filesystem::path{file}.is_absolute()) {
      return first;
    }
    for (const std::string& folder : context_.search_dirs) {
      const std::filesystem::path candidate = resolved(file, std::filesystem::path{folder});
      if (context_.files->exists(candidate)) {
        return Reference{candidate, true};
      }
    }
    return first;
  }

  [[nodiscard]] diag::Outcome<Reference> expand(const std::string& file, std::string_view variable,
                                                std::string_view name) const {
    std::string base;
    if (variable == "$PDK_ROOT") {
      base = context_.pdk_store;
    } else if (variable == "$PDKPATH") {
      base = context_.pdk_path.empty() ? context_.pdk_store : context_.pdk_path;
    } else {
      return diag::make("SIM-DECK-023", "Unresolved variable " + std::string{variable} + " in " + std::string{name});
    }
    if (base.empty()) {  // M9 R7 fix pass: never resolved from the filesystem root
      return diag::make("SIM-DECK-023", "Unresolved variable " + std::string{variable} + " in " + std::string{name} +
                                            ": no PDK store");
    }
    const std::filesystem::path path =
        std::filesystem::path{base + file.substr(variable.size())}.lexically_normal();
    return Reference{path, context_.files->exists(path)};
  }

  /// A schematic deck's reference found nowhere: commented out, with a
  /// warning (proposed row R7-SIMCORE-2).
  [[nodiscard]] std::string unresolved(const std::string& line, const std::string& file,
                                       std::string_view name) const {
    if (context_.warnings != nullptr) {
      diag::Diagnostic warning = diag::make("SIM-DECK-024", "Cannot find included file " + file + " (from " +
                                                                std::string{name} + "); the line is commented out");
      warning.severity = diag::Severity::warning;
      context_.warnings->push_back(std::move(warning));
    }
    return "* hefesto unresolved: " + line;
  }

  [[nodiscard]] bool below_store(const std::filesystem::path& path) const {
    std::string store = context_.pdk_store;
    while (store.size() > 1 && store.back() == '/') {
      store.pop_back();
    }
    if (store.empty()) {
      return false;
    }
    const std::filesystem::path relative = path.lexically_relative(std::filesystem::path{store}.lexically_normal());
    return !relative.empty() && *relative.begin() != "..";
  }

  diag::Status include(const std::string& line, const std::filesystem::path& dir, const std::string& at,
                       std::string_view from, std::size_t depth) {
    const std::string file = include_path(line);
    if (file.empty()) {
      return diag::make("SIM-DECK-001", at + ": .include names no file");
    }
    auto reference = resolve(file, dir, from);
    if (!reference.ok()) {
      return reference.error();
    }
    if (!reference.value().found && context_.comment_unresolved) {
      return add(unresolved(line, file, from), from);
    }
    const std::filesystem::path path = reference.value().path;
    if (depth + 1 > context_.limits.max_include_depth) {
      return diag::make("SIM-DECK-002", "include depth limit " + std::to_string(context_.limits.max_include_depth) +
                                            " exceeded by " + path.generic_string() + " (" + at + ")");
    }
    if (++includes_ > context_.limits.max_includes) {
      return diag::make("SIM-DECK-014", "include count limit " + std::to_string(context_.limits.max_includes) +
                                            " exceeded by " + path.generic_string() + " (" + at + ")");
    }
    auto text = context_.files->read_at_most(path, context_.limits.max_deck_bytes + 1);
    if (!text.ok()) {
      return diag::make("SIM-DECK-001", "File not found: " + path.generic_string() + " (" + at + ")");
    }
    const std::string name = path.generic_string();
    if (diag::Status s = add("* hefesto include " + name, name); !s.ok()) {
      return s;
    }
    if (diag::Status s = walk(split_text(text.value()), path.parent_path(), name, depth + 1, 0); !s.ok()) {
      return s;
    }
    return add("* hefesto end include", name);
  }

  diag::Status add(std::string line, std::string_view name) {
    bytes_ += line.size() + 1;
    if (bytes_ > context_.limits.max_deck_bytes) {
      return diag::make("SIM-DECK-003", "prepared deck larger than the limit of " +
                                            std::to_string(context_.limits.max_deck_bytes) + " bytes in " +
                                            std::string{name});
    }
    out_.push_back(std::move(line));
    return diag::Done{};
  }

  const IncludeContext& context_;
  std::vector<std::string> out_;
  std::size_t bytes_ = 0;
  std::size_t includes_ = 0;  // files read so far
};

// The last line of the `.control` section that starts at `from`.
std::size_t control_end(const std::vector<std::string>& lines, std::size_t from) {
  for (std::size_t i = from + 1; i < lines.size(); ++i) {
    if (card_of(lines[i]) == ".endc") {
      return i;
    }
  }
  return lines.size() - 1;
}

// The variable names that a `set` or `setcs` line assigns: ngspice takes
// `set [word [= value]] ...`, with `=` also written against a word. A value
// is skipped, a list value `( a b )` up to its `)`.
std::size_t skip_value(const std::vector<std::string>& words, std::size_t at) {
  if (at >= words.size() || words[at].front() != '(') {
    return at;
  }
  while (at < words.size() && words[at].back() != ')') {
    ++at;
  }
  return at;
}

std::vector<std::string> set_names(std::string_view rest) {
  std::string spaced;
  for (const char c : rest) {
    spaced += c == '=' ? std::string{" = "} : std::string(1, c);
  }
  std::vector<std::string> words;
  for (std::size_t at = spaced.find_first_not_of(" \t\r"); at != std::string::npos;
       at = spaced.find_first_not_of(" \t\r", at)) {
    const std::size_t end = std::min(spaced.find_first_of(" \t\r", at), spaced.size());
    words.push_back(spaced.substr(at, end - at));
    at = end;
  }
  std::vector<std::string> names;
  for (std::size_t i = 0; i < words.size(); ++i) {
    if (words[i] == "=") {
      i = skip_value(words, i + 1);
      continue;
    }
    names.push_back(ascii_lower(words[i]));
  }
  return names;
}

// A variable name that is, or may become, `unixcom`: the name itself, in
// quotes, or one made by `$` substitution.
bool unixcom_name(std::string name) {
  std::erase_if(name, [](char c) { return c == '"' || c == '\''; });
  return name == "unixcom" || name.find('$') != std::string::npos;
}

// `set unixcom` (R10-SEC-5): ngspice then runs every unknown command
// through the shell. Matches `set unixcom`, `set unixcom=1`, `set unixcom
// = 1`, `set a=1 unixcom` and the same with `setcs`, in any case (review
// fix: only the first word after `set` was checked, and `setcs` not at all).
bool forbidden_set(std::string_view line, std::string_view command) {
  if (command != "set" && command != "setcs") {
    return false;
  }
  const std::size_t start = line.find_first_not_of(" \t") + command.size();
  const std::vector<std::string> names = set_names(line.substr(std::min(start, line.size())));
  return std::any_of(names.begin(), names.end(), unixcom_name);
}

// Review fix (R11-SEC-1): ngspice runs a backquoted word through the shell
// (`popen`), an alias can name a forbidden command, and a `$` command word
// is substituted before it runs. The command that is refused, or nullopt.
std::optional<std::string> forbidden_indirection(std::string_view line, const std::string& command) {
  if (is_blank_or_comment(line)) {
    return std::nullopt;
  }
  if (line.find('`') != std::string_view::npos) {
    return std::string{"`"};
  }
  if (command == "alias" || command.find('$') != std::string::npos) {
    return command;
  }
  return std::nullopt;
}

// The words of a control line outside quotes, with `>`, `>>`, `>&` and
// `>>&` split off as words of their own (ngspice's command parser takes
// them as output redirection, also when written against a word).
// The quote in force after `c`: an opening `"` or `'`, or none after the
// closing one.
char quote_after(char quote, char c) {
  if (quote == 0) {
    return c == '"' || c == '\'' ? c : char{0};
  }
  return c == quote ? char{0} : quote;
}

std::vector<std::string> control_words(std::string_view line) {
  std::vector<std::string> words{std::string{}};
  char quote = 0;
  for (std::size_t i = 0; i < line.size(); ++i) {
    const char c = line[i];
    if (quote != 0 || (c != ' ' && c != '\t' && c != '>')) {
      quote = quote_after(quote, c);
      words.back().push_back(c);
      continue;
    }
    if (!words.back().empty()) {
      words.emplace_back();
    }
    if (c == '>') {
      const std::size_t end = std::min(line.find_first_not_of(">&", i), line.size());
      words.back() = std::string{line.substr(i, end - i)};
      i = end - 1;
      words.emplace_back();
    }
  }
  if (words.back().empty()) {
    words.pop_back();
  }
  return words;
}

// A redirection target outside the job folder (the engine's working
// folder): empty, absolute, from the home folder, from a variable, or with
// a `..` part.
bool outside_job_folder(std::string_view target) {
  if (target.size() >= 2 && (target.front() == '"' || target.front() == '\'') && target.back() == target.front()) {
    target = target.substr(1, target.size() - 2);
  }
  if (target.empty() || target.front() == '/' || target.front() == '\\' || target.front() == '~' ||
      target.find('$') != std::string_view::npos || (target.size() > 1 && target[1] == ':')) {
    return true;
  }
  std::size_t start = 0;
  for (std::size_t end = target.find_first_of("/\\"); end != std::string_view::npos;
       start = end + 1, end = target.find_first_of("/\\", start)) {
    if (target.substr(start, end - start) == "..") {
      return true;
    }
  }
  return target.substr(start) == "..";
}

// The first output redirection of a control line whose target is outside
// the job folder (R10-SEC-5).
std::optional<std::string> outside_redirection(std::string_view line) {
  const std::vector<std::string> words = control_words(line);
  for (std::size_t i = 0; i < words.size(); ++i) {
    if (words[i].front() != '>') {
      continue;
    }
    const std::string target = i + 1 < words.size() ? words[i + 1] : std::string{};
    if (outside_job_folder(target)) {
      return target.empty() ? words[i] : words[i] + " " + target;
    }
  }
  return std::nullopt;
}

std::optional<diag::Diagnostic> forbidden_command(const std::vector<std::string>& lines, std::size_t from,
                                                  std::size_t to) {
  for (std::size_t i = from + 1; i < to; ++i) {
    const std::string command = card_of(lines[i]);
    if (std::find(kForbidden.begin(), kForbidden.end(), command) != kForbidden.end()) {
      return diag::make("SIM-DECK-004", "Control command '" + command + "' is not allowed in simulation decks");
    }
    if (forbidden_set(lines[i], command)) {
      return diag::make("SIM-DECK-004", "Control command 'set unixcom' is not allowed in simulation decks");
    }
    if (const auto indirect = forbidden_indirection(lines[i], command)) {
      return diag::make("SIM-DECK-004", "Control command '" + *indirect + "' is not allowed in simulation decks");
    }
    if (const auto redirection = outside_redirection(lines[i])) {
      return diag::make("SIM-DECK-004", "Output redirection '" + *redirection +
                                            "' outside the job folder is not allowed in simulation decks");
    }
  }
  return std::nullopt;
}

// The subcircuit an `X` instance calls: its last token that is not a
// parameter (`w=1u`, or anything after `params:`).
std::string called_subckt(std::string_view text) {
  std::string last;
  std::string token;
  std::size_t count = 0;
  const auto flush = [&] {
    if (!token.empty()) {
      const std::string lower = ascii_lower(token);
      if (lower == "params:") {
        count = 1U << 30U;
      } else if (token.find('=') == std::string::npos && count < (1U << 30U)) {
        last = lower;
        ++count;
      }
      token.clear();
    }
  };
  for (const char c : text) {
    if (c == ' ' || c == '\t') {
      flush();
    } else {
      token.push_back(c);
    }
  }
  flush();
  return count >= 2 ? last : std::string{};
}

struct Structure {
  std::vector<std::string> defined;
  std::vector<std::pair<std::size_t, std::string>> calls;  // line, subckt
  std::vector<std::pair<std::size_t, std::string>> open;   // .subckt stack
  bool has_lib = false;
  bool has_analysis = false;
};

std::optional<diag::Diagnostic> scan_card(const LogicalLine& line, Structure& s) {
  const std::string card = card_of(line.text);
  const std::vector<std::string> tokens = spice_tokens(line.text);
  if (card == ".subckt") {
    const std::string name = tokens.size() > 1 ? ascii_lower(tokens[1]) : std::string{};
    s.defined.push_back(name);
    s.open.emplace_back(line.first, name);
  } else if (card == ".ends") {
    if (s.open.empty()) {
      return diag::make("SIM-DECK-006", ".ends at line " + std::to_string(line.first + 1) + " has no matching .subckt");
    }
    s.open.pop_back();
  } else if (card == ".lib") {
    s.has_lib = true;
  } else if (std::find(kAnalysisCards.begin(), kAnalysisCards.end(), card) != kAnalysisCards.end()) {
    s.has_analysis = true;
  } else if (card.starts_with("x")) {
    s.calls.emplace_back(line.first, called_subckt(line.text));
  }
  return std::nullopt;
}

diag::Status check_calls(const Structure& s) {
  if (s.has_lib) {
    return diag::Done{};  // PDK subcircuits are exempt and resolved by the engine
  }
  for (const auto& [index, name] : s.calls) {
    if (std::find(s.defined.begin(), s.defined.end(), name) == s.defined.end()) {
      return diag::make("SIM-DECK-007", "undefined subcircuit '" + name + "' called at line " +
                                            std::to_string(index + 1));
    }
  }
  return diag::Done{};
}

diag::Status check_raw(const std::vector<std::string>& lines, const Structure& s) {
  if (!s.has_analysis) {
    return diag::make("SIM-DECK-008", "Deck has no analysis");
  }
  for (auto it = lines.rbegin(); it != lines.rend(); ++it) {
    if (!is_blank_or_comment(*it)) {
      if (card_of(*it) == ".end") {
        return diag::Done{};
      }
      break;
    }
  }
  return diag::make("SIM-DECK-009", "Deck does not end with .end");
}

}  // namespace

std::string card_of(std::string_view text) {
  const std::size_t start = text.find_first_not_of(" \t");
  if (start == std::string_view::npos) {
    return {};
  }
  const std::size_t end = text.find_first_of(" \t\r", start);
  return ascii_lower(text.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start));
}

std::vector<LogicalLine> logical_lines(const std::vector<std::string>& lines, std::size_t from) {
  std::vector<LogicalLine> out;
  for (std::size_t i = from; i < lines.size(); ++i) {
    if (is_blank_or_comment(lines[i])) {
      continue;
    }
    if (is_continuation(lines[i]) && !out.empty()) {
      const std::string& line = lines[i];
      out.back().text += " " + line.substr(line.find('+') + 1);
      out.back().last = i;
      continue;
    }
    out.push_back(LogicalLine{i, i, lines[i]});
  }
  return out;
}

diag::Outcome<std::vector<std::string>> inline_includes(const std::vector<std::string>& lines,
                                                        const IncludeContext& context) {
  Inliner inliner{context};
  const std::size_t from = context.title ? 1 : 0;
  if (diag::Status s = inliner.walk(lines, std::filesystem::path{context.base_dir}, context.source, context.depth, from);
      !s.ok()) {
    return s.error();
  }
  return inliner.take();
}

diag::Status sanitise(std::vector<std::string>& lines, bool allow_control, std::vector<diag::Diagnostic>& warnings) {
  std::vector<std::string> out;
  out.reserve(lines.size());
  for (std::size_t i = 0; i < lines.size(); ++i) {
    if (i == 0 || card_of(lines[i]) != ".control") {  // line 0: the title, which ngspice never parses
      out.push_back(std::move(lines[i]));
      continue;
    }
    const std::size_t end = control_end(lines, i);
    if (auto refused = forbidden_command(lines, i, end)) {
      return std::move(*refused);
    }
    if (allow_control) {
      for (std::size_t j = i; j <= end; ++j) {
        out.push_back(std::move(lines[j]));
      }
    } else {
      diag::Diagnostic warning = diag::make("SIM-DECK-005", "Removed .control section (lines " +
                                                                std::to_string(i + 1) + "-" + std::to_string(end + 1) +
                                                                ")");
      warning.severity = diag::Severity::warning;
      warnings.push_back(std::move(warning));
    }
    i = end;
  }
  lines = std::move(out);
  return diag::Done{};
}

diag::Status validate(const std::vector<std::string>& lines, bool raw) {
  Structure s;
  bool control = false;
  for (const LogicalLine& line : logical_lines(lines, 1)) {
    const std::string card = card_of(line.text);
    if (card == ".control" || card == ".endc") {
      control = card == ".control";
      continue;
    }
    if (control) {
      // M9 R7: an analysis command of a kept `.control` section.
      s.has_analysis = s.has_analysis || is_control_analysis(card);
      continue;
    }
    if (auto error = scan_card(line, s)) {
      return *error;
    }
  }
  if (!s.open.empty()) {
    return diag::make("SIM-DECK-006", ".subckt " + s.open.back().second + " at line " +
                                          std::to_string(s.open.back().first + 1) + " is missing its .ends");
  }
  if (diag::Status calls = check_calls(s); !calls.ok()) {
    return calls;
  }
  return raw ? check_raw(lines, s) : diag::Status{diag::Done{}};
}

namespace {

// One card as delivery lines: continuation lines at space boundaries.
void split_card(std::string_view rest, std::vector<std::string>& out) {
  std::string_view prefix;
  while (prefix.size() + rest.size() > kMaxDeliveredLine) {
    const std::size_t room = kMaxDeliveredLine - prefix.size();
    std::size_t cut = rest.rfind(' ', room);
    if (cut == std::string_view::npos || cut == 0) {
      cut = room;
    }
    out.push_back(std::string{prefix} + std::string{rest.substr(0, cut)});
    rest.remove_prefix(cut);
    prefix = "+";
  }
  out.push_back(std::string{prefix} + std::string{rest});
}

}  // namespace

std::vector<std::string> split_long_lines(const std::vector<std::string>& lines) {
  std::vector<std::string> out;
  out.reserve(lines.size());
  for (std::size_t i = 0; i < lines.size(); ++i) {
    // M9 R2 review: a `+` line after a comment (or the title) would join
    // the previous card, so these are cut instead.
    if (i == 0 || is_blank_or_comment(lines[i])) {
      out.push_back(lines[i].substr(0, kMaxDeliveredLine));
    } else {
      split_card(lines[i], out);
    }
  }
  return out;
}

diag::Status check_line_breaks(const std::vector<std::string>& lines) {
  static constexpr std::string_view kBreaks{"\n\r\0", 3};
  for (std::size_t i = 0; i < lines.size(); ++i) {
    if (lines[i].find_first_of(kBreaks) != std::string::npos) {
      return diag::make("SIM-DECK-015", "line " + std::to_string(i + 1) +
                                            " of the deck holds a newline, carriage return or NUL character");
    }
  }
  return diag::Done{};
}

std::size_t deck_bytes(const std::vector<std::string>& lines) {
  std::size_t n = 0;
  for (const std::string& line : lines) {
    n += line.size() + 1;
  }
  return n;
}

}  // namespace hefesto::sim::deck
