// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A scripted DigitalBlockService for the digital-flow view-model tests: it
// returns canned answers and records every request, so a test can check
// how many core calls (undo groups) an action makes. plan_import can be
// held on a gate to test progress and cancel off the UI thread.
//
// Owner: SHELL (openspec/changes/m10-digital-flow task 7.2).

#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "hefesto/shell/digital_block_service.hpp"

namespace hefesto::shell::digital::test {

/// A one-shot gate the worker waits on (released by the test).
class Gate {
 public:
  void open() {
    {
      const std::lock_guard lock(mutex_);
      open_ = true;
    }
    cv_.notify_all();
  }
  /// Waits until opened or `cancel` is set; true when opened.
  bool wait(const std::atomic<bool>& cancel) {
    std::unique_lock lock(mutex_);
    while (!open_) {
      if (cancel.load()) return false;
      cv_.wait_for(lock, std::chrono::milliseconds{2});
    }
    return true;
  }

 private:
  std::mutex mutex_;
  std::condition_variable cv_;
  bool open_ = false;
};

class FakeDigitalService final : public DigitalBlockService {
 public:
  std::vector<BlockSummary> blocks;
  std::map<std::string, BlockDetail> details;
  std::function<PlanOutcome(const ImportRequest&)> planner;
  Gate* gate = nullptr;               // plan_import waits on it after its first progress
  std::thread::id plan_thread;        // the thread plan_import ran on
  std::vector<ImportRequest> plan_requests;
  std::vector<ImportPlanView> commits;
  std::vector<std::pair<std::string, Representation>> representation_calls;
  std::vector<PlacementRequest> place_calls;
  std::function<PlacementResult(const PlacementRequest&)> placer;
  std::map<std::string, std::vector<SupplyEntry>> supply;
  std::vector<std::string> nets{"vccd1", "vssd1", "vdda1"};
  std::vector<SupplyEdit> supply_calls;
  std::vector<Finding> check_findings;
  std::vector<StrapRequest> strap_calls;
  ServiceResult strap_result;

  std::vector<BlockSummary> list_blocks() override { return blocks; }

  std::optional<BlockDetail> block_info(const std::string& name) override {
    const auto it = details.find(name);
    if (it == details.end()) return std::nullopt;
    return it->second;
  }

  PlanOutcome plan_import(const ImportRequest& request, const ProgressSink& progress,
                          const std::atomic<bool>& cancel) override {
    plan_thread = std::this_thread::get_id();
    {
      const std::lock_guard lock(mutex_);
      plan_requests.push_back(request);
    }
    progress(Progress{"reading the source", 1, 4});
    if (gate != nullptr && !gate->wait(cancel)) return PlanOutcome{std::nullopt, {}, true};
    progress(Progress{"hashing spm.gds", 3, 4});
    return planner ? planner(request) : PlanOutcome{};
  }

  ServiceResult commit_import(const ImportPlanView& plan) override {
    commits.push_back(plan);
    return {};
  }

  ServiceResult set_representation(const std::string& block, Representation r) override {
    representation_calls.emplace_back(block, r);
    for (BlockSummary& b : blocks) {
      if (b.name == block) b.representation = r;
    }
    return {};
  }

  std::string default_instance_name(const std::string& block) override { return "u_" + block + "_2"; }

  PlacementResult place(const PlacementRequest& request) override {
    place_calls.push_back(request);
    return placer ? placer(request) : PlacementResult{};
  }

  std::vector<std::string> instances() override {
    std::vector<std::string> out;
    for (const auto& [name, map] : supply) out.push_back(name);
    return out;
  }

  std::vector<SupplyEntry> supply_map(const std::string& instance) override { return supply[instance]; }
  std::vector<std::string> parent_nets() override { return nets; }

  ServiceResult set_supply_map(const SupplyEdit& edit) override {
    supply_calls.push_back(edit);
    for (const auto& [pin, net] : edit.pins) {
      for (SupplyEntry& e : supply[edit.instance]) {
        if (e.pin == pin) {
          e.net = net;
          e.is_default = false;
        }
      }
    }
    return {};
  }

  std::vector<Finding> supply_check() override { return check_findings; }

  ServiceResult draw_strap(const StrapRequest& request) override {
    strap_calls.push_back(request);
    return strap_result;
  }

  // Round 3: PDN entries, canvas picks, Reveal file, Open DEF view.
  std::vector<std::string> pdn;
  std::vector<Finding> pdn_warnings;
  std::optional<std::string> picked;
  std::optional<std::pair<std::string, std::string>> box_centre;
  std::vector<std::string> def_views;

  std::vector<std::string> pdn_entries(std::vector<Finding>& findings) override {
    findings.insert(findings.end(), pdn_warnings.begin(), pdn_warnings.end());
    return pdn;
  }
  std::optional<std::string> selected_instance() override { return picked; }
  std::optional<std::pair<std::string, std::string>> box_center_um() override { return box_centre; }
  std::string stored_path(const std::string& block, const std::string& relative) override {
    return "/p/blocks/" + block + "/" + relative;
  }
  ServiceResult open_def_view(const std::string& block) override {
    def_views.push_back(block);
    return {};
  }

  [[nodiscard]] std::size_t plan_count() {
    const std::lock_guard lock(mutex_);
    return plan_requests.size();
  }

 private:
  std::mutex mutex_;
};

/// Block `spm` of the spec's scenarios, in full representation.
inline BlockSummary spm_summary() {
  BlockSummary b;
  b.name = "spm";
  b.representation = Representation::full;
  b.pdk = "sky130A";
  b.pdk_version = "bdc9412b";
  return b;
}

}  // namespace hefesto::shell::digital::test
