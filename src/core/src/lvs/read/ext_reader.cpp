// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// netgen's legacy `.ext` reader, kept for script compatibility
// (lvs-netlist-input "Legacy .ext input", Q-LVS-1: no GUI entry; in both
// netgen-compat modes `device` records create no device and only the
// obsolete `fet` records become transistors). One cell named after the
// file is filled flat: `node` records name nets, `equiv` and `merge`
// join them, `fet` records of types nfet, pfet, ecap, bnpn and
// zpolyResistor become the `n`, `p`, `e`, `b` and `z` primitives of the
// `.sim` table, `cap` records become `c` (attofarads), and each `use`
// reads `<def>.ext` next to the including file and flattens it in with its
// names prefixed `<id>/`. `readnet ext` and `readnet extflat` read alike.
// Other records (the header, `device`, `port`, `resist`, ...) are skipped.
// The `use` reads count against the include limits (LVS-READ-019, -025).
//
// Owner: LVSREAD.

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/lvs/net/codes.hpp"
#include "hefesto/lvs/net/si_value.hpp"
#include "hefesto/lvs/read/codes.hpp"
#include "hefesto/platform/file_system.hpp"
#include "lvs/read/read_common.hpp"
#include "lvs/read/readers.hpp"
#include "lvs/read/spice_reader.hpp"

namespace hefesto::lvs::read {

namespace {

struct FetType {
  std::string_view type;
  char letter;
};

constexpr auto kFetTypes = std::to_array<FetType>(
    {{"nfet", 'n'}, {"pfet", 'p'}, {"ecap", 'e'}, {"bnpn", 'b'}, {"zpolyResistor", 'z'}});

/// The fields of a `fet` record: `fet type xl yl xh yh area perim sub`
/// then (name, length, attributes) for the gate and each diffusion
/// terminal.
constexpr std::size_t kFetGate = 9;
constexpr std::size_t kTerminalFields = 3;

class ExtReader {
 public:
  ExtReader(NetlistDb& db, const ReadOptions& options, FileNumber file, const std::string& name)
      : db_(db), options_(options), file_(file), warnings_(options, name), devices_(db.instance_count()) {
    cell_ = add_cell(db, name, file, DeviceClass::subcircuit, false);
    db.cells.at(cell_).flags.top = true;
  }

  diag::Outcome<CellId> read(std::string_view bytes) {
    if (auto status = read_file(warnings_.file(), bytes, {}, 1); !status) {
      return status.error();
    }
    merge_nets(db_.cells.at(cell_), joins_);
    warnings_.summary();
    return cell_;
  }

 private:
  diag::Status read_file(const std::string& name, std::string_view bytes, const std::string& prefix,
                         std::size_t depth) {
    return for_each_record(options_, warnings_, bytes, [&](const Words& words, std::uint32_t line) {
      return record(Context{name, prefix, depth, line}, words);
    });
  }

  struct Context {
    const std::string& file;
    const std::string& prefix;
    std::size_t depth;
    std::uint32_t line;
  };

  diag::Status record(const Context& at, const Words& words) {
    const std::string& kind = words.front();
    if (kind == "node" && words.size() >= 2) {
      (void)net(at, words[1]);
    } else if ((kind == "equiv" || kind == "merge") && words.size() >= 3) {
      joins_.emplace_back(net(at, words[1]), net(at, words[2]));
    } else if (kind == "fet") {
      return fet(at, words);
    } else if (kind == "cap") {
      return cap(at, words);
    } else if (kind == "use") {
      return use(at, words);
    }
    return diag::Done{};
  }

  NetId net(const Context& at, const std::string& name) {
    return db_.cells.at(cell_).net_named(at.prefix + name);
  }

  diag::Status count_device(const Context& at) {
    if (++devices_ > options_.limits.devices) {
      return warnings_.error(net_codes::kDeviceLimit,
                             "the device limit of " + std::to_string(options_.limits.devices) +
                                 " per netlist database is exceeded in " + at.file + " line " +
                                 std::to_string(at.line),
                             at.line, &at.file);
    }
    return diag::Done{};
  }

  void malformed(const Context& at, const Words& words) {
    warnings_.warn(read_codes::kRecordSkipped, "Ignoring malformed .ext record starting with: " + words.front(),
                   at.line, &at.file);
  }

  diag::Status fet(const Context& at, const Words& words) {
    const auto* type = std::find_if(kFetTypes.begin(), kFetTypes.end(),
                                    [&](const FetType& f) { return words.size() > 1 && f.type == words[1]; });
    if (type == kFetTypes.end()) {
      return diag::Done{};  // a fet type netgen does not map
    }
    if (words.size() < kFetGate + 2 * kTerminalFields) {
      malformed(at, words);
      return diag::Done{};
    }
    if (auto status = count_device(at); !status) {
      return status;
    }
    const NetId gate = net(at, words[kFetGate]);
    const NetId first = net(at, words[kFetGate + kTerminalFields]);
    const bool two = words.size() >= kFetGate + 3 * kTerminalFields;
    const NetId second = two ? net(at, words[kFetGate + 2 * kTerminalFields]) : first;
    // .sim port orders: n/p drain gate source; e top bottom_a bottom_b;
    // b collector base emitter; z end_a end_b body.
    std::vector<NetId> connections;
    switch (type->letter) {
      case 'n':
      case 'p': connections = {second, gate, first}; break;
      case 'e': connections = {gate, first, second}; break;
      case 'b': connections = {second, gate, first}; break;
      default: connections = {first, second, gate}; break;
    }
    add(at, type->letter, words[2] + "," + words[3], std::move(connections), {});
    return diag::Done{};
  }

  diag::Status cap(const Context& at, const Words& words) {
    const auto value = words.size() >= 4 ? parse_si_value(words[3]) : std::nullopt;
    if (!value) {
      malformed(at, words);
      return diag::Done{};
    }
    if (auto status = count_device(at); !status) {
      return status;
    }
    add(at, 'c', std::to_string(++caps_), {net(at, words[1]), net(at, words[2])},
        {Property{"value", format_number(*value * 1e-18)}});
    return diag::Done{};
  }

  void add(const Context& at, char letter, const std::string& where, std::vector<NetId> connections,
           PropertyRecord properties) {
    Instance instance;
    instance.cell = sim_model(db_, file_, letter);
    instance.name = at.prefix + std::string(1, letter) + "@" + where;
    instance.connections = std::move(connections);
    instance.properties.push_back(std::move(properties));
    db_.cells.at(cell_).instances.push_back(std::move(instance));
  }

  diag::Status use(const Context& at, const Words& words) {
    if (words.size() < 3 || words[2].find('[') != std::string::npos) {
      malformed(at, words);  // an arrayed use is not read
      return diag::Done{};
    }
    if (at.depth >= options_.limits.include_depth) {
      return warnings_.error(read_codes::kIncludeDepth,
                             "include depth limit of " + std::to_string(options_.limits.include_depth) +
                                 " exceeded in " + at.file + " line " + std::to_string(at.line),
                             at.line, &at.file);
    }
    if (++uses_ > spice::kMaxIncludes) {
      return warnings_.error(read_codes::kIncludeCount,
                             "more than " + std::to_string(spice::kMaxIncludes) + " include reads in one netlist at " +
                                 at.file + " line " + std::to_string(at.line),
                             at.line, &at.file);
    }
    const std::string path =
        (std::filesystem::path{at.file}.parent_path() / std::filesystem::path{words[1] + ".ext"}).string();
    auto bytes = options_.files == nullptr ? diag::Outcome<std::string>{diag::make(read_codes::kPathUnreadable, path)}
                                           : options_.files->read(path);
    if (!bytes) {
      warnings_.warn(read_codes::kRecordSkipped, "Use of unknown cell " + words[1] + ": no file " + path, at.line,
                     &at.file);
      return diag::Done{};
    }
    use_bytes_ += bytes.value().size();
    if (use_bytes_ > spice::kIncludeBytesPerLogicalLine * options_.limits.logical_line) {
      return warnings_.error(read_codes::kIncludeCount,
                             "more than " +
                                 std::to_string(spice::kIncludeBytesPerLogicalLine * options_.limits.logical_line) +
                                 " bytes of include files in one netlist at " + at.file + " line " +
                                 std::to_string(at.line),
                             at.line, &at.file);
    }
    const std::string child_prefix = at.prefix + words[2] + "/";
    return read_file(path, bytes.value(), child_prefix, at.depth + 1);
  }

  NetlistDb& db_;
  const ReadOptions& options_;
  FileNumber file_;
  WarningCounter warnings_;
  CellId cell_ = 0;
  std::uint64_t devices_ = 0;
  std::uint64_t caps_ = 0;
  std::size_t uses_ = 0;
  std::uint64_t use_bytes_ = 0;
  std::vector<std::pair<NetId, NetId>> joins_;
};

}  // namespace

diag::Outcome<CellId> read_ext(NetlistDb& db, const ReadOptions& options, FileNumber file, const std::string& name,
                               std::string_view bytes) {
  db.case_sensitive_read = true;
  ExtReader reader{db, options, file, name};
  return reader.read(bytes);
}

}  // namespace hefesto::lvs::read
