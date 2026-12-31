// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SHELL (COLLAB; openspec/changes/m10-diff-collab design D11).

#include "hefesto/shell/collab_compare_model.hpp"

#include <map>
#include <sstream>
#include <utility>

#include "collab_text.hpp"
#include "hefesto/cell/disk_changes.hpp"
#include "hefesto/cell/host.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/regions/region.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/platform/services.hpp"

namespace hefesto::shell {

namespace {

constexpr std::size_t kRevisionRows = 50;

/// `file` from the working directory when it lies inside it, as a `git:`
/// side and the user write it.
std::string cell_path(const std::string& file, const platform::Path& folder) {
  const platform::Path path{file};
  const platform::Path relative = path.is_absolute() ? path.lexically_relative(folder) : path;
  return relative.empty() || *relative.begin() == ".." ? file : relative.generic_string();
}

}  // namespace

// --- the dialog ---------------------------------------------------------------------

CompareDialogModel::CompareDialogModel(editor::EditorState& editor, std::string cell)
    : editor_(editor), cell_(std::move(cell)) {
  const db::CellDef* def = editor_.cells.find(cell_);
  if (def != nullptr) {
    path_ = cell_path(collab_text::cell_file(*def), editor_.cell_session.file_host().current_directory());
  }
  add_sources();
}

void CompareDialogModel::add_sources() {
  const bool has_file = !path_.empty();
  sources_.push_back({CompareSource::saved, "Saved version", has_file, has_file ? "" : "never saved",
                      "Compare with saved version"});
  sources_.push_back({CompareSource::file, "File…", true, "", "Compare with file"});
  if (editor_.collab.git != nullptr) {
    if (const auto version = editor_.collab.git->version(); version.ok()) {
      sources_.push_back({CompareSource::revision, "Git revision", has_file, has_file ? "" : "never saved",
                          "Compare with git revision"});
    } else {
      git_note_ = version.error().text;
    }
  } else {
    git_note_ = "Git revisions need git 2.25 or later";
  }
  if (auto* versions = editor_.cell_session.disk.service.get(); versions != nullptr && has_file) {
    conflicts_ = versions->unresolved_conflicts(editor_.cell_session.file_host().current_directory() / path_);
  }
  sources_.push_back({CompareSource::conflict, "Conflict version", !conflicts_.empty(),
                      conflicts_.empty() ? "none" : conflicts_.front().device, "Compare with conflict version"});
  source_ = has_file ? CompareSource::saved : CompareSource::file;
}

const std::vector<collab::GitCommit>& CompareDialogModel::revisions() {
  if (revisions_) {
    return *revisions_;
  }
  revisions_.emplace();
  if (editor_.collab.git == nullptr || path_.empty()) {
    return *revisions_;
  }
  collab::GitService& git = *editor_.collab.git;
  const auto file = git.locate((editor_.cell_session.file_host().current_directory() / path_).string());
  if (!file.ok()) {
    revisions_error_ = file.error().text;
    return *revisions_;
  }
  auto log = git.log(file.value(), kRevisionRows);
  if (log.ok()) {
    revisions_ = std::move(log).value();
  } else {
    revisions_error_ = log.error().text;
  }
  return *revisions_;
}

void CompareDialogModel::choose(CompareSource source) {
  for (const CompareSourceRow& row : sources_) {
    if (row.source == source && row.enabled) {
      source_ = source;
    }
  }
}

std::string CompareDialogModel::side_b() const {
  const db::CellDef* def = editor_.cells.find(cell_);
  return cell_ + (def != nullptr && def->flags().modified ? " (edit state, modified)" : " (edit state)");
}

std::string CompareDialogModel::side_a() const {
  switch (source_) {
    case CompareSource::saved:
      return path_.empty() ? std::string{} : "saved:" + cell_;
    case CompareSource::file:
      return file_;
    case CompareSource::revision:
      if (!revision_ || !revisions_ || *revision_ >= revisions_->size()) {
        return {};
      }
      return "git:" + (*revisions_)[*revision_].hash.substr(0, 12) + ":" + path_;
    case CompareSource::conflict:
      return conflicts_.empty() ? std::string{} : conflicts_.front().content.generic_string();
  }
  return {};
}

std::string CompareDialogModel::command() const {
  const std::string a = side_a();
  if (a.empty()) {
    return {};
  }
  std::string line = "diff -scope " + std::string{collab::scope_name(scope_)};
  if (metadata_) {
    line += " -metadata";
  }
  return line + " " + collab_text::word(a) + " " + collab_text::word(cell_);
}

// --- the comparison -------------------------------------------------------------------

/// One revision in its own session: memory files, its own cell table.
struct CompareSession::Loaded {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  editor::EditorState editor;
};

namespace {

/// `text` with every use's path dropped, so that the session's own copy of
/// a child is found and no other file is looked for.
std::string without_use_paths(const std::string& text) {
  std::istringstream in(text);
  std::string out;
  out.reserve(text.size());
  for (std::string line; std::getline(in, line);) {
    if (line.starts_with("use ")) {
      std::istringstream words(line);
      std::string use;
      std::string child;
      std::string id;
      words >> use >> child >> id;
      line = use + " " + child + (id.empty() ? "" : " " + id);
    }
    out += line + "\n";
  }
  return out;
}

CompareArea in_lambda(const collab::Box& b, const collab::Grid& g) {
  const double unit = static_cast<double>(g.num) / static_cast<double>(g.den);
  return {static_cast<double>(b.l) * unit, static_cast<double>(b.b) * unit, static_cast<double>(b.r) * unit,
          static_cast<double>(b.t) * unit};
}

CompareArea with_margin(const CompareArea& a) {
  const double dx = (a.r - a.l) / 10;
  const double dy = (a.t - a.b) / 10;
  return {a.l - dx, a.b - dy, a.r + dx, a.t + dy};
}

/// "+", "−" or "~", and the word for it.
struct Kind {
  const char* glyph;
  const char* word;
};

constexpr Kind kAdded{"+", "added"};
constexpr Kind kRemoved{"−", "removed"};

Kind kind_of(collab::InstanceChange change) {
  switch (change) {
    case collab::InstanceChange::added: return kAdded;
    case collab::InstanceChange::removed: return kRemoved;
    case collab::InstanceChange::moved: return {"~", "moved"};
    case collab::InstanceChange::transformed: return {"~", "transformed"};
    case collab::InstanceChange::array: return {"~", "array changed"};
    case collab::InstanceChange::renamed: return {"~", "renamed"};
  }
  return {"~", "changed"};
}

Kind kind_of(collab::RecordChange change) {
  switch (change) {
    case collab::RecordChange::added: return kAdded;
    case collab::RecordChange::removed: return kRemoved;
    case collab::RecordChange::changed: break;
  }
  return {"~", "changed"};
}

/// One change of a report, and the boxes that place it in a region.
struct Change {
  Kind kind = kAdded;
  std::string name;    // "metal1", "inv_0"
  std::string detail;  // "(10,0)–(15,10)"; may be empty
  std::vector<collab::Box> boxes;
};

std::vector<Change> paint_changes(const collab::CellReport& cell, const collab::Grid& grid) {
  std::vector<Change> out;
  for (const collab::PaintDiff& p : cell.paint) {
    for (const bool added : {true, false}) {
      const Kind kind = added ? kAdded : kRemoved;
      for (const collab::Box& b : added ? p.added : p.removed) {
        out.push_back({kind, p.type, collab_text::box(b, grid), {b}});
      }
      for (const collab::Tri& t : added ? p.added_tris : p.removed_tris) {
        out.push_back({kind, p.type, collab_text::box(t.box, grid) + " triangle", {t.box}});
      }
    }
  }
  return out;
}

std::vector<Change> instance_changes(const collab::CellReport& cell, const collab::Grid& grid) {
  std::vector<Change> out;
  for (const collab::InstanceDiff& d : cell.instances) {
    std::string detail;
    if (d.change == collab::InstanceChange::renamed && d.to) {
      detail = "to " + d.to->id;
    } else if (d.change == collab::InstanceChange::moved && d.from && d.to) {
      const auto by = [&](std::size_t i) {
        const std::string v = collab::lambda_text(d.to->transform[i] - d.from->transform[i], grid);
        return v.starts_with('-') || v == "0" ? v : "+" + v;
      };
      detail = by(2) + "," + by(5);
    }
    out.push_back({kind_of(d.change), d.id, detail, d.boxes});
  }
  return out;
}

std::vector<Change> label_changes(const collab::CellReport& cell, const collab::Grid& grid) {
  std::vector<Change> out;
  for (const collab::LabelDiff& d : cell.labels) {
    const collab::LabelRec& l = d.to ? *d.to : *d.from;
    const collab::Box at{l.rect[0], l.rect[1], l.rect[2], l.rect[3]};
    out.push_back({kind_of(d.change), l.text, l.type + " " + collab_text::box(at, grid), {}});
  }
  return out;
}

std::vector<Change> named_changes(const std::vector<collab::NamedDiff>& list) {
  std::vector<Change> out;
  for (const collab::NamedDiff& d : list) {
    out.push_back({kind_of(d.change), d.name, {}, {}});
  }
  return out;
}

std::vector<Change> metadata_changes(const collab::CellReport& cell) {
  std::vector<Change> out;
  for (const collab::MetadataDiff& d : cell.metadata) {
    out.push_back({{"~", "changed"}, d.item, d.from + " to " + d.to, {}});
  }
  return out;
}

/// The regions of a cell whose changed areas are known, so that a change
/// is given the region it is part of and not one whose box merely holds it.
class RegionIndex {
 public:
  RegionIndex(const collab::CellReport& cell, const std::vector<Change>& paint, const std::vector<Change>& instances) {
    for (const auto* list : {&paint, &instances}) {
      for (const Change& c : *list) {
        boxes_.insert(boxes_.end(), c.boxes.begin(), c.boxes.end());
      }
    }
    bool truncated = false;
    const auto components = collab::regions::components(boxes_, cell.regions.size(), truncated);
    for (std::size_t r = 0; r < components.size() && !truncated; ++r) {
      for (const std::size_t m : components[r].members) {
        // A truncated report lists fewer changes than its regions hold: then
        // the regions found here are not the report's, and none is given.
        if (components[r].box == cell.regions[r].box) {
          region_.emplace(boxes_[m], r);
        }
      }
    }
  }

  [[nodiscard]] std::optional<std::size_t> of(const Change& change) const {
    if (change.boxes.empty()) {
      return std::nullopt;
    }
    const auto at = region_.find(change.boxes.front());
    return at == region_.end() ? std::nullopt : std::optional{at->second};
  }

 private:
  std::vector<collab::Box> boxes_;
  std::map<collab::Box, std::size_t> region_;
};

/// "metal1 removed", "metal1 removed, inv_0 moved", at most three.
std::string region_summary(const collab::CellReport& cell, std::size_t region, const collab::Grid& grid) {
  const auto paint = paint_changes(cell, grid);
  const auto instances = instance_changes(cell, grid);
  const RegionIndex index(cell, paint, instances);
  std::vector<std::string> parts;
  std::set<std::string> seen;
  for (const auto* list : {&paint, &instances}) {
    for (const Change& c : *list) {
      const std::string part = c.name + " " + c.kind.word;
      if (index.of(c) == region && seen.insert(part).second) {
        parts.push_back(part);
      }
    }
  }
  constexpr std::size_t kShown = 3;
  std::string out;
  for (std::size_t i = 0; i < parts.size() && i < kShown; ++i) {
    out += (i == 0 ? "" : ", ") + parts[i];
  }
  return parts.size() > kShown ? out + ", …" : out;
}

}  // namespace

CompareSession::CompareSession(std::shared_ptr<const collab::Comparison> comparison,
                               std::shared_ptr<const tech::Technology> technology)
    : comparison_(std::move(comparison)), technology_(std::move(technology)) {
  if (!show_cell(comparison_->b.cell)) {
    (void)show_cell(comparison_->a.cell);
  }
}

CompareSession::~CompareSession() = default;

std::string CompareSession::no_difference_text() const {
  return "● No layout differences between " + comparison_->a.label + " and " + comparison_->b.label;
}

bool CompareSession::show_cell(std::string_view name) {
  for (const collab::CellReport& cell : comparison_->report.cells) {
    if (cell.name == name) {
      if (shown_ != &cell) {
        shown_ = &cell;
        region_.reset();
      }
      return true;
    }
  }
  return false;
}

std::optional<CompareStep> CompareSession::step_to(std::size_t region) {
  region_ = region;
  const collab::Grid& grid = comparison_->report.scale;
  const collab::Box& box = shown_->regions[region].box;
  CompareStep step;
  step.region = region;
  step.region_box = in_lambda(box, grid);
  step.view = with_margin(step.region_box);
  step.text = region_text() + " · " + collab_text::box(box, grid);
  if (const std::string what = region_summary(*shown_, region, grid); !what.empty()) {
    step.text += " · " + what;
  }
  return step;
}

std::optional<CompareStep> CompareSession::next() {
  if (shown_ == nullptr || shown_->regions.empty()) {
    return std::nullopt;
  }
  return step_to(region_ ? (*region_ + 1) % shown_->regions.size() : 0);
}

std::optional<CompareStep> CompareSession::previous() {
  if (shown_ == nullptr || shown_->regions.empty()) {
    return std::nullopt;
  }
  const std::size_t n = shown_->regions.size();
  return step_to((region_.value_or(0) + n - 1) % n);
}

std::optional<CompareStep> CompareSession::go_to(std::size_t region) {
  if (shown_ == nullptr || region >= shown_->regions.size()) {
    return std::nullopt;
  }
  return step_to(region);
}

std::string CompareSession::region_text() const {
  const std::size_t n = shown_ == nullptr ? 0 : shown_->regions.size();
  return "Region " + (region_ ? std::to_string(*region_ + 1) : std::string{"–"}) + " of " + std::to_string(n);
}

std::array<CompareCount, 6> CompareSession::counts() const {
  std::array<CompareCount, 6> out{{{"Paint", 0, {}},
                                   {"Instances", 0, {}},
                                   {"Labels", 0, {}},
                                   {"Properties", 0, {}},
                                   {"Elements", 0, {}},
                                   {"Cells", 0, {}}}};
  for (const collab::CellReport& cell : comparison_->report.cells) {
    for (const collab::PaintDiff& p : cell.paint) {
      out[0].count += p.added.size() + p.removed.size() + p.added_tris.size() + p.removed_tris.size();
    }
    out[1].count += cell.instances.size();
    out[2].count += cell.labels.size();
    out[3].count += cell.properties.size();
    out[4].count += cell.elements.size();
    const bool whole = cell.status == collab::CellStatus::added || cell.status == collab::CellStatus::removed;
    out[5].count += whole ? 1 : 0;
  }
  for (CompareCount& c : out) {
    c.accessibility = c.category + (c.count == 0 ? std::string{", no changes"}
                                                 : ", " + std::to_string(c.count) +
                                                       (c.count == 1 ? " change" : " changes"));
  }
  return out;
}

diag::Outcome<editor::EditorState*> CompareSession::session(bool a) {
  std::unique_ptr<Loaded>& slot = a ? a_ : b_;
  if (slot != nullptr) {
    return &slot->editor;
  }
  const collab::ComparisonSide& side = a ? comparison_->a : comparison_->b;
  auto loaded = std::make_unique<Loaded>();
  if (!cmd::register_all_commands(loaded->registry)) {
    return diag::make(collab::codes::kDiffSide, "The comparison session cannot be built");
  }
  platform::FileSystem& files = loaded->services.view().files;
  for (const auto& [name, text] : side.cells) {
    if (auto written = files.write_atomic("/" + name + ".mag", without_use_paths(text)); !written.ok()) {
      return written.error();
    }
  }
  loaded->editor.technology = technology_;
  loaded->editor.cell_session.host = cell::make_memory_file_host(files, "/");
  cmd::Dispatcher dispatcher(loaded->registry, loaded->services.view(), loaded->project, loaded->script);
  dispatcher.set_editor(&loaded->editor);
  // Children first: `load` leaves the last cell, the top, in the window.
  std::vector<std::string> order;
  for (const auto& [name, text] : side.cells) {
    if (name != side.cell) {
      order.push_back(name);
    }
  }
  if (!side.cells.empty()) {
    order.push_back(side.cell);
  }
  for (const std::string& name : order) {
    const cmd::Invocation load{"load", {"/" + name}, cmd::Origin::gui, std::nullopt};
    (void)dispatcher.execute(load);
    db::CellDef* def = loaded->editor.cells.find(name);
    if (def == nullptr || !def->flags().available) {
      return diag::make(collab::codes::kDiffSide, "Cell " + name + " of " + side.label + " cannot be read");
    }
  }
  loaded->editor.cells.for_each([](db::CellDef& def) { def.flags().no_edit = true; });
  loaded->editor.edit_cell = nullptr;
  slot = std::move(loaded);
  return &slot->editor;
}

// --- the Changes panel ------------------------------------------------------------------

namespace {

std::string lower(std::string text) {
  for (char& c : text) {
    c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  }
  return text;
}

ChangeRow change_row(const Change& c, std::string id, std::optional<std::size_t> region) {
  ChangeRow row;
  row.depth = 2;
  row.id = std::move(id);
  row.text = c.name + (c.detail.empty() ? std::string{} : " " + c.detail);
  row.glyph = c.kind.glyph;
  row.region = region;
  row.accessibility = c.name + " " + c.kind.word + (c.detail.empty() ? std::string{} : " " + c.detail);
  if (region) {
    row.accessibility += ", region " + std::to_string(*region + 1);
  }
  return row;
}

const char* status_glyph(collab::CellStatus status) {
  switch (status) {
    case collab::CellStatus::added: return "+";
    case collab::CellStatus::removed: return "−";
    case collab::CellStatus::changed: return "~";
    case collab::CellStatus::same: break;
  }
  return "";
}

}  // namespace

ChangesTree::ChangesTree(CompareSession& session) : session_(session) {
  for (const collab::CellReport& cell : session_.comparison().report.cells) {
    if (cell.status != collab::CellStatus::same || !cell.metadata.empty()) {
      add_cell(cell);
    }
  }
}

void ChangesTree::add_cell(const collab::CellReport& cell) {
  const collab::Grid& grid = session_.comparison().report.scale;
  const auto paint = paint_changes(cell, grid);
  const auto instances = instance_changes(cell, grid);
  const RegionIndex regions(cell, paint, instances);
  const std::vector<std::pair<std::string, std::vector<Change>>> categories = {
      {"Paint", paint},
      {"Instances", instances},
      {"Labels", label_changes(cell, grid)},
      {"Properties", named_changes(cell.properties)},
      {"Elements", named_changes(cell.elements)},
      {"Metadata", metadata_changes(cell)}};
  ChangeRow top;
  top.id = cell.name;
  top.text = cell.name;
  top.glyph = status_glyph(cell.status);
  top.accessibility = "Cell " + cell.name;
  all_.push_back(top);
  const std::size_t top_at = all_.size() - 1;
  for (const auto& [name, changes] : categories) {
    if (changes.empty()) {
      continue;
    }
    all_[top_at].expandable = true;
    ChangeRow category;
    category.depth = 1;
    category.id = cell.name + "/" + lower(name);
    category.text = name;
    category.count = changes.size();
    category.expandable = true;
    category.accessibility = name + ", " + std::to_string(changes.size()) + (changes.size() == 1 ? " change" : " changes");
    const std::string prefix = category.id + "/";
    all_.push_back(std::move(category));
    for (std::size_t i = 0; i < changes.size() && i < kRowsPerCategory; ++i) {
      all_.push_back(change_row(changes[i], prefix + std::to_string(i), regions.of(changes[i])));
    }
    if (changes.size() > kRowsPerCategory) {
      ChangeRow more;
      more.depth = 2;
      more.id = prefix + "more";
      more.text = "… " + std::to_string(changes.size() - kRowsPerCategory) + " more";
      more.accessibility = more.text;
      all_.push_back(std::move(more));
    }
  }
}

std::vector<ChangeRow> ChangesTree::rows() const {
  std::vector<ChangeRow> out;
  bool cell_open = true;
  bool category_open = true;
  for (const ChangeRow& row : all_) {
    const bool open = !collapsed_.contains(row.id);
    if (row.depth == 0) {
      cell_open = open;
    } else if (row.depth == 1) {
      category_open = open;
    }
    const bool shown = row.depth == 0 || (cell_open && (row.depth == 1 || category_open));
    const bool kept = row.depth < 2 || filter_.empty() || lower(row.text).find(filter_) != std::string::npos;
    if (shown && kept) {
      out.push_back(row);
      out.back().expanded = row.expandable && open;
    }
  }
  return out;
}

void ChangesTree::set_filter(std::string text) {
  filter_ = lower(std::move(text));
}

void ChangesTree::set_expanded(const std::string& id, bool expanded) {
  if (expanded) {
    collapsed_.erase(id);
  } else {
    collapsed_.insert(id);
  }
}

std::optional<CompareStep> ChangesTree::select(const std::string& id) {
  std::string cell;
  for (const ChangeRow& row : all_) {
    if (row.depth == 0) {
      cell = row.id;
    }
    if (row.id == id) {
      selected_ = id;
      (void)session_.show_cell(cell);
      return row.region ? session_.go_to(*row.region) : std::nullopt;
    }
  }
  return std::nullopt;
}

}  // namespace hefesto::shell
