// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the plugin grant and state store (capability
// plugin-security-and-platforms "Grant and state store"; m13-plugins design
// D14, Q-PLUGIN-19): state.json bytes are parsed under the 4 MiB and
// nesting-32 caps; an accepted state is written in canonical form, which
// must parse back to the same state and write back to the same text. The
// grant/consent model is exercised on every accepted grant. Owner: PERM.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/plugin/perm/state_store.hpp"

namespace {

void require(bool condition) {
  if (!condition) {
    std::abort();
  }
}

void check_grants(const hefesto::plugin::perm::State& state) {
  using namespace hefesto::plugin::perm;
  for (const auto& [id, plugin] : state.plugins) {
    if (!plugin.grant) {
      continue;
    }
    const auto requested = PermissionSet::parse(plugin.grant->permissions);
    require(requested.ok());  // stored permissions are canonical
    require(consent_needed(plugin.grant, requested.value(), plugin.grant->key_id, plugin.grant->kind) ==
            ConsentReason::none);
    require(consent_needed(plugin.grant, requested.value(), plugin.grant->key_id + "x", plugin.grant->kind) ==
            ConsentReason::key_changed);
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  using namespace hefesto::plugin::perm;
  const auto parsed = parse_state(hefesto::fuzz::as_text(data, size));
  if (!parsed.ok()) {
    require(parsed.error().code == "PLUGIN-SEC-002");
    return 0;
  }
  check_grants(parsed.value());
  const std::string text = serialize_state(parsed.value());
  require(!text.empty() && text.back() == '\n');
  if (text.size() > kMaxStateBytes) {
    return 0;  // a state that only fits because the input had no spaces to spare
  }
  const auto again = parse_state(text);
  require(again.ok());
  require(again.value() == parsed.value());
  require(serialize_state(again.value()) == text);
  return 0;
}
