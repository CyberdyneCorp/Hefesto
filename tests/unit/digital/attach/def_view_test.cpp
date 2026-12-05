// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// DEF view inspection (digital-flow-block-import "DEF view inspection";
// tasks.md 4.8; golden DF-IMP-12): the block's `def` view read with net
// labels into the read-only cell `<name>__def`, using the PDK variant's
// technology LEF and standard-cell LEFs, without touching the block cell,
// and never saved (hook H2). A hand-made PDK variant folder and block
// folder in a scratch directory stand in for the PDK store and the
// project.
// Owner: PLACE.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/cell/mag_io.hpp"
#include "hefesto/digital/block/attach/attach.hpp"
#include "hefesto/digital/codes.hpp"
#include "place/place_fixture.hpp"

namespace db = hefesto::db;
namespace digital = hefesto::digital;
using digital::test::PlaceSession;
using digital::test::Scratch;

namespace {

constexpr std::string_view kTechLef = R"(VERSION 5.7 ;
BUSBITCHARS "[]" ;
DIVIDERCHAR "/" ;
UNITS
  DATABASE MICRONS 1000 ;
END UNITS
MANUFACTURINGGRID 0.005 ;
LAYER met1
  TYPE ROUTING ;
  DIRECTION HORIZONTAL ;
  WIDTH 0.14 ;
END met1
LAYER met2
  TYPE ROUTING ;
  DIRECTION VERTICAL ;
  WIDTH 0.14 ;
END met2
END LIBRARY
)";

constexpr std::string_view kCellLef = R"(VERSION 5.7 ;
MACRO sc_inv
  CLASS CORE ;
  ORIGIN 0 0 ;
  SIZE 1 BY 2 ;
  PIN A
    DIRECTION INPUT ;
    PORT
      LAYER met1 ;
        RECT 0.1 0.1 0.3 0.3 ;
    END
  END A
END sc_inv
END LIBRARY
)";

constexpr std::string_view kDef = R"(VERSION 5.8 ;
DIVIDERCHAR "/" ;
BUSBITCHARS "[]" ;
DESIGN def_spm ;
UNITS DISTANCE MICRONS 1000 ;
DIEAREA ( 0 0 ) ( 10000 10000 ) ;
COMPONENTS 1 ;
- u1 sc_inv + PLACED ( 1000 1000 ) N ;
END COMPONENTS
NETS 1 ;
- net1 ( u1 A )
  + ROUTED met1 140 ( 1000 5000 ) ( 8000 5000 ) ;
END NETS
END DESIGN
)";

struct DefFixture {
  Scratch pdk;
  Scratch project;
  digital::DefViewOptions options;

  explicit DefFixture(PlaceSession& s) {
    const auto lib = pdk.dir / "sky130A" / "libs.ref" / "sky130_fd_sc_hd";
    digital::test::write_file(lib / "techlef" / "sky130_fd_sc_hd__min.tlef", "VERSION 5.7 ;\nEND LIBRARY\n");
    digital::test::write_file(lib / "techlef" / "sky130_fd_sc_hd__nom.tlef", kTechLef);
    digital::test::write_file(lib / "lef" / "sky130_fd_sc_hd.lef", kCellLef);
    digital::test::write_file(project.dir / "def" / "def_spm.def", kDef);
    digital::BlockRecord record;
    record.name = "def_spm";
    record.dir = project.dir;
    digital::Manifest m;
    m.name = "def_spm";
    m.pdk = digital::PdkInfo{"sky130A", "test", std::string{"sky130_fd_sc_hd"}};
    digital::ViewEntry def;
    def.files = {digital::ViewFile{"def/def_spm.def", std::string(64, '0'), kDef.size()}};
    m.views = {{"def", def}};
    record.manifest = m;
    digital::block_store(s.editor).put(std::move(record));
    options.variant_dir = pdk.dir / "sky130A";
  }
};

}  // namespace

TEST_CASE("The PDK LEFs are the nominal technology LEF, then the cell LEFs",
          "[cap:digital-flow-block-import][req:DEF view inspection]") {
  PlaceSession s;
  const DefFixture f{s};
  hefesto::platform::LocalFileSystem fs;
  const auto lefs = digital::pdk_def_lefs(fs, *f.options.variant_dir, "sky130_fd_sc_hd");
  REQUIRE(lefs.size() == 2);
  CHECK(lefs[0].filename() == "sky130_fd_sc_hd__nom.tlef");
  CHECK(lefs[1].filename() == "sky130_fd_sc_hd.lef");
  CHECK(digital::def_view_name("spm") == "spm__def");
}

TEST_CASE("Open the DEF of a block", "[cap:digital-flow-block-import][req:DEF view inspection][golden:DF-IMP-12]") {
  PlaceSession s;
  const DefFixture f{s};
  db::CellDef* block = s.block("def_spm", db::Rect{0, 0, 1000, 1000}, digital::test::spm_ports());
  const auto labels_before = block->labels();
  const auto bbox_before = block->bbox();
  const auto opened = digital::open_def_view(s.editor, "def_spm", f.options);
  INFO((opened.ok() ? std::string{} : opened.error().text));
  REQUIRE(opened.ok());
  db::CellDef* view = opened.value();
  CHECK(view->name() == "def_spm__def");
  CHECK(view->flags().no_edit);
  CHECK(view->properties().find(digital::kDefViewProperty) != nullptr);
  CHECK(hefesto::cell::is_block_cell(*view));  // never saved as .mag (hook H2)
  bool net_label = false;
  for (const db::Label& l : view->labels()) {
    net_label = net_label || l.text == "net1";
  }
  CHECK(net_label);
  CHECK(db::find_use(*view, "u1") != nullptr);
  // The block itself is unchanged.
  CHECK(block->labels() == labels_before);
  CHECK(block->bbox() == bbox_before);
  CHECK(block->uses().empty());
  // Opening again returns the open cell.
  const auto again = digital::open_def_view(s.editor, "def_spm", f.options);
  REQUIRE(again.ok());
  CHECK(again.value() == view);
}

TEST_CASE("A block without a def view cannot be inspected",
          "[cap:digital-flow-block-import][req:DEF view inspection]") {
  PlaceSession s;
  s.manifest("def_none");
  const auto opened = digital::open_def_view(s.editor, "def_none", digital::DefViewOptions{});
  REQUIRE_FALSE(opened.ok());
  CHECK(opened.error().code == digital::codes::kBadManifest);
}
