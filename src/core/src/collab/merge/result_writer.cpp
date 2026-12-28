// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The merge result as a cell file (capability hefesto-collaboration-and-diff
// "Git-friendly workflow", merge helper, result; Q-COLLAB-12, -13;
// openspec/changes/m10-diff-collab design D7 step 5). The merged snapshot is
// printed in the reader's grammar on the common grid (`magscale` of that
// grid), read into a scratch session of the technology on a memory file
// system, and written back by Hefesto's cell writer with magic-compat ON.
// The writer chooses the paint decomposition, the section order and the
// scale (its own reducer), so a section that neither side changed comes
// out as Magic or Hefesto wrote it.
//
// Owner: MERGE.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "hefesto/cell/mag_io.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/display/font.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tech/technology.hpp"
#include "merge_detail.hpp"

namespace hefesto::collab::merge_detail {

namespace {

std::string ints(const std::int64_t* v, std::size_t n) {
  std::string out;
  for (std::size_t i = 0; i < n; ++i) {
    out += (i == 0 ? "" : " ") + std::to_string(v[i]);
  }
  return out;
}

std::string box_text(const Box& b) {
  const std::int64_t v[4] = {b.l, b.b, b.r, b.t};
  return ints(v, 4);
}

std::string corner_word(Corner c) {
  return std::string{corner_name(c)};
}

void append_paint(const Snapshot& s, std::string& out) {
  for (const auto& [type, paint] : s.paint) {
    if (paint.rects.empty() && paint.tris.empty()) {
      continue;
    }
    out += "<< " + type + " >>\n";
    for (const Box& b : paint.rects) {
      out += "rect " + box_text(b) + "\n";
    }
    for (const Tri& t : paint.tris) {
      out += "tri " + box_text(t.box) + " " + corner_word(t.corner) + "\n";
    }
  }
}

template <typename Map, typename Text>
void append_section(const char* name, const Map& records, const Text& text, std::string& out) {
  if (records.empty()) {
    return;
  }
  out += std::string{"<< "} + name + " >>\n";
  for (const auto& [key, record] : records) {
    out += text(key, record) + "\n";
  }
}

// The scratch session knows the fonts the labels name, so that `flabel`
// records survive whatever fonts are installed: the writer needs only the
// name (a font Magic has not loaded would read as the default font).
void register_label_fonts(const Snapshot& s, display::FontRegistry& fonts) {
  for (const LabelRec& l : s.labels) {
    if (!l.font.empty() && fonts.find(l.font) == -2) {
      auto font = std::make_shared<display::OutlineFont>();
      font->name = l.font;
      fonts.fonts.push_back(std::move(font));
    }
  }
}

// `property compat` (Q-CELL-7): Magic writes every property as `string`
// unless the session turned it off, in which case the records keep their
// types. A side with a typed record was written with it off.
bool all_string_properties(const Snapshot& s) {
  for (const auto& [key, property] : s.properties) {
    if (property.type != "string") {
      return false;
    }
  }
  return true;
}

}  // namespace

std::string use_text(const UseRec& use) {
  std::string out = "use " + use.child;
  if (!use.id.empty() || use.locked) {
    out += " " + std::string{use.locked ? "*" : ""} + use.id;
  }
  if (!use.path.empty()) {
    out += " " + use.path;
  }
  out += "\n";
  if (use.has_array) {
    out += "array " + ints(use.array.data(), 6) + "\n";
  }
  if (use.timestamp != 0) {
    out += "timestamp " + std::to_string(use.timestamp) + "\n";
  }
  out += "transform " + ints(use.transform.data(), 6) + "\n";
  out += "box " + box_text(use.box);
  return out;
}

std::string label_text(const LabelRec& l) {
  const bool font = !l.font.empty();
  std::string out = std::string{font ? "flabel " : "rlabel "} + l.type + (l.sticky ? " s " : " ");
  out += ints(l.rect.data(), 4) + " " + std::to_string(l.position);
  if (font) {
    out += " " + l.font + " " + std::to_string(l.size) + " " + std::to_string(l.rotation) + " " +
           std::to_string(l.offset_x) + " " + std::to_string(l.offset_y);
  }
  out += " " + l.text;
  if (l.is_port) {
    out += "\nport " + std::to_string(l.port_index) + " " + l.port_attrs;
  }
  return out;
}

std::string property_text(const std::string& key, const PropertyRec& p) {
  if (!p.scaled) {
    return p.type + " " + key + " " + p.value;
  }
  return p.type + " " + key + " " + ints(p.numbers.data(), p.numbers.size());
}

std::string element_text(const std::string& name, const ElementRec& e) {
  std::string out = e.kind + " " + name + " " + e.styles + " " + ints(e.coords.data(), e.coords.size());
  return e.rest.empty() ? out : out + " " + e.rest;
}

std::string snapshot_text(const Snapshot& s) {
  std::string out = "magic\n";
  if (!s.tech.empty()) {
    out += "tech " + s.tech + "\n";
  }
  if (s.grid.num != 1 || s.grid.den != 1) {
    out += "magscale " + std::to_string(s.grid.num) + " " + std::to_string(s.grid.den) + "\n";
  }
  out += "timestamp " + std::to_string(s.timestamp) + "\n";
  append_paint(s, out);
  for (const UseRec& use : s.uses) {
    out += use_text(use) + "\n";
  }
  if (!s.labels.empty()) {
    out += "<< labels >>\n";
    for (const LabelRec& l : s.labels) {
      out += label_text(l) + "\n";
    }
  }
  append_section("elements", s.elements, element_text, out);
  append_section("properties", s.properties, property_text, out);
  return out + "<< end >>\n";
}

diag::Outcome<std::string> write_result(const Snapshot& snapshot, const tech::Technology& tech) {
  editor::EditorState scratch;
  register_label_fonts(snapshot, scratch.fonts);
  platform::MemoryFileSystem fs;
  platform::FixedClock clock;
  diag::CollectingSink sink;
  tech::GridScale grid{};
  cell::CellIoContext ctx{fs,
                          clock,
                          scratch.cells,
                          &tech,
                          grid,
                          scratch.search_paths,
                          scratch.path_variables,
                          sink,
                          scratch.cell_session.file_host(),
                          scratch.cell_session.stamps,
                          nullptr,
                          &scratch.fonts,
                          true,
                          all_string_properties(snapshot),
                          nullptr,
                          {},
                          {},
                          {}};
  // The scratch library holds only the cell being read, which is empty
  // while its header is read: a finer grid needs no other rescaling.
  ctx.rescale_database = [](std::int64_t, std::int64_t) { return true; };
  auto def = scratch.cells.create(snapshot.cell.empty() ? "merged" : snapshot.cell, tech.plane_count());
  if (!def.ok()) {
    return def.error();
  }
  const std::string text = snapshot_text(snapshot);
  if (!cell::read_mag(ctx, *def.value(), text, cell::ReadOptions{.verbosity = cell::ReadOptions::Verbosity::none})
           .ok()) {
    return diag::make(codes::kMergeWrite,
                      "The merged cell " + snapshot.cell + " cannot be built in technology " + tech.name());
  }
  return cell::write_mag(ctx, *def.value());
}

}  // namespace hefesto::collab::merge_detail
