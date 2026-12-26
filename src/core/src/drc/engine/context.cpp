// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The engine's check context, kernel seam and hierarchy search primitives.
// Ported from Magic 8.3.694 database/DBcellsrch.c (DBCellSrArea,
// dbCellSrFunc, DBArraySr, DBSrCellPlaneArea) and database/DBcellbox.c
// (DBComputeArrayArea; DBArrayOverlap is db::array_overlap); the engine-generated rules follow
// drc/DRCsubcell.c and drc/DRCarray.c (drcSubcellCookie, drcInSubCookie,
// drcArrayCookie, drcOffGridCookie). Magic is (c) the Regents of the
// University of California, distributed under its permissive license
// (THIRD_PARTY_NOTICES.md).
//
// Owner: ENGINE (openspec/changes/m3-drc/design.md D2).

#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>

#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/use_index.hpp"
#include "hefesto/drc/rules/details.hpp"
#include "hefesto/drc/engine/kernel_hook.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "internal.hpp"

namespace hefesto::drc {

namespace {

std::atomic<KernelFunction> g_kernel{nullptr};

}  // namespace

ScopedKernel::ScopedKernel(KernelFunction kernel) noexcept : previous_(g_kernel.exchange(kernel)) {}

ScopedKernel::~ScopedKernel() {
  g_kernel.store(previous_);
}

std::int32_t current_halo(const editor::EditorState& editor) {
  const std::int32_t style = editor.drc.rules->halo().value;
  return editor.drc.halo_override ? std::min(*editor.drc.halo_override, style) : style;
}

std::int32_t current_step_size(const editor::EditorState& editor) {
  const std::int32_t step = editor.drc.step_size.value_or(editor.drc.rules->step_size());
  // `drc *stepsize` never stores a value <= 0 (Q-DRC-24), and a grid rescale
  // or the default step of a style without rules never computes one
  // (Q-DRC-25): the checker divides by the step size.
  assert(step > 0);
  return step;
}

namespace detail {

KernelFn kernel() noexcept {
  const KernelFunction installed = g_kernel.load();
  return installed != nullptr ? installed : &basic_check;
}

const Rule& engine_rule(WhyIndex why) noexcept {
  static const auto rules = [] {
    std::array<Rule, why::kFirstUser> out{};
    for (WhyIndex w = 0; w < why::kFirstUser; ++w) {
      out[w].why = w;
    }
    return out;
  }();
  return rules[why < rules.size() ? why : 0];
}

Context::Context(const editor::EditorState& editor, ErrorSink& error_sink, const CancelToken& cancel)
    : technology(editor.technology),
      rules(editor.drc.rules),
      halo(current_halo(editor)),
      step(current_step_size(editor)),
      sink(error_sink),
      yank("__DRC__yank", editor.technology->plane_count()) {
  yank.flags().internal = true;
  yank.flags().available = true;
  input.technology = technology.get();
  input.rules = rules.get();
  input.cif = &editor.drc.cif;
  input.euclidean = editor.drc.euclidean;
  input.compat = editor.drc.compat_settings();
  input.cancel = cancel;
  if (const StyleDetails* details = rules->details(); details != nullptr && !details->mask_layer_rules.empty()) {
    generation = std::make_unique<mask::GenerationContext>();
    input.generation = generation.get();
    mask_rules = std::make_unique<MaskRuleCache>();
    input.mask_rules = mask_rules.get();
  }
  if (sink.statistics() == nullptr) {
    sink.set_statistics(&own_stats);
  }
  stats = sink.statistics();
}

Context::~Context() {
  if (sink.statistics() == &own_stats) {
    sink.set_statistics(nullptr);
  }
}

bool Context::cancel_requested() {
  cancelled = cancelled || input.cancel.requested();
  return cancelled;
}

bool Context::basic(const db::CellDef& cell, const db::Rect& check_area, const db::Rect& clip_area) {
  if (cancelled) {
    return false;
  }
  CheckInput in = input;
  in.cell = &cell;
  if (kernel()(in, check_area, clip_area, sink) == CheckOutcome::cancelled) {
    cancelled = true;
  }
  return !cancelled;
}

void Context::clear_yank() {
  const std::size_t planes = yank.plane_count();
  yank.set_plane_count(0);
  yank.set_plane_count(planes);
  yank.properties().clear();
}

// --- Hierarchy search -------------------------------------------------------

namespace {

/// `v + by` held to the plane's coordinate range (both are 32-bit).
db::Coord moved(db::Coord v, db::Coord by) noexcept {
  return static_cast<db::Coord>(std::clamp<std::int64_t>(std::int64_t{v} + by, db::kMinusInfinity, db::kInfinity));
}

}  // namespace

// The element offset and the moved corners are held to +-kInfinity: a file's
// array step times its index range need not fit 32 bits (fuzz_oasis_reader,
// security.md M5-S12). Inside the plane the result is DBComputeArrayArea's.
db::Rect array_area(const db::Rect& area, const db::CellUse& use, std::int32_t x, std::int32_t y) {
  const db::Point d = db::element_offset(use.array, x, y);
  return db::Rect{moved(area.x0, d.x), moved(area.y0, d.y), moved(area.x1, d.x), moved(area.y1, d.y)};
}

std::vector<const db::CellUse*> uses_overlapping(const db::CellDef& def, const db::Rect& area) {
  // DBTreeSrCells / DBCellSrArea: a BPE_OVERLAP search of the use index,
  // which may bin the cell's uses as Magic's bplane does.
  std::vector<const db::CellUse*> out;
  (void)db::uses_overlapping(def, area, [&](db::CellUse& u) {
    if (u.def != nullptr) {
      out.push_back(&u);
    }
    return true;
  });
  return out;
}

namespace {

// dbCellSrFunc for one use; false when the search must stop.
bool search_use(const db::CellUse& use, const db::Rect& area,
                const std::function<Visit(const Element&, const db::Rect&)>& visit) {
  const IndexRange r = array_overlap(use, area);
  for (std::int32_t y = r.ylo; y <= r.yhi; ++y) {
    for (std::int32_t x = r.xlo; x <= r.xhi; ++x) {
      const db::Transform t = db::element_transform(use, x, y);
      const Visit v = visit(Element{&use, x, y, t}, db::apply(db::invert(t), area));
      if (v == Visit::stop) {
        return false;
      }
      if (v == Visit::skip_array) {
        return true;
      }
    }
  }
  return true;
}

}  // namespace

bool search_elements(const db::CellDef& def, const db::Rect& area,
                     const std::function<Visit(const Element&, const db::Rect&)>& visit) {
  for (const db::CellUse* u : uses_overlapping(def, area)) {
    if (!search_use(*u, area, visit)) {
      return false;
    }
  }
  return true;
}

void array_elements(const db::CellUse& use, const db::Rect& area, const std::function<void(const Element&)>& visit) {
  const IndexRange r = array_overlap(use, area);
  for (std::int32_t y = r.ylo; y <= r.yhi; ++y) {
    for (std::int32_t x = r.xlo; x <= r.xhi; ++x) {
      visit(Element{&use, x, y, db::element_transform(use, x, y)});
    }
  }
}

}  // namespace detail

}  // namespace hefesto::drc
