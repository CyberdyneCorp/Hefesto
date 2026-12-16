// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Runtime binds the bridge's panel and overlay hooks to its own
// panel::Registry and overlay::Store (integration, m13-plugins round 2):
// register_panel / panel_set and overlay_publish / overlay_clear of a slot
// bound to the Runtime's bridge services land there, a hefesto-cli Runtime
// (no UI dispatcher) keeps panels headless, and the 64-panel cap holds
// through the host table (regression: the bridge and the hook both counted
// a panel, so the 33rd registration was refused).
// Capability plugin-api, Requirements "Panels and views", "Overlays",
// "Plugin input limits", "Plugins in headless runs". Owner: INTEGRATION.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string>
#include <variant>
#include <vector>

#include "abi/test_slot.hpp"
#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/bridge/services.hpp"
#include "hefesto/plugin/perm/permission.hpp"
#include "panel/panel_fixture.hpp"
#include "panel/value_text.hpp"
#include "registry/runtime_fixture.hpp"

namespace {

using namespace hefesto::plugin;

// A slot bound to `runtime`'s bridge services, declaring and granted panels
// and overlays, inside init.
struct BoundSlot {
  test::TestSlot slot;
  explicit BoundSlot(Runtime& runtime, bool magic_compat) : slot{magic_compat} {
    slot->declare(abi::ExtensionKind::panel);
    slot->declare(abi::ExtensionKind::overlay);
    slot->granted = perm::PermissionSet::parse(std::vector<std::string>{"ui.panel", "ui.overlay"}).value();
    slot->in_init = true;
    bridge::bind(*slot, &runtime.bridge_services());
  }
  ~BoundSlot() { bridge::bind(*slot, nullptr); }
  BoundSlot(const BoundSlot&) = delete;
  BoundSlot& operator=(const BoundSlot&) = delete;

  hf_status call(hf_status (*hf_host_api::*fn)(hf_ctx, const hf_value*), const std::string& text) {
    auto v = test::ValueText::parse(text);
    REQUIRE(v.has_value());
    return (slot.host().*fn)(slot.ctx(), v->root());
  }
};

std::string dataset(const std::string& id) {
  return "[dataset id " + id + " name n unit u kind net-scalars range [0 1] colour-map heat items []]";
}

}  // namespace

TEST_CASE("The Runtime binds register_panel and panel_set to its panel registry",
          "[cap:plugin-api][req:Panels and views][req:Plugins in headless runs]") {
  const bool compat = GENERATE(true, false);
  test::RuntimeFixture f;
  auto runtime = f.make();
  BoundSlot s{*runtime, compat};
  CHECK(runtime->panels().headless());  // no UI dispatcher: hefesto-cli
  REQUIRE(s.call(&hf_host_api::register_panel,
                 test::panel_text("[number-field var pitch]", "[[pitch 0.5]]")) == HF_OK);
  CHECK(runtime->panels().count("org.example.viafix") == 1);
  REQUIRE(s.call(&hf_host_api::panel_set, "[set panel main values [[pitch 0.9]]]") == HF_OK);
  const auto state = runtime->panels().panel("org.example.viafix", "main");
  REQUIRE(state.has_value());
  REQUIRE(state->values.size() == 1);
  CHECK(std::get<double>(state->values[0]) == 0.9);
  CHECK_FALSE(runtime->panels().press("org.example.viafix", "main", "any"));  // inert
  CHECK(s.slot.count("CORE-NOTIMPL-014") == 0);
}

TEST_CASE("Panels per plugin through the host table: 64 registered; the 65th refused",
          "[cap:plugin-api][req:Plugin input limits]") {
  const bool compat = GENERATE(true, false);
  test::RuntimeFixture f;
  auto runtime = f.make();
  BoundSlot s{*runtime, compat};
  for (std::uint32_t k = 0; k < panel::kMaxPanelsPerPlugin; ++k) {
    INFO(k);
    REQUIRE(s.call(&hf_host_api::register_panel, test::panel_text("[label]", "[]", "p" + std::to_string(k))) ==
            HF_OK);
  }
  CHECK(s.call(&hf_host_api::register_panel, test::panel_text("[label]", "[]", "extra")) == HF_E_LIMIT);
  CHECK(s.slot.codes().back() == codes::kRegLimit);
  CHECK(runtime->panels().count("org.example.viafix") == panel::kMaxPanelsPerPlugin);
  CHECK(s.slot->registrations[abi::ExtensionKind::panel] == panel::kMaxPanelsPerPlugin);
}

TEST_CASE("The Runtime binds overlay_publish and overlay_clear to its overlay store",
          "[cap:plugin-api][req:Overlays]") {
  const bool compat = GENERATE(true, false);
  test::RuntimeFixture f;
  auto runtime = f.make();
  BoundSlot s{*runtime, compat};
  s.slot->in_init = false;  // overlays are published at any time
  REQUIRE(s.call(&hf_host_api::overlay_publish, dataset("d1")) == HF_OK);
  REQUIRE(s.call(&hf_host_api::overlay_publish, dataset("d2")) == HF_OK);
  CHECK(runtime->overlays().count("org.example.viafix") == 2);
  REQUIRE(s.call(&hf_host_api::overlay_clear, "d1") == HF_OK);
  CHECK(runtime->overlays().count("org.example.viafix") == 1);
  CHECK(s.slot.count("CORE-NOTIMPL-014") == 0);
}
