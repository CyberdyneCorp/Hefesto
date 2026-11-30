// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The schematic canvas view model (schematic_canvas.hpp). Owner: SHELL.

#include "hefesto/shell/schematic_canvas.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <functional>
#include <optional>
#include <system_error>
#include <limits>
#include <string_view>

#include "hefesto/schem/file/properties.hpp"
#include "hefesto/schem/file/transform.hpp"
#include "hefesto/schem/lib/symbol_cache.hpp"
#include "hefesto/schem/net/substitute.hpp"
#include "hefesto/schem/sym/tokens.hpp"

namespace hefesto::shell {

namespace {

using schem::Point;

constexpr std::size_t kNone = std::numeric_limits<std::size_t>::max();

std::string attribute(std::string_view props, std::string_view key) {
  return schem::get_token(props, key).value_or(std::string{});
}

// A symbol text drawn for an instance with its tokens replaced
// (schematic-symbols-and-libraries "Text substitution tokens", through the
// core's substitute_text; M8 round 10: the canvas replaced only `@key` of
// the instance and `@symname`, and left an undefined token as written).
// No nets are known to the canvas (`@@pin` and `@#n` give nothing) and the
// modification times are not drawn; `tcleval(` texts are shown as
// substituted, not evaluated.
std::string substitute(std::string_view text, const schem::InstanceRecord& instance, const schem::Symbol& symbol,
                       std::size_t index, const SceneTokens& tokens) {
  schem::TextTokenContext context;
  context.instance = &instance;
  context.symbol = &symbol;
  context.index = index;
  context.path = tokens.path;
  context.schematic = tokens.schematic;
  context.top_schematic = tokens.top_schematic.empty() ? tokens.schematic : tokens.top_schematic;
  return schem::substitute_text(text, context);
}

struct Placer {
  SchematicScene& scene;
  schem::Placement placement;
  SceneSource source = SceneSource::graphic;
  std::size_t index = 0;
  SceneBox* box = nullptr;  // the instance's box, also grown

  [[nodiscard]] Point at(Point p) const noexcept {
    return source == SceneSource::graphic || source == SceneSource::wire ? p
                                                                         : schem::transform_point(placement, p);
  }
  void grow(Point p) const noexcept {
    scene.box.add(p);
    if (box != nullptr) box->add(p);
  }

  void segment(const schem::LineRecord& line, bool highlighted = false) const {
    const SceneSegment s{at(line.p1), at(line.p2), line.layer, source, index, highlighted};
    grow(s.a);
    grow(s.b);
    scene.segments.push_back(s);
  }
  void rectangle(const schem::BoxRecord& rect) const {
    const bool pin = source == SceneSource::symbol && rect.layer == schem::kPinLayer;
    ScenePolygon poly{{}, rect.layer, pin ? SceneSource::pin : source, index, pin || filled(rect.props)};
    for (const Point corner : {rect.p1, Point{rect.p2.x, rect.p1.y}, rect.p2, Point{rect.p1.x, rect.p2.y}}) {
      poly.points.push_back(at(corner));
      grow(poly.points.back());
    }
    scene.polygons.push_back(std::move(poly));
  }
  void polygon(const schem::PolygonRecord& record) const {
    ScenePolygon poly{{}, record.layer, source, index, filled(record.props)};
    for (const Point p : record.points) {
      poly.points.push_back(at(p));
      grow(poly.points.back());
    }
    scene.polygons.push_back(std::move(poly));
  }
  void arc(const schem::ArcRecord& record) const {
    SceneArc a{at(record.centre), record.radius, record.start_angle, record.sweep_angle, record.layer, source, index};
    if (source == SceneSource::symbol) {
      a.start_angle = schem::transform_arc_start(placement, record.start_angle, record.sweep_angle);
    }
    grow(Point{a.centre.x - a.radius, a.centre.y - a.radius});
    grow(Point{a.centre.x + a.radius, a.centre.y + a.radius});
    scene.arcs.push_back(a);
  }
  void text(const schem::TextRecord& record, std::string shown) const {
    SceneText t{std::move(shown), at(record.origin), record.rotation, record.flip, record.y_scale, 0, source, index};
    if (source == SceneSource::symbol) {
      const schem::TextOrientation o = schem::transform_text(placement, record.rotation, record.flip);
      t.rotation = o.rotation;
      t.flip = o.flip;
    }
    t.layer = layer_of(record.props);
    grow(t.origin);
    scene.box.add(scene_text_box(t));  // the fit shows the whole text (round 9), the pick box stays the graphics'
    scene.texts.push_back(std::move(t));
  }

  // The text's `layer` attribute; 0 when absent or not a number.
  static int layer_of(std::string_view props) {
    const std::string value = attribute(props, "layer");
    int layer = 0;
    const auto [end, ec] = std::from_chars(value.data(), value.data() + value.size(), layer);
    return ec == std::errc{} && end == value.data() + value.size() ? layer : 0;
  }
  static bool filled(std::string_view props) {
    const auto fill = schem::get_token(props, "fill");
    return fill && schem::is_true(*fill);
  }
};

// The graphics of `document` (a schematic's own, or a placed symbol's);
// `text_of` gives the text a record shows.
void add_graphics(const Placer& placer, const schem::Document& document,
                  const std::function<std::string(const schem::TextRecord&)>& text_of) {
  for (const schem::LineRecord& line : document.lines) placer.segment(line);
  for (const schem::BoxRecord& rect : document.boxes) placer.rectangle(rect);
  for (const schem::PolygonRecord& poly : document.polygons) placer.polygon(poly);
  for (const schem::ArcRecord& arc : document.arcs) placer.arc(arc);
  for (const schem::TextRecord& text : document.texts) placer.text(text, text_of(text));
}

// The missing-symbol placeholder ("Missing symbols": drawn, with no pins):
// the core's placeholder symbol has no graphics, so the canvas draws a
// kPlaceholderHalf box around the instance origin with "?" in it, the
// same for an instance whose symbol is still being resolved.
void add_placeholder(const Placer& placer) {
  constexpr double h = kPlaceholderHalf;
  placer.rectangle(schem::BoxRecord{4, Point{-h, -h}, Point{h, h}, {}});
  placer.text(schem::TextRecord{"?", Point{-h / 2.0, -h / 2.0}, 0, 0, 0.4, 0.4, {}}, "?");
}

void add_instance(SchematicScene& scene, const schem::InstanceRecord& instance, std::size_t index,
                  const SymbolLookup& lookup, const SceneHighlight& highlight, const schem::Symbol* pending,
                  const SceneTokens& tokens) {
  const schem::Symbol& symbol = lookup(instance);
  SceneInstance shown{attribute(instance.props, "name"), instance.symbol, {}, symbol.placeholder, &symbol == pending,
                      false};
  shown.highlighted = highlight.instances.contains(shown.name);
  const Placer placer{scene, schem::Placement{instance.origin, instance.rotation, instance.flip}, SceneSource::symbol,
                      index, &shown.box};
  add_graphics(placer, symbol.document, [&](const schem::TextRecord& text) {
    return substitute(text.text, instance, symbol, index, tokens);
  });
  if (shown.box.empty && symbol.placeholder) add_placeholder(placer);
  if (shown.box.empty) placer.grow(instance.origin);  // a symbol without graphics: its origin
  scene.instances.push_back(std::move(shown));
}

}  // namespace

void SceneBox::add(Point p) noexcept {
  if (empty) {
    *this = SceneBox{p.x, p.y, p.x, p.y, false};
    return;
  }
  x1 = std::min(x1, p.x);
  y1 = std::min(y1, p.y);
  x2 = std::max(x2, p.x);
  y2 = std::max(y2, p.y);
}

void SceneBox::add(const SceneBox& other) noexcept {
  if (other.empty) return;
  add(Point{other.x1, other.y1});
  add(Point{other.x2, other.y2});
}

bool SceneBox::contains(Point p) const noexcept {
  return !empty && p.x >= x1 && p.x <= x2 && p.y >= y1 && p.y <= y2;
}

std::size_t SchematicScene::instance_at(Point p) const noexcept {
  for (std::size_t i = instances.size(); i > 0; --i) {
    if (instances[i - 1].box.contains(p)) return i - 1;
  }
  return kNone;
}

std::size_t SchematicScene::wire_at(Point p, double tolerance) const noexcept {
  std::size_t hit = kNone;
  for (const SceneSegment& s : segments) {
    if (s.source != SceneSource::wire) continue;
    const double dx = s.b.x - s.a.x;
    const double dy = s.b.y - s.a.y;
    const double length2 = dx * dx + dy * dy;
    const double t = length2 > 0.0 ? std::clamp(((p.x - s.a.x) * dx + (p.y - s.a.y) * dy) / length2, 0.0, 1.0) : 0.0;
    if (std::hypot(p.x - (s.a.x + t * dx), p.y - (s.a.y + t * dy)) <= tolerance) hit = s.index;  // the last drawn wins
  }
  return hit;
}

SchematicScene build_scene(const schem::Document& document, const SymbolLookup& lookup,
                           const SceneHighlight& highlight, const schem::Symbol* pending, SceneTokens tokens) {
  SchematicScene scene;
  if (tokens.schematic.empty()) tokens.schematic = document.path;
  add_graphics(Placer{scene, {}, SceneSource::graphic, 0, nullptr}, document,
               [](const schem::TextRecord& text) { return text.text; });
  for (std::size_t i = 0; i < document.wires.size(); ++i) {
    const schem::WireRecord& wire = document.wires[i];
    const auto lab = schem::get_token(wire.props, "lab");
    const bool lit = lab && highlight.nets.contains(*lab);
    Placer{scene, {}, SceneSource::wire, i, nullptr}.segment(schem::LineRecord{0, wire.p1, wire.p2, {}}, lit);
  }
  for (std::size_t i = 0; i < document.instances.size(); ++i) {
    add_instance(scene, document.instances[i], i, lookup, highlight, pending, tokens);
  }
  return scene;
}

SymbolLookup session_symbol_lookup(schem::Session& session, const schem::Document& document,
                                   diag::DiagnosticSink* warnings) {
  return [&session, &document, warnings](const schem::InstanceRecord& instance) -> const schem::Symbol& {
    if (session.files == nullptr) return session.symbols.placeholder();
    const bool compat = session.compat == nullptr || session.compat->xschem_compat;
    const schem::ResolveContext context{session.search_path, *session.files, warnings, compat};
    return session.symbols.resolve(schem::Reference{schem::instance_lookup_reference(instance)}, document, context);
  };
}

// --- viewport ------------------------------------------------------------------------------

void SchematicViewport::set_size(double width, double height) noexcept {
  width_ = std::max(width, 0.0);
  height_ = std::max(height, 0.0);
}

CanvasPoint SchematicViewport::to_canvas(Point p) const noexcept {
  return CanvasPoint{width_ / 2.0 + (p.x - centre_.x) * zoom_, height_ / 2.0 + (p.y - centre_.y) * zoom_};
}

Point SchematicViewport::to_schematic(CanvasPoint p) const noexcept {
  return Point{centre_.x + (p.x - width_ / 2.0) / zoom_, centre_.y + (p.y - height_ / 2.0) / zoom_};
}

void SchematicViewport::pan_by(double dx, double dy) noexcept {
  centre_.x -= dx / zoom_;
  centre_.y -= dy / zoom_;
}

void SchematicViewport::zoom_at(double factor, CanvasPoint at) noexcept {
  if (!(factor > 0.0)) return;
  const Point anchor = to_schematic(at);
  zoom_ = std::clamp(zoom_ * factor, kMinZoom, kMaxZoom);
  const Point moved = to_schematic(at);
  centre_.x += anchor.x - moved.x;
  centre_.y += anchor.y - moved.y;
}

void SchematicViewport::fit(const SceneBox& box) noexcept {
  if (box.empty || width_ <= 0.0 || height_ <= 0.0) return;
  centre_ = Point{(box.x1 + box.x2) / 2.0, (box.y1 + box.y2) / 2.0};
  const double usable = 1.0 - 2.0 * kFitMargin;
  const double w = std::max(box.x2 - box.x1, 1.0);
  const double h = std::max(box.y2 - box.y1, 1.0);
  zoom_ = std::clamp(std::min(width_ * usable / w, height_ * usable / h), kMinZoom, kMaxZoom);
}

namespace {

SceneBox padded(SceneBox box) noexcept {
  if (box.empty) return box;
  box.x1 -= kSelectionPad;
  box.y1 -= kSelectionPad;
  box.x2 += kSelectionPad;
  box.y2 += kSelectionPad;
  return box;
}

}  // namespace

SelectionMarks selection_marks(const SchematicScene& scene, const std::set<std::string>& instances,
                               const std::set<std::size_t>& wires, std::size_t wire_count) {
  SelectionMarks marks;
  marks.instances.assign(scene.instances.size(), false);
  marks.wires.assign(wire_count, false);
  for (std::size_t i = 0; i < scene.instances.size(); ++i) {
    if (!instances.contains(scene.instances[i].name)) continue;
    marks.instances[i] = true;
    marks.boxes.push_back(padded(scene.instances[i].box));
  }
  for (const SceneSegment& s : scene.segments) {
    if (s.source != SceneSource::wire || s.index >= wire_count || !wires.contains(s.index)) continue;
    marks.wires[s.index] = true;
    SceneBox box;
    box.add(s.a);
    box.add(s.b);
    marks.boxes.push_back(padded(box));
  }
  return marks;
}

namespace {

// The reading direction (ux, uy) and the line direction (vx, vy) of a text
// on screen: flipped, then turned 90 degrees clockwise per rotation step
// (y down: (x, y) becomes (-y, x)).
struct TextAxes {
  int ux = 1;
  int uy = 0;
  int vx = 0;
  int vy = 1;
};

TextAxes text_axes(int rotation, int flip) noexcept {
  TextAxes a;
  if (flip != 0) a.ux = -1;
  const int steps = ((rotation % 4) + 4) % 4;
  for (int i = 0; i < steps; ++i) a = TextAxes{-a.uy, a.ux, -a.vy, a.vx};
  return a;
}

std::size_t code_points(std::string_view line) noexcept {
  return static_cast<std::size_t>(std::count_if(
      line.begin(), line.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U; }));
}

std::vector<std::string_view> split_lines(std::string_view text) {
  std::vector<std::string_view> lines;
  std::size_t start = 0;
  while (true) {
    const std::size_t end = text.find('\n', start);
    lines.push_back(text.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start));
    if (end == std::string_view::npos) return lines;
    start = end + 1;
  }
}

// Line `i` of `count` placed about `anchor` along the axes.
SceneTextLine place_line(std::string_view line, std::size_t i, std::size_t count, Point anchor, const TextAxes& a,
                         double height) {
  SceneTextLine out{std::string{line}, anchor, a.ux == 0, a.ux < 0, code_points(line), height};
  const auto n = static_cast<double>(i);
  if (!out.vertical) {  // lines from the top: under the anchor, or above it when the lines run up
    out.at.y = a.vy > 0 ? anchor.y + n * height : anchor.y - static_cast<double>(count - i) * height;
    return out;
  }
  // Columns from the left: right of the anchor, or left of it when the lines run left.
  out.at.x = a.vx > 0 ? anchor.x + n * height : anchor.x - (n + 1.0) * height;
  if (a.uy < 0) out.at.y = anchor.y - static_cast<double>(out.glyphs) * kVerticalGlyphStep * height;
  return out;
}

SceneBox line_box(const SceneTextLine& line) noexcept {
  const auto glyphs = static_cast<double>(line.glyphs);
  SceneBox box;
  if (line.vertical) {
    box.add(line.at);
    box.add(Point{line.at.x + line.height, line.at.y + glyphs * kVerticalGlyphStep * line.height});
    return box;
  }
  const double width = glyphs * kTextAdvance * line.height;
  const double x0 = line.align_end ? line.at.x - width : line.at.x;
  box.add(Point{x0, line.at.y});
  box.add(Point{x0 + width, line.at.y + line.height});
  return box;
}

}  // namespace

std::vector<SceneTextLine> scene_text_lines(const SceneText& text) {
  const double height = (text.size > 0.0 ? text.size : kDefaultTextScale) * kTextUnitHeight;
  const TextAxes axes = text_axes(text.rotation, text.flip);
  const std::vector<std::string_view> lines = split_lines(text.text);
  std::vector<SceneTextLine> out;
  out.reserve(lines.size());
  for (std::size_t i = 0; i < lines.size(); ++i) {
    out.push_back(place_line(lines[i], i, lines.size(), text.origin, axes, height));
  }
  return out;
}

SceneBox scene_text_box(const SceneText& text) {
  SceneBox box;
  box.add(text.origin);
  for (const SceneTextLine& line : scene_text_lines(text)) box.add(line_box(line));
  return box;
}

std::optional<double> scene_text_px(double scale, double zoom) noexcept {
  const double units = (scale > 0.0 ? scale : kDefaultTextScale) * kTextUnitHeight;
  const double px = units * zoom;
  if (!(px >= kMinTextPx)) return std::nullopt;  // also NaN
  return std::min(px, kMaxTextPx);
}

}  // namespace hefesto::shell
