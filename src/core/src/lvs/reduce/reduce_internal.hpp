// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Helpers shared by the reduction passes.
//
// Owner: LVSRED.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "hefesto/lvs/net/netlist_db.hpp"
#include "hefesto/lvs/reduce/reduce.hpp"

namespace hefesto::lvs::reduce_detail {

/// The cancel poll interval of "Reduction cost".
inline constexpr std::size_t kCancelInterval = 65536;

/// The record a device without records contributes to a merge: {M = 1}.
[[nodiscard]] PropertyRecord unit_record();

/// Appends `from`'s records (or a bare marker record), each marked as joined
/// in series, and names to `into`.
void append_series(Instance& into, Instance& from);

/// The running state of the parallel merges into one survivor: whether its
/// records hold a series marker and which record holds its last group
/// marker. Kept across a group's merges so that merging N devices costs
/// their record count, not N squared record scans.
struct ParallelMarks {
  static constexpr std::size_t kNoRecord = static_cast<std::size_t>(-1);
  bool ready = false;  ///< false until the survivor's own records are scanned
  bool series = false;
  std::size_t last_group = kNoRecord;
};

/// Appends `from`'s records (or the unit record), with the group markers of
/// R3-7 b, and names to `into`; `marks` is the survivor's running state.
void append_parallel(Instance& into, Instance& from, ParallelMarks& marks);

/// Device pins per net (index NetId), counting every connection.
[[nodiscard]] std::vector<std::uint32_t> net_fanout(const Cell& cell);

/// Whether each net (index NetId) is a port's net.
[[nodiscard]] std::vector<bool> port_nets(const Cell& cell);

/// Erases the instances flagged dead, keeping the order of the rest.
void erase_dead(Cell& cell, const std::vector<bool>& dead);

/// The file number as printed in the messages.
[[nodiscard]] std::string file_label(const Cell& cell);

/// Polls `cancel` every kCancelInterval calls; true once cancelled.
class CancelPoll {
 public:
  explicit CancelPoll(const CancelToken& cancel) : cancel_(cancel) {}
  bool operator()() {
    if (++count_ % kCancelInterval == 0 && cancel_.requested()) {
      cancelled_ = true;
    }
    return cancelled_;
  }
  [[nodiscard]] bool cancelled() const noexcept { return cancelled_; }

 private:
  const CancelToken& cancel_;
  std::size_t count_ = 0;
  bool cancelled_ = false;
};

}  // namespace hefesto::lvs::reduce_detail
