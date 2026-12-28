// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plow::EdgeQueue (capability plow, "Edge queue ordering and merging").
// The paint-edge insertion follows plowQueueAdd step by step (its "hairy"
// loop, its clip-below, clip-above, absorb and merge-down steps), with
// std::list iterators for Magic's eprev/ep pointers: inserting before `ep`
// is "eprev->e_next = enew; enew->e_next = ep".
//
// Ported from Magic VLSI 8.3.694 plow/PlowQueue.c:154-588, Copyright (C)
// 1985, 1990 Regents of the University of California (see
// THIRD_PARTY_NOTICES.md).
//
// Owner: PLANE (openspec/changes/m12-plowing design D3).

#include "hefesto/plow/queue/edge_queue.hpp"

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace hefesto::plow {

namespace {

bool same_type(const Edge& a, const Edge& b) noexcept {
  return a.ltype == b.ltype && a.rtype == b.rtype;
}

/// One plowQueueAdd of a paint edge into a non-empty bin. `prev` is Magic's
/// eprev (bin.end() for none), `ep` its ep, [bot, top) the unprocessed part
/// of the added edge (addRect).
class PaintInsert {
 public:
  PaintInsert(std::list<Edge>& bin, const Edge& add, std::size_t& count)
      : bin_(bin), add_(add), count_(count), ep_(bin.begin()), prev_(bin.end()), bot_(add.ybot), top_(add.ytop) {}

  void run() {
    // Skip all edges strictly below the added one.
    while (ep_ != bin_.end() && ep_->ytop < add_.ybot) {
      advance();
    }
    for (; ep_ != bin_.end() && ep_->ybot < top_; advance()) {
      if (bot_ >= top_) {
        merge_final();
        return;
      }
      if (same_type(*ep_, add_)) {
        overlap_step();
      }
    }
    insert_rest();
    merge_final();
  }

 private:
  using It = std::list<Edge>::iterator;

  [[nodiscard]] bool has_prev() const noexcept { return prev_ != bin_.end(); }

  void advance() {
    prev_ = ep_;
    ++ep_;
  }

  It insert_before_ep(const Edge& e) {
    ++count_;
    return bin_.insert(ep_, e);
  }

  // One iteration of the loop for an edge `ep` of the same types that
  // overlaps or touches the top of [bot, top).
  void overlap_step() {
    if (ep_->newx == add_.newx) {  // absorb into ep
      ep_->ybot = std::min(ep_->ybot, bot_);
      merge_down();
      return;
    }
    if (bot_ < ep_->ybot) {
      clip_below_ep();
    } else if (ep_->ybot < bot_) {
      if (ep_->ytop == bot_) {  // they only touch
        merge_down();
        return;
      }
      clip_ep_below();
    }
    clip_ep_above();
    ep_->newx = std::max(ep_->newx, add_.newx);
    merge_down();
  }

  // The part of addRect below ep: merged into eprev or a new edge.
  void clip_below_ep() {
    if (has_prev() && same_type(add_, *prev_) && prev_->newx == add_.newx && prev_->ytop == bot_) {
      prev_->ytop = ep_->ybot;
    } else {
      Edge e = *ep_;
      e.ybot = bot_;
      e.ytop = ep_->ybot;
      e.newx = add_.newx;
      prev_ = insert_before_ep(e);
    }
    bot_ = ep_->ybot;
  }

  // The part of ep below addRect becomes eprev.
  void clip_ep_below() {
    Edge e = *ep_;
    e.ytop = bot_;
    ep_->ybot = bot_;
    prev_ = insert_before_ep(e);
  }

  // The part of ep above addRect follows ep.
  void clip_ep_above() {
    if (ep_->ytop <= top_) {
      return;
    }
    Edge e = *ep_;
    e.ybot = top_;
    ep_->ytop = top_;
    bin_.insert(std::next(ep_), e);
    ++count_;
  }

  // mergeDown: ep joins eprev when they touch with the same types and
  // final position; ep then stands for eprev.
  void merge_down() {
    bot_ = ep_->ytop;
    if (has_prev() && same_type(*ep_, *prev_) && prev_->newx == ep_->newx && prev_->ytop == ep_->ybot) {
      prev_->ytop = ep_->ytop;
      bin_.erase(ep_);
      --count_;
      ep_ = prev_;
    }
  }

  // What is left of addRect: merged into eprev or a new edge before ep.
  void insert_rest() {
    if (bot_ >= top_) {
      return;
    }
    if (has_prev() && same_type(*prev_, add_) && prev_->newx == add_.newx && prev_->ytop == bot_) {
      prev_->ytop = top_;
      return;
    }
    Edge e = add_;
    e.ybot = bot_;
    prev_ = insert_before_ep(e);
  }

  // mergeFinal: ep (above or touching eprev) joins eprev when it can.
  void merge_final() {
    if (ep_ == bin_.end() || !has_prev()) {
      return;
    }
    if (same_type(*ep_, *prev_) && ep_->newx == prev_->newx && ep_->ybot == prev_->ytop) {
      prev_->ytop = ep_->ytop;
      bin_.erase(ep_);
      --count_;
    }
  }

  std::list<Edge>& bin_;
  const Edge& add_;
  std::size_t& count_;
  It ep_;
  It prev_;
  db::Coord bot_;
  db::Coord top_;
};

}  // namespace

bool EdgeQueue::add(Edge edge) {
  bool clamped = false;
  // Clamp to the plow distance, in 64 bits so a crafted distance cannot
  // overflow (Q-LEGACY-56, both modes).
  const std::int64_t limit = std::int64_t{edge.x} + distance_;
  if (edge.newx > limit) {
    edge.newx = static_cast<db::Coord>(limit);
    ++too_far_;
    clamped = true;
  }
  Bin& bin = planes_[edge.plane][edge.x];
  if (bin.empty()) {
    bin.push_front(edge);
    ++count_;
  } else if (edge.plane == kCellPlane) {
    add_cell(bin, edge);
  } else {
    add_paint(bin, edge);
  }
  return clamped;
}

void EdgeQueue::add_cell(Bin& bin, const Edge& edge) {
  for (Edge& e : bin) {
    if (e.use == edge.use) {
      e.newx = std::max(e.newx, edge.newx);
      return;
    }
  }
  bin.push_front(edge);
  ++count_;
}

void EdgeQueue::add_paint(Bin& bin, const Edge& edge) {
  PaintInsert{bin, edge, count_}.run();
}

std::optional<Edge> EdgeQueue::pop(bool leftmost) {
  Plane* best = nullptr;
  Plane::iterator best_bin;
  for (auto& [plane, bins] : planes_) {
    if (bins.empty()) {
      continue;
    }
    const auto candidate = leftmost ? bins.begin() : std::prev(bins.end());
    const bool better = best == nullptr || (leftmost ? candidate->first < best_bin->first
                                                     : candidate->first > best_bin->first);
    if (better) {
      best = &bins;
      best_bin = candidate;
    }
  }
  if (best == nullptr) {
    return std::nullopt;
  }
  Edge edge = best_bin->second.front();
  best_bin->second.pop_front();
  if (best_bin->second.empty()) {
    best->erase(best_bin);
  }
  --count_;
  return edge;
}

std::optional<Edge> EdgeQueue::pop_leftmost() {
  return pop(true);
}

std::optional<Edge> EdgeQueue::pop_rightmost() {
  return pop(false);
}

std::vector<Edge> EdgeQueue::bin(tech::PlaneId plane, db::Coord x) const {
  const auto p = planes_.find(plane);
  if (p == planes_.end()) {
    return {};
  }
  const auto b = p->second.find(x);
  return b == p->second.end() ? std::vector<Edge>{} : std::vector<Edge>{b->second.begin(), b->second.end()};
}

}  // namespace hefesto::plow
