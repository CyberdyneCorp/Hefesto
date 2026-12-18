// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The adapters of FlowConfigService and FlowResultsService over the landed
// core CONFIG and RESULTS modules (openspec/changes/m10-digital-flow tasks
// 10.2, 13.2; design D4, D8, D14). With digital_core_service.cpp they are the
// only shell code that includes hefesto/digital/**:
//
//   CoreFlowConfigService   design folders (find_design_config, list_runs),
//                           the open ConfigDocument (load_config, set_variable,
//                           save_config), the bundled variable catalogue of the
//                           selected installation's version (Q-DIGITAL-20,
//                           -59) and new_design (Q-DIGITAL-58)
//   CoreFlowResultsService  list_runs newest first, read_results with the
//                           design's gates (Q-DIGITAL-79) and parse_metric_name
//
// The FlowRunService adapter over install/ and run/ is CoreFlowRunService
// (digital_flow_run_service.hpp, round 3, task 10.4).
//
// Toolkit-free; tested on the committed spm fixture in
// tests/unit/digital/shell/digital_flow_core_service_test.cpp. Owner:
// INTEGRATION (round 2), then SHELL.

#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/shell/digital_flow_service.hpp"

namespace hefesto::platform {
class FileSystem;
}
namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::shell::digital {

class CoreFlowConfigService final : public FlowConfigService {
 public:
  /// `root`: the folder whose sub-folders (and itself) are listed as flow
  /// designs; `version`: the selected installation's LibreLane version ("" =
  /// the newest tested version).
  CoreFlowConfigService(platform::FileSystem& files, std::filesystem::path root, std::string version = {});
  ~CoreFlowConfigService() override;
  CoreFlowConfigService(const CoreFlowConfigService&) = delete;
  CoreFlowConfigService& operator=(const CoreFlowConfigService&) = delete;

  /// The installation picked in the launch sheet (Q-DIGITAL-59).
  void set_version(std::string version);

  [[nodiscard]] std::vector<FlowDesign> list_designs() override;
  [[nodiscard]] std::optional<ConfigSnapshot> open_config(const std::string& design_dir, const std::string& config_file,
                                                          std::vector<Finding>& findings) override;
  [[nodiscard]] std::vector<CatalogueEntry> catalogue(const std::string& version) override;
  ServiceResult set_value(const std::string& key, const std::string& value_text) override;
  ServiceResult save() override;
  ServiceResult new_design(const NewDesignRequest& request) override;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

class CoreFlowResultsService final : public FlowResultsService {
 public:
  explicit CoreFlowResultsService(platform::FileSystem& files);

  /// UI thread: takes the session's output-style scale for mapping report
  /// microns to internal units (reports::internal_scale); the workers that
  /// map reports never read the editor.
  void use_scale_of(const editor::EditorState& editor);

  [[nodiscard]] std::vector<RunRow> runs(const std::string& design_dir) override;
  [[nodiscard]] std::optional<RunSummary> summary(const RunHandle& run) override;
  [[nodiscard]] std::vector<MetricValue> metrics(const RunHandle& run) override;
  // Round 3 (task 13.3): logs (results::LogView), reports (read_report_file,
  // map_violations) and compare_runs.
  [[nodiscard]] std::vector<std::string> logs(const RunHandle& run) override;
  [[nodiscard]] std::unique_ptr<RunLog> open_log(const RunHandle& run, const std::string& name,
                                                 std::vector<Finding>& findings) override;
  [[nodiscard]] std::vector<ReportRow> reports(const RunHandle& run) override;
  [[nodiscard]] ViolationReport violations(const ReportRow& report) override;
  [[nodiscard]] std::optional<ComparisonView> compare(const std::string& design_dir,
                                                      const std::vector<std::string>& tags,
                                                      std::size_t baseline) override;

 private:
  platform::FileSystem& files_;
  std::atomic<std::int64_t> scale_num_{10};  // nm per internal unit (results::reports InternalScale)
  std::atomic<std::int64_t> scale_den_{1};
};

/// The status words of hefesto-run.json and the results summary
/// ("succeeded", "completed with errors", ...); nullopt for "unknown".
[[nodiscard]] std::optional<RunState> run_state_of(const std::string& status);

/// A catalogue type as the editor groups it ("Decimal" -> number, "'a'｜'b'" -> choice).
[[nodiscard]] KeyType key_type_of(const std::string& type_text);

}  // namespace hefesto::shell::digital
