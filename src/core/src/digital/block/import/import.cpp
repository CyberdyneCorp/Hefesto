// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Block import (block/import/import.hpp; Q-DIGITAL-5, -13, -18). Planning
// gathers the views of a source (a run's final/ folder, a MACROS entry,
// loose files), applies the limits before reading anything large, reads the
// LEF, GDS and netlist views for the consistency checks and hashes every
// file; it writes nothing. write_block copies through `blocks/.<name>.tmp/`,
// checks each copy's SHA-256 against the plan, writes the manifest and
// renames the folder into place; any failure or a cancel removes the
// temporary folder, so nothing is left behind.
//
// Owner: IMPORT.

#include "hefesto/digital/block/import/import.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <set>
#include <string>
#include <type_traits>
#include <utility>

#include "hefesto/diag/codes.hpp"
#include "hefesto/digital/block/check/check.hpp"
#include "hefesto/digital/block/import/macros.hpp"
#include "hefesto/digital/block/pins/pins.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/place/place.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/pdk/sha256.hpp"

namespace hefesto::digital {

namespace {

constexpr std::string_view kCancelled = "UI-INTERRUPT-001";
/// Netlist and DEF texts above this size are not read for checks 3 and 5.
constexpr std::uint64_t kMaxCheckText = 256 * kMiB;

// A source file with the view (and corner) it belongs to.
struct SourceFile {
  std::string view;
  std::string corner;  // "" for plain views
  platform::Path path;
};

struct Gathered {
  std::string name;  // the source's own name for the block ("" = unknown)
  std::vector<SourceFile> files;
  std::vector<MacroInstance> instances;
  std::vector<diag::Diagnostic> warnings;
  SourceKind kind = SourceKind::files;
};

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

bool ends_with(std::string_view s, std::string_view suffix) noexcept {
  return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
}

// The file name without its view extension (".gds.gz" -> stem).
std::string stem_of(const platform::Path& path) {
  std::string name = path.filename().string();
  if (ends_with(name, ".gz")) {
    name.resize(name.size() - 3);
  }
  const auto dot = name.find('.');
  return dot == std::string::npos ? name : name.substr(0, dot);
}

diag::Diagnostic limit(const std::string& what, std::uint64_t value, std::uint64_t max) {
  return diag::make(codes::kBlockLimit, what + " " + std::to_string(value) + " exceeds the limit of " +
                                            std::to_string(max));
}

// --- sources ---------------------------------------------------------------------

constexpr std::array<std::string_view, 17> kFinalViews{"gds", "klayout_gds", "mag_gds", "lef",  "def", "odb",
                                                       "mag", "nl",          "pnl",     "vh",   "spice", "cdl",
                                                       "lib", "spef",        "sdf",     "sdc",  "json_h"};

diag::Status gather_corners(platform::FileSystem& fs, const platform::Path& folder, const std::string& view,
                            Gathered& out) {
  auto corners = fs.list(folder);
  if (!corners) {
    return corners.error();
  }
  for (const platform::Path& corner : corners.value()) {
    auto files = fs.list(corner);
    if (!files) {
      continue;  // a stray file next to the corner folders
    }
    for (const platform::Path& file : files.value()) {
      out.files.push_back({view, corner.filename().string(), file});
    }
  }
  return diag::Done{};
}

// The block name a source implies: the stem of its first LEF file.
void name_from_lef(Gathered& out) {
  for (const SourceFile& f : out.files) {
    if (f.view == "lef" && out.name.empty()) {
      out.name = stem_of(f.path);
    }
  }
}

// One entry of a run's final/ folder: metrics.json, a view folder or
// (skipped) anything else.
diag::Status gather_run_entry(platform::FileSystem& fs, const platform::Path& entry, Gathered& out) {
  const std::string name = entry.filename().string();
  if (name == "metrics.json") {
    out.files.push_back({"metrics", "", entry});
    return diag::Done{};
  }
  if (std::find(kFinalViews.begin(), kFinalViews.end(), name) == kFinalViews.end()) {
    return diag::Done{};
  }
  if (is_corner_view(name)) {
    return gather_corners(fs, entry, name, out);
  }
  auto files = fs.list(entry);
  for (const platform::Path& file : files ? files.value() : std::vector<platform::Path>{}) {
    out.files.push_back({name, "", file});
  }
  return diag::Done{};
}

diag::Status gather_run(platform::FileSystem& fs, const ImportSource& source, Gathered& out) {
  out.kind = SourceKind::run;
  auto entries = fs.list(source.path);
  if (!entries) {
    return entries.error();
  }
  for (const platform::Path& entry : entries.value()) {
    if (auto done = gather_run_entry(fs, entry, out); !done) {
      return done;
    }
  }
  name_from_lef(out);
  return diag::Done{};
}

diag::Status gather_macro(platform::FileSystem& fs, const ImportSource& source, const Limits& limits, Gathered& out) {
  out.kind = SourceKind::macro;
  const auto syntax = config_syntax(source.path);
  if (!syntax) {
    return diag::make(codes::kConfigParse, "configuration " + source.path.generic_string() +
                                               " is not a .json, .yaml or .yml file");
  }
  auto size = fs.size(source.path);
  if (size && size.value() > limits.config_bytes) {
    return limit("configuration file size in bytes", size.value(), limits.config_bytes);
  }
  auto text = fs.read_at_most(source.path, limits.config_bytes + 1);
  if (!text) {
    return text.error();
  }
  auto entry = parse_macros_entry(text.value(), *syntax, source.path.parent_path(), source.macro_key, limits);
  if (!entry) {
    return entry.error();
  }
  out.name = entry.value().name;
  out.instances = std::move(entry.value().instances);
  out.warnings = std::move(entry.value().warnings);
  for (const auto& [view, paths] : entry.value().views) {
    for (const platform::Path& p : paths) {
      out.files.push_back({view, "", p});
    }
  }
  for (const auto& [view, corners] : entry.value().corners) {
    for (const auto& [corner, paths] : corners) {
      for (const platform::Path& p : paths) {
        out.files.push_back({view, corner, p});
      }
    }
  }
  return diag::Done{};
}

diag::Status gather_files(const ImportSource& source, Gathered& out) {
  out.kind = SourceKind::files;
  for (const ViewOverride& o : source.overrides) {
    out.files.push_back({o.view, is_corner_view(o.view) && o.corner.empty() ? "*" : o.corner, o.path});
  }
  for (const platform::Path& path : source.files) {
    const auto view = infer_view(path.filename().string());
    if (!view) {
      return diag::make(diag::codes::kCmdUsage, "the view of " + path.generic_string() +
                                                    " cannot be inferred from its extension; give it with -view");
    }
    out.files.push_back({*view, is_corner_view(*view) ? "*" : "", path});
  }
  name_from_lef(out);
  return diag::Done{};
}

diag::Status gather(platform::FileSystem& fs, const ImportSource& source, const Limits& limits, Gathered& out) {
  switch (source.kind) {
    case ImportKind::run_final:
      return gather_run(fs, source, out);
    case ImportKind::macro:
      return gather_macro(fs, source, limits, out);
    case ImportKind::files:
      break;
  }
  return gather_files(source, out);
}

// --- planning --------------------------------------------------------------------

// Every planned file of a view: its plain files, then each corner's.
template <typename View>
auto planned_files(View& view) {
  using File = std::conditional_t<std::is_const_v<View>, const PlannedFile, PlannedFile>;
  std::vector<File*> out;
  for (File& f : view.files) {
    out.push_back(&f);
  }
  for (auto& corner : view.corners) {
    for (File& f : corner.second) {
      out.push_back(&f);
    }
  }
  return out;
}

// The file and corner counts of one view (Q-DIGITAL-18).
diag::Status check_counts(const std::string& id, const PlannedView& view, const ManifestLimits& limits) {
  if (view.files.size() > limits.files_per_view || view.corners.size() > limits.corners_per_view) {
    return limit("view " + id + " file or corner count", std::max(view.files.size(), view.corners.size()),
                 std::min(limits.files_per_view, limits.corners_per_view));
  }
  for (const auto& corner : view.corners) {
    if (corner.second.size() > limits.files_per_view) {
      return limit("view " + id + " file count", corner.second.size(), limits.files_per_view);
    }
  }
  return diag::Done{};
}

// The size of one planned file, within the view-file limit.
diag::Outcome<std::uint64_t> checked_size(platform::FileSystem& fs, const PlannedFile& f, const Limits& limits) {
  auto size = fs.size(f.source);
  if (size && size.value() > limits.view_file_bytes) {
    return limit("view file " + f.source.generic_string() + " size in bytes", size.value(), limits.view_file_bytes);
  }
  return size;
}

diag::Status check_limits(platform::FileSystem& fs, const std::map<std::string, PlannedView>& views,
                          const Limits& limits) {
  if (views.size() > limits.manifest.views) {
    return limit("view count", views.size(), limits.manifest.views);
  }
  std::uint64_t total = 0;
  for (const auto& [id, view] : views) {
    if (auto counts = check_counts(id, view, limits.manifest); !counts) {
      return counts;
    }
    for (const PlannedFile* f : planned_files(view)) {
      auto size = checked_size(fs, *f, limits);
      if (!size) {
        return size.error();
      }
      total += size.value();
    }
  }
  if (total > limits.block_bytes) {
    return limit("block size in bytes", total, limits.block_bytes);
  }
  return diag::Done{};
}

std::map<std::string, PlannedView> plan_views(const Gathered& gathered) {
  std::map<std::string, PlannedView> views;
  for (const SourceFile& f : gathered.files) {
    PlannedView& view = views[f.view];
    view.id = f.view;
    view.cornered = !f.corner.empty();
    const std::string folder = view.cornered ? f.view + "/" + corner_folder(f.corner) : f.view;
    PlannedFile planned{f.path, folder + "/" + f.path.filename().string(), {}, 0};
    if (view.cornered) {
      view.corners[f.corner].push_back(std::move(planned));
    } else {
      view.files.push_back(std::move(planned));
    }
  }
  return views;
}

diag::Status check_corners(const std::map<std::string, PlannedView>& views) {
  for (const auto& [id, view] : views) {
    std::vector<std::string> keys;
    for (const auto& corner : view.corners) {
      keys.push_back(corner.first);
    }
    if (auto ok = check_corner_keys(id, keys); !ok) {
      return ok;
    }
  }
  return diag::Done{};
}

// Every stored path is a safe relative path inside the block folder, and
// no two planned files share one (two files of one view with the same file
// name would overwrite each other).
diag::Status check_stored_paths(const std::map<std::string, PlannedView>& views) {
  std::set<std::string> stored;
  for (const auto& [id, view] : views) {
    for (const PlannedFile* f : planned_files(view)) {
      if (!is_safe_relative_path(f->stored)) {
        return diag::make(codes::kPathOutside, "view " + id + " file " + f->source.generic_string() +
                                                   " would be stored outside its view folder as \"" + f->stored +
                                                   "\"");
      }
      if (!stored.insert(f->stored).second) {
        return diag::make(codes::kBadName, "view " + id + " has two files stored as \"" + f->stored +
                                               "\"; files of one view (or corner) need distinct names");
      }
    }
  }
  return diag::Done{};
}

diag::Outcome<std::string> read_text(platform::FileSystem& fs, const platform::Path& path, std::uint64_t max) {
  auto source = gds::open_source(fs, path);  // inflates gzip
  if (!source) {
    return source.error();
  }
  std::string out;
  std::array<std::byte, 65536> buffer{};
  for (;;) {
    auto n = source.value()->read(buffer);
    if (!n) {
      return n.error();
    }
    if (n.value() == 0) {
      return out;
    }
    if (out.size() + n.value() > max) {
      return limit("inflated size in bytes of " + path.generic_string(), out.size() + n.value(), max);
    }
    out.append(reinterpret_cast<const char*>(buffer.data()), n.value());
  }
}

// "Pin mapping": LEF pins without a GDS label (DIGITAL-BLOCK-015) are
// reported at import, as the full representation will make their ports from
// the LEF geometry.
void add_pin_warnings(const LefSummary& lef, const GdsSummary* gds, ImportPlan& plan) {
  const LefMacro* macro = lef.macro(plan.name);
  const GdsStructure* top = gds != nullptr ? gds->find(plan.name) : nullptr;
  if (macro == nullptr || top == nullptr) {
    return;
  }
  for (diag::Diagnostic& w : map_pins(*macro, top->labels, /*full=*/true).warnings) {
    plan.warnings.push_back(std::move(w));
  }
}

// The GDS view's structure scan; nullopt for an abstract-only block.
diag::Outcome<std::optional<GdsSummary>> plan_gds_summary(platform::FileSystem& fs, const ImportPlan& plan,
                                                          const Limits& limits) {
  const auto it = plan.views.find("gds");
  if (it == plan.views.end()) {
    return std::optional<GdsSummary>{};
  }
  auto source = gds::open_source(fs, it->second.files.front().source);
  if (!source) {
    return source.error();
  }
  auto summary = scan_gds(*source.value(), limits.gds_references);
  if (!summary) {
    return summary.error();
  }
  return std::optional<GdsSummary>{std::move(summary).value()};
}

// The DEF and netlist texts of checks 3 and 5; a text that cannot be read
// within kMaxCheckText is not checked, with a DIGITAL-BLOCK-007 warning.
void read_check_texts(platform::FileSystem& fs, ImportPlan& plan, CheckInputs& inputs) {
  for (const std::string_view view : {"def", "vh", "nl", "pnl", "spice", "cdl"}) {
    const auto it = plan.views.find(std::string{view});
    if (it == plan.views.end() || it->second.files.empty()) {
      continue;
    }
    auto text = read_text(fs, it->second.files.front().source, kMaxCheckText);
    if (text) {
      inputs.texts[std::string{view}] = std::move(text).value();
      continue;
    }
    diag::Diagnostic skipped = diag::make(codes::kMismatch, "checks 3 and 5 skipped for view " + std::string{view} +
                                                                ": " + text.error().text);
    skipped.severity = diag::Severity::warning;
    plan.warnings.push_back(std::move(skipped));
  }
}

// Checks 1-5 over the planned views; error findings stop the import.
diag::Status run_view_checks(platform::FileSystem& fs, ImportPlan& plan, const ProjectView& project,
                             const Limits& limits) {
  auto lef_text = read_text(fs, plan.views.at("lef").files.front().source, limits.lef_text_bytes);
  if (!lef_text) {
    return lef_text.error();
  }
  auto lef = scan_lef(lef_text.value(), limits);
  if (!lef) {
    return lef.error();
  }
  auto gds = plan_gds_summary(fs, plan, limits);
  if (!gds) {
    return gds.error();
  }
  const GdsSummary* summary = gds.value() ? &*gds.value() : nullptr;
  CheckInputs inputs{plan.name, &lef.value(), summary, {}, project.manufacturing_grid_nm};
  read_check_texts(fs, plan, inputs);
  plan.manifest.checks = run_checks(inputs);
  const auto diagnostics = check_diagnostics(plan.manifest.checks);
  for (std::size_t i = 0; i < diagnostics.size(); ++i) {
    if (plan.manifest.checks[i].error) {
      return diagnostics[i];
    }
    plan.warnings.push_back(diagnostics[i]);
  }
  add_pin_warnings(lef.value(), summary, plan);
  return diag::Done{};
}

diag::Status hash_files(platform::FileSystem& fs, ImportPlan& plan) {
  for (auto& [id, view] : plan.views) {
    for (PlannedFile* f : planned_files(view)) {
      auto data = fs.read(f->source);
      if (!data) {
        return data.error();
      }
      pdk::Sha256 hash;
      hash.update(data.value());
      f->sha256 = hash.finish_hex();
      f->bytes = data.value().size();
    }
  }
  return diag::Done{};
}

void fill_manifest(ImportPlan& plan, const Gathered& gathered, const ImportSource& source,
                   const ProjectView& project) {
  Manifest& m = plan.manifest;
  m.name = plan.name;
  m.representation = plan.abstract_only ? Representation::abstract : Representation::full;
  m.pdk = PdkInfo{project.pdk_name, project.pdk_version, std::nullopt};
  platform::Path origin = source.path;
  if (origin.empty() && !source.files.empty()) {
    origin = source.files.front();
  } else if (origin.empty() && !source.overrides.empty()) {
    origin = source.overrides.front().path;
  }
  m.source = SourceInfo{gathered.kind, origin.generic_string(), source.librelane_version, source.run_tag};
  for (const auto& [id, view] : plan.views) {
    ViewEntry entry;
    entry.cornered = view.cornered;
    for (const PlannedFile& f : view.files) {
      entry.files.push_back({f.stored, f.sha256, f.bytes});
    }
    for (const auto& [corner, files] : view.corners) {
      for (const PlannedFile& f : files) {
        entry.corners[corner].push_back({f.stored, f.sha256, f.bytes});
      }
    }
    m.views.emplace(id, std::move(entry));
  }
}

diag::Status check_target(platform::FileSystem& fs, const ImportPlan& plan) {
  if (fs.exists(plan.block_dir)) {
    return diag::make(codes::kBadName, "a block named " + plan.name + " already exists; use block update");
  }
  return diag::Done{};
}

// --- writing --------------------------------------------------------------------

// Removes `path`, a file or a folder tree; a missing path is fine.
void remove_tree(platform::FileSystem& fs, const platform::Path& path) {
  if (auto children = fs.list(path); children) {
    for (const platform::Path& child : children.value()) {
      remove_tree(fs, child);
    }
  }
  (void)fs.remove(path);
}

diag::Status copy_file(platform::FileSystem& fs, const PlannedFile& file, const platform::Path& tmp) {
  auto data = fs.read(file.source);
  if (!data) {
    return data.error();
  }
  pdk::Sha256 hash;
  hash.update(data.value());
  if (hash.finish_hex() != file.sha256) {
    return diag::make(codes::kUpdateStopped, file.source.generic_string() + " changed since the import was planned");
  }
  const platform::Path target = tmp / file.stored;
  if (auto dirs = fs.create_directories(target.parent_path()); !dirs) {
    return dirs;
  }
  return fs.write_atomic(target, data.value());
}

diag::Status copy_views(platform::FileSystem& fs, const ImportPlan& plan, const platform::Path& tmp,
                        const ImportProgress& progress) {
  std::uint64_t total = 0;
  for (const ViewFile* f : plan.manifest.all_files()) {
    total += f->bytes;
  }
  std::uint64_t done = 0;
  for (const auto& [id, view] : plan.views) {
    for (const PlannedFile* f : planned_files(view)) {
      if (progress && !progress(done, total)) {
        return diag::make(kCancelled, "block import cancelled; nothing was written");
      }
      if (auto copied = copy_file(fs, *f, tmp); !copied) {
        return copied;
      }
      done += f->bytes;
    }
  }
  return diag::Done{};
}

}  // namespace

std::optional<std::string> infer_view(std::string_view filename) {
  const std::string name = lower(std::string{filename});
  if (name == "metrics.json") {
    return "metrics";
  }
  constexpr std::array<std::pair<std::string_view, std::string_view>, 24> kTable{{
      {".pnl.v", "pnl"},   {".nl.v", "nl"},     {".gds.gz", "gds"},   {".gds", "gds"},     {".gdsii", "gds"},
      {".lef.gz", "lef"},  {".lef", "lef"},     {".def", "def"},      {".odb", "odb"},     {".mag", "mag"},
      {".vh.gz", "vh"},    {".vh", "vh"},       {".v", "nl"},         {".spice", "spice"}, {".sp", "spice"},
      {".cdl", "cdl"},     {".lib.gz", "lib"},  {".lib", "lib"},      {".spef.gz", "spef"}, {".spef", "spef"},
      {".sdf", "sdf"},     {".sdc", "sdc"},     {".json", "json_h"},  {".tlef", "lef"},
  }};
  for (const auto& [suffix, view] : kTable) {
    if (ends_with(name, suffix)) {
      return std::string{view};
    }
  }
  return std::nullopt;
}

bool is_corner_view(std::string_view view) noexcept {
  return view == "lib" || view == "spef" || view == "sdf";
}

bool accepts_gzip(std::string_view view) noexcept {
  return view == "gds" || view == "lef" || view == "vh" || view == "lib" || view == "spef";
}

namespace {

// The LEF view is required; without it the gathered warnings explain why.
diag::Status require_lef(const ImportPlan& plan, std::vector<diag::Diagnostic>* refused_warnings) {
  if (plan.views.count("lef") != 0 && !plan.views.at("lef").files.empty()) {
    return diag::Done{};
  }
  std::string why;
  for (const diag::Diagnostic& w : plan.warnings) {
    why += " (" + w.text + ")";
  }
  if (refused_warnings != nullptr) {
    refused_warnings->insert(refused_warnings->end(), plan.warnings.begin(), plan.warnings.end());
  }
  return diag::make(codes::kNoLef, "block " + plan.name + ": a LEF view is required (a macro needs a GDS and a "
                                                          "LEF file); nothing was imported" + why);
}

diag::Status check_gzip(const ImportPlan& plan) {
  for (const auto& [id, view] : plan.views) {
    for (const PlannedFile* f : planned_files(view)) {
      if (ends_with(lower(f->source.filename().string()), ".gz") && !accepts_gzip(id)) {
        return diag::make(diag::codes::kCmdUsage, "view " + id + " does not accept gzip: " +
                                                      f->source.generic_string());
      }
    }
  }
  return diag::Done{};
}

// The plan's name, views and folder from what was gathered.
diag::Outcome<ImportPlan> initial_plan(Gathered& gathered, const ImportSource& source, const ProjectView& project,
                                       std::vector<diag::Diagnostic>* refused_warnings) {
  ImportPlan plan;
  plan.warnings = std::move(gathered.warnings);
  plan.instances = gathered.instances;
  plan.name = source.name.empty() ? gathered.name : source.name;
  if (auto name = check_block_name(plan.name); !name) {
    return name.error();
  }
  plan.views = plan_views(gathered);
  if (auto lef = require_lef(plan, refused_warnings); !lef) {
    return lef.error();
  }
  plan.block_dir = block_dir(project.project, plan.name);
  plan.abstract_only = plan.views.count("gds") == 0;
  if (plan.abstract_only) {
    plan.warnings.push_back(diag::make(codes::kAbstractOnly, "block " + plan.name +
                                                                 " has no GDS view: it is imported abstract-only, "
                                                                 "and GDS and macro export are refused while it is "
                                                                 "present"));
  }
  return plan;
}

// The checks that read no view: gzip, corner keys, stored paths, limits and
// the target folder.
diag::Status check_plan(const ImportPlan& plan, const ImportSource& source, const ProjectView& project,
                        const Limits& limits) {
  diag::Status ok = check_gzip(plan);
  if (ok) {
    ok = check_corners(plan.views);
  }
  if (ok) {
    ok = check_stored_paths(plan.views);
  }
  if (ok) {
    ok = check_limits(project.fs, plan.views, limits);
  }
  if (ok && !source.replace) {
    ok = check_target(project.fs, plan);
  }
  return ok;
}

}  // namespace

diag::Outcome<ImportPlan> plan_import(const ImportSource& source, const ProjectView& project, const Limits& limits,
                                      std::vector<diag::Diagnostic>* refused_warnings) {
  if (project.platform != HostPlatform::desktop) {
    return diag::make(codes::kDesktopOnly, "block import is available only in the desktop app");
  }
  Gathered gathered;
  if (auto ok = gather(project.fs, source, limits, gathered); !ok) {
    return ok.error();
  }
  auto planned = initial_plan(gathered, source, project, refused_warnings);
  if (!planned) {
    return planned.error();
  }
  ImportPlan& plan = planned.value();
  diag::Status ok = check_plan(plan, source, project, limits);
  if (ok) {
    ok = run_view_checks(project.fs, plan, project, limits);
  }
  if (ok) {
    ok = hash_files(project.fs, plan);
  }
  if (!ok) {
    return ok.error();
  }
  fill_manifest(plan, gathered, source, project);
  return std::move(planned).value();
}

diag::Status write_block(platform::FileSystem& fs, const ImportPlan& plan, const ImportProgress& progress) {
  const platform::Path tmp = plan.block_dir.parent_path() / ("." + plan.name + ".tmp");
  remove_tree(fs, tmp);  // a folder left by a crashed import
  auto status = fs.create_directories(tmp);
  if (status) {
    status = copy_views(fs, plan, tmp, progress);
  }
  if (status) {
    status = fs.write_atomic(tmp / std::string{kManifestFile}, write_manifest(plan.manifest));
  }
  if (status && fs.exists(plan.block_dir)) {
    status = diag::make(codes::kBadName, "a block named " + plan.name + " already exists");
  }
  if (status) {
    status = fs.rename(tmp, plan.block_dir);
  }
  if (!status) {
    remove_tree(fs, tmp);
  }
  return status;
}

diag::Status commit_import(editor::EditorState& editor, const ImportPlan& plan, const ImportProgress& progress) {
  BlockStore& store = block_store(editor);
  if (store.platform() != HostPlatform::desktop) {
    return diag::make(codes::kDesktopOnly, "block import is available only in the desktop app");
  }
  if (auto written = write_block(store.files(), plan, progress); !written) {
    return written;
  }
  BlockRecord record;
  record.name = plan.name;
  record.dir = plan.block_dir;
  record.manifest = plan.manifest;
  record.active = plan.manifest.representation;
  store.put(std::move(record));
  return store.load(editor, plan.name);
}

ProjectView project_view(editor::EditorState& editor, platform::FileSystem& fs) {
  BlockStore& store = block_store(editor);
  ProjectView view{fs, store.project(), {}, {}, 0, store.platform()};
  if (editor.technology) {
    view.pdk_name = editor.technology->name();
    view.pdk_version = project_pdk_version(editor);
    view.manufacturing_grid_nm = placement_grid(editor).manufacturing_nm;  // Q-DIGITAL-48, as placement
  }
  return view;
}

diag::Outcome<std::string> read_view_text(platform::FileSystem& fs, const platform::Path& path, std::uint64_t max) {
  return read_text(fs, path, max);
}

}  // namespace hefesto::digital
