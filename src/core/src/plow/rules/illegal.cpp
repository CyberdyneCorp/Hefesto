// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The illegal edge rules 15 and 16 (capability plow, "Illegal edge
// rules"; m12-plowing tasks.md 7.3): as the LHS slides right over the top
// (bottom) of the RHS material, it must not come to touch a type it may
// not be adjacent to; the first such type found along the outline is
// pushed ahead of the LHS, up to the spacing the LHS needs from it.
//
// Ported from Magic VLSI 8.3.694 plow/PlowRules2.c:446-674 (prIllegalTop,
// prIllegalBot, plowCoverTopProc, plowCoverBotProc, plowIllegalTopProc,
// plowIllegalBotProc), Copyright (C) 1985, 1990 Regents of the University
// of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: ENGINE (openspec/changes/m12-plowing design D3).

#include <algorithm>
#include <optional>

#include "hefesto/plow/rules/rules.hpp"
#include "hefesto/plow/rules/search.hpp"
#include "plow/rules/rules_util.hpp"

namespace hefesto::plow {

namespace {

constexpr HeadingMask kCoverHeadings =
    heading_bit(Heading::west) | heading_bit(Heading::north) | heading_bit(Heading::south);

/// One side of the illegal edge rule: ar_slivtype (the bad type),
/// ar_mustmove and ar_clip.
class IllegalEdges {
 public:
  IllegalEdges(RuleContext& ctx, const Edge& edge, bool top)
      : ctx_(ctx), e_(edge), top_(top), t_(ctx.planes.plane(edge.plane)), clip_{edge.newx, 0} {}

  void run() {
    const tech::TypeMask rhs = tech::TypeMask::of(e_.rtype);
    const Heading heading = top_ ? Heading::north : Heading::south;
    trace_outline(ctx_.planes, e_.plane, db::Point{e_.x, end_y()}, top_ ? ~rhs : rhs, heading, kAllHeadings,
                  [this](const OutlineSegment& s) { return find_bad(s); });
    if (!bad_) {
      return;
    }
    const tech::TypeMask bad = tech::TypeMask::of(*bad_);
    trace_outline(ctx_.planes, e_.plane, db::Point{must_move_, end_y()}, top_ ? ~bad : bad, heading,
                  kCoverHeadings, [this](const OutlineSegment& s) { return cover(s); });
  }

 private:
  [[nodiscard]] db::Coord end_y() const noexcept { return top_ ? e_.ytop : e_.ybot; }
  /// The material lying on the RHS's top (inside) or bottom (outside).
  [[nodiscard]] StitchTile neighbour(const OutlineSegment& s) const noexcept { return top_ ? s.inside : s.outside; }

  /// plowIllegalTopProc / plowIllegalBotProc.
  bool find_bad(const OutlineSegment& s) {
    if (s.current != Heading::east || s.rect.x0 >= clip_.x) {
      return true;
    }
    const StitchTile tile = neighbour(s);
    const tech::TileType b = t_.type(tile);
    if (!illegal_pair(ctx_.drc, e_.ltype, b) || t_.left(tile) < e_.x) {
      return false;  // legal, or the violation already existed
    }
    bad_ = b;
    must_move_ = s.rect.x0;
    const db::Coord width = spacing_to(b, left_type(s, tile));
    clip_.y = top_ ? plus(e_.ytop, width) : plus(e_.ybot, -Wide{width});
    return true;
  }

  /// The type left of the bad material at the segment.
  [[nodiscard]] tech::TileType left_type(const OutlineSegment& s, StitchTile tile) const noexcept {
    StitchTile tp = t_.bl(tile);
    if (!top_) {
      while (tp && t_.top(tp) < s.rect.y0) {
        tp = t_.rt(tp);
      }
    }
    return t_.type(tp);
  }

  /// The largest distance of S[l][left] whose ok-types exclude `b`, at
  /// least 1.
  [[nodiscard]] db::Coord spacing_to(tech::TileType b, tech::TileType left) const noexcept {
    db::Coord width = 1;
    for (const PlowRule& rule : ctx_.tables.spacing(e_.ltype, left)) {
      if (!rule.oktypes.test(b)) {
        width = std::max(width, rule.dist);
      }
    }
    return width;
  }

  /// plowCoverTopProc / plowCoverBotProc.
  bool cover(const OutlineSegment& s) {
    if (s.current != (top_ ? Heading::north : Heading::south) || s.rect.x0 >= clip_.x) {
      return true;
    }
    db::Rect piece = s.rect;
    bool last = false;
    if (top_ && piece.y1 >= clip_.y) {
      piece.y1 = clip_.y;
      last = true;
    } else if (!top_ && piece.y0 <= clip_.y) {
      piece.y0 = clip_.y;
      last = true;
    }
    const StitchTile right = top_ ? s.outside : s.inside;
    const StitchTile left = top_ ? s.inside : s.outside;
    if (piece.y1 > piece.y0 && t_.trail(right) < e_.newx) {
      ctx_.propagate(rule_edge(piece, e_.newx, e_.plane, t_.type(left), t_.type(right)));
    }
    return last;
  }

  RuleContext& ctx_;
  const Edge& e_;
  bool top_;
  PlaneTiles t_;
  db::Point clip_;
  std::optional<tech::TileType> bad_;
  db::Coord must_move_ = 0;
};

}  // namespace

void illegal_top(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> /*rules*/) {
  IllegalEdges(ctx, edge, true).run();
}

void illegal_bottom(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> /*rules*/) {
  IllegalEdges(ctx, edge, false).run();
}

}  // namespace hefesto::plow
