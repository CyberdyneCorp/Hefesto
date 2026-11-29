// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Port of utils/heap.c (see heap.hpp).
//
// Owner: MZ.

#include "route/maze/heap.hpp"

#include <utility>

namespace hefesto::route::maze::detail {

// heapify: sift `root` down; ties keep the left child and stop the sift.
void MagicHeap::sift_down(std::size_t root) {
  const std::size_t used = size();
  while (true) {
    std::size_t x = 2 * root;
    if (x > used) {
      return;
    }
    if (x + 1 <= used && better(list_[x + 1].key, list_[x].key)) {
      x = x + 1;
    }
    if (!better(list_[x].key, list_[root].key)) {
      return;
    }
    std::swap(list_[root], list_[x]);
    root = x;
  }
}

void MagicHeap::build() {
  if (!built_) {
    for (std::size_t i = size(); i > 0; --i) {
      sift_down(i);
    }
  }
  built_ = true;
}

void MagicHeap::add(std::int64_t key, std::uint32_t id) {
  list_.push_back(Entry{key, id});
  if (!built_) {
    return;
  }
  // HeapAdd's sift-up: compare the pair of siblings first (ties go to the
  // left sibling), then the parent.
  std::size_t i = size();
  while (true) {
    std::size_t cmp = i;
    if ((i & 1U) != 0 && i != 1 && !better(list_[i].key, list_[i - 1].key)) {
      cmp = i - 1;
    }
    i >>= 1U;
    if (i == 0) {
      return;
    }
    if (!better(list_[cmp].key, list_[i].key)) {
      return;
    }
    std::swap(list_[cmp], list_[i]);
    sift_down(cmp);
  }
}

std::optional<MagicHeap::Entry> MagicHeap::top() {
  if (empty()) {
    return std::nullopt;
  }
  build();
  return list_[1];
}

std::optional<MagicHeap::Entry> MagicHeap::remove_top() {
  if (empty()) {
    return std::nullopt;
  }
  build();
  const Entry result = list_[1];
  list_[1] = list_.back();
  list_.pop_back();
  sift_down(1);
  return result;
}

}  // namespace hefesto::route::maze::detail
