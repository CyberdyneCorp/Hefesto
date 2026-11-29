// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The array heap of Magic's utils/heap.c (capability router-maze "Heap
// ordering"; Q-LEGACY-6 replicate): entries added before the first top or
// removal stay unordered until then, sift-down keeps the left child and
// stops on ties, sift-up compares with the left sibling. Equal keys
// therefore come out in exactly Magic's order. 64-bit keys, 32-bit ids.
// (Magic ref: utils/heap.c:241-453)
//
// Owner: MZ.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace hefesto::route::maze::detail {

class MagicHeap {
 public:
  struct Entry {
    std::int64_t key = 0;
    std::uint32_t id = 0;
  };

  /// `biggest_on_top` true: a max-heap (Magic's he_big).
  explicit MagicHeap(bool biggest_on_top = false) : big_(biggest_on_top) { list_.resize(1); }

  void add(std::int64_t key, std::uint32_t id);
  /// HeapLookAtTop: orders the heap on first use.
  [[nodiscard]] std::optional<Entry> top();
  /// HeapRemoveTop.
  [[nodiscard]] std::optional<Entry> remove_top();

  [[nodiscard]] std::size_t size() const noexcept { return list_.size() - 1; }
  [[nodiscard]] bool empty() const noexcept { return list_.size() == 1; }
  /// Bytes held by the entries (for the search-memory account).
  [[nodiscard]] std::size_t bytes() const noexcept { return list_.capacity() * sizeof(Entry); }

 private:
  /// Strict "better" (a < b for min-heaps, a > b for max-heaps).
  [[nodiscard]] bool better(std::int64_t a, std::int64_t b) const noexcept { return big_ ? a > b : a < b; }
  void build();
  void sift_down(std::size_t root);

  bool big_;
  bool built_ = false;
  std::vector<Entry> list_;  // list_[0] is Magic's scratch slot; entries are 1..n
};

}  // namespace hefesto::route::maze::detail
