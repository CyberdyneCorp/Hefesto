// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Plugin work off and onto the command thread (see thread/threads.hpp).
// Owner: THREAD (openspec/changes/m13-plugins design D3, D9).

#include "hefesto/plugin/thread/threads.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "hefesto/cmd/command_log.hpp"
#include "hefesto/platform/task_executor.hpp"
#include "hefesto/plugin/abi/plugin_slot.hpp"
#include "hefesto/plugin/bridge/handler.hpp"
#include "hefesto/plugin/bridge/invoke.hpp"
#include "hefesto/plugin/bridge/services.hpp"
#include "hefesto/plugin/thread/codes.hpp"

/// The C ABI's hf_task: one submitted task.
struct hf_task_s {
  hefesto::plugin::abi::PluginSlot* slot = nullptr;
  hf_task_fn run = nullptr;
  void* user = nullptr;
  std::string name;
  std::atomic<bool> cancelled{false};
  double fraction = 0.0;  // guarded by Tasks::mutex_
  std::string message;    // guarded by Tasks::mutex_
};

namespace hefesto::plugin::thread {

// ---- PostQueue ---------------------------------------------------------------

hf_status PostQueue::post(abi::PluginSlot& slot, std::string line) {
  {
    const std::scoped_lock lock{mutex_};
    std::size_t& count = counts_[&slot];
    if (count < kMaxPostedPerPlugin) {
      ++count;
      queue_.push_back(Posted{&slot, std::move(line)});
      return HF_OK;
    }
  }
  slot.emitter.emit_host(hefesto::diag::make(codes::kPostQueueFull,
                                             "post_command: 10000 posted commands of " + slot.id +
                                                 " are already waiting; nothing was queued"));
  return HF_E_LIMIT;
}

std::vector<Posted> PostQueue::take() {
  const std::scoped_lock lock{mutex_};
  std::vector<Posted> out(std::make_move_iterator(queue_.begin()), std::make_move_iterator(queue_.end()));
  queue_.clear();
  counts_.clear();
  return out;
}

std::size_t PostQueue::drop(const abi::PluginSlot& slot) {
  const std::scoped_lock lock{mutex_};
  const std::size_t before = queue_.size();
  std::erase_if(queue_, [&slot](const Posted& p) { return p.slot == &slot; });
  counts_.erase(&slot);
  return before - queue_.size();
}

std::size_t PostQueue::pending(const abi::PluginSlot& slot) const {
  const std::scoped_lock lock{mutex_};
  const auto it = counts_.find(&slot);
  return it == counts_.end() ? 0 : it->second;
}

const abi::PluginSlot* PostQueue::front_slot() const {
  const std::scoped_lock lock{mutex_};
  return queue_.empty() ? nullptr : queue_.front().slot;
}

std::size_t PostQueue::size() const {
  const std::scoped_lock lock{mutex_};
  return queue_.size();
}

// ---- Tasks -------------------------------------------------------------------

struct Tasks::Running : hf_task_s {};

Tasks::Tasks(platform::TaskExecutor* executor) : executor_(executor) {
  if (executor_ == nullptr) {
    own_ = std::make_unique<platform::ThreadPoolExecutor>(2);
    executor_ = own_.get();
  }
}

Tasks::~Tasks() {
  stop_all();
}

hf_status Tasks::submit(abi::PluginSlot& slot, hf_task_fn run, void* user, std::string name) {
  auto task = std::make_unique<Running>();
  task->slot = &slot;
  task->run = run;
  task->user = user;
  task->name = std::move(name);
  {
    const std::scoped_lock lock{mutex_};
    PerPlugin& plugin = plugins_[&slot];
    if (plugin.stopping) {
      return HF_E_STATE;
    }
    if (plugin.tasks.size() >= kMaxTasksPerPlugin) {
      slot.emitter.emit_host(hefesto::diag::make(codes::kTooManyTasks, "submit_task: 64 tasks of " + slot.id +
                                                                            " are already queued or running"));
      return HF_E_LIMIT;
    }
    plugin.tasks.insert(task.get());
  }
  Running* raw = task.release();  // owned by the task until finish()
  executor_->submit([this, raw] { execute(raw); });
  return HF_OK;
}

void Tasks::execute(Running* task) noexcept {
  abi::PluginSlot& slot = *task->slot;
  // Every accepted task runs exactly once, also one cancelled before it started (task_cancelled then answers
  // true from its first call): `user` belongs to the plugin until run returns, and skipping run would leak
  // whatever the plugin passed there (the C++ wrapper's task record). The plugin's tasks are always stopped
  // while it may still call the host (NativeInstance: before shutdown, and before a failed init marks it).
  const hf_status status = bridge::invoke(
      slot, fault::CallbackKind::task, [&] { return task->run(slot.ctx(), task->user, static_cast<hf_task>(task)); });
  if (status != HF_OK && status != HF_E_CANCELLED) {
    try {
      slot.emitter.emit_host(hefesto::diag::make(codes::kTaskFailed, "task \"" + task->name + "\" of " + slot.id +
                                                                         " returned status " + std::to_string(status)));
    } catch (...) {  // NOLINT(bugprone-empty-catch): nothing may escape to the worker
    }
  }
  finish(task);
}

void Tasks::finish(Running* task) noexcept {
  {
    // Notified under the lock: a waiter in stop() may destroy this object
    // as soon as it sees the set empty.
    const std::scoped_lock lock{mutex_};
    if (const auto plugin = plugins_.find(task->slot); plugin != plugins_.end()) {
      plugin->second.tasks.erase(task);
    }
    done_.notify_all();
  }
  delete task;  // NOLINT(cppcoreguidelines-owning-memory): released in submit()
}

Tasks::Running* Tasks::find_locked(const abi::PluginSlot& slot, hf_task task) const {
  const auto plugin = plugins_.find(&slot);
  if (plugin == plugins_.end()) {
    return nullptr;
  }
  for (Running* r : plugin->second.tasks) {
    if (static_cast<hf_task>(r) == task) {
      return r;
    }
  }
  return nullptr;
}

namespace {

hf_status bad_task(abi::PluginSlot& slot, std::string_view function, std::string_view why) {
  slot.emitter.emit_host(hefesto::diag::make(codes::kBadTask, std::string{function} + ": " + std::string{why}));
  return HF_E_INVALID_ARG;
}

}  // namespace

hf_status Tasks::progress(abi::PluginSlot& slot, hf_task task, double fraction, std::string message) {
  if (!std::isfinite(fraction) || fraction < 0.0 || fraction > 1.0) {
    return bad_task(slot, "task_progress", "the fraction must be between 0 and 1");
  }
  const std::scoped_lock lock{mutex_};
  Running* running = find_locked(slot, task);
  if (running == nullptr) {
    return bad_task(slot, "task_progress", "the task is not running for this plugin");
  }
  running->fraction = fraction;
  running->message = std::move(message);
  return HF_OK;
}

hf_status Tasks::cancelled(abi::PluginSlot& slot, hf_task task, bool* out) {
  if (out == nullptr) {
    return HF_E_INVALID_ARG;
  }
  const std::scoped_lock lock{mutex_};
  const Running* running = find_locked(slot, task);
  if (running == nullptr) {
    return bad_task(slot, "task_cancelled", "the task is not running for this plugin");
  }
  *out = running->cancelled.load(std::memory_order_acquire);
  return HF_OK;
}

void Tasks::stop(const abi::PluginSlot& slot) {
  std::unique_lock lock{mutex_};
  PerPlugin& plugin = plugins_[&slot];
  plugin.stopping = true;
  for (Running* r : plugin.tasks) {
    r->cancelled.store(true, std::memory_order_release);
  }
  done_.wait(lock, [&plugin] { return plugin.tasks.empty(); });
}

void Tasks::resume(const abi::PluginSlot& slot) {
  const std::scoped_lock lock{mutex_};
  plugins_[&slot].stopping = false;
}

void Tasks::stop_all() {
  std::unique_lock lock{mutex_};
  for (auto& [slot, plugin] : plugins_) {
    plugin.stopping = true;
    for (Running* r : plugin.tasks) {
      r->cancelled.store(true, std::memory_order_release);
    }
  }
  done_.wait(lock, [this] {
    return std::all_of(plugins_.begin(), plugins_.end(), [](const auto& p) { return p.second.tasks.empty(); });
  });
}

std::size_t Tasks::running(const abi::PluginSlot& slot) const {
  const std::scoped_lock lock{mutex_};
  const auto plugin = plugins_.find(&slot);
  return plugin == plugins_.end() ? 0 : plugin->second.tasks.size();
}

std::vector<TaskProgress> Tasks::progress_of(const abi::PluginSlot& slot) const {
  std::vector<TaskProgress> out;
  const std::scoped_lock lock{mutex_};
  const auto plugin = plugins_.find(&slot);
  if (plugin != plugins_.end()) {
    for (const Running* r : plugin->second.tasks) {
      out.push_back(TaskProgress{r->name, r->fraction, r->message});
    }
  }
  return out;
}

// ---- Threads -----------------------------------------------------------------

void Threads::stop(abi::PluginSlot& slot) {
  tasks_.stop(slot);
  if (const std::size_t dropped = posts_.drop(slot); dropped > 0) {
    slot.emitter.emit_host(hefesto::diag::make(codes::kDropped, std::to_string(dropped) + " posted commands of " +
                                                                    slot.id + " were dropped: the plugin stopped"));
  }
}

namespace {

// Whether the command thread is between two commands: not inside a plugin
// callback or a nested run_command, whose undo group a posted command must
// not join.
bool between_commands(const bridge::Session& session) {
  return session.on_command_thread() && session.dispatcher() != nullptr && !session.in_callback() &&
         session.depth() == 0 && !hefesto::cmd::ReplayedByOuterCommand::active();
}

void run_one(Posted& posted) {
  abi::PluginSlot& slot = *posted.slot;
  bridge::Services* services = bridge::services_of(slot);
  if (services == nullptr || services->session == nullptr) {
    return;
  }
  if (!abi::may_call_host(slot.state)) {  // disabled while the lines before it ran
    slot.emitter.emit_host(hefesto::diag::make(codes::kDropped, "1 posted commands of " + slot.id +
                                                                    " were dropped: the plugin stopped"));
    return;
  }
  bridge::RunOutcome outcome = bridge::run_posted(*services->session, posted.line, slot.origin(),
                                                  bridge::class_check_for(slot, *services), slot.compat.magic_compat);
  if (outcome.status == bridge::RunStatus::ok) {
    return;
  }
  std::string why = outcome.result.diagnostics.empty() ? std::string{"it failed"}
                                                       : outcome.result.diagnostics.front().code + " " +
                                                             outcome.result.diagnostics.front().text;
  slot.emitter.emit_host(hefesto::diag::make(codes::kPostedFailed,
                                             "posted command `" + posted.line + "` of " + slot.id + ": " + why));
}

}  // namespace

void Threads::drain() {
  const abi::PluginSlot* first = posts_.front_slot();
  if (draining_ || first == nullptr) {
    return;
  }
  // Every slot of one runtime shares its Session; any waiting line names it.
  const bridge::Services* services = bridge::services_of(*first);
  if (services == nullptr || services->session == nullptr || !between_commands(*services->session)) {
    return;  // not now; the lines wait for the next command boundary
  }
  std::vector<Posted> lines = posts_.take();
  draining_ = true;
  for (Posted& p : lines) {
    run_one(p);
  }
  draining_ = false;
}

}  // namespace hefesto::plugin::thread
