// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The reduction schedule, merged counts and shared helpers
// (lvs-device-reduction "Reduction schedule", "Merged-device counts in the
// summary", "Permutable pins in matching").
//
// Owner: LVSRED.

#include "hefesto/lvs/reduce/reduce.hpp"

#include <algorithm>
#include <charconv>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/lvs/net/names.hpp"
#include "lvs/reduce/reduce_internal.hpp"

namespace hefesto::lvs {

namespace reduce_detail {

PropertyRecord unit_record() {
  return PropertyRecord{Property{"M", "1"}};
}

namespace {

/// The series marker of an appended record: `+` when it had none, else `S`
/// prepended; the marker is the record's first property.
void mark_series(PropertyRecord& record) {
  for (auto& property : record) {
    if (property.key == "_tag") {
      property.value = "S" + property.value;
      return;
    }
  }
  record.insert(record.begin(), Property{"_tag", "+"});
}

const Property* tag_of(const PropertyRecord& record) {
  const auto it = std::find_if(record.begin(), record.end(), [](const Property& p) { return p.key == "_tag"; });
  return it == record.end() ? nullptr : &*it;
}

Property* tag_of(PropertyRecord& record) {
  const auto it = std::find_if(record.begin(), record.end(), [](const Property& p) { return p.key == "_tag"; });
  return it == record.end() ? nullptr : &*it;
}

/// Prepends `marker` to the record's `_tag`, adding one when it has none.
void prepend_marker(PropertyRecord& record, std::string_view marker) {
  if (Property* tag = tag_of(record)) {
    tag->value.insert(0, marker);
    return;
  }
  record.insert(record.begin(), Property{"_tag", std::string{marker}});
}

/// Whether the record carries a series marker.
bool series_marked(const PropertyRecord& record) {
  const Property* tag = tag_of(record);
  return tag != nullptr && tag->value.find('+') != std::string::npos;
}

/// The group marker of a record: a tag holding `)` closes a group (also
/// when it opens the next one), else one holding `(` opens one.
enum class GroupMark { none, open, close };

GroupMark group_mark(const PropertyRecord& record) {
  const Property* tag = tag_of(record);
  if (tag == nullptr) {
    return GroupMark::none;
  }
  if (tag->value.find(')') != std::string::npos) {
    return GroupMark::close;
  }
  return tag->value.find('(') != std::string::npos ? GroupMark::open : GroupMark::none;
}

/// Adds `records[from..]` to the running state.
void scan_records(const std::vector<PropertyRecord>& records, std::size_t from, ParallelMarks& marks) {
  for (std::size_t i = from; i < records.size(); ++i) {
    marks.series = marks.series || series_marked(records[i]);
    if (group_mark(records[i]) != GroupMark::none) {
      marks.last_group = i;
    }
  }
}

/// Whether the last group marker of `records` opens a group.
bool open_group(const std::vector<PropertyRecord>& records, const ParallelMarks& marks) {
  return marks.last_group != ParallelMarks::kNoRecord && group_mark(records[marks.last_group]) == GroupMark::open;
}

/// The group markers of a parallel merge (R3-7 b, approved 2026-11-28): when
/// series markers are present, each device whose records hold one is
/// enclosed in a group. `(` opens a group on its first record; `)` on the
/// next record closes it, and a group at the end of the records stays open
/// to the end.
void mark_parallel(Instance& into, Instance& from, ParallelMarks& marks) {
  const bool from_series = std::any_of(from.properties.begin(), from.properties.end(), series_marked);
  if (!marks.series && !from_series) {
    return;
  }
  const Property* front = tag_of(into.properties.front());
  const bool enclosed = front != nullptr && front->value.starts_with('(');
  if (marks.series && !enclosed && !open_group(into.properties, marks)) {
    prepend_marker(into.properties.front(), "(");
    if (marks.last_group == ParallelMarks::kNoRecord) {
      marks.last_group = 0;
    }
  }
  std::string marker = open_group(into.properties, marks) ? ")" : "";
  if (from_series) {
    marker += "(";
  }
  if (!marker.empty()) {
    prepend_marker(from.properties.front(), marker);
  }
}

/// R3-7 c (approved 2026-11-28): in a series merge a device without records
/// brings a record holding only its series marker; in a parallel merge it
/// brings {M = 1}.
void ensure_record(Instance& instance, bool series) {
  if (instance.properties.empty()) {
    instance.properties.push_back(series ? PropertyRecord{} : unit_record());
  }
}

/// Moves `from`'s records and names to the end of `into`'s.
void move_records(Instance& into, Instance& from) {
  for (auto& record : from.properties) {
    into.properties.push_back(std::move(record));
  }
  from.properties.clear();
  into.merged.push_back(std::move(from.name));
  for (auto& name : from.merged) {
    into.merged.push_back(std::move(name));
  }
  from.merged.clear();
}

}  // namespace

void append_series(Instance& into, Instance& from) {
  ensure_record(into, true);
  ensure_record(from, true);
  for (auto& record : from.properties) {
    mark_series(record);
  }
  move_records(into, from);
}

void append_parallel(Instance& into, Instance& from, ParallelMarks& marks) {
  ensure_record(into, false);
  ensure_record(from, false);
  if (!marks.ready) {
    marks.ready = true;
    scan_records(into.properties, 0, marks);
  }
  mark_parallel(into, from, marks);
  const std::size_t appended = into.properties.size();
  move_records(into, from);
  scan_records(into.properties, appended, marks);
}

std::vector<std::uint32_t> net_fanout(const Cell& cell) {
  std::vector<std::uint32_t> fanout(cell.nets.size() + 1, 0);
  for (const auto& instance : cell.instances) {
    for (const NetId net : instance.connections) {
      if (net != kNoNet && net < fanout.size()) {
        ++fanout[net];
      }
    }
  }
  return fanout;
}

std::vector<bool> port_nets(const Cell& cell) {
  std::vector<bool> ports(cell.nets.size() + 1, false);
  for (const auto& port : cell.ports) {
    if (port.net != kNoNet && port.net < ports.size()) {
      ports[port.net] = true;
    }
  }
  return ports;
}

void erase_dead(Cell& cell, const std::vector<bool>& dead) {
  std::size_t out = 0;
  for (std::size_t i = 0; i < cell.instances.size(); ++i) {
    if (!dead[i]) {
      if (out != i) {
        cell.instances[out] = std::move(cell.instances[i]);
      }
      ++out;
    }
  }
  cell.instances.resize(out);
}

std::string file_label(const Cell& cell) {
  return std::to_string(cell.file);
}

}  // namespace reduce_detail

namespace {

/// True when `a` and `b`, in either order, are a declared permutable pair.
bool permute_declared(const Cell& cell, const std::string& a, const std::string& b) {
  const bool fold = cell.flags.case_insensitive;
  return std::any_of(cell.permutes.begin(), cell.permutes.end(), [&](const PinPair& pair) {
    const bool same = names_equal(pair.first, a, fold) && names_equal(pair.second, b, fold);
    const bool swapped = names_equal(pair.first, b, fold) && names_equal(pair.second, a, fold);
    return same || swapped;
  });
}

/// The real ports of `cell` by the net they are on, in port order.
std::map<NetId, std::vector<std::size_t>> ports_by_net(const Cell& cell) {
  std::map<NetId, std::vector<std::size_t>> by_net;
  for (std::size_t i = 0; i < cell.ports.size(); ++i) {
    if (cell.ports[i].net != kNoNet && !cell.ports[i].proxy) {
      by_net[cell.ports[i].net].push_back(i);
    }
  }
  return by_net;
}

}  // namespace

ReductionSummary reduce(NetlistDb& db, CellId cell, const ReduceOptions& options) {
  ReductionSummary summary;
  parallel_pass(db, cell, options, summary);
  while (!summary.cancelled) {
    std::uint64_t phase = 0;
    for (;;) {
      const std::uint64_t merged = series_pass(db, cell, options, summary);
      phase += merged;
      if (merged == 0 || summary.cancelled) {
        break;
      }
    }
    if (phase == 0 || summary.cancelled || parallel_pass(db, cell, options, summary) == 0) {
      break;
    }
  }
  return summary;
}

std::vector<std::string> declare_shorted_ports(NetlistDb& db, CellId id) {
  Cell& cell = db.cells.at(id);
  std::vector<std::string> messages;
  for (const auto& [net, ports] : ports_by_net(cell)) {
    for (std::size_t k = 1; k < ports.size(); ++k) {
      const std::string& a = cell.ports[ports[k - 1]].name;
      const std::string& b = cell.ports[ports[k]].name;
      if (names_equal(a, b, cell.flags.case_insensitive) || permute_declared(cell, a, b)) {
        continue;
      }
      cell.permutes.push_back(PinPair{a, b});
      messages.push_back("Pins " + a + " and " + b + " are shorted in cell " + cell.name + " (" +
                         reduce_detail::file_label(cell) + ")");
    }
  }
  return messages;
}

std::vector<ClassCount> class_counts(const NetlistDb& db, CellId id) {
  const Cell& cell = db.cells.at(id);
  std::vector<ClassCount> entries;
  std::map<CellId, std::size_t> index;
  for (const auto& instance : cell.instances) {
    const auto [it, added] = index.try_emplace(instance.cell, entries.size());
    if (added) {
      entries.push_back(ClassCount{db.cells.at(instance.cell).name, 0, 0});
    }
    ClassCount& entry = entries[it->second];
    ++entry.count;
    if (instance.properties.empty()) {
      ++entry.multiplicity;
    }
    for (const auto& record : instance.properties) {
      const auto* m = find_property(record, "M");
      std::uint64_t value = 1;
      if (m != nullptr) {
        const auto* end = m->value.data() + m->value.size();
        if (std::from_chars(m->value.data(), end, value).ptr != end) {
          value = 1;
        }
      }
      entry.multiplicity += value;
    }
  }
  return entries;
}

std::string format_class_count(const ClassCount& entry) {
  if (entry.multiplicity == entry.count) {
    return entry.name + " (" + std::to_string(entry.count) + ")";
  }
  return entry.name + " (" + std::to_string(entry.multiplicity) + "->" + std::to_string(entry.count) + ")";
}

}  // namespace hefesto::lvs
