// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The staleness of stored runs (store/design.hpp).
//
// Owner: IR (shared with SIGNOFF).

#include "hefesto/reliability/store/design.hpp"

#include <algorithm>
#include <optional>
#include <set>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/reliability/cmd/commands.hpp"
#include "hefesto/reliability/ir/ir.hpp"
#include "hefesto/tech/technology.hpp"
#include "reliability/cmd/session.hpp"

namespace hefesto::reliability {

namespace {

DesignCell design_cell(const db::CellDef& def, const editor::EditorState& editor, platform::FileSystem& files) {
  DesignCell out;
  std::set<std::string> children;
  for (const auto& use : def.uses()) {
    if (use && use->def != nullptr) {
      children.insert(use->def->name());
    }
  }
  out.children.assign(children.begin(), children.end());
  out.saved = session::saved_file(def, editor, files).value_or(platform::Path{});
  out.modified = def.flags().modified;
  return out;
}

/// The cells of the hierarchy of `top`, by name.
std::map<std::string, const DesignCell*> hierarchy_of(const DesignSnapshot& design, const std::string& top) {
  std::map<std::string, const DesignCell*> out;
  std::vector<std::string> open{top};
  while (!open.empty()) {
    const std::string name = std::move(open.back());
    open.pop_back();
    const auto cell = design.cells.find(name);
    if (cell != design.cells.end() && out.emplace(name, &cell->second).second) {
      open.insert(open.end(), cell->second.children.begin(), cell->second.children.end());
    }
  }
  return out;
}

/// The first difference of a run's layout and the saved files now.
std::string layout_change(const StoredRun& run, const DesignSnapshot& design, platform::FileSystem& files) {
  const auto cells = hierarchy_of(design, run.cell);
  if (cells.empty()) {
    return "cell " + run.cell + " is not loaded";
  }
  std::map<std::string, std::string> before(run.staleness.cells.begin(), run.staleness.cells.end());
  for (const auto& [name, cell] : cells) {
    if (cell->modified) {
      return name + " has unsaved edits";
    }
    const auto was = before.find(name);
    if (was == before.end()) {
      return name + " was added to the layout";
    }
    const std::string now = session::file_digest(cell->saved, files);
    if (now != was->second) {
      return now.empty() ? "the saved layout of " + name + " cannot be read" : "the saved layout of " + name + " changed";
    }
    before.erase(was);
  }
  return before.empty() ? std::string{} : before.begin()->first + " is no longer in the layout";
}

/// Whether the job's result differs from the one the run used.
std::string job_change(const std::string& id, const std::string& digest, platform::FileSystem& files,
                       const platform::Path& project) {
  if (id.empty()) {
    return {};
  }
  const auto job = session::read_job(files, project, id);
  if (!job.ok()) {
    return "the result of job " + id + " cannot be read";
  }
  return job.value().digest == digest ? std::string{} : "the result of job " + id + " changed";
}

std::string setup_change(const StoredRun& run, platform::FileSystem& files, const platform::Path& project) {
  const auto setup = session::read_setup(files, project, run.cell, Limits{});
  return setup.ok() && setup.value().sha256 == run.staleness.setup_sha256 ? std::string{} : "the setup file changed";
}

std::string rules_change(const StoredRun& run, const DesignSnapshot& design, platform::FileSystem& files,
                         const platform::Path& project) {
  if (run.kind != RunKind::em) {
    return {};
  }
  diag::NullSink quiet;
  const auto rules = effective_rules(files, project, design.technology->name(), *design.technology, quiet);
  return rules.ok() && sha256_hex(rules.value().text) == run.staleness.rules_sha256
             ? std::string{}
             : "the electromigration rules changed";
}

}  // namespace

DesignSnapshot snapshot_design(const editor::EditorState& editor, platform::FileSystem& files,
                               const db::CellDef* top) {
  DesignSnapshot out;
  out.technology = editor.technology;
  out.extract_style = session::extract_style(editor);
  if (top == nullptr) {
    editor.cells.for_each([&](const db::CellDef& def) { out.cells.emplace(def.name(), design_cell(def, editor, files)); });
    return out;
  }
  for (const db::CellDef* def : session::hierarchy(*top)) {
    out.cells.emplace(def->name(), design_cell(*def, editor, files));
  }
  return out;
}

std::string stale_reason(const StoredRun& run, const DesignSnapshot& design, platform::FileSystem& files,
                         const platform::Path& project) {
  if (!design.unavailable.empty()) {
    return design.unavailable;
  }
  if (design.technology == nullptr) {
    return "no technology is loaded";
  }
  if (std::string why = layout_change(run, design, files); !why.empty()) {
    return why;
  }
  const StalenessRecord& was = run.staleness;
  if (was.extract_style != design.extract_style) {
    return "the extract style is \"" + design.extract_style + "\", the run used \"" + was.extract_style + "\"";
  }
  for (const auto& [id, digest] : {std::pair{was.job, was.job_digest}, std::pair{was.signal_job, was.signal_job_digest}}) {
    if (std::string why = job_change(id, digest, files, project); !why.empty()) {
      return why;
    }
  }
  if (std::string why = setup_change(run, files, project); !why.empty()) {
    return why;
  }
  return rules_change(run, design, files, project);
}

bool run_is_stale(const StoredRun& run, editor::EditorState& editor, platform::FileSystem& files,
                  const platform::Path& project) {
  const db::CellDef* def = editor.cells.find(run.cell);
  return def == nullptr || !stale_reason(run, snapshot_design(editor, files, def), files, project).empty();
}

}  // namespace hefesto::reliability
