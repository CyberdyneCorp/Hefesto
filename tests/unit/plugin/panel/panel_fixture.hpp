// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A plugin slot declaring `panel`, inside init, with a panel registry and a
// queued UI dispatcher (tasks run when the test calls run_ui()).
// Owner: PANEL.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "abi/test_slot.hpp"
#include "hefesto/plugin/panel/codes.hpp"
#include "hefesto/plugin/panel/registry.hpp"
#include "panel/value_text.hpp"

namespace hefesto::plugin::test {

class QueuedDispatcher final : public panel::UiDispatcher {
 public:
  void post(std::function<void()> task) override { tasks.push_back(std::move(task)); }
  std::size_t run() {
    const std::size_t n = tasks.size();
    for (auto& t : tasks) {
      t();
    }
    tasks.clear();
    return n;
  }
  std::vector<std::function<void()>> tasks;
};

struct PanelFixture {
  TestSlot slot;
  QueuedDispatcher ui;
  std::vector<panel::Event> events;
  panel::Registry registry;

  explicit PanelFixture(bool magic_compat, bool headless = false)
      : slot{magic_compat},
        registry{panel::Registry::Options{headless, headless ? nullptr : &ui,
                                          [this](const panel::Event& e) { events.push_back(e); }}} {
    slot->declare(abi::ExtensionKind::panel);
    slot->in_init = true;
  }

  static ValueText parse(std::string_view text) {
    auto v = ValueText::parse(text);
    REQUIRE(v.has_value());
    return std::move(*v);
  }

  hf_status reg(std::string_view text) {
    const ValueText v = parse(text);
    return panel::register_from_value(registry, *slot, v.root());
  }
  hf_status reg(const ValueText& v) { return panel::register_from_value(registry, *slot, v.root()); }
  hf_status set(std::string_view text) {
    const ValueText v = parse(text);
    return panel::set_from_value(registry, *slot, v.root());
  }
  [[nodiscard]] std::string last_code() const {
    const auto codes = slot.codes();
    return codes.empty() ? std::string{} : codes.back();
  }
  std::size_t run_ui() { return ui.run(); }
};

/// [panel id ID variables VARS root ROOT].
inline std::string panel_text(std::string_view root, std::string_view vars = "[]", std::string_view id = "main") {
  return "[panel id " + std::string{id} + " title \"Test\" variables " + std::string{vars} + " root " +
         std::string{root} + "]";
}

}  // namespace hefesto::plugin::test
