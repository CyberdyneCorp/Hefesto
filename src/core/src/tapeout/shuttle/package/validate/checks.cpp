// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Mapping of profile checks to sign-off items (design D4, D8).
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/validate/checks.hpp"

#include <algorithm>
#include <utility>

namespace hefesto::tapeout::shuttle {

namespace {

bool applies(const CheckItem& check, std::string_view variant) {
  return variant.empty() || check.pdk_variants.empty() ||
         std::find(check.pdk_variants.begin(), check.pdk_variants.end(), variant) != check.pdk_variants.end();
}

const SignoffItem* reported(const SignoffSummary& summary, const CheckItem& check) {
  const auto it = std::find_if(summary.items.begin(), summary.items.end(), [&check](const SignoffItem& item) {
    return item.id == check.id || (!item.program_name.empty() && item.program_name == check.program_name);
  });
  return it == summary.items.end() ? nullptr : &*it;
}

SignoffItem item_for(const CheckItem& check, const SignoffSummary& from_port) {
  SignoffItem item;
  if (const SignoffItem* found = reported(from_port, check)) {
    item = *found;
  }
  item.id = check.id;
  item.program_name = check.program_name;
  if (item.title.empty()) {
    item.title = check.program_name;
  }
  item.severity = check.severity;
  if (check.external) {
    item.result = CheckResult::external;
    item.messages = {"run by the program's own precheck: " + *check.external};
  }
  return item;
}

}  // namespace

bool blocks_ready(const SignoffItem& item) noexcept {
  return item.severity == CheckSeverity::error && (item.result == CheckResult::fail || item.result == CheckResult::not_run);
}

SignoffSummary map_signoff(const ProgramProfile& profile, const SignoffSummary& from_port, std::string_view pdk_variant) {
  SignoffSummary out = from_port;
  out.profile_id = profile.id;
  out.profile_version = profile.version;
  out.items.clear();
  for (const CheckItem& check : profile.checks) {
    if (applies(check, pdk_variant)) {
      out.items.push_back(item_for(check, from_port));
    }
  }
  out.ready = from_port.ready && std::none_of(out.items.begin(), out.items.end(), blocks_ready);
  return out;
}

}  // namespace hefesto::tapeout::shuttle
