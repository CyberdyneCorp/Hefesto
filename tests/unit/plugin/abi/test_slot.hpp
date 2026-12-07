// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A plugin slot for unit tests: identity viafix (org.example.viafix 1.2.0),
// the host table built, every diagnostic collected. Other workstreams may
// include it ("abi/test_slot.hpp"). Owner: ABI.

#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/plugin/abi/host_installers.hpp"
#include "hefesto/plugin/abi/strings.hpp"

namespace hefesto::plugin::test {

struct TestSlot {
  std::unique_ptr<abi::PluginSlot> slot = std::make_unique<abi::PluginSlot>();
  std::shared_ptr<std::vector<diag::PluginDiagnostic>> seen = std::make_shared<std::vector<diag::PluginDiagnostic>>();

  explicit TestSlot(bool magic_compat = true, std::string_view id = "org.example.viafix",
                    std::string_view prefix = "viafix", std::string_view version = "1.2.0") {
    slot->id = std::string{id};
    slot->prefix = std::string{prefix};
    slot->version = std::string{version};
    slot->compat.magic_compat = magic_compat;
    slot->state = abi::SlotState::active;
    slot->emitter.bind(id, version, prefix);
    auto sink = seen;
    slot->emitter.set_sink([sink](const diag::PluginDiagnostic& d) { sink->push_back(d); });
    (void)abi::make_host_table(*slot);
  }

  [[nodiscard]] abi::PluginSlot& operator*() { return *slot; }
  [[nodiscard]] abi::PluginSlot* operator->() { return slot.get(); }
  [[nodiscard]] const hf_host_api& host() const { return slot->host_api; }
  [[nodiscard]] hf_ctx ctx() { return slot->ctx(); }

  /// The codes seen so far, in order.
  [[nodiscard]] std::vector<std::string> codes() const {
    std::vector<std::string> out;
    for (const auto& d : *seen) {
      out.push_back(d.diagnostic.code);
    }
    return out;
  }
  [[nodiscard]] std::size_t count(std::string_view code) const {
    std::size_t n = 0;
    for (const auto& d : *seen) {
      n += d.diagnostic.code == code ? 1U : 0U;
    }
    return n;
  }
};

}  // namespace hefesto::plugin::test
