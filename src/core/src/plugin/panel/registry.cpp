// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// panel::Registry (see hefesto/plugin/panel/registry.hpp).
// Owner: PANEL (openspec/changes/m13-plugins design D20).

#include "hefesto/plugin/panel/registry.hpp"

#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/plugin/panel/codes.hpp"

namespace hefesto::plugin::panel {

namespace {

PanelState fresh_state(Tree tree, std::uint64_t revision) {
  PanelState state;
  for (const Variable& v : tree.variables()) {
    state.values.push_back(v.initial);
  }
  state.tree = std::make_shared<const Tree>(std::move(tree));
  state.revision = revision;
  return state;
}

hefesto::diag::Diagnostic unknown_panel(std::string_view plugin, std::string_view panel) {
  return hefesto::diag::make(codes::kUnknown, "plugin " + std::string{plugin} + " has no panel `" +
                                                  std::string{panel} + "`");
}

}  // namespace

hefesto::diag::Status Registry::add(const std::string& plugin, Tree tree) {
  const std::scoped_lock lock{mutex_};
  Panels& panels = plugins_[plugin];
  if (panels.contains(tree.id())) {
    return hefesto::diag::make(codes::kMalformed, "plugin " + plugin + " already registered the panel `" +
                                                      tree.id() + "`");
  }
  const std::string id = tree.id();
  panels.emplace(id, fresh_state(std::move(tree), ++revision_));
  return hefesto::diag::Done{};
}

hefesto::diag::Status Registry::replace(const std::string& plugin, Tree tree) {
  const std::scoped_lock lock{mutex_};
  PanelState* state = find(plugin, tree.id());
  if (state == nullptr) {
    return unknown_panel(plugin, tree.id());
  }
  *state = fresh_state(std::move(tree), ++revision_);
  return hefesto::diag::Done{};
}

hefesto::diag::Status Registry::set_values(const std::string& plugin, std::string_view panel,
                                           const std::vector<std::pair<std::string, Scalar>>& values) {
  const std::scoped_lock lock{mutex_};
  PanelState* state = find(plugin, panel);
  if (state == nullptr) {
    return unknown_panel(plugin, panel);
  }
  std::vector<Scalar> next = state->values;
  for (const auto& [name, value] : values) {
    const auto index = state->tree->find_variable(name);
    if (!index) {
      return hefesto::diag::make(codes::kUnknown, "panel `" + std::string{panel} + "` has no variable `" + name + "`");
    }
    auto coerced = coerce(state->tree->variables()[*index].initial, value);
    if (!coerced || !state->tree->accepts(*index, *coerced)) {
      return hefesto::diag::make(codes::kMalformed, "panel `" + std::string{panel} + "` variable `" + name +
                                                        "` cannot hold that value (another type, or not "
                                                        "one of its choice's values)");
    }
    next[*index] = std::move(*coerced);
  }
  state->values = std::move(next);
  state->revision = ++revision_;
  return hefesto::diag::Done{};
}

void Registry::remove_plugin(std::string_view plugin) {
  const std::scoped_lock lock{mutex_};
  if (const auto it = plugins_.find(plugin); it != plugins_.end()) {
    plugins_.erase(it);
    ++revision_;
  }
}

std::size_t Registry::count(std::string_view plugin) const {
  const std::scoped_lock lock{mutex_};
  const auto it = plugins_.find(plugin);
  return it == plugins_.end() ? 0 : it->second.size();
}

std::optional<PanelState> Registry::panel(std::string_view plugin, std::string_view panel) const {
  const std::scoped_lock lock{mutex_};
  const PanelState* state = find(plugin, panel);
  if (state == nullptr) {
    return std::nullopt;
  }
  return *state;
}

std::vector<std::pair<std::string, std::string>> Registry::list() const {
  const std::scoped_lock lock{mutex_};
  std::vector<std::pair<std::string, std::string>> out;
  for (const auto& [plugin, panels] : plugins_) {
    for (const auto& [id, state] : panels) {
      out.emplace_back(plugin, id);
    }
  }
  return out;
}

std::uint64_t Registry::revision() const {
  const std::scoped_lock lock{mutex_};
  return revision_;
}

bool Registry::press(std::string_view plugin, std::string_view panel, std::string_view node) {
  if (options_.headless) {
    return false;
  }
  Event event;
  {
    const std::scoped_lock lock{mutex_};
    const PanelState* state = find(plugin, panel);
    const Node* button = state == nullptr ? nullptr : state->tree->find_node(node);
    if (button == nullptr || button->kind != NodeKind::button) {
      return false;
    }
    event.kind = Event::Kind::pressed;
    event.node = button->id;
    event.command = state->tree->expand_command(*button, state->values);
  }
  event.plugin = std::string{plugin};
  event.panel = std::string{panel};
  post(std::move(event));
  return true;
}

bool Registry::change(std::string_view plugin, std::string_view panel, std::string_view variable,
                      const Scalar& value) {
  if (options_.headless) {
    return false;
  }
  Event event;
  {
    const std::scoped_lock lock{mutex_};
    PanelState* state = find(plugin, panel);
    const auto index = state == nullptr ? std::nullopt : state->tree->find_variable(variable);
    auto coerced = index ? coerce(state->tree->variables()[*index].initial, value) : std::nullopt;
    if (!coerced || !state->tree->accepts(*index, *coerced)) {
      return false;
    }
    state->values[*index] = *coerced;
    state->revision = ++revision_;
    event.kind = Event::Kind::changed;
    event.value = std::move(*coerced);
    for (const Node& n : state->tree->nodes()) {
      if (n.variable == variable) {
        event.node = n.id;
        break;
      }
    }
  }
  event.plugin = std::string{plugin};
  event.panel = std::string{panel};
  event.variable = std::string{variable};
  post(std::move(event));
  return true;
}

PanelState* Registry::find(std::string_view plugin, std::string_view panel) {
  return const_cast<PanelState*>(std::as_const(*this).find(plugin, panel));  // NOLINT(cppcoreguidelines-pro-type-const-cast)
}

const PanelState* Registry::find(std::string_view plugin, std::string_view panel) const {
  const auto p = plugins_.find(plugin);
  if (p == plugins_.end()) {
    return nullptr;
  }
  const auto it = p->second.find(panel);
  return it == p->second.end() ? nullptr : &it->second;
}

void Registry::post(Event event) {
  if (options_.dispatcher == nullptr || !options_.sink) {
    return;
  }
  options_.dispatcher->post([sink = options_.sink, e = std::move(event)] { sink(e); });
}

}  // namespace hefesto::plugin::panel
