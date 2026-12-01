// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Magic's text helpers and parameter setters for `iroute` (capability
// router-maze-iroute "Layer and contact parameter tables", "Search,
// verbosity, version and wizard parameters"; design D12). The setters keep
// Magic's messages and its print-after-error behaviour, except that a
// boolean shown without a new value prints no error (Q-LEGACY-36, both
// modes) and an integer that does not fit in an int is refused with the
// non-integer message (Q-LEGACY-120, both modes).
//
// Ported from Magic VLSI 8.3.694 utils/set.c (SetNoisyInt, SetNoisyBool,
// SetNoisyDI), utils/lookup.c (LookupStruct), utils/strdup.c (StrIsInt,
// StrIsNumeric) and irouter/irCommand.c (irSetNoisyAutoInt), Copyright (C)
// 1985, 1987, 1990 the Regents of the University of California (see
// THIRD_PARTY_NOTICES.md).
//
// Owner: IROUTE.

#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <limits>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tech/technology.hpp"
#include "route/iroute/internal.hpp"
#include "tech/build_state.hpp"

namespace hefesto::route::iroute_detail {

namespace {

// LookupStruct's character rule: equal, or the same letter in the other case.
bool same_letter(char table, char word) noexcept {
  const auto t = static_cast<unsigned char>(table);
  const auto w = static_cast<unsigned char>(word);
  return t == w || (std::isalpha(t) != 0 && std::tolower(t) == std::tolower(w));
}

// How `word` matches `entry`: 2 exact, 1 prefix, 0 none (an entry ends at a
// space, as in Magic's tables).
int match_entry(std::string_view word, std::string_view entry) noexcept {
  std::size_t i = 0;
  while (i < word.size() && i < entry.size() && entry[i] != ' ' && same_letter(entry[i], word[i])) {
    ++i;
  }
  if (i < word.size()) {
    return 0;
  }
  return i == entry.size() || entry[i] == ' ' ? 2 : 1;
}

constexpr std::array<std::string_view, 8> kBoolNames = {"yes", "no", "true", "false", "1", "0", "on", "off"};
constexpr std::array<bool, 8> kBoolValues = {true, false, true, false, true, false, true, false};

}  // namespace

int lookup(std::string_view word, std::span<const std::string_view> table) noexcept {
  int match = -2;
  for (std::size_t pos = 0; pos < table.size(); ++pos) {
    const int how = match_entry(word, table[pos]);
    if (how == 2) {
      return static_cast<int>(pos);
    }
    if (how == 1) {
      match = match == -2 ? static_cast<int>(pos) : -1;
    }
  }
  return match;
}

bool str_is_int(std::string_view word) noexcept {
  if (!word.empty() && (word.front() == '-' || word.front() == '+')) {
    word.remove_prefix(1);
  }
  for (const char c : word) {
    if (std::isdigit(static_cast<unsigned char>(c)) == 0) {
      return false;
    }
  }
  return true;
}

std::optional<int> magic_int(std::string_view word) noexcept {
  if (!str_is_int(word)) {
    return std::nullopt;
  }
  const bool negative = !word.empty() && word.front() == '-';
  if (!word.empty() && (word.front() == '-' || word.front() == '+')) {
    word.remove_prefix(1);
  }
  std::int64_t value = 0;
  for (const char c : word) {
    value = value * 10 + (c - '0');
    if (value > std::int64_t{std::numeric_limits<int>::max()} + 1) {
      return std::nullopt;
    }
  }
  value = negative ? -value : value;
  if (value > std::numeric_limits<int>::max() || value < std::numeric_limits<int>::min()) {
    return std::nullopt;
  }
  return static_cast<int>(value);
}

std::optional<bool> magic_bool(std::string_view word) noexcept {
  const int which = lookup(word, kBoolNames);
  if (which < 0) {
    return std::nullopt;
  }
  return kBoolValues[static_cast<std::size_t>(which)];
}

bool str_is_numeric(std::string_view word) {
  const std::string text{word};
  char* end = nullptr;
  (void)std::strtod(text.c_str(), &end);
  return end != text.c_str();
}

std::string int8(std::int64_t value) {
  std::array<char, 48> text{};
  (void)std::snprintf(text.data(), text.size(), "%8lld ", static_cast<long long>(value));
  return text.data();
}

std::string bool8(bool value) {
  return value ? "     YES " : "      NO ";
}

std::string dlong(std::int64_t value) {
  std::array<char, 64> text{};
  (void)std::snprintf(text.data(), text.size(), "%.0f ", static_cast<double>(value));
  return text.data();
}

std::string first20(std::string_view text) {
  return std::string{text.substr(0, 20)};
}

std::string penalty_text(const Penalty& penalty) {
  std::array<char, 400> text{};
  const double scale = static_cast<double>(std::int64_t{1} << penalty.exponent);
  (void)std::snprintf(text.data(), text.size(), "%f", static_cast<double>(penalty.mantissa) / scale);
  return text.data();
}

std::string auto_int(int value) {
  return value == -1 ? std::string{"AUTOMATIC"} : int8(value);
}

std::string window_text(const std::optional<int>& window) {
  return window ? std::to_string(*window) : std::string{"COMMAND"};
}

void Console::print(std::string_view text) {
  if (quiet_) {
    return;
  }
  pending_ += text;
  flush_lines();
}

void Console::flush_lines() {
  const std::size_t end = pending_.rfind('\n');
  if (end == std::string::npos) {
    return;
  }
  sink_.emit(diag::make(report_code_, pending_.substr(0, end)));
  pending_.erase(0, end + 1);
}

void Console::finish() {
  if (pending_.empty()) {
    return;
  }
  diag::Diagnostic partial = diag::make(report_code_, pending_);
  partial.no_newline = true;
  sink_.emit(partial);
  pending_.clear();
}

void Console::error(std::string_view code, std::string text) {
  finish();
  sink_.emit(diag::make(code, std::move(text)));
}

void Console::warn(std::string_view code, std::string text) {
  finish();
  sink_.emit(diag::make(code, std::move(text)));
}

void Console::emit(const diag::Diagnostic& diagnostic) {
  if (quiet_ && diagnostic.severity == diag::Severity::info) {
    return;
  }
  finish();
  sink_.emit(diagnostic);
}

std::string noisy_int(Console& out, int& parm, std::optional<std::string_view> value) {
  if (value) {
    if (const std::optional<int> parsed = magic_int(*value)) {
      parm = *parsed;
    } else {
      out.error(kBadValue, "Noninteger value for integer parameter (\"" + first20(*value) + "\") ignored.");
    }
  }
  return int8(parm);
}

std::string noisy_bool(Console& out, bool& parm, std::optional<std::string_view> value) {
  if (value) {
    const int which = lookup(*value, kBoolNames);
    if (which >= 0) {
      parm = kBoolValues[static_cast<std::size_t>(which)];
    } else if (which == -1) {
      out.error(kBadValue, "Ambiguous boolean value: \"" + std::string{*value} + "\"");
    } else {
      std::string valid = "Valid values are:  ";
      for (const std::string_view name : kBoolNames) {
        valid += " ";
        valid += name;
      }
      out.error(kBadValue, "Unrecognized boolean value: \"" + std::string{*value} + "\"");
      out.error(kBadValue, std::move(valid));
    }
  }
  // Q-LEGACY-36: Magic also reports `Unrecognized boolean value: "(null)"`
  // when no value is given; Hefesto prints nothing then.
  return bool8(parm);
}

std::string noisy_dlong(Console& out, std::int64_t& parm, std::optional<std::string_view> value) {
  if (value) {
    if (const std::optional<int> parsed = magic_int(*value)) {
      parm = *parsed;
    } else {
      out.error(kBadValue, "Noninteger value for integer parameter (\"" + first20(*value) + "\") ignored.");
    }
  }
  return dlong(parm);
}

std::optional<std::string> noisy_auto_int(Console& out, int& parm, std::optional<std::string_view> value) {
  constexpr std::array<std::string_view, 1> kSpecial = {"automatic"};
  if (value) {
    const int which = lookup(*value, kSpecial);
    const std::optional<int> parsed = which == -2 ? magic_int(*value) : std::nullopt;
    if (which == -1) {
      out.error(kBadValue, "Ambiguous value: '" + std::string{*value} + "'");
      out.error(kBadValue, "Value must be 'AUTOMATIC', or a nonnegative integer");
      return std::nullopt;
    }
    if (which == 0) {
      parm = -1;
    } else if (parsed && *parsed >= 0) {
      parm = *parsed;
    } else {
      out.error(kBadValue, "Bad value: \"" + std::string{*value} + "\"");
      out.error(kBadValue, "Value must be 'AUTOMATIC', or a nonnegative integer");
      return std::nullopt;
    }
  }
  return auto_int(parm);
}

int name_type(const tech::Technology& tech, std::string_view name) {
  return tech::name_type(tech.data(), name);
}

std::string long_name(const tech::Technology& tech, tech::TileType type) {
  return std::string{tech.type_name(type)};
}

}  // namespace hefesto::route::iroute_detail
