// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// SealRingSessionPort: the shuttle SealRingPort onto sealring::place
// (openspec/changes/m13-tapeout-shuttle design.md D4, D7, task 11.1;
// Q-TAPEOUT-332). See the header.
//
// Owner: INTEGRATION.

#include "hefesto/tapeout/shuttle/ports/sealring_adapter.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <random>
#include <string_view>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/transform.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/sealring/place/place.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"
#include "hefesto/tapeout/shuttle/codes.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::tapeout::shuttle {

namespace sr = tapeout::sealring;

namespace {

/// `run-<16 hex digits>`: one export's ring folder name.
std::string run_name(std::random_device& random) {
  constexpr std::string_view kHex = "0123456789abcdef";
  std::string name = "run-";
  for (int i = 0; i < 4; ++i) {
    const std::uint32_t word = random();
    for (int shift = 0; shift < 16; shift += 4) {
      name += kHex[(word >> static_cast<unsigned>(shift)) & 0xFU];
    }
  }
  return name;
}

/// Removes `dir` and everything below it through `files` (best effort).
void remove_tree(platform::FileSystem& files, const std::filesystem::path& dir) {
  if (diag::Outcome<std::vector<platform::Path>> entries = files.list(dir); entries.ok()) {
    for (const platform::Path& entry : entries.value()) {
      remove_tree(files, entry);
    }
  }
  (void)files.remove(dir);
}

/// The session technology's recipe: the one named as the technology, else
/// the first.
std::optional<sr::Recipe> session_recipe(const editor::EditorState& editor) {
  if (editor.technology == nullptr) {
    return std::nullopt;
  }
  const std::vector<sr::Recipe> recipes = sr::recipes_for(*editor.technology);
  if (recipes.empty()) {
    return std::nullopt;
  }
  for (const sr::Recipe& r : recipes) {
    if (r.name == editor.technology->name()) {
      return r;
    }
  }
  return recipes.front();
}

/// Whether this build can generate the recipe's ring (Q-TAPEOUT-332): the
/// native gf180mcu ring (m13-tapeout-sealring task 7.1) needs no PDK files;
/// the sky130 and IHP rings need the PDK's libs.tech/magic.
bool generator_ready(const sr::Recipe& recipe, const tech::Technology& technology) {
  if (recipe.kind == sr::Kind::native_gf180) {
    return true;
  }
  return !sr::sky130::pdk_paths_for(technology).magic_dir.empty();
}

/// A length in internal units as a decimal µm value.
sr::Decimal microns(db::Coord units, double nm_per_unit) {
  return sr::Decimal::nanometers(std::llround(static_cast<double>(units) * nm_per_unit));
}

db::Rect united(const db::Rect& a, const db::Rect& b) {
  return db::Rect{std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::max(a.x1, b.x1), std::max(a.y1, b.y1)};
}

/// The chip area of the assembled top: its children's boundaries (each
/// one's FIXED_BBOX, else its bounding box) in the top's coordinates, so a
/// scratch top holding the design cell is sealed around the design's
/// boundary, not its painted extent.
db::Rect children_boundary(const db::CellDef& top) {
  std::optional<db::Rect> area;
  for (const auto& use : top.uses()) {
    if (use->def != nullptr) {
      const db::Rect r = db::apply(use->transform, sr::place::chip_boundary(*use->def));
      area = area ? united(*area, r) : r;
    }
  }
  return area.value_or(sr::place::chip_boundary(top));
}

void set_fixed_bbox(db::CellDef& cell, const db::Rect& r) {
  db::set_property(cell, "FIXED_BBOX",
                   db::DimensionList{{static_cast<std::int32_t>(r.x0), static_cast<std::int32_t>(r.y0),
                                      static_cast<std::int32_t>(r.x1), static_cast<std::int32_t>(r.y1)}});
}

/// One command through its handler (as sealring::place does).
diag::Status run_command(cmd::CommandContext& ctx, const std::string& name, std::vector<std::string> args) {
  const cmd::CommandSpec* spec = ctx.registry().find(name);
  if (spec == nullptr) {
    return diag::make(codes::kSealRingUnavailable, "seal ring: the " + name + " command is not available");
  }
  const cmd::CommandResult result = spec->handler(ctx, cmd::Invocation{name, std::move(args), cmd::Origin::script,
                                                                       std::nullopt});
  if (result.ok()) {
    return diag::Done{};
  }
  return diag::make(codes::kSealRingUnavailable, "seal ring: " + name + " failed");
}

db::CellUse* use_of(const db::CellDef& parent, const db::CellDef& child) {
  for (const auto& use : parent.uses()) {
    if (use->def == &child) {
      return use.get();
    }
  }
  return nullptr;
}

/// Moves every instance of `top` by `shift` (the top's own transform in
/// `<top>_sealed`).
diag::Status shift_uses(db::CellDef& top, const db::Transform& shift) {
  struct Moved {
    db::CellDef* def;
    std::string id;
    db::Transform transform;
    db::ArrayInfo array;
  };
  std::vector<Moved> moved;
  for (const auto& use : top.uses()) {
    moved.push_back(Moved{use->def, use->id, db::compose(shift, use->transform), use->array});
  }
  while (!top.uses().empty()) {
    if (auto removed = db::remove_use(*top.uses().back()); !removed) {
      return removed.error();
    }
  }
  for (const Moved& m : moved) {
    db::PlaceOptions options;
    options.id = m.id;
    options.transform = m.transform;
    options.array = m.array;
    if (auto placed = db::place(top, *m.def, options); !placed) {
      return placed.error();
    }
  }
  return diag::Done{};
}

/// `<top>_sealed` emptied and removed.
void remove_sealed(editor::EditorState& editor, db::CellDef& sealed) {
  while (!sealed.uses().empty()) {
    (void)db::remove_use(*sealed.uses().back());
  }
  if (editor.cells.check_removable(sealed).ok()) {
    (void)editor.cells.remove(sealed);
  }
}

/// The ring of `<top>_sealed` moved into `top` (header).
diag::Status move_into_top(editor::EditorState& editor, db::CellDef& top, const sr::place::WrapResult& wrap) {
  db::CellDef* sealed = editor.cells.find(wrap.sealed_cell);
  db::CellUse* chip = sealed == nullptr ? nullptr : use_of(*sealed, top);
  db::CellUse* ring = sealed == nullptr ? nullptr : db::find_use(*sealed, wrap.ring.instance);
  if (chip == nullptr || ring == nullptr || ring->def == nullptr) {
    std::string held;
    if (sealed != nullptr) {
      for (const auto& use : sealed->uses()) {
        held += " " + use->id + "=" + (use->def != nullptr ? use->def->name() : std::string{"?"});
      }
    }
    return diag::make(codes::kSealRingUnavailable, "seal ring: " + wrap.sealed_cell + " does not hold the ring " +
                                                       wrap.ring.instance + " and " + top.name() + " (holds" + held +
                                                       ")");
  }
  db::CellDef& ring_def = *ring->def;
  const db::Transform ring_at = ring->transform;
  const db::Transform shift = chip->transform;
  remove_sealed(editor, *sealed);
  if (auto shifted = shift_uses(top, shift); !shifted) {
    return shifted.error();
  }
  db::PlaceOptions options;
  options.id = "seal_ring";
  options.transform = ring_at;
  if (auto placed = db::place(top, ring_def, options); !placed) {
    return placed.error();
  }
  // The sealed top's boundary is the ring's outer edge (LEF SIZE, die area).
  set_fixed_bbox(top, db::apply(ring_at, sr::place::chip_boundary(ring_def)));
  db::update_bounding_boxes(top, *editor.technology);
  return diag::Done{};
}

}  // namespace

SealRingSessionPort::SealRingSessionPort(cmd::CommandContext& ctx, editor::EditorState& editor,
                                         std::filesystem::path ring_root)
    : ctx_(ctx), editor_(editor), ring_root_(std::move(ring_root)) {}

SealRingSessionPort::~SealRingSessionPort() {
  if (!run_dir_.empty()) {
    remove_tree(ctx_.services().files, run_dir_);
  }
}

diag::Status SealRingSessionPort::make_run_folder() {
  if (!run_dir_.empty()) {
    return diag::Done{};
  }
  platform::FileSystem& files = ctx_.services().files;
  std::random_device random;
  constexpr int kAttempts = 8;
  for (int attempt = 0; attempt < kAttempts; ++attempt) {
    const std::filesystem::path candidate = ring_root_ / run_name(random);
    diag::Outcome<bool> made = files.create_directory_new(candidate);
    if (!made.ok()) {
      return made.error();
    }
    if (made.value()) {
      run_dir_ = candidate;
      return diag::Done{};
    }
  }
  return diag::make(codes::kSealRingUnavailable,
                    "seal ring: no new ring folder could be made under " + ring_root_.string());
}

bool SealRingSessionPort::available() const {
  const auto recipe = session_recipe(editor_);
  return recipe && generator_ready(*recipe, *editor_.technology);
}

diag::Outcome<diag::Done> SealRingSessionPort::place(db::CellDef& top, const ProgramProfile& profile,
                                                     const Slot& /*slot*/) {
  const auto recipe = session_recipe(editor_);
  if (!recipe || !generator_ready(*recipe, *editor_.technology)) {
    return diag::make(codes::kSealRingUnavailable,
                      "seal ring required by " + profile.id + ": no seal-ring generator for this technology");
  }
  const double per_unit = sr::place::nm_per_unit(editor_);
  const db::Rect boundary = children_boundary(top);
  set_fixed_bbox(top, boundary);  // what seal_into seals and offsets
  // The scratch top has no file: mark it read, so seal_into's `getcell`
  // places it instead of looking for chip_top.mag on disk.
  top.flags().available = true;
  sr::RingRequest request;
  request.recipe = recipe->name;
  request.width = microns(boundary.x1 - boundary.x0, per_unit);
  request.height = microns(boundary.y1 - boundary.y0, per_unit);
  request.force = true;
  if (diag::Status folder = make_run_folder(); !folder.ok()) {
    return folder.error();
  }
  request.dir = run_dir_ / top.name();
  auto checked = sr::validate(*recipe, request);
  if (!checked) {
    return checked.error();
  }
  const std::string previous = editor_.edit_cell == nullptr ? std::string{} : editor_.edit_cell->name();
  const undo::ScopedSuspend quiet{editor_.undo};
  editor_.edit_cell = &top;
  auto wrapped = sr::place::seal_into(ctx_, editor_, *recipe, checked.value(), sr::CancelToken{});
  if (!previous.empty() && previous != top.name()) {
    (void)run_command(ctx_, "load", {previous});
  }
  editor_.edit_cell = previous.empty() ? nullptr : editor_.cells.find(previous);
  if (!wrapped) {
    return wrapped.error();
  }
  return move_into_top(editor_, top, wrapped.value());
}

}  // namespace hefesto::tapeout::shuttle
