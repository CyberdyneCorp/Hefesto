// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Script plugin limit settings (hefesto/plugin/script/limits.hpp).
// Owner: SCRIPT.

#include "hefesto/plugin/script/limits.hpp"

#include <algorithm>
#include <charconv>
#include <string>
#include <system_error>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/plugin/script/codes.hpp"

namespace hefesto::plugin::script {

namespace {

std::string quoted(std::string_view text) {
  constexpr std::size_t kShown = 64;  // a setting text is shown, not echoed whole
  std::string out = "\"" + std::string{text.substr(0, kShown)};
  return out + (text.size() > kShown ? "...\"" : "\"");
}

hefesto::diag::Diagnostic setting_warning(const LimitRule& rule, std::string_view id, std::string_view text,
                                          std::int64_t used, std::string_view why) {
  hefesto::diag::Diagnostic d = hefesto::diag::make(
      codes::kSettingValue, std::string{rule.key_prefix} + std::string{id} + " = " + quoted(text) + " " +
                                std::string{why} + "; using " + std::to_string(used) + " " +
                                std::string{rule.unit});
  d.severity = hefesto::diag::Severity::warning;
  return d;
}

}  // namespace

LimitValue limit_value(const LimitRule& rule, std::string_view id, const std::optional<std::string>& text) {
  if (!text) {
    return LimitValue{rule.fallback, std::nullopt};
  }
  std::int64_t parsed = 0;
  const char* begin = text->data();
  const char* end = begin + text->size();
  const auto [stop, error] = std::from_chars(begin, end, parsed);
  if (text->empty() || stop != end || error == std::errc::invalid_argument) {
    return LimitValue{rule.fallback, setting_warning(rule, id, *text, rule.fallback, "is not a whole number")};
  }
  if (error == std::errc::result_out_of_range) {
    parsed = text->front() == '-' ? rule.min : rule.max;
  }
  const std::int64_t used = std::clamp(parsed, rule.min, rule.max);
  if (used != parsed || error != std::errc{}) {
    const std::string why = "is outside " + std::to_string(rule.min) + "-" + std::to_string(rule.max) + " " +
                            std::string{rule.unit};
    return LimitValue{used, setting_warning(rule, id, *text, used, why)};
  }
  return LimitValue{used, std::nullopt};
}

Limits resolve_limits(const app::SettingsStack* settings, std::string_view id) {
  auto text_of = [&](const LimitRule& rule) -> std::optional<std::string> {
    if (settings == nullptr) {
      return std::nullopt;
    }
    auto setting = settings->effective(std::string{rule.key_prefix} + std::string{id});
    return setting ? std::optional<std::string>{setting->value} : std::nullopt;
  };
  Limits limits;
  LimitValue time = limit_value(kTimeLimitRule, id, text_of(kTimeLimitRule));
  LimitValue memory = limit_value(kMemoryLimitRule, id, text_of(kMemoryLimitRule));
  limits.time = std::chrono::seconds{time.value};
  limits.memory_bytes = static_cast<std::uint64_t>(memory.value) << 20U;
  for (auto* warning : {&time.warning, &memory.warning}) {
    if (*warning) {
      limits.warnings.push_back(std::move(**warning));
    }
  }
  return limits;
}

}  // namespace hefesto::plugin::script
