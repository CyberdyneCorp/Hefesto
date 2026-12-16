// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin/thread: the host functions this module implements, installed into
// each plugin's table by abi::install_all_host_functions: post_command,
// submit_task, task_progress and task_cancelled (Requirement "Threading
// rules"; design D9; Q-PLUGIN-50). All any-thread. Owner: THREAD.

#include <string>

#include "hefesto/plugin/abi/host_installers.hpp"
#include "hefesto/plugin/abi/strings.hpp"
#include "hefesto/plugin/bridge/codes.hpp"
#include "hefesto/plugin/bridge/services.hpp"
#include "hefesto/plugin/thread/threads.hpp"

namespace hefesto::plugin::thread {

namespace {

// The runtime's Threads for the calling plugin; null when it has none.
Threads* threads_of(hf_ctx ctx) {
  const bridge::Services* services = bridge::services_of(*abi::slot_of(ctx));
  return services == nullptr ? nullptr : services->threads;
}

// A string the plugin passed, or the refusal's status after it was emitted
// (abi::check_str's code, or `code` when given; HF_E_LIMIT past the cap).
struct Checked {
  std::string text;
  hf_status status = HF_OK;
};

Checked checked(abi::PluginSlot& slot, hf_str text, std::size_t cap, std::string_view what,
                std::string_view code = {}) {
  auto value = abi::check_str(text, cap, what);
  if (value.ok()) {
    return {std::string{value.value()}, HF_OK};
  }
  hefesto::diag::Diagnostic failure = value.error();
  const hf_status status = abi::status_of(failure);
  if (!code.empty()) {
    failure.code = std::string{code};
  }
  slot.emitter.emit_host(std::move(failure));
  return {{}, status};
}

hf_status post_command_impl(hf_ctx ctx, hf_str line) {
  abi::PluginSlot& slot = *abi::slot_of(ctx);
  Threads* threads = threads_of(ctx);
  if (threads == nullptr) {
    return HF_E_STATE;
  }
  // The same line rules as run_command: PLUGIN-CMD-002, HF_E_LIMIT past 1 MiB.
  Checked text = checked(slot, line, abi::kMaxStringArgument, "post_command line", bridge::codes::kBadArgument);
  if (text.status != HF_OK) {
    return text.status;
  }
  return threads->posts().post(slot, std::move(text.text));
}

hf_status submit_task_impl(hf_ctx ctx, hf_task_fn run, void* user, hf_str name) {
  abi::PluginSlot& slot = *abi::slot_of(ctx);
  Threads* threads = threads_of(ctx);
  if (threads == nullptr) {
    return HF_E_STATE;
  }
  if (run == nullptr) {
    return HF_E_INVALID_ARG;
  }
  Checked label = checked(slot, name, abi::kMaxDescriptorString, "submit_task name");
  if (label.status != HF_OK) {
    return label.status;
  }
  return threads->tasks().submit(slot, run, user, std::move(label.text));
}

hf_status task_progress_impl(hf_ctx ctx, hf_task task, double fraction, hf_str message) {
  abi::PluginSlot& slot = *abi::slot_of(ctx);
  Threads* threads = threads_of(ctx);
  if (threads == nullptr) {
    return HF_E_STATE;
  }
  Checked text = checked(slot, message, abi::kMaxDescriptorString, "task_progress message");
  if (text.status != HF_OK) {
    return text.status;
  }
  return threads->tasks().progress(slot, task, fraction, std::move(text.text));
}

hf_status task_cancelled_impl(hf_ctx ctx, hf_task task, bool* out) {
  Threads* threads = threads_of(ctx);
  if (threads == nullptr) {
    return HF_E_STATE;
  }
  return threads->tasks().cancelled(*abi::slot_of(ctx), task, out);
}

}  // namespace

void install_host_functions(abi::HostFunctionTable& table) {
  table.set<HF_FN_POST_COMMAND>(&post_command_impl);
  table.set<HF_FN_SUBMIT_TASK>(&submit_task_impl);
  table.set<HF_FN_TASK_PROGRESS>(&task_progress_impl);
  table.set<HF_FN_TASK_CANCELLED>(&task_cancelled_impl);
}

}  // namespace hefesto::plugin::thread
