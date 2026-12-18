// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Plugin work off and onto the command thread (capability plugin-api,
// Requirement "Threading rules"; Q-PLUGIN-11, Q-PLUGIN-50, Q-PLUGIN-52;
// openspec/changes/m13-plugins design D9):
//
//   - PostQueue: host->post_command (any-thread). Lines wait in one queue,
//     at most kMaxPostedPerPlugin per plugin, and run on the command thread
//     between two commands (Threads::drain, called by the session's runtime
//     from the post-command update), each as its own top-level command: its
//     own undo group, logged (Origin::plugin, source `plugin:<id>@<version>`),
//     with the command class checked when it runs.
//   - Tasks: host->submit_task over platform::TaskExecutor, with progress
//     and cancellation; at most kMaxTasksPerPlugin queued or running per
//     plugin. Every task runs through bridge::invoke (fault counter,
//     breadcrumb). stop(slot) cancels and joins a plugin's tasks (before its
//     shutdown, and when the session ends).
//
// One Threads per plugin::Runtime, reached from host functions through the
// slot's bridge::Services.
//
// Owner: THREAD.

#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/plugin.h"

namespace hefesto::platform {
class TaskExecutor;
class ThreadPoolExecutor;
}  // namespace hefesto::platform

namespace hefesto::plugin::abi {
struct PluginSlot;
}

namespace hefesto::plugin::bridge {
struct Services;
}

namespace hefesto::plugin::thread {

/// "Threading rules" caps (Q-PLUGIN-50): posted commands waiting per plugin,
/// tasks queued or running per plugin. The same with magic-compat ON and OFF.
inline constexpr std::size_t kMaxPostedPerPlugin = 10'000;
inline constexpr std::size_t kMaxTasksPerPlugin = 64;

/// One posted command line.
struct Posted {
  abi::PluginSlot* slot = nullptr;
  std::string line;
};

class PostQueue {
 public:
  /// Queues `line` for `slot`: HF_OK, or HF_E_LIMIT (PLUGIN-THR-002 emitted)
  /// when kMaxPostedPerPlugin lines of the plugin are waiting.
  hf_status post(abi::PluginSlot& slot, std::string line);
  /// Takes the lines waiting now, in order (later posts wait for the next
  /// drain, so a command that posts again cannot loop forever).
  [[nodiscard]] std::vector<Posted> take();
  /// Drops `slot`'s waiting lines; returns how many.
  std::size_t drop(const abi::PluginSlot& slot);
  [[nodiscard]] std::size_t pending(const abi::PluginSlot& slot) const;
  [[nodiscard]] std::size_t size() const;
  /// The plugin of the oldest waiting line; null when none waits.
  [[nodiscard]] const abi::PluginSlot* front_slot() const;

 private:
  mutable std::mutex mutex_;
  std::deque<Posted> queue_;
  std::map<const abi::PluginSlot*, std::size_t> counts_;
};

/// What a task last reported (task_progress).
struct TaskProgress {
  std::string name;
  double fraction = 0.0;
  std::string message;
};

class Tasks {
 public:
  /// `executor` runs the tasks; null: a small pool owned by this object.
  explicit Tasks(platform::TaskExecutor* executor);
  ~Tasks();
  Tasks(const Tasks&) = delete;
  Tasks& operator=(const Tasks&) = delete;

  /// host->submit_task: HF_OK; HF_E_LIMIT (PLUGIN-THR-003) past
  /// kMaxTasksPerPlugin; HF_E_STATE while the plugin is being stopped.
  hf_status submit(abi::PluginSlot& slot, hf_task_fn run, void* user, std::string name);
  /// host->task_progress / host->task_cancelled for a task running for
  /// `slot` (HF_E_INVALID_ARG with PLUGIN-THR-005 otherwise).
  hf_status progress(abi::PluginSlot& slot, hf_task task, double fraction, std::string message);
  hf_status cancelled(abi::PluginSlot& slot, hf_task task, bool* out);

  /// Cancels `slot`'s tasks, refuses new ones and waits until none runs.
  void stop(const abi::PluginSlot& slot);
  /// Accepts tasks of `slot` again (the plugin is enabled again).
  void resume(const abi::PluginSlot& slot);
  /// stop() for every plugin.
  void stop_all();

  /// Tasks of `slot` queued or running now.
  [[nodiscard]] std::size_t running(const abi::PluginSlot& slot) const;
  /// The progress of `slot`'s running tasks.
  [[nodiscard]] std::vector<TaskProgress> progress_of(const abi::PluginSlot& slot) const;
  [[nodiscard]] platform::TaskExecutor& executor() noexcept { return *executor_; }

 private:
  struct Running;
  struct PerPlugin {
    std::set<Running*> tasks;
    bool stopping = false;
  };
  void execute(Running* task) noexcept;
  void finish(Running* task) noexcept;
  [[nodiscard]] Running* find_locked(const abi::PluginSlot& slot, hf_task task) const;

  std::unique_ptr<platform::ThreadPoolExecutor> own_;
  platform::TaskExecutor* executor_ = nullptr;
  mutable std::mutex mutex_;
  std::condition_variable done_;
  std::map<const abi::PluginSlot*, PerPlugin> plugins_;
};

/// The threads part of one plugin runtime.
class Threads {
 public:
  explicit Threads(platform::TaskExecutor* executor) : tasks_(executor) {}

  [[nodiscard]] PostQueue& posts() noexcept { return posts_; }
  [[nodiscard]] Tasks& tasks() noexcept { return tasks_; }

  /// Stops one plugin's work before its shutdown: tasks cancelled and
  /// joined, posted lines dropped (PLUGIN-THR-004 with the count).
  void stop(abi::PluginSlot& slot);
  /// The plugin runs again (enable): its tasks are accepted.
  void resume(abi::PluginSlot& slot) { tasks_.resume(slot); }

  /// Command thread, between two commands: runs the lines waiting now,
  /// each as its own top-level command (see the file comment); a line that
  /// is refused or fails is reported to its plugin with PLUGIN-THR-001.
  /// No-op off the command thread, inside a plugin callback or nested
  /// run_command, and while a drain is already running.
  void drain();

 private:
  PostQueue posts_;
  Tasks tasks_;
  bool draining_ = false;
};

}  // namespace hefesto::plugin::thread
