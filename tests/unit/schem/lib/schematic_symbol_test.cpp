// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Schematics used as symbols (capability schematic-symbols-and-libraries
// "Schematic used as symbol"), built from hand-made documents; the recursion
// limit runs through the symbol cache once FORMAT's reader lands.
//
// Owner: SYMLIB.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/schem/file/properties.hpp"
#include "hefesto/schem/file/read_write.hpp"
#include "hefesto/schem/file/transform.hpp"
#include "hefesto/schem/lib/schematic_symbol.hpp"
#include "hefesto/schem/lib/symbol_cache.hpp"
#include "sanitizers.hpp"

namespace schem = hefesto::schem;
namespace diag = hefesto::diag;
namespace platform = hefesto::platform;

namespace {

constexpr const char* kSchematicSymbol = "[cap:schematic-symbols-and-libraries][req:Schematic used as symbol]";

schem::Symbol port_symbol(const char* type) {
  schem::Symbol symbol;
  symbol.document.kind = schem::FileKind::symbol;
  symbol.document.globals.k = std::string{"type="} + type + " template=\"name=p1 lab=xxx\"";
  symbol.document.boxes.push_back({5, {-2.5, -2.5}, {2.5, 2.5}, "name=p dir=in"});
  symbol.document.lines.push_back({4, {0, 0}, {20, 0}, ""});
  symbol.pins = schem::make_symbol("", "", symbol.document).pins;
  return symbol;
}

struct Library {
  std::map<std::string, schem::Symbol> symbols;
  schem::Symbol missing;

  Library() {
    missing.placeholder = true;
    symbols["ipin.sym"] = port_symbol("ipin");
    symbols["opin.sym"] = port_symbol("opin");
    symbols["title.sym"] = port_symbol("logo");
  }

  [[nodiscard]] schem::NestedResolver resolver() const {
    return [this](const schem::InstanceRecord& instance, const schem::Document&) -> schem::NestedTarget {
      const auto it = symbols.find(instance.symbol);
      return {nullptr, it == symbols.end() ? &missing : &it->second};
    };
  }
};

schem::Document inverter() {
  schem::Document sch;
  sch.globals.k = "type=subcircuit format=\"@name @pinlist @symname\"";
  sch.lines.push_back({4, {0, 0}, {10, 10}, ""});
  sch.wires.push_back({{0, 0}, {50, 0}, "lab=A"});
  sch.texts.push_back({"INV", {0, -20}, 0, 0, 0.4, 0.4, ""});
  sch.texts.push_back({"W=@W", {0, -30}, 0, 0, 0.4, 0.4, "name=M1"});            // floater: dropped
  sch.boxes.push_back({4, {0, 0}, {5, 5}, "symbol_ignore=true"});                // dropped
  sch.instances.push_back({"ipin.sym", {100, 200}, 1, 0, "name=p1 lab=A"});
  sch.instances.push_back({"opin.sym", {300, 200}, 0, 1, "name=p2 lab=Y"});
  sch.instances.push_back({"title.sym", {0, 0}, 0, 0, "name=l1"});               // logo: left out
  return sch;
}

}  // namespace

TEST_CASE("a schematic used as a symbol takes its K record, graphics and wires", kSchematicSymbol) {
  const Library library;
  const schem::Document sch = inverter();
  const schem::Symbol symbol = schem::schematic_symbol("inv.sch", "/lib/inv.sch", sch, library.resolver(), nullptr);
  CHECK(symbol.document.kind == schem::FileKind::symbol);
  CHECK(symbol.property() == sch.globals.k);
  CHECK(symbol.file == "/lib/inv.sch");
  CHECK(symbol.document.path == "/lib/inv.sch");
  // The wire is a layer-1 line after the schematic's own line.
  REQUIRE(symbol.document.lines.size() >= 2);
  CHECK(symbol.document.lines[0] == sch.lines[0]);
  CHECK(symbol.document.lines[1] == schem::LineRecord{1, {0, 0}, {50, 0}, "lab=A"});
}

TEST_CASE("instances inside are drawn transformed and their pin boxes move to layer 7", kSchematicSymbol) {
  Library library;
  library.symbols["buf.sym"] = port_symbol("primitive");  // not a port: drawn with its own graphics
  schem::Document sch;
  sch.instances.push_back({"buf.sym", {100, 200}, 1, 0, "name=x1"});
  sch.instances.push_back({"buf.sym", {300, 200}, 0, 1, "name=x2"});
  sch.instances.push_back({"title.sym", {0, 0}, 0, 0, "name=l1"});  // logo: left out
  const schem::Symbol symbol = schem::schematic_symbol("s.sch", "/lib/s.sch", sch, library.resolver(), nullptr);
  REQUIRE(symbol.document.lines.size() == 2);
  // x1 at (100,200) r=1: its line (0,0)-(20,0) becomes (100,200)-(100,220).
  CHECK(symbol.document.lines[0] == schem::LineRecord{4, {100, 200}, {100, 220}, ""});
  // x2 at (300,200) flipped: (0,0)-(20,0) becomes (300,200)-(280,200).
  CHECK(symbol.document.lines[1] == schem::LineRecord{4, {300, 200}, {280, 200}, ""});
  int nested_pins = 0;
  for (const auto& box : symbol.document.boxes) nested_pins += box.layer == 7 ? 1 : 0;
  CHECK(nested_pins == 2);
}

// M8 round 8 (SCHEM-RT-05): a level-0 pin instance draws the fixed pin
// drawing, not its own symbol's line and pin box, in both modes.
TEST_CASE("pin instances draw the pin drawing instead of their own graphics", kSchematicSymbol) {
  const Library library;
  for (const bool compat : {true, false}) {
    INFO("xschem-compat " << compat);
    const schem::Symbol symbol = schem::schematic_symbol("inv.sch", "/lib/inv.sch", inverter(), library.resolver(),
                                                         nullptr, nullptr, {}, compat);
    const schem::Placement ipin{{100, 200}, 1, 0};
    const schem::Placement opin{{300, 200}, 0, 1};
    REQUIRE(symbol.document.lines.size() == 6);  // own line, the wire, two arrows per pin
    CHECK(symbol.document.lines[2] == schem::LineRecord{7, schem::transform_point(ipin, {10, -2.5}),
                                                        schem::transform_point(ipin, {12.5, 0}), ""});
    CHECK(symbol.document.lines[3] == schem::LineRecord{7, schem::transform_point(ipin, {10, 2.5}),
                                                        schem::transform_point(ipin, {12.5, 0}), ""});
    CHECK(symbol.document.lines[4] == schem::LineRecord{7, schem::transform_point(opin, {-12.5, -2.5}),
                                                        schem::transform_point(opin, {-10, 0}), ""});
    for (const auto& box : symbol.document.boxes) CHECK(box.layer != 7);  // no pin box of the port symbols
    REQUIRE(symbol.document.texts.size() == 3);
    CHECK(symbol.document.texts[1].text == "%A");
    CHECK(symbol.document.texts[1].origin == schem::transform_point(ipin, {3.75, -16.25}));
    CHECK(symbol.document.texts[2].text == "%Y");
    CHECK(symbol.document.texts[2].origin == schem::transform_point(opin, {-3.75, -16.25}));
    const schem::TextOrientation flipped = schem::transform_text(opin, 0, 1);
    CHECK(symbol.document.texts[2].flip == flipped.flip);
  }
}

TEST_CASE("texts of nested levels are translated once", kSchematicSymbol) {
  const schem::InstanceRecord outer{"blk.sch", {0, 0}, 0, 0, "name=x1 W=WOUT"};
  const schem::InstanceRecord inner{"lib/res.sym", {0, 0}, 0, 0, "name=R1 value=W m=@m L=\"\""};
  const std::vector<const schem::InstanceRecord*> one{&inner};
  const std::vector<const schem::InstanceRecord*> two{&outer, &inner};
  CHECK(schem::translate_nested_text("@name @value", one) == "%R1 %W");
  CHECK(schem::translate_nested_text("@value", two) == "%WOUT");   // looked up again as a key of x1
  CHECK(schem::translate_nested_text("@name", two) == "%R1");      // x1 has no key R1
  CHECK(schem::translate_nested_text("@nokey=1", one) == "");  // removed: `=1` is part of the token
  CHECK(schem::translate_nested_text("a @nokey b", one) == "a  b");
  CHECK(schem::translate_nested_text("%nokey %name", one) == "%nokey %R1");
  CHECK(schem::translate_nested_text("@@P @#0:net_name x", one) == "  x");
  CHECK(schem::translate_nested_text("@spice_get_voltage", one) == "@spice_get_voltage");
  CHECK(schem::translate_nested_text("@symname @path", two) == "res x1.");
  CHECK(schem::translate_nested_text("@name@value\\n", one) == "%R1%W\\n");
  CHECK(schem::translate_nested_text("@L", one) == "");  // an empty value is no value
  CHECK(schem::translate_nested_text("@name", {}) == "@name");  // level 0: unchanged
}

TEST_CASE("Other attributes of a generated pin, xschem-compat OFF", kSchematicSymbol) {
  const Library library;
  schem::Document blk;
  blk.instances.push_back({"ipin.sym", {0, 0}, 0, 0, "name=p1 lab=IN a=1 sig_type=\"x y\""});
  const auto pin_props = [&](bool compat) {
    const schem::Symbol symbol =
        schem::schematic_symbol("blk.sch", "/lib/blk.sch", blk, library.resolver(), nullptr, nullptr, {}, compat);
    REQUIRE(symbol.pins.size() == 1);
    return symbol.pins[0].box.props;
  };
  CHECK(pin_props(false) == "name=IN dir=in   a=1 sig_type=\"x y\"");
  CHECK(pin_props(true) == "name=IN dir=in    sig_type=x y");
  blk.instances[0].props = "name=p1 lab=IN";
  CHECK(pin_props(false) == "name=IN dir=in  ");
  CHECK(pin_props(true) == "name=IN dir=in  ");
  blk.instances[0].props = "name=p1 lab=IN spiceprefix=X model=m b";
  CHECK(pin_props(false) == "name=IN dir=in     b");
  CHECK(pin_props(true) == "name=IN dir=in     ");
}

namespace {

std::string golden_file(const std::string& relative) {
  std::ifstream in(std::string{HEFESTO_SOURCE_DIR} + "/tests/golden/SCHEM/cases/SCHEM-RT-05/" + relative,
                   std::ios::binary);
  REQUIRE(in);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// What `schematic save` does to an embed=true instance whose symbol the
// file does not embed (cmd/document_options.cpp embed_symbols).
std::string saved_with_blocks(schem::Document document, schem::SymbolCache& cache, const schem::ResolveContext& context) {
  for (const schem::InstanceRecord& instance : document.instances) {
    if (instance.props.find("embed=true") == std::string::npos) continue;
    const bool held = std::any_of(document.embedded.begin(), document.embedded.end(),
                                  [&](const schem::EmbeddedSymbol& e) { return e.reference == instance.symbol; });
    if (held) continue;
    auto block = cache.block_document({instance.symbol}, document, context);
    REQUIRE(block);
    document.embedded.push_back({instance.symbol, std::move(*block)});
  }
  return schem::write_document(document);
}

}  // namespace

// Golden case SCHEM-RT-05 (task 7.1/7.2, M8 round 8): the block written for
// the embed=true instance of block.sch, in both modes.
TEST_CASE("Embedded schematic used as symbol", "[cap:schematic-symbols-and-libraries][req:Schematic used as symbol]"
                                               "[cap:schematic-file-format][req:Embedded symbols]") {
  for (const bool compat : {true, false}) {
    INFO("xschem-compat " << compat);
    platform::MemoryFileSystem fs;
    for (const char* name : {"block.sch", "block_in.sym", "block_out.sym", "block_res.sym", "shape.sym"}) {
      REQUIRE(fs.write_atomic(std::string{"/work/input/"} + name, golden_file(std::string{"input/"} + name)).ok());
    }
    const schem::SearchPath path{{"/work/input"}};
    schem::ReadOptions options;
    options.xschem_compat = compat;
    auto top = schem::read_document(golden_file("input/embed.sch"), options);
    REQUIRE(top.ok());
    top.value().path = "/work/input/embed.sch";
    schem::SymbolCache cache;
    const schem::ResolveContext context{path, fs, nullptr, compat};
    const std::string first = saved_with_blocks(top.value(), cache, context);
    CHECK(first == golden_file("expected/embed.sch"));
    auto again = schem::read_document(first, options);
    REQUIRE(again.ok());
    again.value().path = "/work/out/embed.sch";
    CHECK(saved_with_blocks(again.value(), cache, context) == golden_file("expected/2-embed.sch"));
  }
}

TEST_CASE("pins come from the port instances at their positions", kSchematicSymbol) {
  const Library library;
  const schem::Symbol symbol =
      schem::schematic_symbol("inv.sch", "/lib/inv.sch", inverter(), library.resolver(), nullptr);
  REQUIRE(symbol.pins.size() == 2);
  CHECK(symbol.pins[0].direction == "in");
  CHECK(symbol.pins[1].direction == "out");
  CHECK(symbol.pins[0].box.layer == 5);
  CHECK(symbol.pins[0].box.p1 == schem::Point{97.5, 197.5});
  CHECK(symbol.pins[0].box.p2 == schem::Point{102.5, 202.5});
  CHECK(symbol.pins[1].box.p1 == schem::Point{297.5, 197.5});
  CHECK(symbol.pins[0].name == "A");
  CHECK(symbol.pins[1].name == "Y");
}

TEST_CASE("floaters and symbol_ignore objects are dropped", kSchematicSymbol) {
  const Library library;
  const schem::Symbol symbol =
      schem::schematic_symbol("inv.sch", "/lib/inv.sch", inverter(), library.resolver(), nullptr);
  for (const auto& text : symbol.document.texts) CHECK(text.text != "W=@W");
  for (const auto& box : symbol.document.boxes) CHECK(box.props != "symbol_ignore=true");
}

TEST_CASE("a .sym next to the schematic orders the generated pins", kSchematicSymbol) {
  const Library library;
  schem::Symbol sibling;
  sibling.pins.resize(2);
  sibling.pins[0].name = "Y";
  sibling.pins[1].name = "A";
  const schem::Symbol symbol =
      schem::schematic_symbol("inv.sch", "/lib/inv.sch", inverter(), library.resolver(), &sibling);
  REQUIRE(symbol.pins.size() == 2);
  CHECK(symbol.pins[0].name == "Y");
  CHECK(symbol.pins[1].name == "A");
}

std::size_t record_count(const schem::Symbol& symbol) {
  const schem::Document& d = symbol.document;
  return d.lines.size() + d.boxes.size() + d.arcs.size() + d.polygons.size() + d.texts.size();
}

TEST_CASE("Recursion limit", kSchematicSymbol) {
  platform::MemoryFileSystem fs;
  REQUIRE(fs.write_atomic("/w/a.sch",
                          "v {xschem version=3.4.8RC file_version=1.3}\nK {type=subcircuit}\n"
                          "L 4 0 0 10 0 {}\nC {a.sch} 0 0 0 0 {name=x1}\n")
              .ok());
  const schem::SearchPath path{{"/w"}};
  schem::Document top;
  top.path = "/w/top.sch";
  diag::CollectingSink sink;
  schem::SymbolCache cache;
  const schem::Symbol& a = cache.resolve({"a.sch"}, top, {path, fs, &sink});
  CHECK_FALSE(a.placeholder);
  CHECK(a.document.lines.size() == 40);  // levels 0 to 39
  for (const auto& line : a.document.lines) CHECK(line == schem::LineRecord{4, {0, 0}, {10, 0}, ""});
  const auto warnings = sink.take();
  REQUIRE(warnings.size() == 1);
  CHECK(warnings[0].code == "SCHEM-LIB-005");
  CHECK(warnings[0].text == "Symbol recursively instantiating symbol: max depth reached, skipping");
}

TEST_CASE("Recursion limit: nothing after the deep instance is read at any level", kSchematicSymbol) {
  platform::MemoryFileSystem fs;
  REQUIRE(fs.write_atomic("/w/a.sch",
                          "v {xschem version=3.4.8RC file_version=1.3}\nK {type=subcircuit}\n"
                          "C {a.sch} 0 0 0 0 {name=x1}\nC {b.sch} 0 0 0 0 {name=x2}\n")
              .ok());
  REQUIRE(fs.write_atomic("/w/b.sch", "v {xschem version=3.4.8RC file_version=1.3}\nL 4 0 0 1 1 {}\n").ok());
  const schem::SearchPath path{{"/w"}};
  schem::Document top;
  top.path = "/w/top.sch";
  schem::SymbolCache cache;
  const schem::Symbol& a = cache.resolve({"a.sch"}, top, {path, fs, nullptr});
  CHECK(a.document.lines.empty());  // every b.sch comes after the instance that would open level 40
}

// Input limit approved 2026-11-21 (Q-SCHEM-32): a chain of schematics that
// each place the next twice would flatten to 2^40 records.
TEST_CASE("Flattened size limit", "[cap:schematic-symbols-and-libraries][req:Schematic used as symbol]") {
  for (const bool compat : {true, false}) {
    INFO("xschem-compat " << compat);
    platform::MemoryFileSystem fs;
    for (int i = 0; i < 40; ++i) {
      std::string text = "v {xschem version=3.4.8RC file_version=1.3}\nK {type=subcircuit}\nL 4 0 0 10 0 {}\n";
      if (i < 39) {
        const std::string next = "s" + std::to_string(i + 1) + ".sch";
        text += "C {" + next + "} 0 0 0 0 {name=x1}\nC {" + next + "} 0 20 0 0 {name=x2}\n";
      }
      REQUIRE(fs.write_atomic("/w/s" + std::to_string(i) + ".sch", text).ok());
    }
    const schem::SearchPath path{{"/w"}};
    schem::Document top;
    top.path = "/w/top.sch";
    diag::CollectingSink sink;
    schem::SymbolCache cache;
    const auto start = std::chrono::steady_clock::now();
    const schem::Symbol& s0 = cache.resolve({"s0.sch"}, top, {path, fs, &sink, compat});
    // Without the cap the 2^40 expansion never ends; with it the run takes
    // seconds (about 90 s under ASan or TSan), so the bound is generous.
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::minutes{10});
    CHECK(record_count(s0) == schem::kMaxFlattenedRecords);
    const auto warnings = sink.take();
    REQUIRE(warnings.size() == 1);
    CHECK(warnings[0].code == "SCHEM-LIB-009");
    CHECK(warnings[0].text == "Symbol s0.sch: more than 1000000 records when flattened; the rest is not loaded");
  }
}

// Input limit approved 2026-11-22 (Q-SCHEM-40, M8-D2): a few records with
// huge strings stayed far below the record cap and could flatten to any
// size. The byte cap is shortened here; the default is checked on its own.
TEST_CASE("Flattened symbol larger than 256 MiB", kSchematicSymbol) {
  CHECK(schem::kMaxFlattenedBytes == 268'435'456);
  CHECK(schem::FlattenLimits{}.max_bytes == schem::kMaxFlattenedBytes);
  CHECK(schem::flattened_bytes(schem::LineRecord{4, {0, 0}, {1, 1}, "abc"}) == 2 * 16 + 3);
  CHECK(schem::flattened_bytes(schem::TextRecord{"hello", {0, 0}, 0, 0, 0.2, 0.2, "x=1"}) == 16 + 5 + 3);
  CHECK(schem::flattened_bytes(schem::PolygonRecord{4, {{0, 0}, {1, 0}, {1, 1}}, ""}) == 3 * 16);
  constexpr std::size_t kHuge = 1 << 20;  // each line carries 1 MiB of properties
  for (const bool compat : {true, false}) {
    INFO("xschem-compat " << compat);
    platform::MemoryFileSystem fs;
    std::string text = "v {xschem version=3.4.8RC file_version=1.3}\nK {type=subcircuit}\n";
    for (int i = 0; i < 4; ++i) text += "L 4 0 0 10 0 {note=" + std::string(kHuge, 'a') + "}\n";
    REQUIRE(fs.write_atomic("/w/big.sch", text).ok());
    const schem::SearchPath path{{"/w"}};
    schem::Document top;
    top.path = "/w/top.sch";
    diag::CollectingSink sink;
    const std::size_t max_bytes = 3 * kHuge;  // room for two lines, not three
    schem::SymbolCache cache({schem::kMaxSymbolDepth, schem::kMaxFlattenedRecords, max_bytes});
    const schem::Symbol& big = cache.resolve({"big.sch"}, top, {path, fs, &sink, compat});
    CHECK(record_count(big) == 2);
    const auto warnings = sink.take();
    REQUIRE(warnings.size() == 1);
    CHECK(warnings[0].code == "SCHEM-LIB-009");
    CHECK(warnings[0].text == "Symbol big.sch: more than " + std::to_string(max_bytes) +
                                  " bytes when flattened; the rest is not loaded");
  }
  const Library library;
  schem::Document sch;
  for (int i = 0; i < 3; ++i) sch.texts.push_back({std::string(kHuge, 't'), {0, 0}, 0, 0, 0.2, 0.2, ""});
  schem::FlattenReport report;
  const schem::Symbol symbol = schem::schematic_symbol("t.sch", "/lib/t.sch", sch, library.resolver(), nullptr,
                                                       &report, {schem::kMaxSymbolDepth, 1000, kHuge + 100});
  CHECK(report.bytes_reached);
  CHECK_FALSE(report.size_reached);
  CHECK(record_count(symbol) == 1);
}

TEST_CASE("the flattened-size limit counts generated pins and keeps what was added", kSchematicSymbol) {
  const Library library;
  schem::FlattenReport report;
  const schem::Symbol symbol = schem::schematic_symbol("inv.sch", "/lib/inv.sch", inverter(), library.resolver(),
                                                       nullptr, &report, {schem::kMaxSymbolDepth, 3});
  CHECK(report.size_reached);
  CHECK_FALSE(report.depth_reached);
  CHECK(record_count(symbol) == 3);
}

TEST_CASE("Generated pins and graph boxes", kSchematicSymbol) {
  const Library library;
  schem::Document blk;
  blk.instances.push_back({"ipin.sym", {40, 20}, 0, 0, "name=p1 lab=IN sig_type=std_logic"});
  blk.boxes.push_back({2, {0, 0}, {100, 100}, "flags=graph"});
  const schem::Symbol symbol = schem::schematic_symbol("blk.sch", "/lib/blk.sch", blk, library.resolver(), nullptr);
  REQUIRE(symbol.pins.size() == 1);
  CHECK(symbol.pins[0].box.layer == 5);
  CHECK(symbol.pins[0].box.p1 == schem::Point{37.5, 17.5});
  CHECK(symbol.pins[0].box.p2 == schem::Point{42.5, 22.5});
  CHECK(symbol.pins[0].box.props.rfind("name=IN dir=in ", 0) == 0);
  CHECK(symbol.pins[0].box.props.find("sig_type=std_logic") != std::string::npos);
  for (const auto& box : symbol.document.boxes) CHECK(box.layer != 2);
}

// Regression: SYMLIB and NETLIST had their own copies of the orientation
// transform, which disagreed with FORMAT's for flip values other than 0
// and 1. All three now use hefesto/schem/file/transform.hpp; the graphics a
// schematic symbol draws must match it for every rotation and flip.
TEST_CASE("placed graphics follow FORMAT's orientation transform",
          "[cap:schematic-file-format][req:Orientation transform]") {
  schem::Symbol shape;
  shape.document.kind = schem::FileKind::symbol;
  shape.document.globals.k = "type=subcircuit";
  shape.document.lines.push_back({4, {0, 0}, {20, 10}, ""});
  shape.document.arcs.push_back({4, {5, -5}, 10, 30, 90, ""});
  shape.document.texts.push_back({"t", {-10, 3}, 1, 0, 0.2, 0.2, ""});
  Library library;
  library.symbols["shape.sym"] = shape;
  for (int rotation = 0; rotation < 4; ++rotation) {
    for (int flip = 0; flip < 3; ++flip) {
      INFO("rotation " << rotation << " flip " << flip);
      schem::Document sch;
      sch.instances.push_back({"shape.sym", {100, 50}, rotation, flip, "name=x1"});
      const schem::Symbol placed = schem::schematic_symbol("s.sch", "/lib/s.sch", sch, library.resolver(), nullptr);
      const schem::Placement at{{100, 50}, rotation, flip};
      REQUIRE(placed.document.lines.size() == 1);
      CHECK(placed.document.lines[0].p1 == schem::transform_point(at, {0, 0}));
      CHECK(placed.document.lines[0].p2 == schem::transform_point(at, {20, 10}));
      REQUIRE(placed.document.arcs.size() == 1);
      CHECK(placed.document.arcs[0].centre == schem::transform_point(at, {5, -5}));
      CHECK(placed.document.arcs[0].start_angle == schem::transform_arc_start(at, 30, 90));
      REQUIRE(placed.document.texts.size() == 1);
      CHECK(placed.document.texts[0].origin == schem::transform_point(at, {-10, 3}));
      const schem::TextOrientation text = schem::transform_text(at, 1, 0);
      CHECK(placed.document.texts[0].rotation == text.rotation);
      CHECK(placed.document.texts[0].flip == text.flip);
    }
  }
  // Any non-zero flip mirrors (F5), so a flip of 2 acts as 1.
  CHECK(schem::transform_point({{0, 0}, 0, 2}, {3, 7}) == schem::Point{-3, 7});
}

// Regression: ordering the generated pins like the sibling .sym searched
// every generated pin for each sibling pin, O(pins^2) on counts taken from
// hostile files. Pins are now bucketed by name; duplicates keep their order.
// The wall-clock bound is 10 s; under a sanitizer, which slows the run
// several times (11.45 s under ThreadSanitizer in CI run 46219518648), 60 s.
// The quadratic version takes far longer than either.
#if defined(__SANITIZE_THREAD__) || defined(__SANITIZE_ADDRESS__)
constexpr std::chrono::seconds kManyPinsBound{60};
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer) || __has_feature(address_sanitizer)
constexpr std::chrono::seconds kManyPinsBound{60};
#else
constexpr std::chrono::seconds kManyPinsBound{10};
#endif
#else
constexpr std::chrono::seconds kManyPinsBound{10};
#endif

TEST_CASE("a .sym with many pins orders the generated pins in near-linear time", kSchematicSymbol) {
  HEFESTO_SKIP_UNDER_TSAN();
  const Library library;
  constexpr int kPins = 100000;  // quadratic: about 5 x 10^9 name comparisons
  schem::Document sch;
  schem::Symbol sibling;
  for (int i = 0; i < kPins; ++i) {
    sch.instances.push_back({"ipin.sym", {0, 10.0 * i}, 0, 0, "name=p" + std::to_string(i) + " lab=N" + std::to_string(i)});
    schem::Pin pin;
    pin.name = "N" + std::to_string(kPins - 1 - i);
    sibling.pins.push_back(pin);
  }
  sch.instances.push_back({"ipin.sym", {5, 5}, 0, 0, "name=dup lab=N0"});  // a second N0, kept after the first
  const auto start = std::chrono::steady_clock::now();
  const schem::Symbol symbol = schem::schematic_symbol("big.sch", "/lib/big.sch", sch, library.resolver(), &sibling);
  const auto elapsed = std::chrono::steady_clock::now() - start;
  CHECK(elapsed < kManyPinsBound);
  REQUIRE(symbol.pins.size() == kPins + 1);
  CHECK(symbol.pins.front().name == "N" + std::to_string(kPins - 1));
  CHECK(symbol.pins[kPins - 1].name == "N0");
  CHECK(symbol.pins[kPins - 1].box.p1.y == -2.5);  // the first N0, not the duplicate
  CHECK(symbol.pins.back().name == "N0");
  CHECK(symbol.pins.back().box.p1.x == 2.5);
}
