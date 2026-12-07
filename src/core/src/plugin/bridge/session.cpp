// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The command bridge's per-session state (see session.hpp).
// Owner: CMD (openspec/changes/m13-plugins design D3, D9).

#include "hefesto/plugin/bridge/session.hpp"

#include "hefesto/cmd/dispatcher.hpp"

namespace hefesto::plugin::bridge {

void Session::attach(hefesto::cmd::Dispatcher& dispatcher) noexcept {
  dispatcher_ = &dispatcher;
  command_thread_.store(std::this_thread::get_id(), std::memory_order_release);
}

void Session::detach() noexcept {
  dispatcher_ = nullptr;
  command_thread_.store(std::thread::id{}, std::memory_order_release);
}

editor::EditorState* Session::editor() const noexcept {
  return dispatcher_ != nullptr ? dispatcher_->editor() : nullptr;
}

bool Session::on_command_thread() const noexcept {
  const std::thread::id recorded = command_thread_.load(std::memory_order_acquire);
  return recorded != std::thread::id{} && recorded == std::this_thread::get_id();
}

bool Session::take_command() noexcept {
  if (budgets_.empty()) {
    return true;
  }
  if (budgets_.back() >= kMaxCommandsPerCallback) {
    return false;
  }
  ++budgets_.back();
  return true;
}

std::uint64_t Session::commands_taken() const noexcept {
  return budgets_.empty() ? 0 : budgets_.back();
}

}  // namespace hefesto::plugin::bridge
