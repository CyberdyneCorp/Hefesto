// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `.sim` reader (lvs-netlist-input ".sim input"): one cell named after
// the file, matched case-sensitively. `| units: s` sets the scale; `n`,
// `p`, `e`, `b`, `c`, `r` and `z` records become instances of the
// primitives of the record table; other lines starting with `|` are
// comments and any other record is skipped with LVS-READ-029.
//
// Owner: LVSREAD.

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/lvs/net/codes.hpp"
#include "hefesto/lvs/net/si_value.hpp"
#include "hefesto/lvs/read/codes.hpp"
#include "lvs/read/read_common.hpp"
#include "lvs/read/readers.hpp"

namespace hefesto::lvs::read {

namespace {

/// One record type of the table: the primitive it creates, its ports and,
/// for each port, the record field (after the type letter) that connects
/// it.
struct SimRecord {
  char letter;
  DeviceClass device_class;
  std::size_t nodes;
  std::array<std::string_view, 3> ports;
  std::array<std::size_t, 3> field;
  bool transistor;    // length and width follow the nodes, then the position
  double value_scale;  // 0: no value field
};

constexpr auto kRecords = std::to_array<SimRecord>({
    {'n', DeviceClass::nmos, 3, {"drain", "gate", "source"}, {1, 0, 2}, true, 0.0},
    {'p', DeviceClass::pmos, 3, {"drain", "gate", "source"}, {1, 0, 2}, true, 0.0},
    {'e', DeviceClass::ecap, 3, {"top", "bottom_a", "bottom_b"}, {0, 1, 2}, true, 0.0},
    {'b', DeviceClass::npn, 3, {"collector", "base", "emitter"}, {2, 0, 1}, false, 0.0},
    {'c', DeviceClass::capacitor, 2, {"top", "bottom", ""}, {0, 1, 0}, false, 1e-15},
    {'r', DeviceClass::resistor, 2, {"end_a", "end_b", ""}, {0, 1, 0}, false, 1.0},
    {'z', DeviceClass::res3, 3, {"end_a", "end_b", "body"}, {0, 1, 2}, false, 1.0},
});

const SimRecord* record_for(std::string_view word) noexcept {
  if (word.size() != 1) {
    return nullptr;
  }
  const auto* it = std::find_if(kRecords.begin(), kRecords.end(), [&](const SimRecord& r) { return r.letter == word[0]; });
  return it == kRecords.end() ? nullptr : it;
}

class SimReader {
 public:
  SimReader(NetlistDb& db, const ReadOptions& options, FileNumber file, const std::string& name)
      : db_(db), options_(options), file_(file), warnings_(options, name), devices_(db.instance_count()) {
    cell_ = add_cell(db, name, file, DeviceClass::subcircuit, false);
    db.cells.at(cell_).flags.top = true;
  }

  diag::Outcome<CellId> read(std::string_view bytes) {
    auto status = for_each_record(options_, warnings_, bytes,
                                  [this](const Words& words, std::uint32_t line) { return record(words, line); });
    if (!status) {
      return status.error();
    }
    warnings_.summary();
    return cell_;
  }

 private:
  diag::Status record(const Words& words, std::uint32_t line) {
    if (words.front().starts_with('|')) {
      units(words);
      return diag::Done{};
    }
    const SimRecord* spec = record_for(words.front());
    if (spec == nullptr || words.size() < spec->nodes + 1) {
      warnings_.warn(read_codes::kRecordSkipped, "Ignoring .sim record starting with: " + words.front(), line);
      return diag::Done{};
    }
    if (++devices_ > options_.limits.devices) {
      return warnings_.error(net_codes::kDeviceLimit,
                             "the device limit of " + std::to_string(options_.limits.devices) +
                                 " per netlist database is exceeded in " + warnings_.file() + " line " +
                                 std::to_string(line),
                             line);
    }
    add_instance(*spec, words);
    return diag::Done{};
  }

  void units(const Words& words) {
    const bool units_line = (words.size() >= 3 && words[0] == "|" && words[1] == "units:") ||
                            (words.size() >= 2 && words[0] == "|units:");
    if (!units_line) {
      return;
    }
    const auto value = parse_si_value(words[0] == "|" ? words[2] : words[1]);
    scale_ = value.value_or(scale_);
  }

  /// The properties and the name suffix of a record.
  PropertyRecord properties(const SimRecord& spec, const Words& words, std::string& name) const {
    PropertyRecord record;
    const std::size_t extra = spec.nodes + 1;
    if (spec.transistor) {
      const auto length = words.size() > extra ? parse_si_value(words[extra]) : std::nullopt;
      const auto width = words.size() > extra + 1 ? parse_si_value(words[extra + 1]) : std::nullopt;
      // R14-LVS-5, netgen-compat ON: an `e` record keeps no length and
      // width (NG-READ-11); OFF keeps them as for `n` and `p`.
      if (length && width && !(options_.netgen_compat && spec.letter == 'e')) {
        record.push_back(Property{"length", format_number(*length * scale_ * 1e-8)});
        record.push_back(Property{"width", format_number(*width * scale_ * 1e-8)});
      }
      if (words.size() > extra + 3) {
        name = std::string(1, spec.letter) + "@" + words[extra + 2] + "," + words[extra + 3];
      }
      return record;
    }
    if (spec.value_scale != 0.0 && words.size() > extra) {
      if (const auto value = parse_si_value(words[extra])) {
        record.push_back(Property{"value", format_number(*value * spec.value_scale)});
      }
    }
    return record;
  }

  void add_instance(const SimRecord& spec, const Words& words) {
    const CellId class_id = sim_model(db_, file_, spec.letter);
    Instance instance;
    instance.cell = class_id;
    // R14-LVS-5, both modes: a record without a position is named after its
    // type and its number among the records of that type (`p1`, `c1`;
    // NG-READ-11).
    const auto type = static_cast<std::size_t>(&spec - kRecords.data());
    instance.name = std::string(1, spec.letter) + std::to_string(++count_.at(type));
    instance.properties.push_back(properties(spec, words, instance.name));
    Cell& owner = db_.cells.at(cell_);
    // The record creates its nets in field order (R14-LVS-5, NG-READ-11's
    // contents list `a` of `n a b c` first).
    for (std::size_t i = 1; i <= spec.nodes; ++i) {
      (void)owner.net_named(words.at(i));
    }
    for (std::size_t i = 0; i < spec.nodes; ++i) {
      instance.connections.push_back(owner.net_named(words.at(spec.field.at(i) + 1)));
    }
    owner.instances.push_back(std::move(instance));
  }

  NetlistDb& db_;
  const ReadOptions& options_;
  FileNumber file_;
  WarningCounter warnings_;
  CellId cell_ = 0;
  std::uint64_t devices_ = 0;
  std::array<std::uint64_t, kRecords.size()> count_{};  // records read per type
  double scale_ = 1.0;
};

}  // namespace

CellId sim_model(NetlistDb& db, FileNumber file, char letter) {
  const std::string name(1, letter);
  if (const auto existing = db.find_cell_exact(name, file)) {
    return *existing;
  }
  const SimRecord& spec = *record_for(name);
  const CellId id = add_cell(db, name, file, spec.device_class, false);
  Cell& model = db.cells.at(id);
  for (std::size_t i = 0; i < spec.nodes; ++i) {
    model.ports.push_back(Port{std::string{spec.ports.at(i)}, model.add_net(std::string{spec.ports.at(i)}), false});
  }
  if (spec.transistor) {
    model.properties.push_back(PropertyDef{"length", PropertyType::real, 0.01, {}});
    model.properties.push_back(PropertyDef{"width", PropertyType::real, 0.01, {}});
  } else if (spec.value_scale != 0.0) {
    model.properties.push_back(PropertyDef{"value", PropertyType::real, 0.01, {}});
  }
  return id;
}

diag::Outcome<CellId> read_sim(NetlistDb& db, const ReadOptions& options, FileNumber file, const std::string& name,
                               std::string_view bytes) {
  db.case_sensitive_read = true;
  SimReader reader{db, options, file, name};
  return reader.read(bytes);
}

}  // namespace hefesto::lvs::read
