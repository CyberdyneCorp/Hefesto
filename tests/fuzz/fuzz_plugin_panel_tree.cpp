// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for plugin panel trees (capability plugin-api,
// Requirements "Panels and views", "Plugin input limits"; m13-plugins design
// D14, D20, task 14.1). The input is an hf_value tree written as text
// (tests/unit/plugin/panel/value_text.hpp): it is registered through the
// register_panel hook into a registry, then sent once more as a panel_set
// update. A refusal must carry a PLUGIN-PANEL or PLUGIN-REG code and its
// status; an accepted tree must respect every cap, and pressing each button
// and editing each variable must deliver one callback. Owner: PANEL.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

#include "../unit/plugin/abi/test_slot.hpp"
#include "../unit/plugin/panel/value_text.hpp"
#include "fuzz_common.hpp"
#include "hefesto/plugin/panel/registry.hpp"

namespace {

namespace panel = hefesto::plugin::panel;

void require(bool condition) {
  if (!condition) {
    std::abort();
  }
}

class Inline final : public panel::UiDispatcher {
 public:
  void post(std::function<void()> task) override { task(); }
};

void check_tree(const panel::Tree& tree) {
  require(!tree.nodes().empty() && tree.nodes().size() <= panel::kMaxNodes);
  require(tree.variables().size() <= panel::kMaxVariables);
  std::size_t cells = 0;
  for (const panel::Node& n : tree.nodes()) {
    for (const std::size_t c : n.children) {
      require(c < tree.nodes().size());
    }
    if (n.table) {
      cells += n.table->rows.size() * n.table->columns.size();
    }
    if (n.image) {
      require(n.image->width > 0 && n.image->width <= panel::kMaxImageSide);
      require(n.image->height > 0 && n.image->height <= panel::kMaxImageSide);
    }
    if (n.plot) {
      require(n.plot->series.size() <= panel::kMaxPlotSeries);
    }
  }
  require(cells <= panel::kMaxTableCells);
}

void exercise(panel::Registry& registry, const panel::Tree& tree, const std::size_t& delivered) {
  const std::size_t before = delivered;
  std::size_t expected = 0;
  for (const panel::Node& n : tree.nodes()) {
    if (n.kind == panel::NodeKind::button) {
      require(registry.press("org.example.fuzz", tree.id(), n.id));
      ++expected;
    }
  }
  for (const panel::Variable& v : tree.variables()) {
    require(registry.change("org.example.fuzz", tree.id(), v.name, v.initial));
    ++expected;
  }
  require(delivered - before == expected);
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  using hefesto::plugin::test::ValueText;
  const auto value = ValueText::parse(hefesto::fuzz::as_text(data, size));
  if (!value) {
    return 0;
  }
  hefesto::plugin::test::TestSlot slot{true, "org.example.fuzz", "fuzz"};
  slot->declare(hefesto::plugin::abi::ExtensionKind::panel);
  slot->in_init = true;
  Inline ui;
  std::size_t delivered = 0;
  panel::Registry registry{panel::Registry::Options{false, &ui, [&delivered](const panel::Event&) { ++delivered; }}};
  const hf_status status = panel::register_from_value(registry, *slot, value->root());
  if (status != HF_OK) {
    require(status == HF_E_INVALID_ARG || status == HF_E_LIMIT);
    require(slot.seen->size() == 1);
    const std::string& code = slot.seen->back().diagnostic.code;
    require(code == (status == HF_E_LIMIT ? "PLUGIN-PANEL-002" : "PLUGIN-PANEL-001"));
    require(registry.count("org.example.fuzz") == 0);
  } else {
    const auto listed = registry.list();
    require(listed.size() == 1);
    const auto state = registry.panel("org.example.fuzz", listed[0].second);
    require(state.has_value());
    check_tree(*state->tree);
    exercise(registry, *state->tree, delivered);
  }
  // The same value as an update: a whole panel replaces (or is unknown).
  const hf_status update = panel::set_from_value(registry, *slot, value->root());
  require(update == HF_OK || update == HF_E_INVALID_ARG || update == HF_E_LIMIT || update == HF_E_NOT_FOUND);
  return 0;
}
