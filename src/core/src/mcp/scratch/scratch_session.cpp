// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop scratch session (agent-mcp-server "Scratch-session
// isolation"; design D15).

#include "hefesto/mcp/scratch/scratch_session.hpp"

#include <algorithm>
#include <optional>
#include <set>
#include <utility>

#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/lock.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/safety/provenance.hpp"
#include "hefesto/script/project.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::mcp::scratch {

namespace {

// One use of a cell, its child named rather than pointed to, so a content
// can move between libraries and survive the child being recreated.
struct UseCopy {
  std::string id;
  std::string child;
  db::Transform transform;
  db::ArrayInfo array;
  bool locked = false;
};

// Everything a definition holds that an agent can change.
db::CellFlags available() {
  db::CellFlags flags;
  flags.available = true;
  return flags;
}

struct CellContent {
  db::CellFlags flags = available();
  std::vector<db::Plane> planes;
  std::vector<db::Label> labels;
  db::PropertyStore properties;
  std::vector<db::Element> elements;
  std::vector<UseCopy> uses;
};

// The content of a cell that holds nothing (an undone apply's created cell).
const CellContent& empty_content() {
  static const CellContent empty;
  return empty;
}

CellContent snapshot(const db::CellDef& def) {
  CellContent out;
  out.flags = def.flags();
  out.planes.reserve(def.plane_count());
  for (std::size_t i = 0; i < def.plane_count(); ++i) {
    out.planes.push_back(def.plane(static_cast<tech::PlaneId>(i)).clone());
  }
  out.labels = def.labels();
  out.properties = def.properties();
  out.elements = def.elements();
  for (const auto& use : def.uses()) {
    out.uses.push_back(UseCopy{use->id, use->def != nullptr ? use->def->name() : std::string{}, use->transform,
                               use->array, use->locked});
  }
  return out;
}

void replace_uses(db::CellLibrary& library, db::CellDef& def, const std::vector<UseCopy>& uses) {
  std::vector<db::CellUse*> old;
  for (const auto& use : std::as_const(def).uses()) {
    old.push_back(use.get());
  }
  for (db::CellUse* use : old) {
    static_cast<void>(db::remove_use(*use));
  }
  for (const UseCopy& use : uses) {
    db::CellDef* child = library.find(use.child);
    if (child == nullptr) {
      continue;  // a child neither session has (not reachable from an apply)
    }
    db::PlaceOptions options;
    options.id = use.id;
    options.transform = use.transform;
    options.array = use.array;
    options.locked = use.locked;
    static_cast<void>(db::place(def, *child, options));
  }
}

// Replaces the contents of `def` by `content` (recording must be suspended
// by the caller, or a replay must be running). The definition counts as
// modified afterwards, as every undo event's cell does (Q-MODEL-12).
void restore(db::CellLibrary& library, db::CellDef& def, const CellContent& content, const tech::Technology& tech) {
  const bool internal = def.flags().internal;
  def.flags() = content.flags;
  def.flags().internal = internal;
  def.set_plane_count(std::max(def.plane_count(), content.planes.size()));
  for (std::size_t i = 0; i < def.plane_count(); ++i) {
    def.plane(static_cast<tech::PlaneId>(i)) = i < content.planes.size() ? content.planes[i].clone() : db::Plane{};
  }
  def.labels() = content.labels;
  db::clear_properties(def);
  content.properties.for_each(
      [&](std::string_view name, const db::PropertyValue& value) { db::set_property(def, name, value); });
  def.elements() = content.elements;
  replace_uses(library, def, content.uses);
  db::update_bounding_boxes(def, tech);
  db::mark_modified(def);
}

// One applied cell: its content before (none: the apply created it) and after.
struct AppliedCell {
  std::string name;
  std::optional<CellContent> before;
  CellContent after;
};

// The native undo event of an apply (layout-undo "Native undo events for
// Hefesto compound operations"): undo restores every cell's previous
// content and deletes the cells the apply created; redo applies again.
class ApplyEvent final : public undo::Event {
 public:
  explicit ApplyEvent(std::vector<AppliedCell> cells) : cells_(std::move(cells)) {}

  // A cell is reported to the undo log (note_changed keeps its address)
  // only once it is known to survive the replay: a created cell is emptied
  // first, so the uses between created cells go, and then deleted.
  void undo(editor::EditorState& editor) override {
    for (const AppliedCell& cell : cells_) {
      db::CellDef* def = editor.cells.find(cell.name);
      if (def != nullptr) {
        restore(editor.cells, *def, cell.before ? *cell.before : empty_content(), *editor.technology);
      }
      if (def != nullptr && cell.before) {
        editor.undo.note_changed(*def, {});
      }
    }
    for (auto it = cells_.rbegin(); it != cells_.rend(); ++it) {
      db::CellDef* def = it->before ? nullptr : editor.cells.find(it->name);
      if (def == nullptr) {
        continue;
      }
      if (removable(editor, *def)) {
        static_cast<void>(editor.cells.remove(*def));
      } else {
        editor.undo.note_changed(*def, {});
      }
    }
  }

  void redo(editor::EditorState& editor) override {
    create_missing(editor);
    for (const AppliedCell& cell : cells_) {
      if (db::CellDef* def = editor.cells.find(cell.name); def != nullptr) {
        restore(editor.cells, *def, cell.after, *editor.technology);
        editor.undo.note_changed(*def, {});
      }
    }
  }

  [[nodiscard]] std::string describe() const override {
    return "apply agent scratch session (" + std::to_string(cells_.size()) + " cells)";
  }

 private:
  // A created cell is deleted again only while nothing refers to it (no
  // use, window or edit frame); otherwise it stays, emptied.
  static bool removable(const editor::EditorState& editor, const db::CellDef& def) {
    return def.instances().empty() && &def != editor.edit_cell && &def != editor.edit_root &&
           &def != editor.box_root && editor.cells.check_removable(def).ok();
  }

  void create_missing(editor::EditorState& editor) const {
    for (const AppliedCell& cell : cells_) {
      if (editor.cells.find(cell.name) == nullptr) {
        static_cast<void>(editor.cells.create(cell.name, cell.after.planes.size()));
      }
    }
  }

  std::vector<AppliedCell> cells_;
};

bool copyable(const db::CellDef& def) {
  return !def.flags().internal;
}

}  // namespace

struct ScratchSession::State {
  editor::EditorState* user = nullptr;
  settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;
  std::set<std::string> baseline;  // the names copied in (or applied)

  explicit State(const ScratchSource& source) : user(source.user), project(source.project) {
    dispatcher = std::make_unique<cmd::Dispatcher>(*source.commands, *source.services, project, script);
    dispatcher->set_editor(&editor);
    dispatcher->set_typed_abbreviations(false);
    if (source.tool_files != nullptr) {
      dispatcher->set_script_files(source.tool_files);
    }
  }
  ~State() { script::close_project_interpreter(editor); }
  State(const State&) = delete;
  State& operator=(const State&) = delete;

  void copy_settings() {
    editor.technology = user->technology;
    editor.grid = user->grid;
    editor.settings = user->settings;
    editor.search_paths = user->search_paths;
    editor.path_variables = user->path_variables;
    editor.units = user->units;
    editor.snap = user->snap;
    editor.property_compat = user->property_compat;
  }

  // Every user cell, as a new definition of the same name (cell copy
  // semantics), unmodified in the scratch library.
  void copy_cells() {
    // The user session may run a command on another thread meanwhile.
    const db::DatabaseLock::Shared reading{user->database_lock};
    const undo::ScopedSuspend quiet{editor.undo};
    std::vector<const db::CellDef*> sources;
    user->cells.for_each([&](db::CellDef& def) {
      if (copyable(def)) {
        sources.push_back(&def);
      }
    });
    for (const db::CellDef* def : sources) {
      if (editor.cells.find(def->name()) == nullptr) {
        static_cast<void>(editor.cells.create(def->name(), def->plane_count()));
      }
    }
    for (const db::CellDef* def : sources) {
      db::CellDef* copy = editor.cells.find(def->name());
      restore(editor.cells, *copy, snapshot(*def), *editor.technology);
      copy->set_file_path(def->file_path());
      copy->set_timestamp(def->timestamp());
    }
    mark_all_unchanged();
    editor.undo.clear();
  }

  // After an apply: the applied cells count as unchanged, the others stay.
  void mark_unchanged(const std::vector<std::string>& names) {
    for (const std::string& name : names) {
      if (db::CellDef* def = editor.cells.find(name)) {
        def->flags().modified = false;
        baseline.insert(name);
      }
    }
  }

  void mark_all_unchanged() {
    baseline.clear();
    editor.cells.for_each([&](db::CellDef& def) {
      if (copyable(def)) {
        def.flags().modified = false;
        baseline.insert(def.name());
      }
    });
  }
};

ScratchSession::ScratchSession(std::unique_ptr<State> state) : state_(std::move(state)) {}

ScratchSession::~ScratchSession() = default;

diag::Outcome<std::unique_ptr<ScratchSession>> ScratchSession::create(ScratchSource source) {
  if (source.user == nullptr || source.commands == nullptr || source.services == nullptr) {
    return diag::make(diag::codes::kCmdInternal,
                      "a scratch session needs the user's session, its commands and its host services");
  }
  auto state = std::make_unique<State>(source);
  state->copy_settings();
  if (source.prepare) {
    source.prepare(state->editor);
  }
  if (auto frame = state->editor.windows.open_frame(nullptr); !frame) {
    return frame.error();
  }
  state->copy_cells();
  return std::unique_ptr<ScratchSession>(new ScratchSession(std::move(state)));
}

editor::EditorState& ScratchSession::editor() {
  return state_->editor;
}

cmd::Dispatcher& ScratchSession::dispatcher() {
  return *state_->dispatcher;
}

std::vector<std::string> ScratchSession::changed_cells() const {
  std::vector<std::string> out;
  if (state_ == nullptr) {
    return out;
  }
  state_->editor.cells.for_each([&](db::CellDef& def) {
    if (copyable(def) && (def.flags().modified || !state_->baseline.contains(def.name()))) {
      out.push_back(def.name());
    }
  });
  std::sort(out.begin(), out.end());
  return out;
}

diag::Outcome<std::vector<std::string>> ScratchSession::apply(const ApplyOptions& options) {
  if (state_ == nullptr) {
    return diag::make(diag::codes::kCmdInternal, "the scratch session was discarded");
  }
  std::vector<std::string> names = changed_cells();
  if (!options.cells.empty()) {
    const std::set<std::string> chosen{options.cells.begin(), options.cells.end()};
    std::erase_if(names, [&](const std::string& name) { return !chosen.contains(name); });
  }
  if (names.empty()) {
    return names;
  }
  editor::EditorState& user = *state_->user;
  const std::string provenance = safety::agent_property_value(options.client, options.session_id, options.time);
  std::vector<AppliedCell> applied;
  {
    const db::DatabaseLock::Exclusive writing{user.database_lock};
    const undo::ScopedSuspend quiet{user.undo};
    for (const std::string& name : names) {
      const db::CellDef& source = *state_->editor.cells.find(name);
      AppliedCell cell{name, std::nullopt, {}};
      if (const db::CellDef* mine = user.cells.find(name)) {
        cell.before = snapshot(*mine);
      } else {
        static_cast<void>(user.cells.create(name, source.plane_count()));
      }
      applied.push_back(std::move(cell));
    }
    for (AppliedCell& cell : applied) {
      db::CellDef& target = *user.cells.find(cell.name);
      restore(user.cells, target, snapshot(*state_->editor.cells.find(cell.name)), *user.technology);
      db::set_property(target, safety::kAgentProperty, db::PropertyValue{provenance});
      cell.after = snapshot(target);
    }
  }
  user.undo.close_step();  // whatever the user's open step holds stays its own step
  user.undo.record(std::make_unique<ApplyEvent>(std::move(applied)));
  user.undo.close_step(options.label);
  state_->mark_unchanged(names);
  return names;
}

void ScratchSession::revert() {
  if (state_ == nullptr) {
    return;
  }
  State& s = *state_;
  {
    const db::DatabaseLock::Shared reading{s.user->database_lock};
    const undo::ScopedSuspend quiet{s.editor.undo};
    for (const std::string& name : changed_cells()) {
      db::CellDef& copy = *s.editor.cells.find(name);
      const db::CellDef* mine = s.user->cells.find(name);
      restore(s.editor.cells, copy, mine != nullptr ? snapshot(*mine) : CellContent{}, *s.editor.technology);
    }
  }
  s.editor.undo.clear();
  s.mark_all_unchanged();
}

void ScratchSession::discard() {
  state_.reset();
}

}  // namespace hefesto::mcp::scratch
