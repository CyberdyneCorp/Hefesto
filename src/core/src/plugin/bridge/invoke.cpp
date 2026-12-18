// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The callback helper (see bridge/invoke.hpp). Owner: CMD/FAULT
// (openspec/changes/m13-plugins design D3, D9, D15).

#include "hefesto/plugin/bridge/invoke.hpp"

#include <array>
#include <cstdio>
#include <string>

#include "hefesto/plugin/abi/plugin_slot.hpp"
#include "hefesto/plugin/bridge/services.hpp"
#include "hefesto/plugin/fault/codes.hpp"
#include "hefesto/plugin/thread/codes.hpp"

namespace hefesto::plugin::bridge {

namespace {

std::chrono::nanoseconds now(const Services& services) {
  if (services.clock) {
    return services.clock();
  }
  return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch());
}

std::string seconds_text(std::chrono::nanoseconds elapsed) {
  std::array<char, 32> text{};
  const double seconds = std::chrono::duration<double>(elapsed).count();
  (void)std::snprintf(text.data(), text.size(), "%.1f", seconds);
  return text.data();
}

void report_long(abi::PluginSlot& slot, fault::CallbackKind kind, std::chrono::nanoseconds elapsed) {
  slot.emitter.emit_host(hefesto::diag::make(
      thread::codes::kLongCallback, "plugin " + slot.id + " " + slot.version + ": " +
                                        std::string{fault::callback_kind_name(kind)} + " callback ran " +
                                        seconds_text(elapsed) +
                                        " s on the command thread (longer than 2 s); move long work to a task "
                                        "(submit_task)"));
}

void report_fault_limit(abi::PluginSlot& slot, Services* services) {
  slot.emitter.emit_host(hefesto::diag::make(
      fault::codes::kDisabled, "plugin " + slot.id + " " + slot.version +
                                   " returned HF_E_INTERNAL or an undocumented status from 5 consecutive callbacks; "
                                   "it is disabled for this session (`plugin enable " + slot.id +
                                   "` enables it again)"));
  if (services != nullptr && services->on_fault_limit) {
    services->on_fault_limit(slot);
  }
}

}  // namespace

InvokeScope::InvokeScope(abi::PluginSlot& slot, fault::CallbackKind kind) noexcept
    : slot_(slot), kind_(kind), services_(services_of(slot)) {
  if (services_ == nullptr) {
    return;
  }
  if (services_->breadcrumb != nullptr) {
    ticket_ = services_->breadcrumb->open(slot.id, slot.version, kind);
  }
  if (services_->session != nullptr && services_->session->on_command_thread()) {
    started_ = now(*services_);
  }
}

InvokeScope::~InvokeScope() {
  close_breadcrumb();
}

void InvokeScope::close_breadcrumb() noexcept {
  if (services_ != nullptr && services_->breadcrumb != nullptr) {
    services_->breadcrumb->close(ticket_);
  }
  ticket_ = fault::Breadcrumb::kNone;
}

hf_status InvokeScope::finish(hf_status status) noexcept {
  close_breadcrumb();
  try {
    if (started_) {
      const std::chrono::nanoseconds elapsed = now(*services_) - *started_;
      if (elapsed > services_->long_callback) {
        report_long(slot_, kind_, elapsed);
      }
    }
    if (slot_.faults.record(status)) {
      report_fault_limit(slot_, services_);
    }
  } catch (...) {  // NOLINT(bugprone-empty-catch): a diagnostic that cannot be built is dropped
  }
  return status;
}

}  // namespace hefesto::plugin::bridge
