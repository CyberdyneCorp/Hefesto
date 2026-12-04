// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fixture of the PLACE workstream tests (digital place/, supply/, attach/,
// hooks_place/): a session over every command with a small technology
// loaded from memory (metal1, metal2 and their contact; a cifoutput style
// of 5 nm internal units with a 5 nm manufacturing grid, as the spec's
// sky130 examples; a `lef` section naming met1/met2 routing layers), and
// hand-built block cells: HEFESTO_BLOCK, no_edit, LEFview and LEF-ordered
// port labels with their USE, as the IMPORT representations leave them.
// Manifests are filled directly into the session's block store.
//
// Owner: PLACE.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>
#include <vector>

#include "digital_fixture.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/label.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/digital/block/properties.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::digital::test {

inline constexpr std::string_view kPlaceTech = R"(tech
    format 35
    placetest
end

planes
    metal1,m1
    metal2,m2
end

types
    metal1    metal1,m1
    metal1    m2contact,m2c
    metal2    metal2,m2
end

contact
    m2c  metal1 metal2
end

styles
    styletype mos
end

compose
end

connect
    metal1,m2c metal1,m2c
    metal2,m2c metal2,m2c
end

cifoutput
style gds
    scalefactor 5 nanometers
    gridlimit 5
    layer M1 metal1,m2c
        calma 68 20
    layer M2 metal2,m2c
        calma 69 20
end

cifinput
end

drc
    width metal1 2 "metal1 width < 2"
    width metal2 2 "metal2 width < 2"
end

lef
    routing metal1 met1
    routing metal2 met2
    cut m2c via1
end

extract
end
)";

/// One port of a hand-built block: name, LEF use and geometry.
struct Port {
  std::string name;
  db::PortUse use = db::PortUse::signal;
  std::string layer = "metal1";
  db::Rect rect;
};

struct PlaceSession : Session {
  db::CellDef* top = nullptr;

  explicit PlaceSession(bool magic_compat = true) : Session(magic_compat, /*in_memory=*/true) {
    REQUIRE(services.view().files.write_atomic("/t/place.tech", std::string{kPlaceTech}).ok());
    const auto loaded = run("tech load /t/place.tech -noprompt");
    INFO((loaded.diagnostics.empty() ? std::string{} : loaded.diagnostics.back().text));
    REQUIRE(loaded.ok());
    editor.drc.compat = &project.compat;
    top = cell("top");
    editor.edit_cell = top;
    editor.edit_root = top;
    REQUIRE(editor.windows.open_frame(top).ok());
  }

  [[nodiscard]] tech::TileType type(std::string_view name) const {
    const auto found = editor.technology->find_type(name);
    REQUIRE(found.ok());
    return *found.id;
  }

  db::CellDef* cell(const std::string& name) {
    auto made = editor.cells.create(name, editor.technology->plane_count());
    REQUIRE(made.ok());
    made.value()->flags().available = true;
    return made.value();
  }

  void paint(db::CellDef& def, std::string_view layer, const db::Rect& r) {
    REQUIRE(db::paint(def, *editor.technology, r, type(layer)).ok());
    db::recompute_bbox(def, true);
  }

  void label(db::CellDef& def, const std::string& text, std::string_view layer, const db::Rect& r) {
    db::Label l;
    l.text = text;
    l.type = type(layer);
    l.rect = r;
    def.labels().push_back(l);
  }

  /// A block top cell as a representation leaves it: obstruction paint over
  /// `box` on metal1 is left out (the abstract has only pins), the ports in
  /// `ports` order (port index 1..n) with their paint, FIXED_BBOX = `box`,
  /// HEFESTO_BLOCK, LEFview and no_edit.
  db::CellDef* block(const std::string& name, const db::Rect& box, const std::vector<Port>& ports) {
    db::CellDef* def = cell(name);
    std::uint32_t index = 1;
    for (const Port& p : ports) {
      paint(*def, p.layer, p.rect);
      db::Label l;
      l.text = p.name;
      l.type = type(p.layer);
      l.rect = p.rect;
      l.port_directions = db::kPortNorth | db::kPortEast | db::kPortSouth | db::kPortWest;
      l.port_use = p.use;
      l.port_index = index++;
      def->labels().push_back(l);
    }
    db::set_property(*def, "FIXED_BBOX", db::PropertyValue{db::DimensionList{{box.x0, box.y0, box.x1, box.y1}}});
    db::set_property(*def, kBlockProperty, db::PropertyValue{name});
    db::set_property(*def, kLefViewProperty, db::PropertyValue{std::string{"TRUE"}});
    db::recompute_bbox(*def, true);
    def->flags().no_edit = true;
    return def;
  }

  db::CellUse* place(db::CellDef& parent, db::CellDef& child, const db::Transform& t, const std::string& id) {
    db::PlaceOptions po;
    po.transform = t;
    po.id = id;
    auto use = db::place(parent, child, po);
    REQUIRE(use.ok());
    db::recompute_bbox(parent, true);
    return use.value();
  }

  /// Closes the undo step the fixture's direct edits went into, so that the
  /// next command's `undo` takes back that command only.
  void settle() { (void)editor.undo.close_step("setup"); }

  /// A manifest for `name` in the session's block store (no folder).
  void manifest(const std::string& name, const std::string& halo = "0") {
    BlockRecord record;
    record.name = name;
    Manifest m;
    m.name = name;
    m.halo = halo;
    m.pdk = PdkInfo{"sky130A", "test", std::string{"sky130_fd_sc_hd"}};
    record.manifest = m;
    record.loaded = true;
    block_store(editor).put(std::move(record));
  }
};

/// The `spm` block of the spec scenarios: VPWR, VGND then signal pins.
inline std::vector<Port> spm_ports() {
  return {
      {"VPWR", db::PortUse::power, "metal1", db::Rect{0, 900, 100, 1000}},
      {"VGND", db::PortUse::ground, "metal1", db::Rect{0, 0, 100, 100}},
      {"a", db::PortUse::signal, "metal2", db::Rect{900, 400, 1000, 500}},
  };
}

inline std::string texts(const cmd::CommandResult& r) {
  std::string out;
  for (const auto& d : r.diagnostics) {
    out += d.code + ": " + d.text + "\n";
  }
  return out;
}

}  // namespace hefesto::digital::test
