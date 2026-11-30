// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The schematic canvas view model (schematic_canvas.hpp; M8 task 13.2): the
// read-only scene of a document with its symbols placed, the highlighted
// wires and instances, and the viewport's pan, zoom and fit.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>
#include <vector>

#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/schem/lib/search_path.hpp"
#include "hefesto/schem/session.hpp"
#include "hefesto/shell/schematic_canvas.hpp"

using namespace hefesto::shell;
namespace schem = hefesto::schem;
using Catch::Approx;
using schem::Point;

namespace {

// A symbol with one line from (0,-30) to (0,30), a pin box at the top and
// the text `@name`.
schem::Symbol resistor() {
  schem::Document doc;
  doc.kind = schem::FileKind::symbol;
  doc.lines.push_back(schem::LineRecord{4, Point{0, -30}, Point{0, 30}, {}});
  doc.boxes.push_back(schem::BoxRecord{schem::kPinLayer, Point{-2.5, -32.5}, Point{2.5, -27.5}, "name=P dir=inout"});
  doc.texts.push_back(schem::TextRecord{"@name @value", Point{10, 0}, 0, 0, 0.2, 0.2, {}});
  return schem::make_symbol("r.sym", "/lib/r.sym", std::move(doc));
}

schem::Document two_resistors() {
  schem::Document doc;
  doc.instances.push_back(schem::InstanceRecord{"r.sym", Point{0, 0}, 0, 0, "name=R1 value=1k"});
  doc.instances.push_back(schem::InstanceRecord{"r.sym", Point{100, 0}, 1, 0, "name=R2"});
  doc.wires.push_back(schem::WireRecord{Point{0, 30}, Point{100, 30}, "lab=OUT"});
  doc.wires.push_back(schem::WireRecord{Point{0, -30}, Point{-50, -30}, {}});
  doc.texts.push_back(schem::TextRecord{"title", Point{-60, -60}, 0, 0, 0.4, 0.4, "layer=8"});
  return doc;
}

}  // namespace

TEST_CASE("the canvas draws wires, placed symbols and texts read-only",
          "[cap:schematic-editing][req:Desktop and touch interaction]") {
  const schem::Symbol symbol = resistor();
  const schem::Document doc = two_resistors();
  const schem::Document before = doc;
  const SchematicScene scene = build_scene(doc, [&symbol](const schem::InstanceRecord&) -> const schem::Symbol& {
    return symbol;
  });
  CHECK(doc.instances == before.instances);  // read-only
  CHECK(doc.wires == before.wires);
  CHECK(doc.texts == before.texts);
  CHECK(doc.modified == before.modified);

  REQUIRE(scene.instances.size() == 2);
  CHECK(scene.instances[0].name == "R1");
  CHECK(scene.instances[1].name == "R2");
  CHECK_FALSE(scene.instances[0].placeholder);

  // 2 wires + one symbol line per instance.
  REQUIRE(scene.segments.size() == 4);
  CHECK(scene.segments[0].source == SceneSource::wire);
  CHECK(scene.segments[2].source == SceneSource::symbol);
  // R2 is rotated once (90 degrees): its vertical line becomes horizontal.
  const SceneSegment& r2 = scene.segments[3];
  CHECK(r2.index == 1);
  CHECK(r2.a.y == Approx(r2.b.y));
  CHECK(r2.a.x != Approx(r2.b.x));

  // The pin box is a filled pin polygon.
  REQUIRE(scene.polygons.size() == 2);
  CHECK(scene.polygons[0].source == SceneSource::pin);
  CHECK(scene.polygons[0].filled);

  // Texts: the document's own, then each instance's with @tokens replaced
  // (an attribute neither the instance nor the template sets is empty).
  REQUIRE(scene.texts.size() == 3);
  CHECK(scene.texts[0].text == "title");
  CHECK(scene.texts[0].layer == 8);
  CHECK(scene.texts[1].text == "R1 1k");
  CHECK(scene.texts[2].text == "R2 ");

  CHECK(scene.box.x1 <= -60.0);
  CHECK(scene.box.x2 >= 130.0);
  CHECK(scene.instance_at(Point{0, 0}) == 0);
  CHECK(scene.instance_at(Point{500, 500}) == static_cast<std::size_t>(-1));
}

TEST_CASE("highlighted nets and instances are marked in the scene", "[cap:schematic-editing][req:Net highlighting]") {
  const schem::Symbol symbol = resistor();
  const auto lookup = [&symbol](const schem::InstanceRecord&) -> const schem::Symbol& { return symbol; };
  const SchematicScene plain = build_scene(two_resistors(), lookup);
  CHECK_FALSE(plain.segments[0].highlighted);
  const SchematicScene lit = build_scene(two_resistors(), lookup, SceneHighlight{{"OUT"}, {"R2"}});
  CHECK(lit.segments[0].highlighted);       // lab=OUT
  CHECK_FALSE(lit.segments[1].highlighted);  // no lab
  CHECK_FALSE(lit.instances[0].highlighted);
  CHECK(lit.instances[1].highlighted);
}

TEST_CASE("the session lookup draws the system library's symbols",
          "[cap:schematic-symbols-and-libraries][req:System library]") {
  hefesto::platform::LocalFileSystem fs;
  const std::string devices = std::string{HEFESTO_SOURCE_DIR} + "/assets/schematic/xschem_library/devices";
  const hefesto::compat::CompatSettings compat;
  schem::Session session;
  session.files = &fs;
  session.compat = &compat;
  session.search_path = schem::SearchPath::parse(devices, std::map<std::string, std::string>{}, fs);
  schem::Document doc;
  doc.path = "/work/top.sch";
  doc.instances.push_back(schem::InstanceRecord{"res.sym", Point{0, 0}, 0, 0, "name=R1 value=1k"});
  doc.instances.push_back(schem::InstanceRecord{"nosuch.sym", Point{200, 0}, 0, 0, "name=X1"});
  const SchematicScene scene = build_scene(doc, session_symbol_lookup(session, doc, nullptr));
  REQUIRE(scene.instances.size() == 2);
  CHECK_FALSE(scene.instances[0].placeholder);
  CHECK(scene.instances[1].placeholder);  // the missing-symbol placeholder
  CHECK_FALSE(scene.segments.empty());

  // Without a file system the lookup gives the placeholder.
  schem::Session empty;
  const SchematicScene none = build_scene(doc, session_symbol_lookup(empty, doc, nullptr));
  CHECK(none.instances[0].placeholder);
}

TEST_CASE("the viewport pans, zooms about a point and fits",
          "[cap:schematic-editing][req:Desktop and touch interaction]") {
  SchematicViewport view;
  view.set_size(800, 600);
  CHECK(view.to_canvas(Point{0, 0}).x == Approx(400));
  view.pan_by(100, 50);
  CHECK(view.to_canvas(Point{0, 0}).x == Approx(500));
  CHECK(view.to_canvas(Point{0, 0}).y == Approx(350));

  const CanvasPoint at{200, 100};
  const Point under = view.to_schematic(at);
  view.zoom_at(2.0, at);
  CHECK(view.zoom() == Approx(2.0));
  CHECK(view.to_schematic(at).x == Approx(under.x));
  CHECK(view.to_schematic(at).y == Approx(under.y));
  view.zoom_at(1e9, at);
  CHECK(view.zoom() == Approx(SchematicViewport::kMaxZoom));
  view.zoom_at(0.0, at);  // ignored
  CHECK(view.zoom() == Approx(SchematicViewport::kMaxZoom));

  SceneBox box;
  box.add(Point{-100, -50});
  box.add(Point{300, 150});
  view.fit(box);
  CHECK(view.centre().x == Approx(100));
  CHECK(view.centre().y == Approx(50));
  const CanvasPoint corner = view.to_canvas(Point{-100, -50});
  CHECK(corner.x >= 0.0);
  CHECK(corner.y >= 0.0);
  CHECK(view.to_canvas(Point{300, 150}).x <= 800.0);
  SchematicViewport unsized;
  unsized.fit(box);  // no size: unchanged
  CHECK(unsized.zoom() == Approx(1.0));
}

// Regression (M8 round 7, CI capture review of round 6): canvas texts kept
// one pixel size whatever the zoom, so a fitted test bench drew its labels
// over each other. Their size now follows the zoom.
TEST_CASE("canvas texts scale with the zoom and the fit",
          "[cap:schematic-editing][req:Desktop and touch interaction]") {
  const auto at_one = scene_text_px(0.4, 1.0);
  REQUIRE(at_one.has_value());
  CHECK(*at_one == Approx(0.4 * kTextUnitHeight));
  const auto zoomed_out = scene_text_px(0.4, 0.5);
  REQUIRE(zoomed_out.has_value());
  CHECK(*zoomed_out == Approx(*at_one / 2.0));
  // The record's scale counts; a scale of 0 is the default text scale.
  CHECK(*scene_text_px(0.2, 1.0) == Approx(*at_one / 2.0));
  CHECK(*scene_text_px(0.0, 1.0) == Approx(*at_one));
  // Too small to read: not drawn; very large: capped.
  CHECK_FALSE(scene_text_px(0.4, SchematicViewport::kMinZoom).has_value());
  CHECK(*scene_text_px(0.4, SchematicViewport::kMaxZoom) == Approx(kMaxTextPx));

  // A fit of a large drawing into a small canvas shrinks the texts with it.
  SchematicViewport view;
  view.set_size(800, 600);
  SceneBox box;
  box.add(Point{0, 0});
  box.add(Point{2000, 1500});
  view.fit(box);
  const auto fitted = scene_text_px(0.4, view.zoom());
  REQUIRE(fitted.has_value());
  CHECK(*fitted < *at_one);
}

// Regression (M8 round 9, CI capture `schematic-netlist` of run 46173062888):
// the fit took only each text's origin, so a long resistor value
// ("tcleval([after 4000]10k)") ran past the canvas edge. The scene's box now
// holds every text's extent; an instance's pick box keeps its graphics.
TEST_CASE("the fit holds whole canvas texts", "[cap:schematic-editing][req:Desktop and touch interaction]") {
  const SceneText text{"tcleval([after 4000]10k)", Point{20, -10}, 0, 0, 0.4, 0, SceneSource::symbol, 0};
  const SceneBox box = scene_text_box(text);
  const double height = 0.4 * kTextUnitHeight;
  CHECK(box.x1 == Approx(20));
  CHECK(box.y1 == Approx(-10));
  CHECK(box.x2 == Approx(20 + 24 * kTextAdvance * height));  // 24 characters
  CHECK(box.y2 == Approx(-10 + height));
  // Lines: the longest line and one height per line; UTF-8 counts code points.
  const SceneBox two = scene_text_box(SceneText{"ab\n€€€", Point{0, 0}, 0, 0, 0.0, 0, SceneSource::graphic, 0});
  CHECK(two.x2 == Approx(3 * kTextAdvance * kDefaultTextScale * kTextUnitHeight));
  CHECK(two.y2 == Approx(2 * kDefaultTextScale * kTextUnitHeight));

  schem::Document doc;
  doc.instances.push_back(schem::InstanceRecord{"r.sym", Point{0, 0}, 0, 0, "name=R1 value=tcleval([after_4000]10k)"});
  const schem::Symbol symbol = resistor();  // "@name @value" at (10, 0), y scale 0.2
  const SchematicScene scene = build_scene(doc, [&symbol](const schem::InstanceRecord&) -> const schem::Symbol& {
    return symbol;
  });
  REQUIRE(scene.texts.size() == 1);
  const SceneBox shown = scene_text_box(scene.texts[0]);
  CHECK(scene.box.x2 >= shown.x2);  // round 8: the text origin's x, 10
  CHECK(scene.box.y2 >= shown.y2);
  CHECK(scene.instances[0].box.x2 == Approx(10));  // the pick box: graphics and the text origin only

  // Fitted into the round-8 capture's canvas (469 x 338 px), the text ends inside it.
  SchematicViewport view;
  view.set_size(469, 338);
  view.fit(scene.box);
  CHECK(view.to_canvas(Point{shown.x2, shown.y2}).x <= 469.0);
  CHECK(view.to_canvas(Point{shown.x2, shown.y2}).y <= 338.0);
}

// M8 round 9 (board Schematic.dc.html): the selected instances and wires are
// drawn in white with a dashed box; the round-8 canvas marked nothing.
TEST_CASE("the canvas marks the selected instances and wires", "[cap:schematic-editing][req:Selection]") {
  const schem::Symbol symbol = resistor();
  const SchematicScene scene =
      build_scene(two_resistors(), [&symbol](const schem::InstanceRecord&) -> const schem::Symbol& { return symbol; });
  const SelectionMarks none = selection_marks(scene, {}, {}, 2);
  CHECK(none.boxes.empty());
  CHECK(none.instances == std::vector<bool>{false, false});

  const SelectionMarks marks = selection_marks(scene, {"R2", "nosuch"}, {0, 7}, 2);
  CHECK(marks.instances == std::vector<bool>{false, true});
  CHECK(marks.wires == std::vector<bool>{true, false});  // index 7 is past the wires
  REQUIRE(marks.boxes.size() == 2);
  const SceneBox& r2 = marks.boxes[0];
  CHECK(r2.x1 == Approx(scene.instances[1].box.x1 - kSelectionPad));
  CHECK(r2.x2 == Approx(scene.instances[1].box.x2 + kSelectionPad));
  const SceneBox& wire = marks.boxes[1];  // wire 0 runs from (0,30) to (100,30)
  CHECK(wire.x1 == Approx(-kSelectionPad));
  CHECK(wire.x2 == Approx(100 + kSelectionPad));
  CHECK(wire.y1 == Approx(30 - kSelectionPad));
}

// Regression (M8 round 9; capture `schematic-messages-*` of CI run
// 46235084181): an instance whose symbol is missing was not drawn at all (the
// core's placeholder symbol has no graphics), against "Missing symbols": the
// instance SHALL be drawn with a placeholder symbol that has no pins.
TEST_CASE("a missing symbol is drawn as a placeholder box without pins",
          "[cap:schematic-symbols-and-libraries][req:Missing symbols]") {
  schem::Session empty;  // no file system: every reference is missing
  schem::Document doc;
  doc.instances.push_back(schem::InstanceRecord{"nosuch.sym", Point{200, 0}, 0, 0, "name=X9"});
  const SchematicScene scene = build_scene(doc, session_symbol_lookup(empty, doc, nullptr));
  REQUIRE(scene.instances.size() == 1);
  CHECK(scene.instances[0].placeholder);
  REQUIRE(scene.polygons.size() == 1);
  CHECK(scene.polygons[0].source == SceneSource::symbol);  // not a pin
  CHECK_FALSE(scene.polygons[0].filled);
  CHECK(scene.instances[0].box.x1 == Approx(200.0 - kPlaceholderHalf));
  CHECK(scene.instances[0].box.x2 == Approx(200.0 + kPlaceholderHalf));
  REQUIRE(scene.texts.size() == 1);
  CHECK(scene.texts[0].text == "?");
  CHECK(scene.instance_at(Point{200, 0}) == 0);  // it can be clicked
}

// M8 round 10: the canvas drew every text horizontally from its anchor, so
// a rotated or flipped text (a rotated instance's `@name`, a flipped label)
// ran the wrong way and the fit missed it. A text is now laid out by its
// flip and rotation, readable (upright glyphs): a line read right to left
// ends at the anchor, a line read down or up is a column of glyphs.
TEST_CASE("canvas texts are drawn with their rotation and flip",
          "[cap:schematic-editing][req:Graphics and text]") {
  const double h = 0.2 * kTextUnitHeight;  // 10 units
  const auto lines = [](int rotation, int flip) {
    return scene_text_lines(SceneText{"ab\ncde", Point{100, 50}, rotation, flip, 0.2, 0, SceneSource::graphic, 0});
  };
  SECTION("rotation 0: left to right under the anchor; flipped: ending at the anchor") {
    const auto plain = lines(0, 0);
    REQUIRE(plain.size() == 2);
    CHECK_FALSE(plain[0].vertical);
    CHECK_FALSE(plain[0].align_end);
    CHECK(plain[0].at.x == Approx(100));
    CHECK(plain[0].at.y == Approx(50));
    CHECK(plain[1].at.y == Approx(50 + h));
    CHECK(plain[1].glyphs == 3);
    const auto flipped = lines(0, 1);
    CHECK(flipped[0].align_end);
    CHECK(flipped[1].at.y == Approx(50 + h));
    const SceneBox box = scene_text_box(SceneText{"ab\ncde", Point{100, 50}, 0, 1, 0.2, 0, SceneSource::graphic, 0});
    CHECK(box.x1 == Approx(100 - 3 * kTextAdvance * h));
    CHECK(box.x2 == Approx(100));
  }
  SECTION("rotation 2: above the anchor, ending at it, lines in reading order") {
    const auto turned = lines(2, 0);
    CHECK(turned[0].align_end);
    CHECK(turned[0].at.y == Approx(50 - 2 * h));
    CHECK(turned[1].at.y == Approx(50 - h));
    const auto mirrored = lines(2, 1);
    CHECK_FALSE(mirrored[0].align_end);
    CHECK(mirrored[0].at.y == Approx(50 - 2 * h));
  }
  SECTION("rotation 1: columns read down, left of the anchor") {
    const auto down = lines(1, 0);
    REQUIRE(down.size() == 2);
    CHECK(down[0].vertical);
    CHECK(down[0].at.x == Approx(100 - h));
    CHECK(down[1].at.x == Approx(100 - 2 * h));
    CHECK(down[0].at.y == Approx(50));
    const SceneBox box = scene_text_box(SceneText{"ab\ncde", Point{100, 50}, 1, 0, 0.2, 0, SceneSource::graphic, 0});
    CHECK(box.x1 == Approx(100 - 2 * h));
    CHECK(box.x2 == Approx(100));
    CHECK(box.y2 == Approx(50 + 3 * kVerticalGlyphStep * h));
  }
  SECTION("rotation 3: columns ending at the anchor, right of it") {
    const auto up = lines(3, 0);
    CHECK(up[0].vertical);
    CHECK(up[0].at.x == Approx(100));
    CHECK(up[1].at.x == Approx(100 + h));
    CHECK(up[0].at.y == Approx(50 - 2 * kVerticalGlyphStep * h));  // "ab" ends at the anchor
    CHECK(up[1].at.y == Approx(50 - 3 * kVerticalGlyphStep * h));
    const auto flipped = lines(1, 1);  // flip then rotation 1: read up, left of the anchor
    CHECK(flipped[0].at.x == Approx(100 - h));
    CHECK(flipped[0].at.y == Approx(50 - 2 * kVerticalGlyphStep * h));
  }
  SECTION("a rotated instance's texts turn with it and the fit holds them") {
    const schem::Symbol symbol = resistor();
    const SchematicScene scene = build_scene(two_resistors(), [&symbol](const schem::InstanceRecord&)
                                                                  -> const schem::Symbol& { return symbol; });
    REQUIRE(scene.texts.size() == 3);
    const SceneText& r2 = scene.texts[2];  // R2 is rotated once: its "@name @value" at (10, 0) is at (100, 10)
    CHECK(r2.rotation == 1);
    const auto placed = scene_text_lines(r2);
    REQUIRE(placed.size() == 1);
    CHECK(placed[0].vertical);
    CHECK(placed[0].at.x == Approx(100 - h));
    CHECK(placed[0].at.y == Approx(10));
    const SceneBox box = scene_text_box(r2);
    CHECK(scene.box.x1 <= box.x1);
    CHECK(scene.box.y2 >= box.y2);
  }
}

// M8 round 10: a click on a wire did not select it (only instances were picked).
TEST_CASE("the scene picks the wire under a point", "[cap:schematic-editing][req:Selection]") {
  const schem::Symbol symbol = resistor();
  const SchematicScene scene =
      build_scene(two_resistors(), [&symbol](const schem::InstanceRecord&) -> const schem::Symbol& { return symbol; });
  constexpr std::size_t kNone = static_cast<std::size_t>(-1);
  CHECK(scene.wire_at(Point{50, 30}, 2.0) == 0);   // on wire 0, (0,30)-(100,30)
  CHECK(scene.wire_at(Point{50, 31.5}, 2.0) == 0); // within the tolerance
  CHECK(scene.wire_at(Point{50, 33}, 2.0) == kNone);
  CHECK(scene.wire_at(Point{-25, -30}, 2.0) == 1);  // wire 1, (0,-30)-(-50,-30)
  CHECK(scene.wire_at(Point{-52, -30}, 2.0) == 1);  // past its end, within the tolerance
  CHECK(scene.wire_at(Point{-60, -30}, 2.0) == kNone);
  CHECK(scene.wire_at(Point{0, 0}, 2.0) == kNone);  // R1's own line is not a wire
}

// M8 round 10, schematic-symbols-and-libraries "Text substitution tokens":
// the canvas replaced only an instance's own `@key` and `@symname` and kept
// an undefined token as written ("R2 @value"). It now substitutes through
// the core's token rules: the template's default, `%key`, `@symref`,
// `@index`, `@path` and `@schname`, an undefined `@key` empty.
TEST_CASE("canvas texts substitute every text token", "[cap:schematic-symbols-and-libraries][req:Text substitution tokens]") {
  schem::Document sym;
  sym.kind = schem::FileKind::symbol;
  sym.globals.k = "type=resistor template=\"name=R1 value=1k m=1\"";
  sym.texts.push_back(schem::TextRecord{"@name=@value", Point{0, 0}, 0, 0, 0.2, 0.2, {}});
  sym.texts.push_back(schem::TextRecord{"@name @value m=@m %nokey @nokey", Point{0, 20}, 0, 0, 0.2, 0.2, {}});
  sym.texts.push_back(schem::TextRecord{"@symname @symref #@index", Point{0, 40}, 0, 0, 0.2, 0.2, {}});
  sym.texts.push_back(schem::TextRecord{"@path @schname @topschname", Point{0, 60}, 0, 0, 0.2, 0.2, {}});
  const schem::Symbol symbol = schem::make_symbol("res.sym", "/lib/res.sym", std::move(sym));
  schem::Document doc;
  doc.path = "/w/inv.sch";
  doc.instances.push_back(schem::InstanceRecord{"devices/res.sym", Point{0, 0}, 0, 0, "name=R7 value=4.7k"});
  doc.instances.push_back(schem::InstanceRecord{"devices/res.sym", Point{100, 0}, 0, 0, "name=R8"});
  const SchematicScene scene = build_scene(
      doc, [&symbol](const schem::InstanceRecord&) -> const schem::Symbol& { return symbol; }, {}, nullptr,
      SceneTokens{"x1.", {}, "/w/top.sch"});
  REQUIRE(scene.texts.size() == 8);
  CHECK(scene.texts[0].text == "4.7k");  // the golden case SCHEM-PR-04 reading
  CHECK(scene.texts[1].text == "R7 4.7k m=1 nokey ");
  CHECK(scene.texts[2].text == "res devices/res.sym #0");
  CHECK(scene.texts[3].text == "x1. inv top");
  CHECK(scene.texts[5].text == "R8 1k m=1 nokey ");  // the template's value
  CHECK(scene.texts[6].text == "res devices/res.sym #1");
}
