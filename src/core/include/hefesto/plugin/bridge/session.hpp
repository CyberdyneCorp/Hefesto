// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The command bridge's per-session state (capability plugin-api,
// requirements "Command thread identity", "Threading rules", "Plugin input
// limits"; Q-PLUGIN-11, Q-PLUGIN-16): the dispatcher plugin commands run
// through, the identity of the command thread (the thread that owns that
// dispatcher, recorded when the session attaches it), the `run_command`
// nesting depth and the per-callback command budget.
//
// One Session per plugin::Runtime (design D4); the Runtime attaches the
// session's dispatcher once, on the thread that runs it.
//
// Owner: CMD (openspec/changes/m13-plugins design D3, D9).

#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "hefesto/cmd/command.hpp"

namespace hefesto::cmd {
class Dispatcher;
}

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::plugin::bridge {

/// "Threading rules": `run_command` from a command handler nests at most
/// 16 levels; the 17th returns HF_E_RECURSION.
inline constexpr int kMaxRunCommandDepth = 16;
/// "Plugin input limits": one plugin callback runs at most 1 000 000
/// commands (HF_E_LIMIT, PLUGIN-CMD-005 past it).
inline constexpr std::uint64_t kMaxCommandsPerCallback = 1'000'000;

class Session {
 public:
  Session() = default;
  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;

  /// Attaches the session's dispatcher and records the calling thread as
  /// the command thread (Q-PLUGIN-11). Called on the thread that runs the
  /// dispatcher, when the session starts.
  void attach(hefesto::cmd::Dispatcher& dispatcher) noexcept;
  /// Forgets the dispatcher (session end); every command-thread function
  /// then answers HF_E_STATE.
  void detach() noexcept;

  [[nodiscard]] hefesto::cmd::Dispatcher* dispatcher() const noexcept { return dispatcher_; }
  [[nodiscard]] editor::EditorState* editor() const noexcept;
  /// The calling thread is the command thread.
  [[nodiscard]] bool on_command_thread() const noexcept;

  // ---- delegation (Q-PLUGIN-51: exporters run on a worker) ----
  //
  // While the command thread waits in run_delegated() for a callback that
  // runs on a worker (an exporter), that worker is the delegate: its
  // run_command calls are carried out by the command thread
  // (call_on_command_thread), inside the waiting command's callback scope,
  // and it may use the streams the host gave the callback.

  /// The calling thread is the current delegate.
  [[nodiscard]] bool on_delegate_thread() const noexcept;
  /// The command thread, or its current delegate.
  [[nodiscard]] bool acts_for_command_thread() const noexcept { return on_command_thread() || on_delegate_thread(); }
  /// Command thread: runs `work` on a thread of its own as the delegate and
  /// serves its call_on_command_thread() requests until it returns. The
  /// thread is never a worker plugin tasks share, so tasks that fill those
  /// workers cannot keep `work` from starting (the command thread would wait
  /// forever). An exception `work` throws is rethrown here.
  void run_delegated(const std::function<void()>& work);
  /// Delegate: runs `fn` on the command thread (waiting in run_delegated)
  /// and returns once it has run; an exception `fn` throws is rethrown here.
  void call_on_command_thread(const std::function<void()>& fn);

  /// One plugin callback (a command handler, an importer or an exporter)
  /// on the command thread: its command budget, from 0. Callbacks nest when a handler runs
  /// another plugin command; each has its own budget.
  class Callback {
   public:
    explicit Callback(Session& session) : session_(session) { session_.budgets_.push_back(0); }
    ~Callback() { session_.budgets_.pop_back(); }
    Callback(const Callback&) = delete;
    Callback& operator=(const Callback&) = delete;

   private:
    Session& session_;
  };

  /// Takes one command from the innermost callback's budget; false past
  /// kMaxCommandsPerCallback. Outside any callback (a plugin's `init`)
  /// nothing is counted.
  [[nodiscard]] bool take_command() noexcept;
  /// Commands run so far by the innermost callback.
  [[nodiscard]] std::uint64_t commands_taken() const noexcept;
  /// A plugin callback is open (a command handler, an importer or an
  /// exporter): `run_command` then refuses `undo` and `redo`, which would
  /// move the history the callback's undo group is built on.
  [[nodiscard]] bool in_callback() const noexcept { return !budgets_.empty(); }

  /// An exporter is running: `run_command` admits only `read`-class
  /// commands (an exporter receives a read-only snapshot).
  [[nodiscard]] bool read_only() const noexcept { return read_only_ > 0; }

  /// Read-only scope of an exporter callback, for its duration.
  class ReadOnly {
   public:
    explicit ReadOnly(Session& session) : session_(session) { ++session_.read_only_; }
    ~ReadOnly() { --session_.read_only_; }
    ReadOnly(const ReadOnly&) = delete;
    ReadOnly& operator=(const ReadOnly&) = delete;

   private:
    Session& session_;
  };

  /// The `run_command` calls running now (nesting depth).
  [[nodiscard]] int depth() const noexcept { return depth_; }

  /// One `run_command` level, for its duration.
  class Level {
   public:
    explicit Level(Session& session) : session_(session) { ++session_.depth_; }
    ~Level() { --session_.depth_; }
    Level(const Level&) = delete;
    Level& operator=(const Level&) = delete;

   private:
    Session& session_;
  };

 private:
  hefesto::cmd::Dispatcher* dispatcher_ = nullptr;
  std::atomic<std::thread::id> command_thread_{};
  int depth_ = 0;
  int read_only_ = 0;
  std::vector<std::uint64_t> budgets_;

  void serve_delegate();

  std::atomic<std::thread::id> delegate_{};
  std::mutex delegate_mutex_;
  std::condition_variable delegate_cv_;
  const std::function<void()>* delegated_call_ = nullptr;  // waiting to run on the command thread
  bool delegated_done_ = false;                           // the delegate's work returned
  bool served_ = false;                                   // the last delegated call ran
  std::exception_ptr served_failure_;                     // what the last delegated call threw
};

}  // namespace hefesto::plugin::bridge
