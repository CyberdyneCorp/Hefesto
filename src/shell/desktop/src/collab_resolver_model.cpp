// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SHELL (COLLAB; openspec/changes/m10-diff-collab design D10, D11).

#include "hefesto/shell/collab_resolver_model.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "collab_text.hpp"
#include "hefesto/cell/disk_changes.hpp"
#include "hefesto/cell/host.hpp"
#include "hefesto/cell/replaced_files.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/diff/diff.hpp"
#include "hefesto/collab/git/git_service.hpp"
#include "hefesto/collab/snapshot/cell_text.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::shell {

namespace codes = collab::codes;

namespace {

using collab_text::cell_file;

/// The session's technology when it is `name`'s, as the merge asks for.
const tech::Technology* technology_for(const editor::EditorState& editor, const std::string& text) {
  const tech::Technology* tech = editor.technology.get();
  return tech != nullptr && tech->name() == collab::tech_line_of(text) ? tech : nullptr;
}

/// Theirs' whole file while git is still in the middle of the operation
/// that called the merge helper; nullopt without git or afterwards.
std::optional<std::string> theirs_file(editor::EditorState& editor, const std::string& file) {
  if (editor.collab.git == nullptr) {
    return std::nullopt;
  }
  const auto located = editor.collab.git->locate((editor.cell_session.file_host().current_directory() / file).string());
  if (!located.ok()) {
    return std::nullopt;
  }
  for (const char* head : {"MERGE_HEAD", "CHERRY_PICK_HEAD", "REBASE_HEAD"}) {
    if (auto text = editor.collab.git->show(head, located.value()); text.ok()) {
      return std::move(text).value();
    }
  }
  return std::nullopt;
}

/// The sidecar's text, up to one byte past the limit: parse_sidecar() then
/// names it (COLLAB-LIMIT-005).
diag::Outcome<std::string> read_sidecar(platform::FileSystem& files, const std::string& path,
                                        const collab::Limits& limits) {
  auto text = files.read_at_most(path, limits.sidecar_bytes + 1);
  if (!text.ok()) {
    return diag::make(codes::kMergeSidecar, "The conflict sidecar " + path + " cannot be read: " + text.error().text);
  }
  return text;
}

bool whole_cell(const collab::Sidecar& sidecar) {
  return sidecar.conflicts.size() == 1 && (sidecar.conflicts.front().kind == "technology" ||
                                           sidecar.conflicts.front().kind == "no-technology");
}

std::string joined(const std::vector<std::string>& parts) {
  std::string out;
  for (const std::string& part : parts) {
    out += (out.empty() ? "" : ", ") + part;
  }
  return out;
}

std::string kind_text(const collab::Choice& choice) {
  if (choice.kind != "region") {
    return choice.kind;
  }
  std::vector<std::string> numbers;
  for (const std::size_t r : choice.regions) {
    numbers.push_back(std::to_string(r + 1));
  }
  return (numbers.size() == 1 ? "region " : "regions ") + joined(numbers);
}

/// Whether two texts of `cell` differ at most in the areas DRC still has to
/// check, which DRC marks and clears by itself (Q-COLLAB-30; the scale the
/// writer picks can follow from them). Anything else, lock flags and paths
/// included, or a text not read completely, is a change.
bool same_but_checkpaint(const std::string& cell, const std::string& a, const std::string& b) {
  if (a == b) {
    return true;
  }
  const auto side = [&cell](const std::string& text) {
    collab::Side out;
    out.cell = cell;
    out.top.text = text;
    return out;
  };
  collab::DiffOptions options;
  options.metadata = true;
  const auto report = collab::diff(side(a), side(b), options);
  if (!report || report->truncated || !report->diagnostics.empty() || report->cells.size() != 1 ||
      report->has_layout_differences()) {
    return false;
  }
  const auto& items = report->cells.front().metadata;
  return std::all_of(items.begin(), items.end(), [](const collab::MetadataDiff& d) {
    return d.item == "magscale" || d.item.starts_with(collab::kCheckPaint);
  });
}

collab::MergeOptions options_for(const std::string& cell) {
  collab::MergeOptions options;
  options.cell = cell;
  return options;
}

}  // namespace

// --- the resolver -----------------------------------------------------------------------

ConflictResolverModel::ConflictResolverModel(editor::EditorState& editor, platform::FileSystem& files,
                                             std::string cell)
    : editor_(&editor), files_(&files), cell_(std::move(cell)) {}

diag::Status ConflictResolverModel::open_cell() {
  const db::CellDef* def = editor_->cells.find(cell_);
  if (def == nullptr || !def->flags().available || def->file_path().empty()) {
    return diag::make(codes::kDiffSide, "Cell " + cell_ + " is not loaded from a file");
  }
  file_ = cell_file(*def);
  mine_ = collab::write_cell_text(*editor_, *def);
  return diag::Done{};
}

diag::Outcome<ConflictResolverModel> ConflictResolverModel::open_merge(editor::EditorState& editor,
                                                                      platform::FileSystem& files,
                                                                      const std::string& cell) {
  ConflictResolverModel model(editor, files, cell);
  if (auto opened = model.open_cell(); !opened.ok()) {
    return opened.error();
  }
  const std::string path = collab::sidecar_path(model.file_);
  const collab::MergeOptions options = options_for(cell);
  auto text = read_sidecar(files, path, options.limits);
  if (!text.ok()) {
    return text.error();
  }
  model.sidecar_text_ = std::move(text).value();
  const auto sidecar = collab::parse_sidecar(model.sidecar_text_, options.limits);
  if (!sidecar.ok()) {
    return sidecar.error();
  }
  std::optional<std::string> theirs;
  if (whole_cell(sidecar.value())) {
    theirs = theirs_file(editor, model.file_);
  }
  auto resolution = collab::resolve_sidecar(model.mine_, sidecar.value(), std::move(theirs),
                                            technology_for(editor, model.mine_), options);
  if (!resolution.ok()) {
    return resolution.error();
  }
  model.resolution_ = std::move(resolution).value();
  model.takes_.assign(model.resolution_.choices().size(), collab::Take::undecided);
  return model;
}

diag::Outcome<ConflictResolverModel> ConflictResolverModel::open_sync(editor::EditorState& editor,
                                                                     platform::FileSystem& files,
                                                                     const std::string& cell,
                                                                     platform::ConflictVersion version) {
  ConflictResolverModel model(editor, files, cell);
  if (auto opened = model.open_cell(); !opened.ok()) {
    return opened.error();
  }
  const auto theirs = files.read(version.content);
  if (!theirs.ok()) {
    return diag::make(codes::kSyncConflictUnreadable, "The other version of " + cell + " cannot be read: " +
                                                          theirs.error().text);
  }
  auto resolution = collab::resolve_versions(model.mine_, theirs.value(), technology_for(editor, model.mine_),
                                             options_for(cell));
  if (!resolution.ok()) {
    return resolution.error();
  }
  model.version_ = std::move(version);
  model.resolution_ = std::move(resolution).value();
  model.takes_.assign(model.resolution_.choices().size(), collab::Take::undecided);
  return model;
}

std::optional<std::size_t> ConflictResolverModel::pending_conflicts(editor::EditorState& editor,
                                                                    platform::FileSystem& files,
                                                                    const std::string& cell) {
  const db::CellDef* def = editor.cells.find(cell);
  if (def == nullptr || def->file_path().empty()) {
    return std::nullopt;
  }
  const std::string path = collab::sidecar_path(cell_file(*def));
  const collab::Limits limits;
  if (!files.exists(path)) {
    return std::nullopt;
  }
  const auto text = read_sidecar(files, path, limits);
  if (!text.ok()) {
    return std::nullopt;
  }
  const auto sidecar = collab::parse_sidecar(text.value(), limits);
  return sidecar.ok() ? std::optional{sidecar.value().conflicts.size()} : std::nullopt;
}

std::string ConflictResolverModel::title() const {
  return (sync() ? "Resolve sync conflict in " : "Resolve merge conflicts in ") + cell_;
}

std::string ConflictResolverModel::mine_name() const {
  return sync() ? "this device" : "ours";
}

std::string ConflictResolverModel::theirs_name() const {
  if (!sync()) {
    return "theirs";
  }
  return version_->device.empty() ? "the other device" : version_->device;
}

std::vector<ResolverRow> ConflictResolverModel::rows() const {
  std::vector<ResolverRow> out;
  const auto& choices = resolution_.choices();
  for (std::size_t i = 0; i < choices.size(); ++i) {
    const collab::Choice& c = choices[i];
    ResolverRow row;
    row.resolved = takes_[i] != collab::Take::undecided;
    row.kind = kind_text(c);
    row.where = c.where;
    row.box = c.box ? collab_text::box(*c.box, resolution_.scale()) : "—";
    row.changes = joined(c.changes);
    row.take = takes_[i];
    row.can_take_theirs = !c.mine_only.has_value();
    row.why_not = c.mine_only ? c.mine_only->text : std::string{};
    out.push_back(std::move(row));
  }
  return out;
}

void ConflictResolverModel::choose(std::size_t row, collab::Take take) {
  if (row >= takes_.size() || (take == collab::Take::theirs && resolution_.choices()[row].mine_only)) {
    return;
  }
  takes_[row] = take;
}

std::size_t ConflictResolverModel::resolved() const noexcept {
  return takes_.size() - static_cast<std::size_t>(std::count(takes_.begin(), takes_.end(), collab::Take::undecided));
}

std::string ConflictResolverModel::progress() const {
  return std::to_string(resolved()) + " of " + std::to_string(takes_.size()) + " resolved";
}

std::string ConflictResolverModel::save_tooltip() const {
  return can_save() ? std::string{}
                    : "Resolve every conflict first (" + std::to_string(takes_.size() - resolved()) + " left)";
}

diag::Status ConflictResolverModel::check_unchanged() {
  const db::CellDef* def = editor_->cells.find(cell_);
  if (def == nullptr || cell_file(*def) != file_ || !same_but_checkpaint(cell_, collab::write_cell_text(*editor_, *def), mine_)) {
    return diag::make(codes::kMergeUnresolved,
                      "Cell " + cell_ + " changed since the resolver opened; open it again. Nothing is written");
  }
  if (def->flags().no_edit || (files_->exists(file_) && !editor_->cell_session.file_host().writable(file_))) {
    return diag::make(codes::kMergeWrite, file_ + " is read-only; nothing is written");
  }
  if (!sync()) {
    const auto text = read_sidecar(*files_, collab::sidecar_path(file_), collab::Limits{});
    if (!text.ok() || text.value() != sidecar_text_) {
      return diag::make(codes::kMergeSidecar, "The conflict sidecar of " + file_ +
                                                  " changed since the resolver opened; open it again. Nothing is written");
    }
  }
  return cell::refuse_changed_on_disk(editor_->cell_session.disk, editor_->cell_session.file_host(), cell_, file_);
}

/// After the cell is saved: the conflict is over.
diag::Status ConflictResolverModel::finish() {
  if (!sync()) {
    return files_->remove(collab::sidecar_path(file_));
  }
  platform::FileVersions* versions = editor_->cell_session.disk.service.get();
  return versions == nullptr ? diag::Status{diag::Done{}} : versions->mark_resolved(file_, *version_);
}

diag::Outcome<std::string> ConflictResolverModel::save(cmd::Dispatcher& dispatcher) {
  const auto text = resolution_.result(takes_);
  if (!text.ok()) {
    return text.error();
  }
  if (auto same = check_unchanged(); !same.ok()) {
    return same.error();
  }
  cell::CellSession& session = editor_->cell_session;
  const auto kept = cell::keep_replaced_file(*files_, session, editor_->path_variables, file_);
  if (!kept.ok()) {
    return kept.error();
  }
  // Again: the copy must be of what is replaced.
  if (auto same = cell::refuse_changed_on_disk(session.disk, session.file_host(), cell_, file_); !same.ok()) {
    return same.error();
  }
  if (auto written = files_->write_atomic(file_, text.value()); !written.ok()) {
    return diag::make(codes::kMergeWrite, "Cannot write " + file_ + ": " + written.error().text);
  }
  cell::record_disk_stamp(session.disk, session.file_host(), file_);
  const std::string where =
      kept.value() ? ". The file it replaced is kept as " + kept.value()->generic_string() : std::string{};
  const auto finished = finish();
  const auto reread =
      dispatcher.execute(cmd::Invocation{"flush", {cell_, "-noprompt"}, cmd::Origin::gui, std::nullopt});
  if (!finished.ok()) {
    return diag::make(codes::kMergeWrite,
                      "Saved " + cell_ + ", but its conflict is still marked: " + finished.error().text + where);
  }
  if (!reread.ok()) {
    return diag::make(codes::kMergeWrite, "Saved " + file_ + ", but " + cell_ + " could not be read again" + where);
  }
  return sync() ? "Saved " + cell_ + "; the sync conflict is resolved" + where
                : "Saved " + cell_ + "; " + collab::sidecar_path(file_) + " removed" + where + ". Run git add " + file_;
}

// --- changed on disk ----------------------------------------------------------------------

namespace {

/// Writes `cell` to its own file. Not `save <cell>`: its argument is a file
/// name in the working directory.
cmd::CommandResult write_cell(cmd::Dispatcher& dispatcher, const std::string& cell) {
  return dispatcher.execute(cmd::Invocation{"writeall", {"force", cell}, cmd::Origin::gui, std::nullopt});
}

bool has_error(const cmd::CommandResult& result) {
  return !result.ok() || std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [](const diag::Diagnostic& d) {
           return d.severity == diag::Severity::error;
         });
}

}  // namespace

std::optional<std::string> DiskChangeModel::changed_file(const std::string& cell) const {
  const db::CellDef* def = editor_.cells.find(cell);
  if (def == nullptr || def->file_path().empty()) {
    return std::nullopt;
  }
  cell::CellSession& session = editor_.cell_session;
  for (const char* compressed : {"", ".gz"}) {
    const std::string file = cell_file(*def) + compressed;
    if (cell::changed_on_disk(session.disk, session.file_host(), file)) {
      return file;
    }
  }
  return std::nullopt;
}

void DiskChangeModel::queue(const std::string& cell, bool on_save) {
  const auto at = std::find_if(queue_.begin(), queue_.end(), [&](const Entry& e) { return e.cell == cell; });
  if (at == queue_.end()) {
    queue_.push_back(Entry{cell, on_save});
  } else {
    at->on_save = at->on_save || on_save;
  }
}

void DiskChangeModel::on_focus() {
  std::vector<std::string> changed;
  editor_.cells.for_each([&](db::CellDef& def) {
    if (def.flags().available && changed_file(def.name())) {
      changed.push_back(def.name());
    }
  });
  std::sort(changed.begin(), changed.end());
  for (const std::string& cell : changed) {
    queue(cell, false);
  }
}

void DiskChangeModel::on_save_result(const std::string& cell, const cmd::CommandResult& result) {
  const bool refused = std::any_of(result.diagnostics.begin(), result.diagnostics.end(),
                                   [](const diag::Diagnostic& d) { return d.code == codes::kSyncChanged; });
  if (refused) {
    queue(cell, true);
  }
}

std::optional<DiskChangePrompt> DiskChangeModel::prompt() const {
  if (queue_.empty()) {
    return std::nullopt;
  }
  const Entry& entry = queue_.front();
  const db::CellDef* def = editor_.cells.find(entry.cell);
  DiskChangePrompt p;
  p.cell = entry.cell;
  p.file = def == nullptr ? std::string{} : cell_file(*def);
  p.on_save = entry.on_save;
  p.unsaved = def != nullptr && def->flags().modified;
  p.title = entry.cell + (entry.on_save ? " changed on disk, not saved" : " changed on disk");
  p.body = "Another program changed " + p.file + " since it was loaded.";
  if (p.unsaved) {
    p.body += " " + entry.cell + " has unsaved changes.";
  }
  p.reload_accessibility = "Reload " + entry.cell + " from disk" + (p.unsaved ? ", discarding unsaved changes" : "");
  p.keep_accessibility = "Keep my version of " + entry.cell + (entry.on_save ? " and save it" : "");
  return p;
}

cmd::CommandResult DiskChangeModel::reload(cmd::Dispatcher& dispatcher) {
  if (queue_.empty()) {
    return cmd::CommandResult::success();
  }
  const Entry entry = queue_.front();
  queue_.pop_front();
  return dispatcher.execute(cmd::Invocation{"flush", {entry.cell, "-noprompt"}, cmd::Origin::gui, std::nullopt});
}

cmd::CommandResult DiskChangeModel::keep_mine(cmd::Dispatcher& dispatcher) {
  if (queue_.empty()) {
    return cmd::CommandResult::success();
  }
  const Entry entry = queue_.front();
  cell::CellSession& session = editor_.cell_session;
  const auto file = changed_file(entry.cell);
  if (entry.on_save && file) {
    return replace_file(dispatcher, entry, *file);
  }
  queue_.pop_front();
  if (file) {
    cell::record_disk_stamp(session.disk, session.file_host(), *file);
  }
  return entry.on_save ? write_cell(dispatcher, entry.cell) : cmd::CommandResult::success();
}

cmd::CommandResult DiskChangeModel::replace_file(cmd::Dispatcher& dispatcher, const Entry& entry,
                                                 const std::string& file) {
  cell::CellSession& session = editor_.cell_session;
  const auto before = session.disk.stamps;
  // The stamp first: a change made after it is refused by the save, so what
  // is replaced is never newer than the copy.
  cell::record_disk_stamp(session.disk, session.file_host(), file);
  const auto kept = cell::keep_replaced_file(files_, session, editor_.path_variables, file);
  if (!kept.ok()) {
    session.disk.stamps = before;
    dispatcher.report(kept.error());
    return cmd::CommandResult::failure(kept.error());
  }
  cmd::CommandResult result = write_cell(dispatcher, entry.cell);
  const db::CellDef* def = editor_.cells.find(entry.cell);
  if ((def != nullptr && def->flags().modified) || has_error(result)) {
    session.disk.stamps = before;  // still the other program's file: ask again
  } else {
    queue_.pop_front();
  }
  if (kept.value()) {
    const auto where = diag::make(codes::kSyncKept, "The other version of " + file + " is kept as " +
                                                        kept.value()->generic_string());
    dispatcher.report(where);
    result.diagnostics.push_back(where);
  }
  return result;
}

cmd::CommandResult DiskChangeModel::compare(cmd::Dispatcher& dispatcher) {
  if (queue_.empty()) {
    return cmd::CommandResult::success();
  }
  const std::string cell = queue_.front().cell;
  return dispatcher.execute(cmd::Invocation{"diff", {"saved:" + cell, cell}, cmd::Origin::gui, std::nullopt});
}

}  // namespace hefesto::shell
