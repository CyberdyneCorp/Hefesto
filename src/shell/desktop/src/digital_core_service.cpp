// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The DigitalBlockService adapter over the core (digital_core_service.hpp).
// Owner: SHELL.

#include "hefesto/shell/digital_core_service.hpp"

#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/cmd/command.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/digital/block/attach/attach.hpp"
#include "hefesto/digital/block/import/import.hpp"
#include "hefesto/digital/block/pins/pins.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/place/place.hpp"
#include "hefesto/digital/reports/mapping.hpp"
#include "hefesto/digital/supply/supply.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace hefesto::shell::digital {

namespace core = ::hefesto::digital;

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

/// The warnings and errors of a command result (info lines are its printed output).
ServiceResult result_of(const cmd::CommandResult& r) {
  ServiceResult out;
  out.ok = r.ok();
  for (const diag::Diagnostic& d : r.diagnostics) {
    if (d.severity == diag::Severity::error || d.severity == diag::Severity::warning) {
      out.findings.push_back(finding_of(d));
    }
  }
  return out;
}

ServiceResult refused(std::string code, std::string text) {
  return ServiceResult{false, {Finding{std::move(code), Severity::error, std::move(text)}}};
}

Representation shell_rep(core::Representation r) {
  return r == core::Representation::full ? Representation::full : Representation::abstract;
}

/// The cell the block screens work on: the edit cell, else the window's root.
db::CellDef* work_cell(editor::EditorState& editor) {
  return editor.edit_cell != nullptr ? editor.edit_cell : editor.edit_root;
}

const db::CellUse* find_use(const db::CellDef& parent, const std::string& id) {
  for (const auto& use : parent.uses()) {
    if (use->id == id) return use.get();
  }
  return nullptr;
}

/// "Attachment <path> of block <b>…" -> <path> (DIGITAL-BLOCK-009's wording).
std::string attachment_path(const std::string& text) {
  constexpr std::string_view kHead = "Attachment ";
  const std::size_t end = text.find(" of block ");
  if (text.rfind(kHead, 0) != 0 || end == std::string::npos) return {};
  return text.substr(kHead.size(), end - kHead.size());
}

// --- block info --------------------------------------------------------------------------------

void add_view_files(BlockDetail& out, const std::string& view, const std::string& corner, const core::FileList& files) {
  for (const core::ViewFile& f : files) {
    out.views.push_back(ViewFile{view, corner, f.path, f.bytes, f.sha256, false});
  }
}

void add_views(BlockDetail& out, const core::Manifest& m) {
  for (const auto& [id, entry] : m.views) {
    if (!entry.cornered) {
      add_view_files(out, id, {}, entry.files);
      continue;
    }
    for (const auto& [corner, files] : entry.corners) add_view_files(out, id, corner, files);
  }
}

/// The LEF pins of the block's `lef` view, in LEF order (the macro named
/// like the block, else the first).
void add_pins(BlockDetail& out, core::BlockStore& store, const core::BlockRecord& record) {
  const core::ViewEntry* lef = record.manifest->view("lef");
  if (lef == nullptr || lef->files.empty()) return;
  auto text = core::read_view_text(store.files(), record.dir / lef->files.front().path, store.limits().lef_text_bytes);
  if (!text) return;
  auto summary = core::scan_lef(text.value(), store.limits());
  if (!summary || summary.value().macros.empty()) return;
  const core::LefMacro* macro = summary.value().macro(record.name);
  if (macro == nullptr) macro = &summary.value().macros.front();
  for (const core::LefPin& p : macro->pins) {
    out.pins.push_back(BlockPin{p.name, std::string{core::direction_name(p.direction)}, std::string{core::use_name(p.use)}});
  }
}

std::string metric_text(const nlohmann::json& value) {
  return value.is_string() ? value.get<std::string>() : value.dump();
}

/// The block's `metrics` attachment (a flat JSON object), values as text.
void add_metrics(BlockDetail& out, core::BlockStore& store, const core::BlockRecord& record) {
  const core::ViewEntry* metrics = record.manifest->view("metrics");
  if (metrics == nullptr || metrics->files.empty()) return;
  auto text = store.files().read_at_most(record.dir / metrics->files.front().path, std::size_t{16} << 20U);
  if (!text) return;
  const nlohmann::json doc = nlohmann::json::parse(text.value(), nullptr, false);
  if (!doc.is_object()) return;
  for (const auto& [key, value] : doc.items()) out.metrics.push_back(BlockMetric{key, metric_text(value)});
}

void fill_summary(BlockSummary& s, const core::BlockRecord& record, const std::string& project_pdk) {
  s.name = record.name;
  if (!record.manifest) {
    s.representation = Representation::abstract;
    s.has_gds = false;
    s.warnings = 1;
    return;
  }
  const core::Manifest& m = *record.manifest;
  s.representation = shell_rep(record.loaded ? record.active : m.representation);
  s.has_gds = m.view("gds") != nullptr;
  s.pdk = m.pdk.name;
  s.pdk_version = m.pdk.version;
  s.other_pdk = !project_pdk.empty() && m.pdk.name != project_pdk;
  s.warnings = m.checks.size() + record.notes.size();
}

void fill_detail(BlockDetail& d, const core::Manifest& m) {
  d.scl = m.pdk.scl.value_or("");
  d.source_kind = std::string{core::source_kind_name(m.source.kind)};
  d.source_origin = m.source.origin;
  d.librelane_version = m.source.librelane_version.value_or("");
  d.run_tag = m.source.run_tag.value_or("");
  d.halo = m.halo;
  d.extraction = std::string{core::extraction_name(m.extraction)};
  for (const core::CheckFinding& c : m.checks) {
    d.checks.push_back(BlockCheck{c.check, c.error ? Severity::error : Severity::warning, c.message});
  }
}

// --- import ------------------------------------------------------------------------------------

/// The files of a loose-file request without the ones the user skipped.
std::vector<std::filesystem::path> kept_files(const ImportRequest& request) {
  std::vector<std::filesystem::path> out;
  for (const std::string& f : request.files) {
    const auto skip = std::find_if(request.view_overrides.begin(), request.view_overrides.end(),
                                   [&f](const auto& o) { return o.first == f && o.second == "skip"; });
    if (skip == request.view_overrides.end()) out.emplace_back(f);
  }
  return out;
}

core::ImportSource core_source(const ImportRequest& request) {
  core::ImportSource source;
  source.kind = request.kind == ImportSourceKind::run_final ? core::ImportKind::run_final
                : request.kind == ImportSourceKind::macro   ? core::ImportKind::macro
                                                            : core::ImportKind::files;
  source.path = request.path;
  source.macro_key = request.macro_key;
  source.files = kept_files(request);
  for (const auto& [file, view] : request.view_overrides) {
    if (view != "skip") source.overrides.push_back(core::ViewOverride{file, view, {}});
  }
  source.name = request.name;
  return source;
}

void add_planned(ImportPlanView& out, const std::string& id, const std::string& corner,
                 const std::vector<core::PlannedFile>& files) {
  for (const core::PlannedFile& f : files) {
    const std::string file = f.source.string();
    out.views.push_back(PlannedView{file, core::infer_view(f.source.filename().string()).value_or(""), id, corner});
  }
}

ImportPlanView plan_view(const core::ImportPlan& plan, const ImportRequest& request) {
  ImportPlanView out;
  out.name = plan.name;
  out.abstract_only = plan.abstract_only;
  for (const auto& [id, view] : plan.views) {
    add_planned(out, id, {}, view.files);
    for (const auto& [corner, files] : view.corners) add_planned(out, id, corner, files);
  }
  for (const auto& [file, view] : request.view_overrides) {
    if (view == "skip") out.views.push_back(PlannedView{file, core::infer_view(file).value_or(""), "skip", {}});
  }
  for (const core::CheckFinding& c : plan.manifest.checks) {
    out.checks.push_back(BlockCheck{c.check, c.error ? Severity::error : Severity::warning, c.message});
  }
  for (const diag::Diagnostic& d : plan.warnings) out.findings.push_back(finding_of(d));
  return out;
}

/// What plan_import needs from the editor, read on the UI thread.
struct ProjectSnapshot {
  std::filesystem::path project;
  std::string pdk_name;
  std::string pdk_version;
  std::int64_t grid_nm = 0;
  core::HostPlatform platform = core::HostPlatform::desktop;
  core::Limits limits;
};

}  // namespace

// --- free functions ----------------------------------------------------------------------------

std::vector<HashMismatch> check_attachment_hashes(const std::filesystem::path& project, const ProgressSink& progress,
                                                  const std::atomic<bool>& cancel) {
  core::BlockStore store;  // private: shares nothing with the session's store
  (void)store.index(project);
  const std::vector<std::string> names = store.names();
  std::vector<HashMismatch> out;
  for (std::size_t i = 0; i < names.size() && !cancel.load(std::memory_order_acquire); ++i) {
    if (progress) progress(Progress{"checking attachments of " + names[i], i, names.size()});
    for (const diag::Diagnostic& d : core::verify_block_attachments(store, names[i])) {
      out.push_back(HashMismatch{names[i], attachment_path(d.text), finding_of(d)});
    }
  }
  if (progress) progress(Progress{{}, names.size(), names.size()});
  return out;
}

std::vector<std::pair<std::string, std::string>> nearest_positions(const std::string& text) {
  std::vector<std::pair<std::string, std::string>> out;
  std::size_t at = text.find("nearest positions are");
  while (at != std::string::npos && out.size() < 2) {
    const std::size_t open = text.find('(', at);
    const std::size_t comma = text.find(", ", open == std::string::npos ? at : open);
    const std::size_t close = text.find(')', comma == std::string::npos ? at : comma);
    if (open == std::string::npos || comma == std::string::npos || close == std::string::npos) break;
    out.emplace_back(text.substr(open + 1, comma - open - 1), text.substr(comma + 2, close - comma - 2));
    at = close;
  }
  return out;
}

HaloProvider core_halo_provider(editor::EditorState& editor) {
  return [&editor]() {
    std::vector<HaloOutline> out;
    const db::CellDef* root = editor.edit_root;
    if (root == nullptr) return out;
    for (const core::HaloOutline& h : core::halo_outlines(editor, *root)) {
      out.push_back(HaloOutline{h.instance, h.box, h.outline});
    }
    return out;
  };
}

// --- the adapter -------------------------------------------------------------------------------

struct CoreDigitalBlockService::Impl {
  editor::EditorState& editor;
  RunLine run;
  mutable std::mutex mutex;  // snapshot and plan (the worker reads and writes them)
  std::optional<ProjectSnapshot> snapshot;
  std::optional<core::ImportPlan> plan;
  std::map<std::string, std::vector<HashMismatch>> mismatches;  // by block

  Impl(editor::EditorState& e, RunLine r) : editor(e), run(std::move(r)) {}

  core::BlockStore& store() { return core::block_store(editor); }

  cmd::CommandResult run_line(const std::string& line) const {
    // No window script action (a headless caller): the line has no session to run in.
    return run ? run(line)
               : cmd::CommandResult::failure(diag::make(diag::codes::kCmdSession,
                                                        "No command runner: '" + line + "' was not run."));
  }
};

CoreDigitalBlockService::CoreDigitalBlockService(editor::EditorState& editor, RunLine run)
    : impl_(std::make_unique<Impl>(editor, std::move(run))) {}

CoreDigitalBlockService::~CoreDigitalBlockService() = default;

std::vector<Finding> CoreDigitalBlockService::open_project(const std::filesystem::path& project) {
  std::vector<Finding> out;
  for (const diag::Diagnostic& d : core::open_project_blocks(impl_->editor, project)) out.push_back(finding_of(d));
  refresh_project();
  return out;
}

void CoreDigitalBlockService::refresh_project() {
  core::BlockStore& store = impl_->store();
  const core::ProjectView view = core::project_view(impl_->editor, store.files());
  ProjectSnapshot snap{view.project, view.pdk_name, view.pdk_version, view.manufacturing_grid_nm, view.platform,
                       store.limits()};
  const std::lock_guard lock(impl_->mutex);
  impl_->snapshot = std::move(snap);
}

std::optional<std::filesystem::path> CoreDigitalBlockService::project() const {
  const std::lock_guard lock(impl_->mutex);
  if (!impl_->snapshot) return std::nullopt;
  return impl_->snapshot->project;
}

void CoreDigitalBlockService::set_hash_findings(std::vector<HashMismatch> mismatches) {
  impl_->mismatches.clear();
  for (HashMismatch& m : mismatches) impl_->mismatches[m.block].push_back(std::move(m));
}

std::vector<BlockSummary> CoreDigitalBlockService::list_blocks() {
  core::BlockStore& store = impl_->store();
  const std::string pdk = core::project_view(impl_->editor, store.files()).pdk_name;
  std::vector<BlockSummary> out;
  for (const std::string& name : store.names()) {
    const core::BlockRecord* record = store.find(name);
    if (record == nullptr) continue;
    BlockSummary s;
    fill_summary(s, *record, pdk);
    const auto it = impl_->mismatches.find(name);
    if (it != impl_->mismatches.end()) s.warnings += it->second.size();
    out.push_back(std::move(s));
  }
  return out;
}

std::optional<BlockDetail> CoreDigitalBlockService::block_info(const std::string& name) {
  core::BlockStore& store = impl_->store();
  const core::BlockRecord* record = store.find(name);
  if (record == nullptr) return std::nullopt;
  BlockDetail d;
  fill_summary(d.summary, *record, core::project_view(impl_->editor, store.files()).pdk_name);
  if (record->error) d.findings.push_back(finding_of(*record->error));
  if (!record->manifest) return d;
  fill_detail(d, *record->manifest);
  add_views(d, *record->manifest);
  add_pins(d, store, *record);
  add_metrics(d, store, *record);
  for (const diag::Diagnostic& n : record->notes) d.findings.push_back(finding_of(n));
  const auto it = impl_->mismatches.find(name);
  if (it == impl_->mismatches.end()) return d;
  for (const HashMismatch& m : it->second) {
    d.findings.push_back(m.finding);
    for (ViewFile& v : d.views) v.hash_mismatch = v.hash_mismatch || v.path == m.path;
  }
  d.summary.warnings += it->second.size();
  return d;
}

PlanOutcome CoreDigitalBlockService::plan_import(const ImportRequest& request, const ProgressSink& progress,
                                                 const std::atomic<bool>& cancel) {
  std::optional<ProjectSnapshot> snap;
  {
    const std::lock_guard lock(impl_->mutex);
    snap = impl_->snapshot;
  }
  if (!snap) return PlanOutcome{std::nullopt, {Finding{"", Severity::error, "No project is open."}}};
  if (progress) progress(Progress{"reading " + (request.path.empty() ? std::string{"files"} : request.path), 0, 0});
  platform::LocalFileSystem fs;
  const core::ProjectView view{fs, snap->project, snap->pdk_name, snap->pdk_version, snap->grid_nm, snap->platform};
  std::vector<diag::Diagnostic> refused_warnings;
  auto plan = core::plan_import(core_source(request), view, snap->limits, &refused_warnings);
  if (cancel.load(std::memory_order_acquire)) return PlanOutcome{std::nullopt, {}, true};
  PlanOutcome out;
  if (!plan) {
    for (const diag::Diagnostic& d : refused_warnings) out.findings.push_back(finding_of(d));
    out.findings.push_back(finding_of(plan.error()));
    return out;
  }
  out.plan = plan_view(plan.value(), request);
  const std::lock_guard lock(impl_->mutex);
  impl_->plan = std::move(plan.value());
  return out;
}

ServiceResult CoreDigitalBlockService::commit_import(const ImportPlanView& plan) {
  std::optional<core::ImportPlan> kept;
  {
    const std::lock_guard lock(impl_->mutex);
    if (impl_->plan && impl_->plan->name == plan.name) kept = std::move(impl_->plan);
    impl_->plan.reset();
  }
  if (!kept) return refused("", "The import plan is out of date; plan the import again.");
  ServiceResult out;
  for (const diag::Diagnostic& d : kept->warnings) out.findings.push_back(finding_of(d));
  if (auto committed = core::commit_import(impl_->editor, *kept); !committed) {
    out.ok = false;
    out.findings.push_back(finding_of(committed.error()));
  }
  return out;
}

ServiceResult CoreDigitalBlockService::set_representation(const std::string& block, Representation representation) {
  const std::string rep = representation == Representation::full ? "full" : "abstract";
  return result_of(impl_->run_line("block representation " + tcl_word(block) + " " + rep));
}

std::string CoreDigitalBlockService::default_instance_name(const std::string& block) {
  const db::CellDef* parent = work_cell(impl_->editor);
  return parent != nullptr ? core::default_instance_name(*parent, block) : "u_" + block;
}

PlacementResult CoreDigitalBlockService::place(const PlacementRequest& request) {
  std::string line = "block place " + tcl_word(request.block) + " " + tcl_word(request.x_um) + " " +
                     tcl_word(request.y_um) + " " + tcl_word(request.orientation);
  if (!request.instance.empty()) line += " -name " + tcl_word(request.instance);
  PlacementResult out;
  out.result = result_of(impl_->run_line(line));
  for (const Finding& f : out.result.findings) {
    if (f.code == "DIGITAL-PLACE-001") out.nearest = nearest_positions(f.message);
  }
  return out;
}

std::vector<std::string> CoreDigitalBlockService::instances() {
  std::vector<std::string> out;
  const db::CellDef* parent = work_cell(impl_->editor);
  if (parent == nullptr) return out;
  for (const auto& use : parent->uses()) {
    if (use->def != nullptr && core::block_name_of(*use->def)) out.push_back(use->id);
  }
  std::sort(out.begin(), out.end());
  return out;
}

std::vector<SupplyEntry> CoreDigitalBlockService::supply_map(const std::string& instance) {
  std::vector<SupplyEntry> out;
  const db::CellDef* parent = work_cell(impl_->editor);
  const db::CellUse* use = parent != nullptr ? find_use(*parent, instance) : nullptr;
  if (use == nullptr || use->def == nullptr) return out;
  const core::SupplyMap effective = core::effective_supply_map(*parent, instance);
  const core::SupplyMaps stored = core::read_supply_maps(*parent);
  const auto own = stored.find(instance);
  const core::BlockSupplyPins pins = core::block_supply_pins(*use->def);
  const auto add = [&](const std::vector<std::string>& names, const char* kind) {
    for (const std::string& pin : names) {
      const auto net = effective.find(pin);
      const bool is_default = own == stored.end() || own->second.find(pin) == own->second.end();
      out.push_back(SupplyEntry{pin, kind, net != effective.end() ? net->second : pin, is_default});
    }
  };
  add(pins.power, "power");
  add(pins.ground, "ground");
  return out;
}

std::vector<std::string> CoreDigitalBlockService::parent_nets() {
  std::set<std::string> nets;
  const db::CellDef* parent = work_cell(impl_->editor);
  if (parent == nullptr) return {};
  for (const db::Label& l : parent->labels()) nets.insert(l.text);
  return {nets.begin(), nets.end()};
}

ServiceResult CoreDigitalBlockService::set_supply_map(const SupplyEdit& edit) {
  std::string line = "block supply map " + tcl_word(edit.instance);
  for (const auto& [pin, net] : edit.pins) line += " " + tcl_word(pin) + " " + tcl_word(net);
  return result_of(impl_->run_line(line));
}

std::vector<Finding> CoreDigitalBlockService::supply_check() {
  std::vector<Finding> out;
  const db::CellDef* parent = work_cell(impl_->editor);
  if (parent == nullptr) return out;
  auto report = core::supply_check(impl_->editor, *parent);
  if (!report) return {finding_of(report.error())};
  for (const diag::Diagnostic& d : report.value().findings) out.push_back(finding_of(d));
  return out;
}

ServiceResult CoreDigitalBlockService::draw_strap(const StrapRequest& request) {
  return result_of(impl_->run_line("block supply strap " + tcl_word(request.instance) + " " + tcl_word(request.pin) +
                                   " " + tcl_word(request.layer) + " " + tcl_word(request.x_um) + " " +
                                   tcl_word(request.y_um)));
}

// --- round 3: PDN entries, canvas picks, Reveal file, Open DEF view ---------------------------

std::string microns_text(std::int64_t units, std::int64_t num, std::int64_t den) {
  // value = units * num / (den * 1000) µm, in millionths rounded half away
  // from zero. Coordinates are 32-bit and scales small, so it fits in 64 bits.
  constexpr std::uint64_t kMillion = 1'000'000U;
  const auto mag = [](std::int64_t v) { return v < 0 ? 0U - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v); };
  const std::uint64_t denom = mag(den) * 1000U;
  if (denom == 0) return "0";
  const std::uint64_t micro = (mag(units) * mag(num) * kMillion + denom / 2U) / denom;
  const bool negative = micro != 0 && ((units < 0) != (num < 0)) != (den < 0);
  std::string decimals = std::to_string(micro % kMillion);
  decimals.insert(0, 6 - decimals.size(), '0');
  while (!decimals.empty() && decimals.back() == '0') decimals.pop_back();
  const std::string whole = (negative ? "-" : "") + std::to_string(micro / kMillion);
  return decimals.empty() ? whole : whole + "." + decimals;
}

std::vector<std::string> CoreDigitalBlockService::pdn_entries(std::vector<Finding>& findings) {
  const db::CellDef* parent = work_cell(impl_->editor);
  if (parent == nullptr) return {};
  core::PdnOutput pdn = core::pdn_output(impl_->editor, *parent);
  for (const diag::Diagnostic& d : pdn.warnings) findings.push_back(finding_of(d));
  return std::move(pdn.entries);
}

std::optional<std::string> CoreDigitalBlockService::selected_instance() {
  const db::CellDef* selected = impl_->editor.selection.def();
  if (selected == nullptr) return std::nullopt;
  std::optional<std::string> first;
  for (const auto& use : selected->uses()) {
    if (use->def == nullptr || !core::block_name_of(*use->def)) continue;
    if (!first || use->id < *first) first = use->id;
  }
  return first;
}

std::optional<std::pair<std::string, std::string>> CoreDigitalBlockService::box_center_um() {
  const std::optional<db::Rect>& box = impl_->editor.box;
  if (!box) return std::nullopt;
  const core::reports::InternalScale scale = core::reports::internal_scale(impl_->editor);
  // The centre in half units, so an odd width stays exact: (x0 + x1) / 2.
  const auto centre = [&scale](std::int64_t a, std::int64_t b) {
    return microns_text(a + b, scale.nm_per_unit_num, scale.nm_per_unit_den * 2);
  };
  return std::pair{centre(box->x0, box->x1), centre(box->y0, box->y1)};
}

std::string CoreDigitalBlockService::stored_path(const std::string& block, const std::string& relative) {
  const core::BlockRecord* record = impl_->store().find(block);
  if (record == nullptr || relative.empty() || relative.find("..") != std::string::npos) return {};
  return (record->dir / relative).lexically_normal().string();
}

ServiceResult CoreDigitalBlockService::open_def_view(const std::string& block) {
  auto cell = core::open_def_view(impl_->editor, block);
  if (!cell) return ServiceResult{false, {finding_of(cell.error())}};
  return result_of(impl_->run_line("load " + tcl_word(cell.value()->name())));
}

}  // namespace hefesto::shell::digital
