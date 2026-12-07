// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold test of the plugin area (m13-plugins tasks.md 2.1): the area
// links, its code table is registered and documented, CORE-NOTIMPL-014 is
// declared, every round-1 module's installer runs, and an unimplemented host
// function answers HF_E_UNSUPPORTED with CORE-NOTIMPL-014. Owner: SCAFFOLD.

#include <catch2/catch_test_macros.hpp>

#include "abi/test_slot.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/plugin.h"
#include "hefesto/plugin/not_implemented.hpp"

using namespace hefesto;

TEST_CASE("the plugin area links and declares its codes", "[m13-plugins-scaffold][cap:plugin-api]") {
  const auto area = hefesto::diag::find_code_area("plugin");
  REQUIRE(area.has_value());
  CHECK(area->prefix == "PLUGIN");
  CHECK(area->doc == "docs/diagnostics/codes/plugin.md");
  for (const std::string_view code : {"PLUGIN-LOAD-001", "PLUGIN-LOAD-003", "PLUGIN-REG-001", "PLUGIN-REG-004",
                                      "PLUGIN-DEPR-001", "PLUGIN-DIAG-001", "PLUGIN-DIAG-002", "PLUGIN-SEC-001"}) {
    INFO(code);
    CHECK(hefesto::diag::find_code(code).has_value());
  }
  const hefesto::diag::Diagnostic stub = plugin::not_implemented("x");
  CHECK(stub.code == "CORE-NOTIMPL-014");
  CHECK(hefesto::diag::find_code("CORE-NOTIMPL-014").has_value());
}

TEST_CASE("every host function slot is a trampoline; an unset one answers CORE-NOTIMPL-014",
          "[m13-plugins-scaffold][cap:plugin-api]") {
  plugin::test::TestSlot slot;
  const hf_host_api& host = slot.host();
  CHECK(host.struct_size == sizeof(hf_host_api));
  CHECK(host.version_major == HF_API_VERSION_MAJOR);
  CHECK(host.version_minor == HF_API_VERSION_MINOR);
  CHECK(host.build_id == HF_API_BUILD_ID);
  for (std::uint32_t i = 0; i < HF_FN_COUNT_1_0; ++i) {
    INFO(plugin::abi::host_function_name(i));
    CHECK_FALSE(plugin::abi::host_function_name(i).empty());
    CHECK(hf_host_has(&host, i));
  }
  CHECK_FALSE(hf_host_has(&host, HF_FN_COUNT_1_0));
  // ostream_write has no permission of its own and no round-1 module has set
  // it in the scaffold: the stub answers.
  if (!slot->functions.implemented(HF_FN_OSTREAM_WRITE)) {
    CHECK(host.ostream_write(slot.ctx(), nullptr, "x", 1) == HF_E_UNSUPPORTED);
    CHECK(slot.count("CORE-NOTIMPL-014") == 1);
  }
  CHECK(host.release(nullptr, nullptr) == HF_E_INVALID_ARG);  // no ctx
}
