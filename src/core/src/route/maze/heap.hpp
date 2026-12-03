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
// Also the point hash of the search ("Path records and the hashed-best
// rule", Magic's mzPointHash): an open-addressing table, one array and no
// allocation per entry. Nothing iterates over it, so its order is free.
//
// Owner: MZ.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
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

/// The hash of a point key (`p`, `layer`, `orient`): the 64-bit finalizer
/// of MurmurHash3, so the index's low bits are well mixed whatever the
/// grid of the coordinates.
struct PointKeyMix {
  template <class Key>
  [[nodiscard]] std::size_t operator()(const Key& k) const noexcept {
    std::uint64_t h = (std::uint64_t{static_cast<std::uint32_t>(k.p.x)} << 32U) | static_cast<std::uint32_t>(k.p.y);
    h ^= ((std::uint64_t{k.layer} << 8U) | static_cast<unsigned char>(k.orient)) * 0x9e3779b97f4a7c15ULL;
    h ^= h >> 33U;
    h *= 0xff51afd7ed558ccdULL;
    h ^= h >> 33U;
    h *= 0xc4ceb9fe1a85ec53ULL;
    h ^= h >> 33U;
    // std::uint64_t is std::size_t on Linux and a different 64-bit type on
    // macOS: an implicit conversion, so no cast is useless on either.
    static_assert(sizeof(std::size_t) == sizeof(std::uint64_t));
    const std::size_t hash = h;
    return hash;
  }
};

/// A hash index from `Key` to a 32-bit id with linear probing, kept at most
/// half full. `Key` needs `==` and `Hash`; `size()` counts the keys, as
/// std::unordered_map::size() does.
template <class Key, class Hash>
class PointIndex {
 public:
  /// The id stored for `key`, or null.
  [[nodiscard]] const std::uint32_t* find(const Key& key) const noexcept {
    if (size_ == 0) {
      return nullptr;
    }
    for (std::size_t i = Hash{}(key) & mask(); entries_[i].used; i = (i + 1) & mask()) {
      if (entries_[i].key == key) {
        return &entries_[i].id;
      }
    }
    return nullptr;
  }

  /// The slot of `key` and whether it is new (a new slot holds `fill`). The
  /// slot stays valid until the next new key.
  std::pair<std::uint32_t*, bool> slot(const Key& key, std::uint32_t fill) {
    if (2 * (size_ + 1) > entries_.size()) {
      grow();
    }
    std::size_t i = Hash{}(key) & mask();
    for (; entries_[i].used; i = (i + 1) & mask()) {
      if (entries_[i].key == key) {
        return {&entries_[i].id, false};
      }
    }
    entries_[i] = Entry{key, fill, true};
    ++size_;
    return {&entries_[i].id, true};
  }

  [[nodiscard]] std::size_t size() const noexcept { return size_; }
  /// Bytes held by the table (for the search-memory account): its whole
  /// capacity, which is at least twice the number of keys.
  [[nodiscard]] std::size_t bytes() const noexcept { return entries_.capacity() * sizeof(Entry); }

 private:
  struct Entry {
    Key key{};
    std::uint32_t id = 0;
    bool used = false;
  };
  static constexpr std::size_t kFirstSize = 64;

  [[nodiscard]] std::size_t mask() const noexcept { return entries_.size() - 1; }

  void grow() {
    std::vector<Entry> old(entries_.empty() ? kFirstSize : 2 * entries_.size());
    old.swap(entries_);
    for (const Entry& e : old) {
      if (e.used) {
        std::size_t i = Hash{}(e.key) & mask();
        while (entries_[i].used) {
          i = (i + 1) & mask();
        }
        entries_[i] = e;
      }
    }
  }

  std::vector<Entry> entries_;  // a power of two in size, or empty
  std::size_t size_ = 0;
};

}  // namespace hefesto::route::maze::detail
