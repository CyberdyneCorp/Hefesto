// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Named-argument parsing of plugin commands (see args.hpp; Q-PLUGIN-12).
// Owner: CMD (openspec/changes/m13-plugins design D3, D10).

#include "hefesto/plugin/bridge/args.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <system_error>
#include <utility>

#include "hefesto/cmd/coordinates.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/editor/coordinate_units.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/plugin/bridge/codes.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::plugin::bridge {

namespace {

hefesto::diag::Diagnostic bad(std::string_view name, std::string text) {
  return hefesto::diag::make(codes::kBadArgument, "argument -" + std::string{name} + ": " + std::move(text));
}

std::string quoted(std::string_view text) {
  constexpr std::size_t kShown = 64;
  return "\"" + std::string{text.substr(0, kShown)} + (text.size() > kShown ? "...\"" : "\"");
}

// The length of the UTF-8 sequence that starts with `lead`, 0 if invalid.
std::size_t sequence_length(unsigned char lead) noexcept {
  if (lead < 0x80U) {
    return 1;
  }
  if (lead >= 0xC2U && lead <= 0xDFU) {
    return 2;
  }
  if (lead >= 0xE0U && lead <= 0xEFU) {
    return 3;
  }
  if (lead >= 0xF0U && lead <= 0xF4U) {
    return 4;
  }
  return 0;
}

// The continuation bytes after `lead` at `text[i]` are valid, with the
// overlong, surrogate and past-U+10FFFF forms refused.
bool valid_sequence(std::string_view text, std::size_t i, std::size_t length) noexcept {
  const auto byte = [&](std::size_t k) { return static_cast<unsigned char>(text[i + k]); };
  for (std::size_t k = 1; k < length; ++k) {
    if ((byte(k) & 0xC0U) != 0x80U) {
      return false;
    }
  }
  const unsigned char lead = byte(0);
  const unsigned char second = length > 1 ? byte(1) : 0;
  if (lead == 0xE0U && second < 0xA0U) {
    return false;  // overlong
  }
  if (lead == 0xEDU && second > 0x9FU) {
    return false;  // surrogate
  }
  if (lead == 0xF0U && second < 0x90U) {
    return false;  // overlong
  }
  return !(lead == 0xF4U && second > 0x8FU);  // past U+10FFFF
}

hefesto::diag::Outcome<ArgValue> parse_integer(const ArgSpec& spec, std::string_view text) {
  std::int64_t value = 0;
  const char* end = text.data() + text.size();
  const auto [ptr, ec] = std::from_chars(text.data(), end, value);
  if (text.empty() || ec != std::errc{} || ptr != end) {
    return bad(spec.name, quoted(text) + " is not a decimal integer that fits in 64 bits");
  }
  return ArgValue{spec.type, value};
}

hefesto::diag::Outcome<ArgValue> parse_real(const ArgSpec& spec, std::string_view text) {
  // A decimal or exponent number only: no leading blanks, hex floats,
  // `inf` or `nan` (std::from_chars for doubles needs macOS 26).
  constexpr std::string_view kNumberChars = "0123456789+-.eE";
  const bool plain = !text.empty() && text.find_first_not_of(kNumberChars) == std::string_view::npos;
  const std::string copy{text};
  char* end = nullptr;
  const double value = plain ? std::strtod(copy.c_str(), &end) : 0.0;
  if (!plain || end != copy.c_str() + copy.size() || !std::isfinite(value)) {
    return bad(spec.name, quoted(text) + " is not a finite number");
  }
  return ArgValue{spec.type, value};
}

hefesto::diag::Outcome<ArgValue> parse_boolean(const ArgSpec& spec, std::string_view text) {
  // Tcl's boolean words (Tcl_GetBoolean without the unique abbreviations).
  constexpr std::array<std::pair<std::string_view, bool>, 8> kWords = {
      {{"1", true}, {"0", false}, {"true", true}, {"false", false}, {"yes", true}, {"no", false}, {"on", true},
       {"off", false}}};
  std::string lower{text};
  std::transform(lower.begin(), lower.end(), lower.begin(),
                 [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
  for (const auto& [word, value] : kWords) {
    if (lower == word) {
      return ArgValue{spec.type, value};
    }
  }
  return bad(spec.name, quoted(text) + " is not a boolean (1 0 true false yes no on off)");
}

hefesto::diag::Outcome<ArgValue> parse_coord(const ArgSpec& spec, std::string_view text, const ParseContext& context) {
  if (context.editor == nullptr) {
    return parse_integer(ArgSpec{spec.name, ArgType::coord, spec.required, {}, {}}, text);
  }
  // The `box` command's coordinate syntax; its "assuming 0" warning for a
  // word that is not a coordinate is a refusal here.
  hefesto::diag::CollectingSink warnings;
  const hefesto::cmd::CoordinateUnits units = editor::coordinate_units(*context.editor, context.magic_compat);
  const auto value = hefesto::cmd::parse_distance(text, units, hefesto::cmd::DistanceRequest{}, &warnings);
  if (text.empty() || !value.ok() || !warnings.snapshot().empty()) {
    return bad(spec.name, quoted(text) + " is not a coordinate");
  }
  return ArgValue{spec.type, std::int64_t{value.value()}};
}

hefesto::diag::Outcome<ArgValue> parse_layer(const ArgSpec& spec, std::string_view text, const ParseContext& context) {
  if (context.editor == nullptr || context.editor->technology == nullptr) {
    return bad(spec.name, "no technology is loaded");
  }
  const tech::Technology& technology = *context.editor->technology;
  const auto found = technology.find_type(text);
  if (text.empty() || !found.ok()) {
    return bad(spec.name, quoted(text) + " is not a layer of the current technology");
  }
  return ArgValue{spec.type, std::string{technology.type_name(*found.id)}};
}

hefesto::diag::Outcome<ArgValue> parse_cell(const ArgSpec& spec, std::string_view text, const ParseContext& context) {
  const db::CellDef* def = context.editor != nullptr ? context.editor->cells.find(text) : nullptr;
  if (def == nullptr || def->flags().internal) {
    return bad(spec.name, quoted(text) + " is not a loaded cell");
  }
  return ArgValue{spec.type, std::string{text}};
}

hefesto::diag::Outcome<ArgValue> parse_enumeration(const ArgSpec& spec, std::string_view text) {
  if (std::find(spec.enum_values.begin(), spec.enum_values.end(), text) == spec.enum_values.end()) {
    std::string choices;
    for (const auto& v : spec.enum_values) {
      choices += (choices.empty() ? "" : " ") + v;
    }
    return bad(spec.name, quoted(text) + " is not one of: " + choices);
  }
  return ArgValue{spec.type, std::string{text}};
}

const ArgSpec* find_spec(const Schema& schema, std::string_view name, std::size_t& index) {
  for (std::size_t i = 0; i < schema.args.size(); ++i) {
    if (schema.args[i].name == name) {
      index = i;
      return &schema.args[i];
    }
  }
  return nullptr;
}

// The given words into `given` (one word per schema argument): the
// unknown, repeated and value-less names are refused here.
hefesto::diag::Status collect_given(const Schema& schema, std::span<const std::string> args,
                           std::vector<std::optional<std::string_view>>& given) {
  for (std::size_t i = 0; i < args.size(); i += 2) {
    const std::string_view word = args[i];
    const std::string_view name = word.size() > 1 && word.front() == '-' ? word.substr(1) : std::string_view{};
    std::size_t index = 0;
    if (name.empty() || find_spec(schema, name, index) == nullptr) {
      return hefesto::diag::make(codes::kBadArgument, "unknown argument " + quoted(word) + " (arguments are -<name> <value>)");
    }
    if (given[index]) {
      return bad(name, "given twice");
    }
    if (i + 1 >= args.size()) {
      return bad(name, "has no value");
    }
    given[index] = args[i + 1];
  }
  return hefesto::diag::Done{};
}

}  // namespace

std::string_view arg_type_name(ArgType type) noexcept {
  constexpr std::array<std::string_view, 8> kNames = {"int", "double", "string", "bool",
                                                      "coord", "layer", "cell", "enum"};
  return kNames.at(static_cast<std::size_t>(type));
}

bool valid_utf8_without_nul(std::string_view text) noexcept {
  std::size_t i = 0;
  while (i < text.size()) {
    const auto lead = static_cast<unsigned char>(text[i]);
    const std::size_t length = sequence_length(lead);
    if (lead == 0 || length == 0 || i + length > text.size() || !valid_sequence(text, i, length)) {
      return false;
    }
    i += length;
  }
  return true;
}

hefesto::diag::Outcome<ArgValue> parse_value(const ArgSpec& spec, std::string_view text, const ParseContext& context) {
  if (text.size() > kMaxStringArgBytes) {
    return bad(spec.name, "the value is longer than 1 MiB");
  }
  if (!valid_utf8_without_nul(text)) {
    return bad(spec.name, "the value is not UTF-8 text without NUL");
  }
  switch (spec.type) {
    case ArgType::integer:
      return parse_integer(spec, text);
    case ArgType::real:
      return parse_real(spec, text);
    case ArgType::string:
      return ArgValue{spec.type, std::string{text}};
    case ArgType::boolean:
      return parse_boolean(spec, text);
    case ArgType::coord:
      return parse_coord(spec, text, context);
    case ArgType::layer:
      return parse_layer(spec, text, context);
    case ArgType::cell:
      return parse_cell(spec, text, context);
    case ArgType::enumeration:
      return parse_enumeration(spec, text);
  }
  return bad(spec.name, "unknown argument type");
}

hefesto::diag::Outcome<ArgList> parse_args(const Schema& schema, std::span<const std::string> args,
                                  const ParseContext& context) {
  std::vector<std::optional<std::string_view>> given(schema.args.size());
  if (auto collected = collect_given(schema, args, given); !collected.ok()) {
    return collected.error();
  }
  ArgList values(schema.args.size());
  for (std::size_t i = 0; i < schema.args.size(); ++i) {
    const ArgSpec& spec = schema.args[i];
    std::optional<std::string_view> text = given[i];
    if (!text && spec.default_text) {
      text = *spec.default_text;
    }
    if (!text) {
      if (spec.required) {
        return bad(spec.name, "is required");
      }
      continue;
    }
    auto value = parse_value(spec, *text, context);
    if (!value.ok()) {
      return value.error();
    }
    values[i] = std::move(value).value();
  }
  return values;
}

}  // namespace hefesto::plugin::bridge
