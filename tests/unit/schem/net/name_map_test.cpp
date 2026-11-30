// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// schem::NetlistResult::names (M9 R5, MAPS; openspec/changes/
// m9-lvs-simulation design.md D4; Q-LVS-33 (a); tasks.md 11.2): on every
// SCHEM-NL case whose top schematic is in its input folder, in both
// xschem-compat modes and in the hier, LVS and flat forms, every element
// line of the netlist has a device entry that refers to an instance of the
// schematic it came from, and every net entry refers to a wire or an
// instance of its schematic. The netlist text itself is compared with the
// captured outputs by netlist_test.cpp, which this change leaves untouched.
//
// Owner: MAPS (written from the specs; M8 clean room).

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/netlist/name_map.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/schem/file/save.hpp"
#include "hefesto/schem/lib/search_path.hpp"
#include "hefesto/schem/lib/symbol_cache.hpp"
#include "hefesto/schem/net/netlist.hpp"

namespace schem = hefesto::schem;
namespace platform = hefesto::platform;
namespace netlist = hefesto::netlist;
using platform::Path;

namespace {

const Path kSource{HEFESTO_SOURCE_DIR};
const Path kDevices = Path{HEFESTO_TEST_DATA_DIR} / "devices";
const Path kCases = kSource / "tests/golden/SCHEM/cases";

schem::NetlistResult run(const Path& top, const schem::NetlistOptions& options, bool xschem_compat) {
  platform::LocalFileSystem fs;
  const schem::SearchPath search{std::vector<Path>{kDevices, top.parent_path()}};
  schem::SymbolCache symbols;
  schem::ReadOptions read;
  read.xschem_compat = xschem_compat;
  auto document = schem::load_document(fs, top, read);
  REQUIRE(document);
  hefesto::compat::CompatSettings compat;
  compat.xschem_compat = xschem_compat;
  const schem::NetlistEnvironment environment{symbols, search, fs, nullptr, {}, 4};
  return schem::netlist(environment, document.value(), options, compat);
}

// The element lines' first fields by section (empty: the top level), as
// the writer scopes them: a `.subckt` other than the top's opens a
// definition, `.ends` closes it.
std::vector<std::pair<std::string, std::string>> elements(const std::string& text, const std::string& top) {
  std::vector<std::pair<std::string, std::string>> out;
  std::istringstream in(text);
  std::string line;
  std::string scope;
  bool user_code = false;
  while (std::getline(in, line)) {
    if (line.starts_with("**** begin user architecture code")) {
      user_code = true;
    } else if (line.starts_with("**** end user architecture code")) {
      user_code = false;
    } else if (user_code || line.empty() || line.front() == '*' || line.front() == '+') {
      continue;
    } else if (line.starts_with(".subckt ") || line.starts_with(".SUBCKT ")) {
      const std::string name = line.substr(8, line.find(' ', 8) - 8);
      scope = name == top ? std::string{} : name;
    } else if (line.starts_with(".ends") || line.starts_with(".ENDS")) {
      scope.clear();
    } else if (line.front() != '.') {
      out.emplace_back(scope, line.substr(0, line.find(' ')));
    }
  }
  return out;
}

// The schematic object a reference names exists.
bool valid(const netlist::SchematicRef* ref, std::map<std::string, schem::Document>& documents) {
  if (ref == nullptr) {
    return false;
  }
  auto it = documents.find(ref->schematic);
  if (it == documents.end()) {
    platform::LocalFileSystem fs;
    auto loaded = schem::load_document(fs, Path{ref->schematic}, schem::ReadOptions{});
    if (!loaded) {
      return false;
    }
    it = documents.emplace(ref->schematic, std::move(loaded).value()).first;
  }
  const schem::Document& d = it->second;
  return ref->object.kind == schem::ObjectKind::wire ? ref->object.index < d.wires.size()
                                                     : ref->object.index < d.instances.size();
}

void check_map(const Path& top, const schem::NetlistOptions& options, bool xschem_compat, int& lines) {
  const schem::NetlistResult r = run(top, options, xschem_compat);
  const netlist::NameMap& map = r.names;
  std::map<std::string, schem::Document> documents;
  for (const netlist::NetEntry& net : map.nets) {
    INFO("net " << net.netlist_name << " in [" << net.hier_path << "]");
    CHECK(valid(net.wire(), documents));
  }
  std::set<std::pair<std::string, std::string>> mapped;
  for (const netlist::DeviceEntry& device : map.devices) {
    INFO("device " << device.netlist_name << " in [" << device.hier_path << "]");
    REQUIRE(device.instance() != nullptr);
    CHECK(device.instance()->object.kind == schem::ObjectKind::instance);
    CHECK(valid(device.instance(), documents));
    mapped.emplace(device.hier_path, device.netlist_name);
  }
  if (options.hierarchy == schem::Hierarchy::flat) {
    return;  // the expanded bodies are not mapped (see NetlistResult::names)
  }
  for (const auto& element : elements(r.text, top.stem().string())) {
    INFO("element " << element.second << " in [" << element.first << "]");
    CHECK(mapped.contains(element));
    ++lines;
  }
}

}  // namespace

TEST_CASE("every net and element of the SCHEM-NL netlists maps to a schematic object",
          "[cap:schematic-netlisting][req:In-process netlisting]") {
  int lines = 0;
  int tops = 0;
  for (const auto& entry : std::filesystem::directory_iterator(kCases)) {
    const std::string id = entry.path().filename().string();
    if (!id.starts_with("SCHEM-NL-")) {
      continue;
    }
    for (const auto& file : std::filesystem::directory_iterator(entry.path() / "input")) {
      const Path top = file.path();
      if (top.extension() != ".sch" ||
          !std::filesystem::exists(entry.path() / "expected" / (top.stem().string() + ".spice"))) {
        continue;
      }
      INFO(id << " " << top.filename().string());
      ++tops;
      for (const bool mode : {true, false}) {
        schem::NetlistOptions options;
        check_map(top, options, mode, lines);
        options.lvs_netlist = true;
        check_map(top, options, mode, lines);
        options.lvs_netlist = false;
        options.hierarchy = schem::Hierarchy::flat;
        check_map(top, options, mode, lines);
      }
    }
  }
  CHECK(tops >= 9);
  CHECK(lines > 50);
}

TEST_CASE("a bus net maps each bit to the wire that carries it",
          "[cap:schematic-netlisting][req:In-process netlisting]") {
  platform::MemoryFileSystem fs;
  platform::LocalFileSystem local;
  auto names = local.list(kDevices);
  REQUIRE(names);
  for (const Path& file : names.value()) {
    auto text = local.read(kDevices / file.filename());
    REQUIRE(text);
    REQUIRE(fs.write_atomic(kDevices / file.filename(), text.value()));
  }
  const std::string sch =
      "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n"
      "N 0 0 100 0 {}\n"
      "C {lab_pin.sym} 0 0 0 0 {name=l1 lab=D[1:0]}\n";
  REQUIRE(fs.write_atomic("/p/bus.sch", sch));
  const schem::SearchPath search{std::vector<Path>{kDevices, Path{"/p"}}};
  schem::SymbolCache symbols;
  auto document = schem::load_document(fs, "/p/bus.sch", schem::ReadOptions{});
  REQUIRE(document);
  const schem::NetlistEnvironment environment{symbols, search, fs, nullptr, {}, 4};
  const auto r = schem::netlist(environment, document.value(), {}, hefesto::compat::CompatSettings{});
  for (const std::string bit : {"D[1]", "D[0]"}) {
    const netlist::NetEntry* entry = r.names.find_net(bit);
    INFO(bit << "\n" << r.text);
    REQUIRE(entry != nullptr);
    CHECK(entry->layout_name == "D[1:0]");
    REQUIRE(entry->wire() != nullptr);
    CHECK(entry->wire()->object == schem::ObjectRef{schem::ObjectKind::wire, 0});
  }
}
