// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The command bridge's per-session state (see session.hpp).
// Owner: CMD (openspec/changes/m13-plugins design D3, D9).

#include "hefesto/plugin/bridge/session.hpp"

#include <exception>
#include <thread>
#include <utility>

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

bool Session::on_delegate_thread() const noexcept {
  const std::thread::id delegate = delegate_.load(std::memory_order_acquire);
  return delegate != std::thread::id{} && delegate == std::this_thread::get_id();
}

void Session::run_delegated(const std::function<void()>& work) {
  {
    const std::scoped_lock lock{delegate_mutex_};
    delegated_done_ = false;
  }
  std::exception_ptr failure;
  std::thread worker{[this, &work, &failure] {
    delegate_.store(std::this_thread::get_id(), std::memory_order_release);
    try {
      work();
    } catch (...) {
      failure = std::current_exception();
    }
    delegate_.store(std::thread::id{}, std::memory_order_release);
    const std::scoped_lock lock{delegate_mutex_};
    delegated_done_ = true;
    delegate_cv_.notify_all();
  }};
  serve_delegate();
  worker.join();
  if (failure) {
    std::rethrow_exception(failure);
  }
}

void Session::serve_delegate() {
  std::unique_lock lock{delegate_mutex_};
  for (;;) {
    delegate_cv_.wait(lock, [this] { return delegated_done_ || delegated_call_ != nullptr; });
    if (delegated_call_ == nullptr) {
      return;  // done, and no call left to serve
    }
    const std::function<void()>* call = std::exchange(delegated_call_, nullptr);
    lock.unlock();
    std::exception_ptr failure;
    try {
      (*call)();
    } catch (...) {
      failure = std::current_exception();  // the delegate rethrows it; the command thread keeps serving
    }
    lock.lock();
    served_failure_ = std::move(failure);
    served_ = true;
    delegate_cv_.notify_all();
  }
}

void Session::call_on_command_thread(const std::function<void()>& fn) {
  std::unique_lock lock{delegate_mutex_};
  served_ = false;
  delegated_call_ = &fn;
  delegate_cv_.notify_all();
  delegate_cv_.wait(lock, [this] { return served_; });
  if (std::exception_ptr failure = std::exchange(served_failure_, nullptr)) {
    std::rethrow_exception(failure);
  }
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
