// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `sim` option table, option and keyword matching, the numeric syntax
// and list arguments (simulation-command "Command and option matching",
// "Subcommand table", "Numeric argument syntax").
//
// Owner: SIMCMD.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/sim/cmd/codes.hpp"
#include "hefesto/sim/cmd/commands.hpp"
#include "sim/cmd/sim_command.hpp"

namespace hefesto::sim {

namespace {

struct OptionRow {
  std::string_view name;
  std::string_view syntax;
};

// "Subcommand table", in its order; the delegated options give the first
// form of their owning capability's table.
constexpr std::array<OptionRow, 38> kOptions{{
    {"testbench", "testbench [new|select|delete|list] [<name>]"},
    {"dut", "dut layout <cell> [-parasitics none|c|rc] [-cthresh <fF>] [-reuse] | dut netlist <file> <subckt> | "
            "dut schematic <file> | dut none <deckfile>"},
    {"bind", "bind [<port> [<node>]]"},
    {"source", "source <name> <n+> <n-> <kind> <params...> [ac <mag> [<phase>]] [-supply] | source delete <name> | "
               "source list"},
    {"extra", "extra add <line> | extra clear | extra list"},
    {"pdk", "pdk [<name>]"},
    {"corner", "corner [<name>] | corner sweep <sections> -temp <list> [-supply <list>] | corner list"},
    {"corners", "corners list [-pdk] | corners sets | corners select <set> | corners define <name> <var>=<word>... "
                "[-temp <t>] [-supply <k>] [-param <p>=<v>]... | corners set <set> <corner...> -temp <list> -supply "
                "<list> | corners set <set> -tuples <c>:<t>:<k>... | corners run [-wait] | corners rerun <run set id> "
                "[-regenerate] [-wait] | corners matrix <run set id>"},
    {"analysis", "analysis add <op|dc|ac|tran|noise|tf> <params...> | analysis clear | analysis list"},
    {"save", "save default|all|all+currents | save <vector...>"},
    {"option", "option <text> | option clear"},
    {"deck", "deck [write <file>]"},
    {"run", "run [-corner <name>|-all] [-wait]"},
    {"sweep", "sweep add <var> lin <start> <stop> -points <n> | sweep add <var> lin <start> <stop> -step <s> | "
              "sweep add <var> dec|oct <start> <stop> <m> | sweep add <var> list <v...> | sweep delete <var> | "
              "sweep clear | sweep list"},
    {"doe", "doe <full|oat|lhs|random> [-points <n>] [-seed <s>] <factor\xE2\x80\xA6> | doe clear"},
    {"runset", "runset run [-keep all|failing|none|measured] [-wait] | runset status [<id>] | runset pause|resume|cancel <id> "
               "| runset list [<testbench>] | runset points <id> | runset rerun <id> <index>"},
    {"mc", "mc [off] | mc set -mode process|mismatch|both [-runs <n>] [-seed <b>] [-nominal on|off] [-stop <h>] "
           "[-failed fail|exclude] | mc param <name> <dist> <args...> [-mismatch] | mc param delete <name> | "
           "mc param list | mc seed <index> | mc run [-wait]"},
    {"status", "status [<job>]"},
    {"pause", "pause <job>|all"},
    {"resume", "resume <job>|all"},
    {"cancel", "cancel <job>|all"},
    {"jobs", "jobs [<testbench>]"},
    {"plots", "plots <job>"},
    {"vectors", "vectors <job> <plot>"},
    {"vector", "vector <job> <plot> <name> [-mode re|im|mag|db|phase] [-columns <n>]"},
    {"measure", "measure <job> <plot> <kind> <vector> <args...>"},
    {"meas", "meas add <name> <plot> <kind> <vector> <args...> [-from <a>] [-to <b>] | meas expr <name> <expression> | meas delete <name> | meas list | meas eval <job>"},
    {"spec", "spec add <measurement> min <lo>|max <hi>|range <lo> <hi>|target <t> <tol> [-scale <x>] [-corners <globs>] | spec override <measurement> <glob> <limit...> | spec delete <measurement> | spec list"},
    {"stats", "stats <run set id> [<measurement>] [-group <g>] | stats yield <run set id> | stats corr <run set id> <col1> <col2> [-spearman] | stats export <run set id> <file> [-format points|statistics|matrix|json] | stats given values <list> [<limit>] [-scale <x>] | stats given spec <value> <limit> [-scale <x>] | stats given yield <passes> <counted> | stats given corr <list> <list> [-spearman] | stats given stop <samples> <h> <failed indices> [-exclude]"},
    {"opt", "opt <subcommand> ..."},
    {"export", "export <job> <file> [-format raw|rawascii|csv] [-plot <p>] [-mode reim|dbphase] [-unpadded] [<vector...>]"},
    {"import", "import <file> [-cell <cell>]"},
    {"probe", "probe [<net>|-selection|-device]"},
    {"view", "view panel add|remove <k> | view trace add|remove <job> <plot> <vector> [-panel <k>] [-mode <m>] | "
             "view axis x|y lin|log | view fit"},
    {"cursor", "cursor a|b [<x>]"},
    {"annotate", "annotate on [<job> [<x>]]|off"},
    {"engine", "engine | engine workers [<n>] | engine reset | engine kill [<point>|off]"},
    {"help", "help"},
}};

double scale_of(char c) {
  switch (c) {
    case 't': return 1e12;
    case 'g': return 1e9;
    case 'k': return 1e3;
    case 'm': return 1e-3;
    case 'u': return 1e-6;
    case 'n': return 1e-9;
    case 'p': return 1e-12;
    case 'f': return 1e-15;
    default: return 0.0;
  }
}

char lower(char c) {
  return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool is_letter(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool is_digit(char c) {
  return c >= '0' && c <= '9';
}

std::size_t skip_digits(std::string_view w, std::size_t i) {
  while (i < w.size() && is_digit(w[i])) {
    ++i;
  }
  return i;
}

/// The length of the float at the start of `w` (sign, digits, fraction,
/// exponent); 0 when there is none.
/// The end of an exponent `e[+-]digits` at `end`, or `end` when there is none.
std::size_t exponent_end(std::string_view w, std::size_t end) {
  if (end >= w.size() || (w[end] != 'e' && w[end] != 'E')) {
    return end;
  }
  std::size_t j = end + 1;
  if (j < w.size() && (w[j] == '+' || w[j] == '-')) {
    ++j;
  }
  return j < w.size() && is_digit(w[j]) ? skip_digits(w, j) : end;
}

std::size_t float_length(std::string_view w) {
  const std::size_t i = !w.empty() && (w[0] == '+' || w[0] == '-') ? 1U : 0U;
  const std::size_t int_end = skip_digits(w, i);
  std::size_t end = int_end;
  if (end < w.size() && w[end] == '.') {
    end = skip_digits(w, end + 1);
  }
  if (int_end == i && end <= int_end + 1) {
    return 0;  // no digit at all
  }
  return exponent_end(w, end);
}

/// The scale of the suffix at the start of `rest` and its length; {1, 0}
/// when `rest` starts with no suffix.
std::pair<double, std::size_t> suffix_of(std::string_view rest) {
  if (rest.size() >= 3 && lower(rest[0]) == 'm' && lower(rest[1]) == 'e' && lower(rest[2]) == 'g') {
    return {1e6, 3};
  }
  if (rest.starts_with("\xC2\xB5")) {  // µ (MICRO SIGN, UTF-8)
    return {1e-6, 2};
  }
  if (!rest.empty()) {
    if (const double s = scale_of(lower(rest[0])); s != 0.0) {
      return {s, 1};
    }
  }
  return {1.0, 0};
}

diag::Diagnostic bad_number(std::string_view word) {
  // Long words are cut in the message; the whole word was refused.
  const std::string shown{word.substr(0, 64)};
  return diag::make(cmd_codes::kBadNumber, "sim: bad number \"" + shown + "\"");
}

}  // namespace

const std::vector<std::string_view>& sim_option_names() {
  static const std::vector<std::string_view> names = [] {
    std::vector<std::string_view> out;
    for (const OptionRow& row : kOptions) {
      out.push_back(row.name);
    }
    return out;
  }();
  return names;
}

diag::Outcome<std::string_view> match_sim_option(std::string_view word) {
  const auto& names = sim_option_names();
  const auto match = cmd::match_name(word, names);
  if (match.status == cmd::LookupStatus::ambiguous) {
    return diag::make(cmd_codes::kAmbiguous, "sim: ambiguous option \"" + std::string{word} + "\"");
  }
  // match_name ignores a leading `magic::`; an option word never has one.
  if (match.status == cmd::LookupStatus::not_found || word.find("::") != std::string_view::npos) {
    return diag::make(cmd_codes::kUnknown, "sim: unknown option \"" + std::string{word} + "\". Use \"sim help\".");
  }
  return names[match.index];
}

diag::Outcome<double> parse_sim_number(std::string_view word) {
  if (word.size() > kMaxNumberChars) {
    return bad_number(word);  // crafted-input limit (standing rule of 2026-11-25)
  }
  const std::size_t n = float_length(word);
  if (n == 0) {
    return bad_number(word);
  }
  const auto [scale, suffix] = suffix_of(word.substr(n));
  if (!std::all_of(word.begin() + static_cast<std::ptrdiff_t>(n + suffix), word.end(), is_letter)) {
    return bad_number(word);
  }
  const std::string text{word.substr(0, n)};
  char* end = nullptr;
  const double value = std::strtod(text.c_str(), &end) * scale;
  if (end != text.c_str() + text.size() || !std::isfinite(value)) {
    return bad_number(word);
  }
  return value;
}

diag::Outcome<std::vector<double>> parse_sim_list(std::string_view word) {
  auto words = cmdimpl::split_list(word);
  if (!words.ok()) {
    return words.error();
  }
  std::vector<double> out;
  out.reserve(words.value().size());
  for (const std::string& w : words.value()) {
    auto v = parse_sim_number(w);
    if (!v.ok()) {
      return v.error();
    }
    out.push_back(v.value());
  }
  return out;
}

namespace cmdimpl {

std::string_view option_syntax(std::string_view option) {
  for (const OptionRow& row : kOptions) {
    if (row.name == option) {
      return row.syntax;
    }
  }
  return option;
}

cmd::Value list_value(const std::vector<std::string>& items) {
  cmd::Value::List list;
  list.reserve(items.size());
  for (const std::string& item : items) {
    list.emplace_back(item);
  }
  return cmd::Value{std::move(list)};
}

namespace {

bool list_space(char c) noexcept {
  return c == ' ' || c == '\t' || c == '\n';
}

/// The number of items split_list makes of `word`: with commas, one more
/// than the commas; with spaces, the runs of other characters (indentation
/// and repeated separators make no item).
std::size_t list_items(std::string_view word, bool spaces) noexcept {
  if (!spaces) {
    return static_cast<std::size_t>(std::count(word.begin(), word.end(), ',')) + 1;
  }
  std::size_t items = 0;
  bool in_item = false;
  for (const char c : word) {
    const bool item = !list_space(c);
    items += (item && !in_item) ? 1U : 0U;
    in_item = item;
  }
  return items;
}

}  // namespace

diag::Outcome<std::vector<std::string>> split_list(std::string_view word) {
  const bool spaces = word.find_first_of(" \t\n") != std::string_view::npos;
  // Count before splitting, so a crafted list allocates nothing (SIM-CMD-010).
  if (list_items(word, spaces) > kMaxListItems) {
    return diag::make(cmd_codes::kListLimit, "sim: list has more than " + std::to_string(kMaxListItems) + " items");
  }
  std::vector<std::string> out;
  std::string current;
  for (const char c : word) {
    if (spaces ? !list_space(c) : c != ',') {
      current += c;
      continue;
    }
    if (!current.empty() || !spaces) {
      out.push_back(std::move(current));
    }
    current.clear();
  }
  if (!current.empty() || !spaces) {
    out.push_back(std::move(current));
  }
  return out;
}

const std::string* Options::get(std::string_view name) const {
  for (const auto& [key, value] : values) {
    if (key == name) {
      return &value;
    }
  }
  return nullptr;
}

bool Options::has(std::string_view name) const {
  return std::find(flags.begin(), flags.end(), name) != flags.end() || get(name) != nullptr;
}

namespace {

/// The option named by `word` (`-name`, any unique prefix) in `with_value`
/// then `flags`; nullopt when it names none.
std::optional<std::pair<std::string, bool>> option_word(std::string_view word,
                                                        const std::vector<std::string_view>& with_value,
                                                        const std::vector<std::string_view>& flags) {
  std::vector<std::string_view> all = with_value;
  all.insert(all.end(), flags.begin(), flags.end());
  const auto index = Call::keyword(word.substr(1), all);
  if (!index) {
    return std::nullopt;
  }
  return std::pair<std::string, bool>{std::string{all[*index]}, *index < with_value.size()};
}

}  // namespace

std::optional<Options> parse_options(const Args& args, std::size_t first,
                                     const std::vector<std::string_view>& with_value,
                                     const std::vector<std::string_view>& flags) {
  Options out;
  for (std::size_t i = first; i < args.size(); ++i) {
    const std::string& word = args[i];
    // A leading `-` followed by a digit or `.` is a negative number.
    const bool is_option = word.size() > 1 && word[0] == '-' && !is_digit(word[1]) && word[1] != '.';
    if (!is_option) {
      out.positional.push_back(word);
      continue;
    }
    const auto named = option_word(word, with_value, flags);
    if (!named) {
      return std::nullopt;
    }
    if (!named->second) {
      out.flags.push_back(named->first);
      continue;
    }
    if (i + 1 >= args.size()) {
      return std::nullopt;
    }
    out.values.emplace_back(named->first, args[++i]);
  }
  return out;
}

}  // namespace cmdimpl

}  // namespace hefesto::sim
