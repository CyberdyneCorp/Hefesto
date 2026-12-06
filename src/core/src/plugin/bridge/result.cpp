// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Plugin command results and the canonical log line (see result.hpp).
// Owner: CMD (openspec/changes/m13-plugins design D3, D10).

#include "hefesto/plugin/bridge/result.hpp"

#include <type_traits>
#include <utility>
#include <variant>

#include "hefesto/plugin/bridge/codes.hpp"

namespace hefesto::plugin::bridge {

bool ResultBudget::take_element(std::size_t bytes) noexcept {
  if (elements_ >= kMaxResultElements) {
    return false;
  }
  ++elements_;
  return take_bytes(bytes);
}

bool ResultBudget::take_bytes(std::size_t bytes) noexcept {
  if (bytes > kMaxResultBytes - bytes_) {
    return false;
  }
  bytes_ += bytes;
  return true;
}

hefesto::diag::Diagnostic result_too_large(std::string_view command) {
  return hefesto::diag::make(codes::kResultTooLarge, std::string{command} +
                                                ": the result is larger than 1000000 list elements or 64 MiB of "
                                                "text; the call failed");
}

std::string format_result(const hefesto::cmd::Value& value) {
  // cmd::Value's Tcl form is the Q-PLUGIN-13 form: shortest round-trip
  // doubles with ".0" on integral values, and Tcl list quoting.
  return value.to_string();
}

std::string format_arg(const ArgValue& value) {
  if (value.type == ArgType::coord) {
    // Internal units with the `i` suffix, so the logged line replays the
    // same whatever `units` and `snap` say when it is replayed.
    return std::to_string(std::get<std::int64_t>(value.data)) + "i";
  }
  return std::visit(
      [](const auto& v) -> std::string {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, bool>) {
          return v ? "1" : "0";
        } else if constexpr (std::is_same_v<T, std::string>) {
          return v;
        } else {
          return hefesto::cmd::Value{v}.to_string();
        }
      },
      value.data);
}

hefesto::cmd::Invocation canonical_invocation(const CommandDesc& desc, const ArgList& values, const hefesto::cmd::Invocation& typed) {
  hefesto::cmd::Invocation logged;
  logged.name = desc.full_name();
  logged.origin = typed.origin;
  logged.source = typed.source;
  for (std::size_t i = 0; i < values.size() && i < desc.schema.args.size(); ++i) {
    if (!values[i]) {
      continue;  // optional, not given, no default
    }
    logged.args.push_back("-" + desc.schema.args[i].name);
    logged.args.push_back(format_arg(*values[i]));
  }
  return logged;
}

std::string canonical_log_line(const CommandDesc& desc, const ArgList& values) {
  return hefesto::cmd::format_command_line(canonical_invocation(desc, values, hefesto::cmd::Invocation{}));
}

}  // namespace hefesto::plugin::bridge
