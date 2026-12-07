// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Reading a plugin's hf_command_desc (see descriptor.hpp).
// Owner: CMD (openspec/changes/m13-plugins design D3, D10).

#include "hefesto/plugin/bridge/descriptor.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/abi/strings.hpp"
#include "hefesto/plugin/abi/struct_reader.hpp"
#include "hefesto/plugin/bridge/registration.hpp"
#include "hefesto/plugin/bridge/result.hpp"

namespace hefesto::plugin::bridge {

namespace {

namespace abi_codes = hefesto::plugin::codes;

hefesto::diag::Diagnostic malformed(std::string text) {
  return hefesto::diag::make(abi_codes::kRegMalformed, std::move(text));
}

hefesto::diag::Diagnostic limit(std::string text) {
  return hefesto::diag::make(abi_codes::kRegLimit, std::move(text));
}

hefesto::diag::Outcome<std::string> text_of(hf_str s, std::size_t cap, std::string_view what) {
  auto checked = abi::check_str(s, cap, what);
  if (!checked.ok()) {
    return checked.error();
  }
  return std::string{checked.value()};
}

hefesto::diag::Outcome<ArgType> arg_type(std::int32_t type) {
  if (type < HF_ARG_INT || type > HF_ARG_ENUM) {
    return malformed("argument type " + std::to_string(type) + " is not one of HF_ARG_*");
  }
  return static_cast<ArgType>(type - HF_ARG_INT);
}

hefesto::diag::Outcome<std::vector<std::string>> enum_values(const hf_arg_desc& arg) {
  if (arg.enum_count > kMaxEnumValues) {
    return limit("an enum argument declares more than 256 values");
  }
  if (arg.enum_count > 0 && arg.enum_values == nullptr) {
    return malformed("enum values: null pointer with a non-zero count");
  }
  std::vector<std::string> values;
  for (std::uint32_t k = 0; k < arg.enum_count; ++k) {
    auto value = text_of(arg.enum_values[k], kMaxEnumValueBytes, "enum value");
    if (!value.ok()) {
      return value.error();
    }
    values.push_back(std::move(value).value());
  }
  if (values.empty()) {
    return malformed("an enum argument declares no values");
  }
  return values;
}

// The default as command-line text; nullopt for NONE.
hefesto::diag::Outcome<std::optional<std::string>> default_text(const hf_value& raw) {
  const auto value = abi::read_struct<hf_value>(&raw);
  if (!value || value->kind == HF_VALUE_NONE) {
    return std::optional<std::string>{};
  }
  switch (value->kind) {
    case HF_VALUE_INT:
      return std::optional<std::string>{std::to_string(value->i)};
    case HF_VALUE_BOOL:
      return std::optional<std::string>{value->i != 0 ? "1" : "0"};
    case HF_VALUE_DOUBLE:
      return std::optional<std::string>{format_result(hefesto::cmd::Value{value->d})};
    case HF_VALUE_STRING: {
      auto text = text_of(value->s, abi::kMaxDescriptorString, "default value");
      if (!text.ok()) {
        return text.error();
      }
      return std::optional<std::string>{std::move(text).value()};
    }
    default:
      return malformed("a default value must be NONE, INT, DOUBLE, STRING or BOOL");
  }
}

hefesto::diag::Outcome<ArgSpec> read_arg(const hf_arg_desc& arg) {
  auto name = text_of(arg.name, abi::kMaxDescriptorString, "argument name");
  if (!name.ok()) {
    return name.error();
  }
  if (!valid_command_name(name.value())) {
    return hefesto::diag::make(abi_codes::kRegBadName, "argument name \"" + name.value().substr(0, 64) +
                                                           "\" does not match [a-z][a-z0-9_]{0,47}");
  }
  if (auto help = abi::check_str(arg.help, abi::kMaxHelpText, "argument help"); !help.ok()) {
    return help.error();
  }
  auto type = arg_type(arg.type);
  if (!type.ok()) {
    return type.error();
  }
  ArgSpec spec{std::move(name).value(), type.value(), arg.required != 0, std::nullopt, {}};
  if (spec.type == ArgType::enumeration) {
    auto values = enum_values(arg);
    if (!values.ok()) {
      return values.error();
    }
    spec.enum_values = std::move(values).value();
  }
  if (!spec.required) {
    auto fallback = default_text(arg.default_value);
    if (!fallback.ok()) {
      return fallback.error();
    }
    spec.default_text = std::move(fallback).value();
  }
  return spec;
}

hefesto::diag::Outcome<Schema> read_schema(const hf_command_desc& desc) {
  if (desc.arg_count > kMaxSchemaArgs) {
    return limit("a command declares more than 32 arguments");
  }
  auto args = abi::read_struct_array<hf_arg_desc>(desc.args, desc.arg_count, "command arguments");
  if (!args.ok()) {
    return args.error();
  }
  Schema schema;
  for (const hf_arg_desc& raw : args.value()) {
    auto spec = read_arg(raw);
    if (!spec.ok()) {
      return spec.error();
    }
    const bool repeated = std::any_of(schema.args.begin(), schema.args.end(),
                                      [&](const ArgSpec& a) { return a.name == spec.value().name; });
    if (repeated) {
      return malformed("argument -" + spec.value().name + " is declared twice");
    }
    schema.args.push_back(std::move(spec).value());
  }
  return schema;
}

}  // namespace

bool valid_command_name(std::string_view name) noexcept {
  constexpr std::size_t kMaxName = 48;
  if (name.empty() || name.size() > kMaxName || name.front() < 'a' || name.front() > 'z') {
    return false;
  }
  return std::all_of(name.begin(), name.end(),
                     [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

hefesto::diag::Outcome<CommandDesc> read_command_desc(const hf_command_desc* raw, std::string_view prefix) {
  const auto desc = abi::read_struct<hf_command_desc>(raw);
  if (!desc) {
    return malformed("command descriptor: null or struct_size below 4 bytes");
  }
  auto name = text_of(desc->name, abi::kMaxDescriptorString, "command name");
  if (!name.ok()) {
    return name.error();
  }
  if (!valid_command_name(name.value())) {
    return hefesto::diag::make(abi_codes::kRegBadName, "command name \"" + name.value().substr(0, 64) +
                                                           "\" does not match [a-z][a-z0-9_]{0,47}");
  }
  auto help = text_of(desc->help, abi::kMaxHelpText, "command help");
  if (!help.ok()) {
    return help.error();
  }
  auto schema = read_schema(*desc);
  if (!schema.ok()) {
    return schema.error();
  }
  CommandDesc out;
  out.prefix = std::string{prefix};
  out.name = std::move(name).value();
  out.help = std::move(help).value();
  out.mutates = (desc->flags & HF_COMMAND_MUTATES) != 0;
  out.schema = std::move(schema).value();
  out.synopsis = out.full_name();
  for (const ArgSpec& a : out.schema.args) {
    const std::string word = "-" + a.name + " <" + std::string{arg_type_name(a.type)} + ">";
    out.synopsis += a.required ? " " + word : " [" + word + "]";
  }
  return out;
}

}  // namespace hefesto::plugin::bridge
