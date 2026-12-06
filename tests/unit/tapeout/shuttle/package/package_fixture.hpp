// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared fixtures of the PACKAGE tests (openspec/changes/m13-tapeout-shuttle
// tasks.md 6-8): built-in profiles, a scratch folder removed at the end, a
// session with a two-metal technology and a GDS output style at 1 nm, a
// Tiny Tapeout top with its ports, and an in-memory unzip helper.
//
// Owner: PACKAGE.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <zlib.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/label.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/lef/tech/table.hpp"
#include "hefesto/mask/style/style.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"
#include "hefesto/tapeout/shuttle/profile/reader.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/source.hpp"
#include "hefesto/tech/technology.hpp"

#define PACKAGE_TAGS(req) "[cap:tapeout-shuttle-packages][req:" req "]"

namespace shuttle_package_test {

namespace shuttle = hefesto::tapeout::shuttle;
namespace db = hefesto::db;
namespace tech = hefesto::tech;
namespace mask = hefesto::mask;
namespace fs = std::filesystem;

inline shuttle::ProgramProfile builtin(std::string_view id) {
  for (const shuttle::EmbeddedProfile& asset : shuttle::embedded_profiles()) {
    if (asset.name == std::string{id} + ".json") {
      auto profile = shuttle::read_profile(asset.json);
      REQUIRE(profile.ok());
      return profile.value();
    }
  }
  FAIL("no built-in profile " << id);
  return {};
}

inline std::string read_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

inline void write_file(const fs::path& path, std::string_view text) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out << text;
}

/// A fresh folder under the system temporary directory, removed at the end.
struct Scratch {
  fs::path root;
  Scratch() {
    std::random_device rd;
    root = fs::temp_directory_path() / ("hefesto-shuttle-pkg-" + std::to_string(rd()) + std::to_string(rd()));
    fs::create_directories(root);
  }
  Scratch(const Scratch&) = delete;
  Scratch& operator=(const Scratch&) = delete;
  ~Scratch() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
  [[nodiscard]] fs::path operator/(std::string_view rel) const { return root / std::string{rel}; }
};

/// The relative paths of every regular file below `root`, sorted.
inline std::vector<std::string> tree(const fs::path& root) {
  std::vector<std::string> out;
  std::error_code ec;
  for (const auto& e : fs::recursive_directory_iterator(root, ec)) {
    if (e.is_regular_file()) {
      out.push_back(fs::relative(e.path(), root).generic_string());
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}

/// A session with metal1/metal2, a GDS output style (1 unit = 1 nm,
/// metal1 -> 68/20, metal2 -> 69/20) and magic-compat as given.
struct Session {
  hefesto::editor::EditorState ed;
  std::shared_ptr<const tech::Technology> technology;
  hefesto::compat::CompatSettings compat;
  tech::TileType m1 = 0;
  tech::TileType m2 = 0;

  explicit Session(bool magic_compat = true) {
    tech::TechnologyBuilder b;
    b.set_name("shuttletest");
    REQUIRE(b.add_plane("metal1").ok());
    REQUIRE(b.add_plane("metal2").ok());
    m1 = b.add_type("metal1", "m1").value();
    m2 = b.add_type("metal2", "m2").value();
    technology = b.finalize().value();
    ed.technology = technology;
    compat.magic_compat = magic_compat;
    ed.drc.compat = &compat;
    mask::OutputStyle style;
    style.name = "gdsii";
    style.scale.scale_factor = 1;
    style.scale.expander = 1;
    add_layer(style, "M1", m1, mask::GdsLayer{68, 20});
    add_layer(style, "M2", m2, mask::GdsLayer{69, 20});
    auto shared = std::make_shared<const mask::OutputStyle>(style);
    ed.mask.output_styles.styles = {shared};
    ed.mask.output_styles.base = {shared};
    ed.mask.output_styles.current = 0;
    for (const auto& [name, type] : {std::pair{"met1", m1}, std::pair{"met2", m2}}) {
      hefesto::lef::LayerRecord record;
      record.layer_class = hefesto::lef::LayerClass::route;
      record.type = type;
      record.canonical_name = name;
      ed.lefdef.layers.add(name, record);
    }
  }

  static void add_layer(mask::OutputStyle& style, std::string name, tech::TileType type, mask::GdsLayer gds) {
    mask::OutputLayer l;
    l.name = std::move(name);
    mask::LayerOp op;
    op.kind = mask::OpKind::op_or;
    op.types.set(type);
    l.ops.push_back(op);
    l.gds = gds;
    style.layers.push_back(std::move(l));
    style.radius = style.compute_halo();
  }

  db::CellDef& cell(const std::string& name) {
    auto made = ed.cells.create(name, technology->plane_count());
    REQUIRE(made.ok());
    made.value()->flags().available = true;
    return *made.value();
  }

  void paint(db::CellDef& def, tech::TileType type, const db::Rect& r) {
    REQUIRE(db::paint_type(def, *technology, r, type).ok());
    db::recompute_bbox(def);
  }

  void port(db::CellDef& def, const std::string& name, db::PortClass port_class, std::uint32_t index,
            db::PortUse use = db::PortUse::default_use) {
    db::Label l;
    l.text = name;
    l.type = m2;
    const auto x = static_cast<db::Coord>(index) * 40;
    l.rect = db::Rect{x, 1000, x + 10, 1010};
    paint(def, m2, db::Rect{x, 1000, x + 10, 1010});  // one island per port
    l.port_directions = db::kPortNorth;
    l.port_class = port_class;
    l.port_use = use;
    l.port_index = index;
    def.labels().push_back(l);
  }

  void place(db::CellDef& parent, db::CellDef& child, const std::string& id) {
    db::PlaceOptions o;
    o.id = id;
    REQUIRE(db::place(parent, child, o).ok());
    db::recompute_bbox(parent);
  }

  /// A Tiny Tapeout digital top: an inverter subcell and the template's ports.
  db::CellDef& tt_top(const std::string& name) {
    db::CellDef& inv = cell("inv");
    paint(inv, m1, db::Rect{0, 0, 400, 800});
    db::CellDef& top = cell(name);
    paint(top, m1, db::Rect{0, 0, 2000, 100});
    place(top, inv, "inv_0");
    std::uint32_t index = 0;
    for (const char* bus : {"ui_in", "uo_out", "uio_in", "uio_out", "uio_oe"}) {
      const bool output = std::string_view{bus}.starts_with("uo") || std::string_view{bus} == "uio_oe" ||
                          std::string_view{bus} == "uio_out";
      for (int bit = 0; bit < 8; ++bit) {
        port(top, std::string{bus} + "[" + std::to_string(bit) + "]",
             output ? db::PortClass::output : db::PortClass::input, index++);
      }
    }
    for (const char* name1 : {"ena", "clk", "rst_n"}) {
      port(top, name1, db::PortClass::input, index++);
    }
    port(top, "VGND", db::PortClass::bidirectional, index++, db::PortUse::ground);
    port(top, "VDPWR", db::PortClass::bidirectional, index++, db::PortUse::power);
    db::recompute_bbox(top);
    return top;
  }
};

/// The entries of a ZIP archive, inflated (path -> bytes); FAILs on a
/// malformed archive.
inline std::map<std::string, std::string> unzip(const std::string& zip) {
  const auto u16 = [&zip](std::size_t at) {
    return static_cast<std::uint32_t>(static_cast<unsigned char>(zip[at])) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(zip[at + 1])) << 8U);
  };
  const auto u32 = [&u16](std::size_t at) { return u16(at) | (u16(at + 2) << 16U); };
  REQUIRE(zip.size() >= 22);
  const std::size_t eocd = zip.size() - 22;
  REQUIRE(u32(eocd) == 0x06054b50U);
  const std::uint32_t entries = u16(eocd + 10);
  std::size_t at = u32(eocd + 16);
  std::map<std::string, std::string> out;
  for (std::uint32_t i = 0; i < entries; ++i) {
    REQUIRE(u32(at) == 0x02014b50U);
    const std::uint32_t compressed = u32(at + 20);
    const std::uint32_t size = u32(at + 24);
    const std::uint32_t name_length = u16(at + 28);
    const std::uint32_t local = u32(at + 42);
    const std::string name = zip.substr(at + 46, name_length);
    const std::size_t data = local + 30 + u16(local + 26) + u16(local + 28);
    std::string bytes(size, '\0');
    z_stream zs{};
    REQUIRE(inflateInit2(&zs, -15) == Z_OK);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast): zlib
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(zip.data() + data));
    zs.avail_in = compressed;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): zlib
    zs.next_out = reinterpret_cast<Bytef*>(bytes.data());
    zs.avail_out = size;
    const int status = inflate(&zs, Z_FINISH);
    inflateEnd(&zs);
    REQUIRE((status == Z_STREAM_END || size == 0));
    out[name] = bytes;
    at += 46 + name_length + u16(at + 30) + u16(at + 32);
  }
  return out;
}

}  // namespace shuttle_package_test
