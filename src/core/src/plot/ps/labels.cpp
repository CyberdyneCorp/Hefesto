// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cell outlines, labels and label margins of the PostScript writer
// (capability plot-output "PostScript cell outlines", "PostScript labels",
// "PostScript label margins", "Plot behaviour with magic-compat off";
// design D8). Ports of plotPSCell, plotPSLabelPosition, plotPSLabelBounds,
// plotPSLabelBox and plotPSLabel; text is escaped by escape_ps_text in both
// modes (Q-MISC-42) and the margins count the unescaped characters.
// (Magic ref: plot/plotPS.c:761-1105, database/DBcellbox.c:62-107,
// utils/match.c:47-136)
//
// Owner: PS.

#include <algorithm>
#include <limits>
#include <string>

#include "hefesto/db/array_overlap.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/plot/ps/postscript.hpp"
#include "plot/ps/writer.hpp"

namespace hefesto::plot::ps {

namespace {

// Magic's psPosition[]: GEO position -> PostScript justification code.
constexpr std::array<int, 9> kPsPosition = {5, 1, 0, 4, 12, 13, 15, 7, 3};

constexpr double kAverageCharWidth = 0.7;  // AVGCHARWIDTH
constexpr double kCharHeight = 1.4;        // CHARHEIGHT
constexpr std::size_t kIdNameSize = 100;   // plotPSCell's idName[100]
constexpr char kLockChar = '*';            // CULOCKCHAR

int trunc_float(float value) noexcept {
  if (!(value > static_cast<float>(std::numeric_limits<int>::min()))) {
    return value != value ? 0 : std::numeric_limits<int>::min();  // NaN gives 0
  }
  if (value >= static_cast<float>(std::numeric_limits<int>::max())) {
    return std::numeric_limits<int>::max();
  }
  return static_cast<int>(value);
}

int trunc_double(double value) noexcept {
  return value >= static_cast<double>(std::numeric_limits<int>::max()) ? std::numeric_limits<int>::max()
                                                                       : static_cast<int>(value);
}

int y_anchor(const db::Rect& r, db::Position pos, const db::Rect& area, int delta) {
  switch (pos) {
    case db::kNorth:
    case db::kNorthEast:
    case db::kNorthWest:
      return r.y1 - area.y0 + delta;
    case db::kSouth:
    case db::kSouthEast:
    case db::kSouthWest:
      return r.y0 - area.y0 - delta;
    default:  // center, west, east
      return (r.y1 + r.y0) / 2 - area.y0;
  }
}

int x_anchor(const db::Rect& r, db::Position pos, const db::Rect& area, int delta) {
  switch (pos) {
    case db::kWest:
    case db::kNorthWest:
    case db::kSouthWest:
      return r.x0 - area.x0 - delta;
    case db::kEast:
    case db::kNorthEast:
    case db::kSouthEast:
      return r.x1 - area.x0 + delta;
    default:  // center, north, south
      return (r.x1 + r.x0) / 2 - area.x0;
  }
}

/// DBPrintUseId(scx, name, 100, TRUE): `*` for a locked use, the id, the
/// array indices; Magic keeps at most 99 characters (with magic-compat;
/// the whole id without).
std::string instance_id(const db::CellUse& use, std::int32_t x, std::int32_t y, bool magic_compat) {
  std::string id;
  if (use.id.empty()) {
    return id;
  }
  if (use.locked) {
    id += kLockChar;
  }
  id += use.id;
  if (use.array.is_array()) {
    if (use.array.xlo == use.array.xhi) {
      id += "[" + std::to_string(y) + "]";
    } else if (use.array.ylo == use.array.yhi) {
      id += "[" + std::to_string(x) + "]";
    } else {
      id += "[" + std::to_string(y) + "," + std::to_string(x) + "]";
    }
  }
  if (magic_compat && id.size() > kIdNameSize - 1) {
    id.resize(kIdNameSize - 1);
  }
  return id;
}

// Moves `p` past the ']' closing a character class (or to the end).
void skip_class(std::string_view pattern, std::size_t& p) {
  while (p < pattern.size() && pattern[p] != ']') {
    ++p;
  }
  if (p < pattern.size()) {
    ++p;
  }
}

// Whether the class item at `p` (a character or a range `a-b`) matches `c`;
// `p` is left on the item's last character, or at the end of the pattern
// for a range with no upper bound (Magic then fails the match).
bool item_matches(std::string_view pattern, std::size_t& p, char c) {
  if (pattern[p] == c) {
    return true;
  }
  if (p + 1 >= pattern.size() || pattern[p + 1] != '-') {
    return false;
  }
  if (p + 2 >= pattern.size()) {
    p = pattern.size();
    return false;
  }
  const char lo = pattern[p];
  const char hi = pattern[p + 2];
  p += 2;
  return (lo <= c && hi >= c) || (lo >= c && hi <= c);
}

// One step of Magic's Match on a character class `[...]`: whether `c`
// matches the class starting after '[' at `p`; `p` is left after the ']'
// (or at the end). False when the class is unterminated.
bool class_matches(std::string_view pattern, std::size_t& p, char c) {
  for (; p < pattern.size() && pattern[p] != ']'; ++p) {
    if (item_matches(pattern, p, c)) {
      skip_class(pattern, p);
      return true;
    }
  }
  return false;
}

// Whether pattern[p] matches font[s] (one non-star step); advances p.
bool step_matches(std::string_view pattern, std::size_t& p, char c) {
  if (pattern[p] == '?') {
    ++p;
    return true;
  }
  if (pattern[p] == '[') {
    ++p;
    return class_matches(pattern, p, c);
  }
  if (pattern[p] == '\\') {
    ++p;
    if (p >= pattern.size()) {
      return false;
    }
  }
  return pattern[p++] == c;
}

}  // namespace

int label_delta(int router_width) noexcept { return std::max(router_width / 8, 1); }

LabelAnchor label_anchor(const db::Rect& root_rect, db::Position justification, const db::Rect& area, int delta) {
  const db::Position pos = justification >= 0 && justification <= db::kNorthWest ? justification : db::kCenter;
  return LabelAnchor{x_anchor(root_rect, pos, area, delta), y_anchor(root_rect, pos, area, delta),
                     kPsPosition[static_cast<std::size_t>(pos)]};
}

void label_overhang(const LabelAnchor& anchor, std::size_t text_length, const db::Rect& area, float scale,
                    int delta, int label_size, bool magic_compat, Margins& margins) {
  const int psdelta = trunc_float(static_cast<float>(delta) / scale);
  // Magic subtracts the absolute area corners from the relative anchor
  // (Q-MISC-43, compat ON); OFF uses the area's own width and height.
  const std::int64_t right = magic_compat ? area.x1 : area.x1 - area.x0;
  const std::int64_t top = magic_compat ? area.y1 : area.y1 - area.y0;
  const std::int64_t left = magic_compat ? area.x0 : 0;
  const std::int64_t bottom = magic_compat ? area.y0 : 0;
  std::int64_t urx = trunc_float(static_cast<float>(anchor.x - right) / scale);
  std::int64_t ury = trunc_float(static_cast<float>(anchor.y - top) / scale);
  std::int64_t llx = trunc_float(static_cast<float>(left - anchor.x) / scale);
  std::int64_t lly = trunc_float(static_cast<float>(bottom - anchor.y) / scale);
  const std::int64_t tw = static_cast<std::int64_t>(text_length) *
                          trunc_double(static_cast<double>(static_cast<float>(label_size)) * kAverageCharWidth);
  const std::int64_t th = trunc_double(static_cast<double>(static_cast<float>(label_size)) * kCharHeight);
  switch (anchor.code) {
    case 0: ury += th + psdelta; urx += tw + psdelta; break;
    case 4: ury += th / 2; lly += th / 2; urx += tw + psdelta; break;
    case 12: lly += th + psdelta; urx += tw + psdelta; break;
    case 13: lly += th + psdelta; urx += tw / 2; llx += tw / 2; break;
    case 15: lly += th + psdelta; llx += tw + psdelta; break;
    case 7: ury += th / 2; lly += th / 2; llx += tw + psdelta; break;
    case 3: ury += th + psdelta; llx += tw + psdelta; break;
    case 1: ury += th + psdelta; urx += tw / 2; llx += tw / 2; break;
    default: ury += th / 2; lly += th / 2; urx += tw / 2; llx += tw / 2; break;  // 5
  }
  margins.px = std::max(margins.px, urx);
  margins.py = std::max(margins.py, ury);
  margins.nx = std::max(margins.nx, llx);
  margins.ny = std::max(margins.ny, lly);
}

bool fonts_match(std::string_view pattern, std::string_view font, bool magic_compat) {
  if (!magic_compat) {
    return pattern == font;
  }
  // Magic's recursive Match, with the usual last-star backtracking (same
  // result, no exponential search on a crafted name).
  std::size_t p = 0;
  std::size_t s = 0;
  std::size_t star = std::string_view::npos;
  std::size_t star_s = 0;
  while (s < font.size()) {
    std::size_t next = p;
    if (p < pattern.size() && pattern[p] == '*') {
      star = ++p;
      star_s = s;
      continue;
    }
    if (p < pattern.size() && step_matches(pattern, next, font[s])) {
      p = next;
      ++s;
      continue;
    }
    if (star == std::string_view::npos) {
      return false;
    }
    p = star;
    s = ++star_s;
  }
  while (p < pattern.size() && pattern[p] == '*') {
    ++p;
  }
  return p == pattern.size();
}

void for_each_label(const Region& region, bool magic_compat, const std::function<void(const db::Label&)>& visit) {
  if (region.root == nullptr) {
    return;
  }
  const tech::TypeMask types = region.layers | tech::TypeMask::of(tech::kSpace);
  connect::search_tree_labels(*region.root, region.area, types, region.expanded, magic_compat,
                              [&](const connect::TreeLabel& found) {
                                visit(connect::transform_label(*found.label, found.to_root, magic_compat));
                                return true;
                              });
}

void Writer::cell_outlines() {
  if (region_.root == nullptr) {
    return;
  }
  connect::search_tree_cells(*region_.root, bbox_, region_.expanded, magic_compat_, [&](const connect::TreeCell& c) {
    const db::CellUse& use = *c.use;
    const db::Rect local = connect::to_local(c.parent_to_root, bbox_);
    const db::ElementRange r = db::array_overlap(use, local);
    for (std::int32_t y = r.ylo; y <= r.yhi; ++y) {
      for (std::int32_t x = r.xlo; x <= r.xhi; ++x) {
        // DBCellSrArea visits every element of DBArrayOverlap's range.
        cell_outline(use, x, y, db::compose(c.parent_to_root, db::element_transform(use, x, y)));
      }
    }
    return true;
  });
  flush_rect(kPsBorder);
  flush_line();
}

void Writer::cell_outline(const db::CellUse& use, std::int32_t x, std::int32_t y, const db::Transform& to_root) {
  const db::Rect root = db::apply(to_root, use.def->bbox());
  set_width(LineWidth::thick);
  emit_outline_rect(root, 0);
  if (!params_.show_cell_names) {
    return;
  }
  const std::int64_t w = std::int64_t{bbox_.x1} - bbox_.x0;
  const std::int64_t h = std::int64_t{bbox_.y1} - bbox_.y0;
  const std::int64_t cx = (std::int64_t{root.x1} + root.x0 - 2 * std::int64_t{bbox_.x0}) / 2;
  const std::int64_t ny = (2 * std::int64_t{root.y1} + root.y0 - 3 * std::int64_t{bbox_.y0}) / 3;
  const std::int64_t iy = (std::int64_t{root.y1} + 2 * std::int64_t{root.y0} - 3 * std::int64_t{bbox_.y0}) / 3;
  if (cx >= 0 && ny >= 0 && cx <= w && ny <= h) {
    out_ << "f2 (" << escape_ps_text(use.def->name()) << ") 5 " << cx << ' ' << ny << " lb\n";
  }
  if (cx >= 0 && iy >= 0 && cx <= w && iy <= h) {
    out_ << "f3 (" << escape_ps_text(instance_id(use, x, y, magic_compat_)) << ") 5 " << cx << ' ' << iy
         << " lb\n";
  }
}

void Writer::labels() {
  for_each_label(region_, magic_compat_, [this](const db::Label& l) { label_marker(l.rect); });
  flush_rect(kPsBorder);
  flush_line();
  reset();
  out_ << "grestore\n";
  out_ << "f1 0 setgray\n";
  for_each_label(region_, magic_compat_, [this](const db::Label& l) { label_text(l); });
}

void Writer::label_marker(const db::Rect& r) {
  set_width(LineWidth::medium);
  if (r.x0 == r.x1 && r.y0 == r.y1) {  // point label: a cross
    out_ << delta_ << ' ' << r.x0 - bbox_.x0 << ' ' << r.y0 - bbox_.y0 << " pl\n";
  } else if (r.x0 == r.x1 || r.y0 == r.y1) {  // line label
    line(db::Point{r.x0, r.y0}, db::Point{r.x1, r.y1});
  } else {
    emit_outline_rect(r, 0);
  }
}

void Writer::label_text(const db::Label& label) {
  const LabelAnchor a = label_anchor(label.rect, label.justification, bbox_, delta_);
  const std::int64_t w = std::int64_t{bbox_.x1} - bbox_.x0;
  const std::int64_t h = std::int64_t{bbox_.y1} - bbox_.y0;
  if (a.x >= -delta_ && a.y >= -delta_ && a.x <= w + delta_ && a.y <= h + delta_) {
    out_ << '(' << escape_ps_text(label.text) << ") " << a.code << ' ' << a.x << ' ' << a.y << " lb\n";
  }
}

}  // namespace hefesto::plot::ps
