// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// panel::Registry: the session's plugin panels (capability plugin-api,
// Requirements "Panels and views", "Plugins in headless runs"; design D18,
// D20). One per session, owned by the plugin runtime; thread-safe. It holds,
// per plugin, the registered panels (an immutable Tree plus the current
// variable values) and delivers panel callbacks on the UI thread through an
// injected UiDispatcher: a press of a button or an edit of a bound field
// becomes an Event posted to the dispatcher, which calls the EventSink there
// (the desktop host runs a pressed button's command; RUNTIME forwards the
// event to the plugin). Callbacks interact with the layout only by running
// commands.
//
// Headless (hefesto-cli, `Options::headless`): registrations and updates are
// accepted and kept, but panels are inert: press() and change() deliver
// nothing and render nothing (no dispatcher is needed).
//
// The hooks for the host functions of RUNTIME (bridge::Services
// register_panel / panel_set): register_from_value and set_from_value read
// the plugin's hf_value, emit the refusal through the slot's emitter and
// answer an hf_status. The registry is either passed or bound to the slot
// with bind() (unbound: HF_E_STATE). Disabling a plugin calls
// remove_plugin(id).
//
// Update forms accepted by set_from_value:
//   ["panel" ...]                                  replace the whole panel (same id)
//   ["set" "panel" ID "values" [[NAME VALUE] ...]]  set variables, all or nothing
//
// Owner: PANEL (openspec/changes/m13-plugins design D3).

#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin.h"
#include "hefesto/plugin/panel/tree.hpp"

namespace hefesto::plugin::abi {
struct PluginSlot;
}

namespace hefesto::plugin::panel {

/// Runs tasks on the UI thread (the desktop host's event loop).
class UiDispatcher {
 public:
  UiDispatcher() = default;
  UiDispatcher(const UiDispatcher&) = delete;
  UiDispatcher& operator=(const UiDispatcher&) = delete;
  UiDispatcher(UiDispatcher&&) = delete;
  UiDispatcher& operator=(UiDispatcher&&) = delete;
  virtual ~UiDispatcher() = default;
  virtual void post(std::function<void()> task) = 0;
};

/// A panel callback.
struct Event {
  enum class Kind : std::uint8_t { pressed, changed };
  Kind kind = Kind::pressed;
  std::string plugin;    // plugin id
  std::string panel;     // panel id
  std::string node;      // the node's id (empty for a field without one)
  std::string variable;  // changed: the variable
  Scalar value;          // changed: its new value
  std::string command;   // pressed: the button's command, variables substituted
};

using EventSink = std::function<void(const Event&)>;

/// One registered panel: its tree and the current variable values (one per
/// tree variable, in declaration order).
struct PanelState {
  std::shared_ptr<const Tree> tree;
  std::vector<Scalar> values;
  std::uint64_t revision = 0;  // the registry revision of its last change
};

class Registry {
 public:
  struct Options {
    bool headless = false;
    UiDispatcher* dispatcher = nullptr;  // not owned; required unless headless
    EventSink sink;                      // called on the UI thread
  };

  Registry() = default;
  explicit Registry(Options options) : options_{std::move(options)} {}

  [[nodiscard]] bool headless() const noexcept { return options_.headless; }

  /// Adds `tree` for `plugin`: PLUGIN-PANEL-001 when the plugin already has
  /// a panel with its id.
  [[nodiscard]] hefesto::diag::Status add(const std::string& plugin, Tree tree);
  /// Replaces the plugin's panel of the same id (values reset to the new
  /// tree's initial values): PLUGIN-PANEL-003 when there is none.
  [[nodiscard]] hefesto::diag::Status replace(const std::string& plugin, Tree tree);
  /// Sets variables of a panel, all or nothing: PLUGIN-PANEL-003 for an
  /// unknown panel or variable, PLUGIN-PANEL-001 for a value of another type.
  [[nodiscard]] hefesto::diag::Status set_values(const std::string& plugin, std::string_view panel,
                                                 const std::vector<std::pair<std::string, Scalar>>& values);
  /// Removes every panel of `plugin` (disable, unload, failed init).
  void remove_plugin(std::string_view plugin);

  [[nodiscard]] std::size_t count(std::string_view plugin) const;
  [[nodiscard]] std::optional<PanelState> panel(std::string_view plugin, std::string_view panel) const;
  /// Every (plugin, panel id), sorted.
  [[nodiscard]] std::vector<std::pair<std::string, std::string>> list() const;
  /// Bumped by every change; the host redraws when it moves.
  [[nodiscard]] std::uint64_t revision() const;

  // The host UI. Both answer whether an event was posted: false when headless,
  // for an unknown panel, node or variable, or a node of another kind.

  /// The user pressed button `node`: posts a `pressed` event with its command.
  bool press(std::string_view plugin, std::string_view panel, std::string_view node);
  /// The user edited the field bound to `variable`: stores the value (coerced
  /// to the variable's type) and posts a `changed` event.
  bool change(std::string_view plugin, std::string_view panel, std::string_view variable, const Scalar& value);

 private:
  using Panels = std::map<std::string, PanelState, std::less<>>;
  PanelState* find(std::string_view plugin, std::string_view panel);
  [[nodiscard]] const PanelState* find(std::string_view plugin, std::string_view panel) const;
  void post(Event event);

  Options options_;
  mutable std::mutex mutex_;
  std::map<std::string, Panels, std::less<>> plugins_;
  std::uint64_t revision_ = 0;
};

/// Binds (nullptr: unbinds) the session's registry to `slot`; not owned.
void bind(const abi::PluginSlot& slot, Registry* registry);
[[nodiscard]] Registry* registry_of(const abi::PluginSlot& slot);

/// register_panel: the registration checks (init only, `panel` declared, at
/// most kMaxPanelsPerPlugin; PLUGIN-REG-003/-001/-004), then read_tree and
/// Registry::add. Refusals are emitted through the slot's emitter.
[[nodiscard]] hf_status register_from_value(Registry& registry, abi::PluginSlot& slot, const hf_value* value);
[[nodiscard]] hf_status register_from_value(abi::PluginSlot& slot, const hf_value* value);
/// panel_set: one of the update forms of the file comment.
[[nodiscard]] hf_status set_from_value(Registry& registry, abi::PluginSlot& slot, const hf_value* value);
[[nodiscard]] hf_status set_from_value(abi::PluginSlot& slot, const hf_value* value);

}  // namespace hefesto::plugin::panel
