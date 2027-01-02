// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sky130 tiled fill flow end to end on the synthetic PDK of
// flow_fixture.hpp (m13-tapeout-fill tasks.md 5.1-5.3, 7.3, 9.1): the
// output's structures and fill, the thread-count independence, the x/28
// remap, `-keep`, the session form, the spill, cancel and the tile limit,
// the user's session left alone, the "no fill over" instance.
//
// Owner: SKYFILL.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <string>
#include <vector>

#include "../flow_fixture.hpp"
#include "hefesto/cell/mag_io.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/pdk/sha256.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/cell/written.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/recipe/catalog.hpp"
#include "hefesto/tapeout/fill/sky130/tiled.hpp"
#include "hefesto/ui/state.hpp"

namespace fill = hefesto::tapeout::fill;
using fill::test::FillConsole;
using hefesto::platform::Path;

#define FLOW "[cap:tapeout-fill-and-density][req:sky130 tiled fill generation]"
#define IN_PROCESS "[cap:tapeout-fill-and-density][req:In-process execution on every platform]"

namespace {

// A 30 x 30 um chip (lambda 10 nm): a metal1 block in the middle, FIXED_BBOX
// on the chip, and a child `blk` (diff, which no fill style obstructs;
// 2 x 2 um) at (2 um, 2 um).
const std::string kChip =
    "magic\ntech sky130T\ntimestamp 1\n<< metal1 >>\nrect 1200 1200 1800 1800\n"
    "use blk blk_0\ntimestamp 1\ntransform 1 0 200 0 1 200\nbox 0 0 200 200\n"
    "<< properties >>\nstring FIXED_BBOX 0 0 3000 3000\n<< end >>\n";
const std::string kBlk = "magic\ntech sky130T\ntimestamp 1\n<< diff >>\nrect 0 0 200 200\n<< end >>\n";

void write_chip(FillConsole& c) {
  REQUIRE(c.fs().write_atomic("/work/chip.mag", kChip).ok());
  REQUIRE(c.fs().write_atomic("/work/blk.mag", kBlk).ok());
}

std::string output(FillConsole& c, const Path& path = "/work/chip_fill_pattern.gds.gz") {
  auto plain = hefesto::cell::maybe_decompress(c.file(path));
  REQUIRE(plain.ok());
  return plain.value();
}

// generate() of the default recipe on /work/chip.mag with `threads`.
std::string generate_with(FillConsole& c, unsigned threads) {
  REQUIRE(c.run("load /work/chip").ok());
  auto catalog = fill::load_catalog(
      fill::CatalogSources{&c.fs(), "sky130T", std::nullopt, Path{"/pdk/sky130T"}}, fill::Limits{});
  REQUIRE(catalog.ok());
  const fill::Recipe* recipe = fill::default_recipe(catalog.value(), "sky130T");
  REQUIRE(recipe != nullptr);
  fill::FillRequest request;
  request.session = &c.editor;
  request.top = c.editor.cells.find("chip");
  request.recipe = recipe;
  request.controls.threads = threads;
  request.host = fill::FillHost{&c.registry, nullptr, true};
  hefesto::platform::PlatformServices services = c.services.view();
  request.host.services = &services;
  request.layout = Path{"/work/chip.mag"};
  auto result = fill::generate(request);
  INFO((result.ok() ? std::string{} : result.error().code + ": " + result.error().text));
  REQUIRE(result.ok());
  CHECK(result.value().plan.tiles.size() == 4);
  return fill::test::without_dates(output(c));
}

bool overlaps(const fill::test::GdsShape& s, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1) {
  return s.x0 < x1 && x0 < s.x1 && s.y0 < y1 && y0 < s.y1;
}

}  // namespace

TEST_CASE("fillgen run fills a layout file as generate_fill_mag.py does", FLOW) {
  FillConsole c;
  write_chip(c);
  const auto run = c.run("fillgen run /work/chip.mag");
  INFO(FillConsole::first_error(run));
  REQUIRE(run.ok());
  CHECK(run.value.to_string() == "pass");
  const std::string gds = output(c);
  const auto spans = fill::structure_spans(gds);
  std::vector<std::string> names;
  for (const auto& s : spans) {
    names.push_back(s.name);
  }
  // The four tiles and the pattern cell instancing them, written last.
  REQUIRE(names.size() == 5);
  CHECK(names.back() == "chip_fill_pattern");
  std::sort(names.begin(), names.end());
  CHECK(names == std::vector<std::string>{"chip_fill_pattern", "chip_fill_pattern_0_0", "chip_fill_pattern_0_1",
                                          "chip_fill_pattern_1_0", "chip_fill_pattern_1_1"});
  const auto shapes = fill::test::gds_shapes(gds);
  REQUIRE_FALSE(shapes.empty());
  for (const auto& s : shapes) {
    CHECK(s.layer == 68);
    CHECK(s.datatype == 99);
    CHECK_FALSE(overlaps(s, 12000, 12000, 18000, 18000));  // the drawn metal1 block (nm)
  }
  // The session got the fill cell and its tiles (read-only abstracts).
  const hefesto::db::CellDef* pattern = c.editor.cells.find("chip_fill_pattern");
  REQUIRE(pattern != nullptr);
  CHECK(pattern->uses().size() == 4);
  const hefesto::db::CellDef* tile = c.editor.cells.find("chip_fill_pattern_1_1");
  REQUIRE(tile != nullptr);
  CHECK(tile->flags().vendor_gds);
  CHECK(tile->properties().find("GDS_FILE") != nullptr);
}

TEST_CASE("Tile results do not depend on the thread count", IN_PROCESS) {
  FillConsole one;
  write_chip(one);
  const std::string single = generate_with(one, 1);
  FillConsole three;
  write_chip(three);
  CHECK(generate_with(three, 3) == single);
}

TEST_CASE("x/28 from the command line", "[cap:tapeout-fill-and-density][req:Fill and density commands]") {
  FillConsole c;
  write_chip(c);
  REQUIRE(c.run("fillgen run /work/chip.mag -gds_layers x28").ok());
  const auto shapes = fill::test::gds_shapes(output(c));
  REQUIRE_FALSE(shapes.empty());
  for (const auto& s : shapes) {
    CHECK(s.layer == 36);
    CHECK(s.datatype == 28);
  }
}

TEST_CASE("fillgen run -keep writes the tile files beside the output", IN_PROCESS) {
  FillConsole c;
  write_chip(c);
  REQUIRE(c.run("fillgen run /work/chip.mag -keep -o /out").ok());
  CHECK(c.fs().exists("/out/chip_fill_pattern.gds.gz"));
  CHECK(c.fs().exists("/out/chip_fill_pattern_0_0.gds"));
  CHECK(c.fs().exists("/out/chip_fill_pattern_1_1.gds"));
  FillConsole plain;
  write_chip(plain);
  REQUIRE(plain.run("fillgen run /work/chip.mag").ok());
  CHECK_FALSE(plain.fs().exists("/work/chip_fill_pattern_0_0.gds"));
}

TEST_CASE("Spilled tile streams give the same output and are removed", IN_PROCESS) {
  FillConsole c;
  write_chip(c);
  REQUIRE(c.run("load /work/chip").ok());
  auto catalog =
      fill::load_catalog(fill::CatalogSources{&c.fs(), "sky130T", std::nullopt, Path{"/pdk/sky130T"}}, fill::Limits{});
  REQUIRE(catalog.ok());
  fill::FillRequest request;
  request.session = &c.editor;
  request.top = c.editor.cells.find("chip");
  request.recipe = fill::default_recipe(catalog.value(), "sky130T");
  hefesto::platform::PlatformServices services = c.services.view();
  request.host = fill::FillHost{&c.registry, &services, true};
  request.layout = Path{"/work/chip.mag"};
  request.controls.limits.tile_spill_bytes = 1;  // every tile goes to the project cache
  REQUIRE(fill::generate(request).ok());
  const std::string spilled = fill::test::without_dates(output(c));
  auto left = c.fs().list("/work/.hefesto/cache/tapeout-fill");
  CHECK((!left.ok() || left.value().empty()));
  FillConsole memory;
  write_chip(memory);
  CHECK(generate_with(memory, 1) == spilled);
}

TEST_CASE("The session's layout is filled as a saved one", FLOW) {
  FillConsole file;
  write_chip(file);
  REQUIRE(file.run("fillgen run /work/chip.mag").ok());
  FillConsole session;
  write_chip(session);
  REQUIRE(session.run("load /work/chip").ok());
  const auto run = session.run("fillgen run");
  INFO(FillConsole::first_error(run));
  REQUIRE(run.ok());
  CHECK(fill::test::without_dates(output(session)) == fill::test::without_dates(output(file)));
}

// Regression: `fillgen run <layout>` on a cell open with unsaved edits
// filled the file on disk but stored the session's digest, so `fillgen
// status` said current for a fill that ignored the edit (Q-TAPEOUT-317).
TEST_CASE("An unsaved layout is filled from the session, not its file", FLOW) {
  const std::vector<std::string> wire{"box values 2200 400 2600 800", "paint metal1"};
  FillConsole saved;
  write_chip(saved);
  saved.script_lines({"load /work/chip"});
  saved.script_lines(wire);
  saved.script_lines({"save"});
  REQUIRE(saved.run("fillgen run /work/chip.mag").ok());
  FillConsole unsaved;
  write_chip(unsaved);
  unsaved.script_lines({"load /work/chip"});
  unsaved.script_lines(wire);
  const auto run = unsaved.run("fillgen run /work/chip.mag");
  INFO(FillConsole::first_error(run));
  REQUIRE(run.ok());
  const std::string gds = output(unsaved);
  CHECK(fill::test::without_dates(gds) == fill::test::without_dates(output(saved)));
  for (const auto& s : fill::test::gds_shapes(gds)) {
    CHECK_FALSE(overlaps(s, 22000, 4000, 26000, 8000));  // the unsaved wire (nm)
  }
  CHECK(unsaved.run("fillgen status").value.to_string() == "current");
}

// Regression: the output of an edited cell went to the working folder when
// the cell came from a stream and so had no file of its own; TAPEOUT-FILL-08
// then found no fill_pattern file beside its layout (Q-TAPEOUT-310, -317).
TEST_CASE("Fill of a named layout is written beside it, edited or not", FLOW) {
  for (const bool edited : {false, true}) {
    INFO("edited " << edited);
    FillConsole c;
    write_chip(c);
    c.script_lines({"load /work/chip", "gds write /work/chip.gds"});
    FillConsole other;
    REQUIRE(other.fs().create_directories("/in").ok());
    REQUIRE(other.fs().write_atomic("/in/chip.gds", c.file("/work/chip.gds")).ok());
    other.script_lines({"gds read /in/chip.gds", "load chip"});
    if (edited) {
      other.script_lines({"fillgen nofill add blk_0"});
      REQUIRE(other.editor.cells.find("chip")->flags().modified);
    }
    const auto run = other.run("fillgen run /in/chip.gds");
    INFO(FillConsole::first_error(run));
    REQUIRE(run.ok());
    CHECK(other.fs().exists("/in/chip_fill_pattern.gds.gz"));
    CHECK_FALSE(other.fs().exists("chip_fill_pattern.gds.gz"));
  }
}

// Regression: an edited cell, and any layout filled from the session or by
// the shuttle export, was filled with the legacy style of `<variant>.tech`
// (x/28 on sky130) instead of the recipe's technology (Q-TAPEOUT-346).
TEST_CASE("A session layout is filled with the recipe's technology", FLOW) {
  std::string legacy = fill::test::fillt_tech();
  const std::size_t at = legacy.find("calma 68 99");
  REQUIRE(at != std::string::npos);
  legacy.replace(at, 11, "calma 36 28");
  const auto legacy_console = [&](FillConsole& c) {
    write_chip(c);
    REQUIRE(c.fs().write_atomic(fill::test::kFilltMagic / "sky130T.tech", legacy).ok());
  };
  const auto sorted_boxes = [](const std::string& gds) {
    std::vector<std::array<std::int32_t, 6>> out;
    for (const auto& s : fill::test::gds_shapes(gds)) {
      out.push_back({s.layer, s.datatype, s.x0, s.y0, s.x1, s.y1});
    }
    std::sort(out.begin(), out.end());
    return out;
  };
  const auto only_on = [](const std::string& gds, int layer, int datatype) {
    const auto shapes = fill::test::gds_shapes(gds);
    return !shapes.empty() && std::all_of(shapes.begin(), shapes.end(), [&](const auto& s) {
      return s.layer == layer && s.datatype == datatype;
    });
  };

  SECTION("a stream gets the same fill before and after an edit that touches no mask layer") {
    FillConsole file;
    legacy_console(file);
    file.script_lines({"load /work/chip", "gds write /work/chip.gds"});
    FillConsole edited;
    legacy_console(edited);
    REQUIRE(edited.fs().write_atomic("/in/chip.gds", file.file("/work/chip.gds")).ok());
    REQUIRE(file.fs().write_atomic("/in/chip.gds", file.file("/work/chip.gds")).ok());
    FillConsole fresh;
    legacy_console(fresh);
    REQUIRE(fresh.fs().write_atomic("/in/chip.gds", file.file("/work/chip.gds")).ok());
    REQUIRE(fresh.run("fillgen run /in/chip.gds").ok());
    edited.script_lines({"gds read /in/chip.gds", "load chip", "box values 0 0 100 100", "paint comment",
                         "erase comment"});
    REQUIRE(edited.editor.cells.find("chip")->flags().modified);
    const auto run = edited.run("fillgen run /in/chip.gds");
    INFO(FillConsole::first_error(run));
    REQUIRE(run.ok());
    const std::string gds = output(edited, "/in/chip_fill_pattern.gds.gz");
    CHECK(only_on(gds, 68, 99));
    CHECK(sorted_boxes(gds) == sorted_boxes(output(fresh, "/in/chip_fill_pattern.gds.gz")));
  }
  SECTION("no layout named, the cell read from .mag") {
    FillConsole c;
    legacy_console(c);
    REQUIRE(c.run("load /work/chip").ok());
    const auto run = c.run("fillgen run");
    INFO(FillConsole::first_error(run));
    REQUIRE(run.ok());
    CHECK(only_on(output(c), 68, 99));
  }
  SECTION("a named .mag layout keeps generate_fill_mag.py's style, edited or not") {
    for (const bool edited : {false, true}) {
      INFO("edited " << edited);
      FillConsole c;
      legacy_console(c);
      REQUIRE(c.run("load /work/chip").ok());
      if (edited) {
        c.script_lines({"box values 2200 400 2600 800", "paint metal1"});
      }
      REQUIRE(c.run("fillgen run /work/chip.mag").ok());
      CHECK(only_on(output(c), 36, 28));
    }
  }
}

TEST_CASE("gds write keeps the fill status of a layout with fill for the sign-off run",
          "[cap:tapeout-signoff-checklist][req:Density, fill and seal ring items]") {
  FillConsole c;
  write_chip(c);
  c.script_lines({"load /work/chip", "gds write /work/plain.gds"});
  CHECK(c.editor.written_layouts == nullptr);  // no fill: nothing read back or kept
  c.script_lines({"fillgen run /work/chip.mag", "gds write /work/chip.gds"});
  REQUIRE(c.editor.written_layouts != nullptr);
  const auto first = c.editor.written_layouts;
  REQUIRE(first->entries.size() == 1);
  const std::string text = c.file("/work/chip.gds");
  hefesto::pdk::Sha256 hash;
  hash.update(text);
  const std::string sha = hash.finish_hex();
  CHECK(first->entries[0].size == text.size());
  CHECK(first->entries[0].sha256 == sha);
  CHECK(first->entries[0].status == fill::FillStatus::current);
  CHECK(text.find("HEFESTO_FILL_DIGEST") == std::string::npos);  // the stream is as before
  // An edit after the fill: the next write is stale, the first keeps its record.
  c.script_lines({"box values 2200 400 2600 800", "paint metal1", "gds write /work/later.gds"});
  REQUIRE(c.editor.written_layouts->entries.size() == 2);
  CHECK(c.editor.written_layouts->entries[1].status == fill::FillStatus::stale);
  CHECK(c.editor.written_layouts->find(sha)->status == fill::FillStatus::current);
  CHECK(first->entries.size() == 1);  // a run's copy does not change
  // The run uses them by SHA-256.
  REQUIRE(c.fs()
              .write_atomic("/work/p.json", R"({"id": "p", "version": 1, "pdk": {"family": "sky130",
                  "variants": ["sky130T"]}, "requires": {"fill": true}, "checks": [{"id": "top-cell"}, {"id": "fill"}]})")
              .ok());
  const auto blocking = [&](const std::string& file) {
    const auto run = c.run("signoff run -profile /work/p.json -out /work/so " + file);
    INFO(FillConsole::first_error(run));
    REQUIRE(run.ok());
    return run.value.to_string();
  };
  // `layers` always blocks here (the synthetic PDK has no .lyp); the fill item only when stale.
  CHECK(blocking("/work/chip.gds").find("fill") == std::string::npos);
  CHECK(blocking("/work/later.gds").find("fill") != std::string::npos);
  // The list is bounded, and a path holds one entry.
  for (int i = 0; i < 20; ++i) {
    REQUIRE(c.run("gds write /work/n" + std::to_string(i) + ".gds").ok());
  }
  REQUIRE(c.run("gds write /work/n19.gds").ok());
  CHECK(c.editor.written_layouts->entries.size() == fill::WrittenLayouts::kMax);
  CHECK(c.editor.written_layouts->entries.back().path == Path{"/work/n19.gds"});
}

TEST_CASE("Cancelling before apply leaves the layout unchanged",
          "[cap:tapeout-fill-and-density][req:In-process execution on every platform]") {
  FillConsole c;
  write_chip(c);
  REQUIRE(c.run("load /work/chip").ok());
  hefesto::ui::state(c.editor).interrupt_pending.store(true);
  const auto run = c.run("fillgen run /work/chip.mag");
  hefesto::ui::state(c.editor).interrupt_pending.store(false);
  REQUIRE_FALSE(run.ok());
  CHECK(FillConsole::first_code(run) == fill::codes::kFillCancelled);
  CHECK(c.editor.cells.find("chip_fill_pattern") == nullptr);
  CHECK_FALSE(c.fs().exists("/work/chip_fill_pattern.gds.gz"));
}

TEST_CASE("Too many fill tiles stop the run before any tile",
          "[cap:tapeout-fill-and-density][req:Fill and density input limits]") {
  FillConsole c;
  write_chip(c);
  REQUIRE(c.run("load /work/chip").ok());
  auto catalog =
      fill::load_catalog(fill::CatalogSources{&c.fs(), "sky130T", std::nullopt, Path{"/pdk/sky130T"}}, fill::Limits{});
  REQUIRE(catalog.ok());
  fill::FillRequest request;
  request.session = &c.editor;
  request.top = c.editor.cells.find("chip");
  request.recipe = fill::default_recipe(catalog.value(), "sky130T");
  hefesto::platform::PlatformServices services = c.services.view();
  request.host = fill::FillHost{&c.registry, &services, true};
  request.layout = Path{"/work/chip.mag"};
  request.controls.limits.max_fill_tiles = 3;  // the chip has 4
  const auto result = fill::generate(request);
  REQUIRE_FALSE(result.ok());
  CHECK(result.error().code == fill::codes::kFillLimit);
  CHECK_FALSE(c.fs().exists("/work/chip_fill_pattern.gds.gz"));
}

TEST_CASE("The fill's technology does not disturb the user's session", FLOW) {
  FillConsole c;
  write_chip(c);
  REQUIRE(c.run("cif ostyle gdsii").ok());
  const auto* tech_before = c.editor.technology.get();
  const auto style_before = c.editor.mask.output_styles.current;
  REQUIRE(c.run("fillgen run /work/chip.mag").ok());
  CHECK(c.editor.technology.get() == tech_before);
  CHECK(c.editor.mask.output_styles.current == style_before);
  CHECK(c.editor.cells.find("chip_fill_pattern_0_0_flat") == nullptr);
}

TEST_CASE("Analog block protected", "[cap:tapeout-fill-and-density][req:Fill blockage and protected regions]") {
  FillConsole c;
  write_chip(c);
  REQUIRE(c.run("load /work/chip").ok());
  REQUIRE(c.run("fillgen nofill add blk_0").ok());
  REQUIRE(c.run("fillgen run /work/chip.mag").ok());
  const auto shapes = fill::test::gds_shapes(output(c));
  REQUIRE_FALSE(shapes.empty());
  for (const auto& s : shapes) {
    CHECK_FALSE(overlaps(s, 2000, 2000, 4000, 4000));  // blk_0's box (nm)
  }
  // Without the mark the fill covers the block: nothing in the style obstructs diff.
  FillConsole open;
  write_chip(open);
  REQUIRE(open.run("fillgen run /work/chip.mag").ok());
  bool covered = false;
  for (const auto& s : fill::test::gds_shapes(output(open))) {
    covered = covered || overlaps(s, 2000, 2000, 4000, 4000);
  }
  CHECK(covered);
}
