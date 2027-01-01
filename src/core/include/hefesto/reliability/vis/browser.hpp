// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The violation browser's model (capability reliability-visualization,
// "Violation browser"; openspec/changes/m10-reliability design D12): the
// grouped violations and warnings of an EM run (the grouping of
// reliability-em-check "Violation grouping and diagnostics", rebuilt from
// the stored rows and the end nodes of `geometry.csv`), or the devices over
// budget of an IR run; sorting, filtering, stepping, counts and the box a
// selection zooms to. It reads the stored run files only.
//
// Owner: VIS.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/reliability/vis/run_files.hpp"

namespace hefesto::reliability {

struct BrowserRow {
  std::string status;  // `fail` or `warn`
  std::string net;
  std::string layer;   // EM: the layer; IR: the layer of the device's node
  std::string device;  // IR runs
  std::string metric;  // EM: the worst metric; IR: `drop`
  double value = 0.0;  // EM: mA (per cut for cuts); IR: mV
  double limit = 0.0;  // the limit, or the budget
  double ratio = 0.0;
  std::string unit;
  RectUm box;  // the location: a box around the row's items
  std::string rule_id;
  bool cut = false;
  std::string worst_item;          // the item whose ratio is shown
  std::vector<std::string> items;  // `R<k>` of `net`: what the views highlight
};

enum class BrowserColumn : std::uint8_t { status, net, where, metric, value, limit, ratio, location, rule_id };

/// Empty members do not filter. `where` matches the layer or the device.
struct BrowserFilter {
  std::string net;
  std::string where;
  std::string status;
  std::string metric;
};

/// Counts of the run's items (EM) or devices (IR) per status.
using StatusCounts = std::map<std::string, std::size_t>;

/// The rows of `data` in report order.
[[nodiscard]] std::vector<BrowserRow> browser_rows(const RunData& data);

/// The row's box with 10 % of its width and height added on every side
/// (0.1 µm for a side without an extent).
[[nodiscard]] RectUm zoom_box(const BrowserRow& row);

class ViolationBrowser {
 public:
  explicit ViolationBrowser(const RunData& data);

  [[nodiscard]] const std::string& run_id() const noexcept { return run_id_; }
  [[nodiscard]] bool stale() const noexcept { return stale_; }
  void set_stale(bool stale) noexcept { stale_ = stale; }

  /// The shown rows, sorted and filtered.
  [[nodiscard]] std::size_t size() const noexcept { return shown_.size(); }
  [[nodiscard]] const BrowserRow& row(std::size_t index) const { return rows_[shown_.at(index)]; }

  /// Sorts by a column; nullopt: the report order.
  void sort(std::optional<BrowserColumn> column, bool descending = false);
  void filter(BrowserFilter filter);
  [[nodiscard]] const BrowserFilter& current_filter() const noexcept { return filter_; }

  /// The selected row, kept over sorting while it is shown.
  [[nodiscard]] std::optional<std::size_t> selected() const;
  /// Selects a shown row (out of range: nothing) and gives its zoom box.
  std::optional<RectUm> select(std::size_t index);
  /// The next or previous row, wrapping at the ends; the first or last one
  /// when none is selected. nullopt when no row is shown.
  std::optional<RectUm> next();
  std::optional<RectUm> previous();
  /// Selects the shown row that holds item `item` of `net` (a picked region).
  std::optional<RectUm> select_item(std::string_view net, std::string_view item);

  [[nodiscard]] const StatusCounts& counts() const noexcept { return counts_; }
  [[nodiscard]] const std::map<std::string, StatusCounts>& counts_per_net() const noexcept { return net_counts_; }

 private:
  void count(const RunData& data);
  void refresh();

  std::string run_id_;
  bool stale_ = false;
  std::vector<BrowserRow> rows_;      // report order
  std::vector<std::size_t> shown_;    // into rows_
  std::optional<std::size_t> picked_;  // into rows_
  std::optional<BrowserColumn> column_;
  bool descending_ = false;
  BrowserFilter filter_;
  StatusCounts counts_;
  std::map<std::string, StatusCounts> net_counts_;
};

}  // namespace hefesto::reliability
