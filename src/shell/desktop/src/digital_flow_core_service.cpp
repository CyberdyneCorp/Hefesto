// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// CoreFlowConfigService and CoreFlowResultsService (see the header).

#include "hefesto/shell/digital_flow_core_service.hpp"

#include <functional>
#include <memory>
#include <set>
#include <string_view>
#include <utility>

#include "hefesto/digital/config/catalogue.hpp"
#include "hefesto/digital/config/config.hpp"
#include "hefesto/digital/config/design.hpp"
#include "hefesto/digital/reports/mapping.hpp"
#include "hefesto/digital/reports/reports.hpp"
#include "hefesto/digital/results/compare.hpp"
#include "hefesto/digital/results/log.hpp"
#include "hefesto/digital/results/metrics.hpp"
#include "hefesto/digital/results/summary.hpp"
#include "hefesto/digital/run/runs.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::shell::digital {

namespace cfg = ::hefesto::digital::config;
namespace res = ::hefesto::digital::results;
namespace rep = ::hefesto::digital::reports;
namespace run = ::hefesto::digital::run;

namespace {

Severity severity_of(diag::Severity s) {
  switch (s) {
    case diag::Severity::error:
      return Severity::error;
    case diag::Severity::warning:
      return Severity::warning;
    default:
      return Severity::info;
  }
}

Finding finding_of(const diag::Diagnostic& d) { return Finding{d.code, severity_of(d.severity), d.text}; }

ServiceResult refused(const diag::Diagnostic& d) { return ServiceResult{false, {finding_of(d)}}; }

ServiceResult refused(std::string code, std::string text) {
  return ServiceResult{false, {Finding{std::move(code), Severity::error, std::move(text)}}};
}

ConfigFormat shell_format(cfg::ConfigFormat f) {
  switch (f) {
    case cfg::ConfigFormat::yaml:
      return ConfigFormat::yaml;
    case cfg::ConfigFormat::tcl:
      return ConfigFormat::tcl;
    default:
      return ConfigFormat::json;
  }
}

/// A copy of `node` without source information (a built node), so it can be
/// set into another document.
cfg::ConfigNode fresh(const cfg::ConfigNode& node) {
  switch (node.kind) {
    case cfg::NodeKind::boolean:
      return cfg::ConfigNode::boolean(node.text == "true");
    case cfg::NodeKind::number:
      return cfg::ConfigNode::number(node.text);
    case cfg::NodeKind::string:
      return cfg::ConfigNode::string(node.text);
    case cfg::NodeKind::list: {
      cfg::ConfigNode list = cfg::ConfigNode::list();
      for (const cfg::ConfigNode& item : node.items) {
        list.items.push_back(fresh(item));
      }
      return list;
    }
    case cfg::NodeKind::mapping: {
      cfg::ConfigNode mapping = cfg::ConfigNode::mapping();
      for (const cfg::ConfigNode& member : node.items) {
        mapping.set_member(member.key, fresh(member));
      }
      return mapping;
    }
    default:
      return cfg::ConfigNode::null_value();
  }
}

/// The editor's value text: a JSON list or dictionary as written, anything
/// else read as `flow config set` reads a word (by the key's type, Q-DIGITAL-59).
diag::Outcome<cfg::ConfigNode> value_of(const std::string& text, const cfg::VariableInfo* info) {
  if (!text.empty() && (text.front() == '[' || text.front() == '{')) {
    auto wrapped = cfg::ConfigDocument::parse("{\"v\": " + text + "}", cfg::ConfigFormat::json);
    if (wrapped.ok() && wrapped.value().get({"v"}) != nullptr) {
      return fresh(*wrapped.value().get({"v"}));
    }
  }
  return cfg::value_from_word(text, info);
}

std::string first_paragraph(const std::string& text) { return text.substr(0, text.find("\n\n")); }

/// The quoted words of a choice type ("'a'｜'b'").
std::vector<std::string> choices_of(const std::string& type_text) {
  std::vector<std::string> out;
  std::size_t at = 0;
  while ((at = type_text.find('\'', at)) != std::string::npos) {
    const std::size_t end = type_text.find('\'', at + 1);
    if (end == std::string::npos) {
      break;
    }
    out.push_back(type_text.substr(at + 1, end - at - 1));
    at = end + 1;
  }
  return out;
}

std::string version_or_newest(std::string version) {
  return version.empty() ? std::string{cfg::kNewestTestedVersion} : std::move(version);
}

RunState row_state(const std::string& status) {
  // A run started outside Hefesto has no recorded status ("unknown"); the
  // list shows it as lost until its summary is read (Q-DIGITAL-73, -67).
  return run_state_of(status).value_or(RunState::lost);
}

RunRow row_of(const run::RunSummary& r) {
  return RunRow{r.tag, row_state(r.status), r.started, {}, r.version, r.pdk, r.label, r.kept};
}

std::string threshold_text(const res::Gate& gate) {
  return std::string{gate.op == res::GateOp::greater ? "≤ " : "≥ "} + gate.threshold_text;
}

GateResult gate_result(res::GateState state) {
  switch (state) {
    case res::GateState::pass:
      return GateResult::pass;
    case res::GateState::fail:
      return GateResult::fail;
    default:
      return GateResult::missing;
  }
}

std::filesystem::path run_dir_of(const RunHandle& run) {
  return std::filesystem::path{run.design_dir} / "runs" / run.tag;
}

std::optional<res::RunResults> read_run(platform::FileSystem& files, const RunHandle& handle) {
  const res::GateSet gates = res::read_design_gates(files, handle.design_dir);
  auto read = res::read_results(files, run_dir_of(handle), {}, &gates);
  if (!read.ok()) {
    return std::nullopt;
  }
  return std::move(read).value();
}

LogLevel level_of(res::LogSeverity s) {
  switch (s) {
    case res::LogSeverity::error:
      return LogLevel::error;
    case res::LogSeverity::warning:
      return LogLevel::warning;
    case res::LogSeverity::info:
      break;
  }
  return LogLevel::info;
}

res::LogSeverity severity_of(LogLevel l) {
  switch (l) {
    case LogLevel::error:
      return res::LogSeverity::error;
    case LogLevel::warning:
      return res::LogSeverity::warning;
    case LogLevel::info:
      break;
  }
  return res::LogSeverity::info;
}

std::vector<LogLineView> lines_of(const diag::Outcome<std::vector<res::LogLine>>& read) {
  std::vector<LogLineView> out;
  if (!read.ok()) return out;
  for (const res::LogLine& l : read.value()) out.push_back(LogLineView{l.number, level_of(l.severity), l.text});
  return out;
}

/// One opened log over results::LogView.
class CoreRunLog final : public RunLog {
 public:
  explicit CoreRunLog(res::LogView view) : view_(std::move(view)) {}
  [[nodiscard]] std::uint64_t line_count() override { return view_.line_count(); }
  [[nodiscard]] bool paged() const override { return view_.paged(); }
  [[nodiscard]] std::vector<LogLineView> page(std::uint64_t first, std::size_t count) override {
    return lines_of(view_.page(first, count));
  }
  [[nodiscard]] std::vector<LogLineView> find(const std::vector<LogLevel>& levels, const std::string& text,
                                              std::uint64_t from, std::size_t max) override {
    res::LogFilter filter;
    for (const LogLevel l : levels) filter.severities.insert(severity_of(l));
    filter.text = text;
    return lines_of(view_.find(filter, from, max));
  }
  std::uint64_t follow() override {
    (void)view_.follow();
    return view_.line_count();
  }

 private:
  res::LogView view_;
};

/// The lines of a small log of the run folder as a set (warning.log, error.log).
std::set<std::string, std::less<>> line_set_of(platform::FileSystem& files, const std::filesystem::path& path) {
  const auto text = files.read_at_most(path, 16U * 1024U * 1024U);
  return text.ok() ? res::line_set(text.value()) : std::set<std::string, std::less<>>{};
}

std::string kind_text(rep::ReportKind kind) {
  switch (kind) {
    case rep::ReportKind::magic_drc:
      return "Magic DRC";
    case rep::ReportKind::openroad_drc:
      return "OpenROAD DRC";
    case rep::ReportKind::klayout:
      return "KLayout";
    case rep::ReportKind::antenna:
      return "antenna";
    case rep::ReportKind::lvs:
      break;
  }
  return "LVS";
}

std::string delta_text(const res::Delta& d) {
  if (d.verdict == res::Verdict::none && d.absolute == "n/a") return "n/a";
  std::string out = d.absolute + " (" + d.relative + ")";
  if (d.verdict != res::Verdict::none) out += " " + std::string{res::verdict_name(d.verdict)};
  return out;
}

ComparisonRow comparison_row(const res::MetricComparison& m, std::size_t baseline) {
  ComparisonRow row;
  row.metric = m.name;
  for (std::size_t i = 0; i < m.values.size(); ++i) {
    row.values.push_back(m.values[i].value_or(std::string{}));
    const bool base = i == baseline || i >= m.deltas.size();
    row.deltas.push_back(base ? std::string{} : delta_text(m.deltas[i]));
    // Changed: the value differs from the baseline's (a missing value included).
    if (!base && baseline < m.values.size() && m.values[i] != m.values[baseline]) row.changed = true;
  }
  return row;
}

std::string config_line(const res::ConfigChange& c) {
  switch (c.kind) {
    case res::ChangeKind::added:
      return "+ " + c.key + " = " + c.after;
    case res::ChangeKind::removed:
      return "- " + c.key + " = " + c.before;
    case res::ChangeKind::changed:
      break;
  }
  return "~ " + c.key + ": " + c.before + " → " + c.after;
}

}  // namespace

std::optional<RunState> run_state_of(const std::string& status) {
  static const std::pair<std::string_view, RunState> kWords[] = {
      {"running", RunState::running},
      {"succeeded", RunState::succeeded},
      {"completed with errors", RunState::completed_with_errors},
      {"failed", RunState::failed},
      {"cancelled", RunState::cancelled},
  };
  for (const auto& [word, state] : kWords) {
    if (status == word) {
      return state;
    }
  }
  return std::nullopt;
}

KeyType key_type_of(const std::string& type_text) {
  std::string t = type_text;
  if (!t.empty() && t.back() == '?') {
    t.pop_back();
  }
  if (t.find('\'') != std::string::npos) {
    return KeyType::choice;
  }
  static const std::pair<std::string_view, KeyType> kPrefixes[] = {
      {"Decimal", KeyType::number}, {"int", KeyType::integer},  {"bool", KeyType::boolean},
      {"str", KeyType::string},     {"Path", KeyType::path},    {"List", KeyType::list},
      {"Tuple", KeyType::list},     {"Dict", KeyType::dictionary}, {"dict", KeyType::dictionary},
  };
  for (const auto& [prefix, type] : kPrefixes) {
    if (t == prefix || t.starts_with(std::string{prefix} + "[")) {
      return type;
    }
  }
  return KeyType::unknown;
}

// --- CoreFlowConfigService -------------------------------------------------------------------

struct CoreFlowConfigService::Impl {
  platform::FileSystem& files;
  std::filesystem::path root;
  std::string version;
  std::optional<cfg::ConfigDocument> doc;
  std::filesystem::path path;

  [[nodiscard]] const cfg::VariableCatalogue* catalogue() const {
    return doc ? cfg::load_catalogue(version, cfg::config_flow(*doc)) : cfg::load_catalogue(version);
  }

  [[nodiscard]] std::optional<FlowDesign> design_at(const std::filesystem::path& dir) const {
    auto found = cfg::find_design_config(files, dir);
    if (!found.ok() || found.value().candidates.empty()) {
      return std::nullopt;
    }
    FlowDesign design;
    design.name = dir.filename().string();
    design.dir = dir.string();
    for (const platform::Path& file : found.value().candidates) {
      design.config_files.push_back(file.filename().string());
    }
    auto runs = run::list_runs(files, dir);
    if (runs.ok() && !runs.value().empty()) {
      const run::RunSummary& last = runs.value().front();
      design.last_run_tag = last.tag;
      design.last_state = run_state_of(last.status);
      design.run_active = design.last_state == RunState::running;
    }
    return design;
  }
};

CoreFlowConfigService::CoreFlowConfigService(platform::FileSystem& files, std::filesystem::path root,
                                             std::string version)
    : impl_(std::make_unique<Impl>(Impl{files, std::move(root), version_or_newest(std::move(version)), {}, {}})) {}

CoreFlowConfigService::~CoreFlowConfigService() = default;

void CoreFlowConfigService::set_version(std::string version) { impl_->version = version_or_newest(std::move(version)); }

std::vector<FlowDesign> CoreFlowConfigService::list_designs() {
  std::vector<FlowDesign> out;
  if (auto self = impl_->design_at(impl_->root)) {
    out.push_back(std::move(*self));
  }
  auto entries = impl_->files.list(impl_->root);
  if (!entries.ok()) {
    return out;
  }
  for (const platform::Path& entry : entries.value()) {
    if (auto design = impl_->design_at(entry)) {
      out.push_back(std::move(*design));
    }
  }
  return out;
}

std::optional<ConfigSnapshot> CoreFlowConfigService::open_config(const std::string& design_dir,
                                                                 const std::string& config_file,
                                                                 std::vector<Finding>& findings) {
  const std::filesystem::path path = std::filesystem::path{design_dir} / config_file;
  auto loaded = cfg::load_config(impl_->files, path);
  if (!loaded.ok()) {
    findings.push_back(finding_of(loaded.error()));
    return std::nullopt;
  }
  impl_->doc.emplace(std::move(loaded).value());
  impl_->path = path;
  const cfg::ConfigDocument& doc = *impl_->doc;
  ConfigSnapshot snap;
  snap.path = path.string();
  snap.format = shell_format(doc.format());
  if (doc.read_only_reason()) {
    snap.read_only = finding_of(*doc.read_only_reason());
  }
  if (const cfg::ConfigNode* root = doc.root()) {
    for (const cfg::ConfigNode& member : root->items) {
      snap.entries.push_back(ConfigEntry{member.key, std::string{doc.source(member)}});
    }
  }
  snap.librelane_version = impl_->version;
  snap.tested_version = impl_->catalogue() != nullptr;
  return snap;
}

std::vector<CatalogueEntry> CoreFlowConfigService::catalogue(const std::string& version) {
  std::vector<CatalogueEntry> out;
  const cfg::VariableCatalogue* catalogue = cfg::load_catalogue(version);
  if (catalogue == nullptr) {
    return out;  // untested version: no types (Q-DIGITAL-20)
  }
  for (const cfg::VariableInfo* info : catalogue->flow_variables()) {
    CatalogueEntry entry{info->name, key_type_of(info->type), info->type,
                         info->default_text == "null" ? std::string{} : info->default_text,
                         first_paragraph(info->description), {}};
    if (entry.type == KeyType::choice) {
      entry.choices = choices_of(info->type);
    }
    out.push_back(std::move(entry));
  }
  return out;
}

ServiceResult CoreFlowConfigService::set_value(const std::string& key, const std::string& value_text) {
  if (!impl_->doc) {
    return refused("DIGITAL-CONFIG-001", "No configuration is open.");
  }
  const cfg::VariableCatalogue* catalogue = impl_->catalogue();
  const cfg::VariableInfo* info = catalogue != nullptr ? catalogue->find(key) : nullptr;
  auto value = value_of(value_text, info);
  if (!value.ok()) {
    return refused(value.error());
  }
  auto set = cfg::set_variable(*impl_->doc, {key}, value.value(), catalogue);
  if (!set.ok()) {
    return refused(set.error());
  }
  ServiceResult out;
  for (const diag::Diagnostic& warning : set.value()) {
    out.findings.push_back(finding_of(warning));
  }
  return out;
}

ServiceResult CoreFlowConfigService::save() {
  if (!impl_->doc) {
    return refused("DIGITAL-CONFIG-001", "No configuration is open.");
  }
  auto saved = cfg::save_config(impl_->files, impl_->path, *impl_->doc);
  return saved.ok() ? ServiceResult{} : refused(saved.error());
}

ServiceResult CoreFlowConfigService::new_design(const NewDesignRequest& request) {
  cfg::NewDesignRequest core;
  core.dir = std::filesystem::path{request.parent_dir} / request.name;
  core.name = request.name;
  if (!request.verilog_file.empty()) {
    core.verilog.emplace_back(request.verilog_file);
  }
  if (!request.clock_port.empty()) {
    core.clock_port = request.clock_port;
  }
  if (!request.clock_period.empty()) {
    core.clock_period = request.clock_period;
  }
  core.format = request.format == ConfigFormat::yaml ? cfg::ConfigFormat::yaml : cfg::ConfigFormat::json;
  auto created = cfg::new_design(impl_->files, core);
  return created.ok() ? ServiceResult{} : refused(created.error());
}

// --- CoreFlowResultsService ------------------------------------------------------------------

CoreFlowResultsService::CoreFlowResultsService(platform::FileSystem& files) : files_(files) {}

void CoreFlowResultsService::use_scale_of(const editor::EditorState& editor) {
  const rep::InternalScale scale = rep::internal_scale(editor);
  scale_num_ = scale.nm_per_unit_num;
  scale_den_ = scale.nm_per_unit_den;
}

std::vector<RunRow> CoreFlowResultsService::runs(const std::string& design_dir) {
  std::vector<RunRow> out;
  auto listed = run::list_runs(files_, design_dir);
  if (!listed.ok()) {
    return out;
  }
  for (const run::RunSummary& r : listed.value()) {
    out.push_back(row_of(r));
  }
  return out;
}

std::optional<RunSummary> CoreFlowResultsService::summary(const RunHandle& handle) {
  const auto read = read_run(files_, handle);
  if (!read) {
    return std::nullopt;
  }
  const res::RunSummary& s = read->summary;
  RunSummary out;
  out.run = RunRow{s.tag.empty() ? handle.tag : s.tag, row_state(s.status), s.started, s.duration,
                   s.librelane_version, s.pdk, s.label, false};
  out.design = s.design;
  out.final_dir = s.has_final ? (run_dir_of(handle) / "final").string() : std::string{};
  for (const res::GateRow& row : read->gates.rows) {
    out.gates.push_back(
        GateRow{row.gate.metric, row.gate.metric, row.value, threshold_text(row.gate), gate_result(row.state)});
  }
  for (const diag::Diagnostic& d : read->diagnostics) {
    out.findings.push_back(finding_of(d));
  }
  return out;
}

std::vector<MetricValue> CoreFlowResultsService::metrics(const RunHandle& handle) {
  std::vector<MetricValue> out;
  const auto read = read_run(files_, handle);
  if (!read) {
    return out;
  }
  for (const res::Metric& metric : read->metrics.items) {
    res::MetricName name = res::parse_metric_name(metric.name);
    out.push_back(MetricValue{metric.name, std::move(name.base), std::move(name.dimensions), metric.text});
  }
  return out;
}

// --- round 3: logs, reports, comparison (task 13.3) ------------------------------------------

std::vector<std::string> CoreFlowResultsService::logs(const RunHandle& handle) {
  std::vector<std::string> out;
  const auto read = read_run(files_, handle);
  if (!read) return out;
  out.emplace_back("flow.log");
  for (const res::StepInfo& step : read->steps) {
    if (step.has_log) out.push_back(step.dir + "/" + step.slug + ".log");
  }
  return out;
}

std::unique_ptr<RunLog> CoreFlowResultsService::open_log(const RunHandle& handle, const std::string& name,
                                                         std::vector<Finding>& findings) {
  const std::filesystem::path dir = run_dir_of(handle);
  const std::filesystem::path path = (dir / name).lexically_normal();
  if (name.empty() || name.find("..") != std::string::npos || std::filesystem::path{name}.is_absolute()) {
    findings.push_back(Finding{"DIGITAL-RESULT-001", Severity::error, "Not a log of run " + handle.tag + ": " + name});
    return nullptr;
  }
  auto source = res::open_file_range(path);
  if (!source.ok()) {
    findings.push_back(finding_of(source.error()));
    return nullptr;
  }
  auto view = res::LogView::open(std::move(source).value());
  if (!view.ok()) {
    findings.push_back(finding_of(view.error()));
    return nullptr;
  }
  res::LogView opened = std::move(view).value();
  opened.set_severity_sets(line_set_of(files_, dir / "warning.log"), line_set_of(files_, dir / "error.log"));
  return std::make_unique<CoreRunLog>(std::move(opened));
}

std::vector<ReportRow> CoreFlowResultsService::reports(const RunHandle& handle) {
  std::vector<ReportRow> out;
  const auto read = read_run(files_, handle);
  if (!read) return out;
  for (const res::ReportRef& r : read->reports) {
    out.push_back(ReportRow{r.path.filename().string(), kind_text(r.kind), r.step, r.path.string()});
  }
  return out;
}

ViolationReport CoreFlowResultsService::violations(const ReportRow& row) {
  ViolationReport out;
  const auto kind = rep::report_kind_of(row.path);
  if (!kind) {
    out.findings.push_back(Finding{"DIGITAL-RESULT-001", Severity::error, "Not a report Hefesto reads: " + row.name});
    return out;
  }
  auto report = rep::read_report_file(files_, row.path, *kind);
  if (!report.ok()) {
    out.findings.push_back(finding_of(report.error()));
    return out;
  }
  for (const diag::Diagnostic& d : report.value().diagnostics) out.findings.push_back(finding_of(d));
  const rep::InternalScale scale{scale_num_.load(), scale_den_.load()};
  const rep::MappedReport mapped = rep::map_violations(report.value(), scale, nullptr);
  for (const diag::Diagnostic& d : mapped.diagnostics) out.findings.push_back(finding_of(d));
  for (const rep::MappedViolation& v : mapped.items) {
    ViolationItem item{v.category, v.text, std::nullopt};
    if (v.area) item.area = ViolationArea{v.area->x0, v.area->y0, v.area->x1, v.area->y1};
    out.items.push_back(std::move(item));
  }
  for (const rep::CategoryCount& c : mapped.categories) out.categories.emplace_back(c.category, c.count);
  return out;
}

std::optional<ComparisonView> CoreFlowResultsService::compare(const std::string& design_dir,
                                                              const std::vector<std::string>& tags,
                                                              std::size_t baseline) {
  std::vector<res::RunResults> runs;
  for (const std::string& tag : tags) {
    auto read = read_run(files_, RunHandle{design_dir, tag});
    if (!read) return std::nullopt;
    runs.push_back(std::move(*read));
  }
  if (runs.size() < 2 || baseline >= runs.size()) return std::nullopt;
  std::vector<const res::RunResults*> pointers;
  for (const res::RunResults& r : runs) pointers.push_back(&r);
  const res::RunComparison c = res::compare_runs(pointers, baseline);
  ComparisonView view;
  view.tags = c.tags;
  view.baseline = c.baseline;
  for (const res::MetricComparison& m : c.metrics) view.metrics.push_back(comparison_row(m, c.baseline));
  for (const res::ConfigChange& change : c.config) view.config.push_back(config_line(change));
  for (const res::EnvironmentChange& e : c.environment) view.environment.push_back(e.field + ": " + e.before + " → " + e.after);
  view.layout_available = c.layout_diff_available;
  view.layout_notice = c.layout_diff_notice;
  for (const diag::Diagnostic& d : c.diagnostics) view.findings.push_back(finding_of(d));
  return view;
}

}  // namespace hefesto::shell::digital
