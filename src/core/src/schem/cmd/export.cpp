// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `schematic export svg <file> [-selection]` (capability schematic-command
// "Subcommand table", row `export`): a headless drawing of the active
// document written by Hefesto itself, so it needs no window, GPU or font
// engine. A run with no editor window has no current view, so the drawing
// covers the whole document (as after "zoom full") or, with `-selection`,
// the selected objects; the margin is 20 units.
//
// Drawn: lines, boxes, arcs, polygons and texts in their layer's colour,
// wires, and each instance's symbol graphics and visible texts placed by
// the "Orientation transform", texts with their tokens substituted for the
// instance as `xschem translate` substitutes them. Texts with `hide=true`
// are left out. Coordinates are schematic units, y down as in the file.
// `pdf` and `png` are deferred past M8 (SR9-9, approved 2026-11-29) and
// answer CORE-NOTIMPL-007 naming "after M8", in both modes. The result is the absolute path of the written file.
//
// Owner: CMD.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <numbers>
#include <string>

#include "hefesto/diag/sink.hpp"
#include "hefesto/schem/file/properties.hpp"
#include "hefesto/schem/file/transform.hpp"
#include "hefesto/schem/net/substitute.hpp"
#include "hefesto/schem/not_implemented.hpp"
#include "hefesto/schem/sym/tokens.hpp"
#include "internal.hpp"

namespace hefesto::schem::cmdimpl {

namespace {

constexpr double kMargin = 20.0;
constexpr double kTextHeight = 50.0;  // units per text scale 1
constexpr const char* kWireColour = "#0044aa";

// One colour per layer 0..21, for a white background.
constexpr std::array<const char*, kLayerCount> kLayerColours{
    "#ffffff", "#00aacc", "#888888", "#000000", "#00a000", "#cc0000", "#aa6600", "#aa00aa",
    "#5555ff", "#0044aa", "#996633", "#007777", "#cc6699", "#666600", "#3333aa", "#aa3333",
    "#33aa33", "#cc9900", "#6633cc", "#339999", "#999933", "#993399"};

const char* layer_colour(int layer) {
  return layer >= 0 && layer < kLayerCount ? kLayerColours.at(static_cast<std::size_t>(layer)) : "#000000";
}

std::string num(double value) {
  std::array<char, 32> buffer{};
  const int n = std::snprintf(buffer.data(), buffer.size(), "%g", value);
  return std::string(buffer.data(), static_cast<std::size_t>(std::max(n, 0)));
}

std::string escaped(std::string_view text) {
  std::string out;
  for (const char c : text) {
    switch (c) {
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '&': out += "&amp;"; break;
      case '"': out += "&quot;"; break;
      default: out += c;
    }
  }
  return out;
}

// The drawing's elements and the extent of the points they use.
class SvgCanvas {
 public:
  void line(Point a, Point b, const char* colour, double width) {
    extend(a);
    extend(b);
    body_ += "<line x1=\"" + num(a.x) + "\" y1=\"" + num(a.y) + "\" x2=\"" + num(b.x) + "\" y2=\"" + num(b.y) +
             "\" stroke=\"" + colour + "\" stroke-width=\"" + num(width) + "\"/>\n";
  }

  void polygon(const std::vector<Point>& points, const char* colour) {
    std::string list;
    for (const Point p : points) {
      extend(p);
      list += (list.empty() ? "" : " ") + num(p.x) + ',' + num(p.y);
    }
    body_ += "<polyline points=\"" + list + "\" fill=\"none\" stroke=\"" + colour + "\"/>\n";
  }

  void arc(Point centre, double radius, double start, double sweep, const char* colour) {
    extend({centre.x - radius, centre.y - radius});
    extend({centre.x + radius, centre.y + radius});
    if (std::abs(sweep) >= 360.0) {
      body_ += "<circle cx=\"" + num(centre.x) + "\" cy=\"" + num(centre.y) + "\" r=\"" + num(radius) +
               "\" fill=\"none\" stroke=\"" + colour + "\"/>\n";
      return;
    }
    const Point a = on_circle(centre, radius, start);
    const Point b = on_circle(centre, radius, start + sweep);
    body_ += "<path d=\"M " + num(a.x) + ' ' + num(a.y) + " A " + num(radius) + ' ' + num(radius) + " 0 " +
             (std::abs(sweep) > 180.0 ? "1" : "0") + ' ' + (sweep > 0 ? "0" : "1") + ' ' + num(b.x) + ' ' + num(b.y) +
             "\" fill=\"none\" stroke=\"" + colour + "\"/>\n";
  }

  void text(std::string_view text, Point at, int rotation, double scale, const char* colour) {
    extend(at);
    const double size = kTextHeight * (scale > 0.0 ? scale : 0.4);
    body_ += "<text x=\"" + num(at.x) + "\" y=\"" + num(at.y) + "\" font-family=\"monospace\" font-size=\"" +
             num(size) + "\" dominant-baseline=\"hanging\" fill=\"" + colour + '"';
    if (rotation % 4 != 0) body_ += " transform=\"rotate(" + num(90.0 * (rotation % 4)) + ' ' + num(at.x) + ' ' + num(at.y) + ")\"";
    body_ += '>' + escaped(text) + "</text>\n";
  }

  [[nodiscard]] std::string document() const {
    const bool none = min_.x > max_.x;
    const Point lo = none ? Point{} : Point{min_.x - kMargin, min_.y - kMargin};
    const Point hi = none ? Point{2 * kMargin, 2 * kMargin} : Point{max_.x + kMargin, max_.y + kMargin};
    const std::string w = num(hi.x - lo.x);
    const std::string h = num(hi.y - lo.y);
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + w +
           "\" height=\"" + h + "\" viewBox=\"" + num(lo.x) + ' ' + num(lo.y) + ' ' + w + ' ' + h +
           "\" stroke-linecap=\"round\">\n<rect x=\"" + num(lo.x) + "\" y=\"" + num(lo.y) + "\" width=\"" + w +
           "\" height=\"" + h + "\" fill=\"#ffffff\"/>\n" + body_ + "</svg>\n";
  }

 private:
  static Point on_circle(Point centre, double radius, double degrees) {
    const double a = degrees * std::numbers::pi / 180.0;
    return {centre.x + radius * std::cos(a), centre.y - radius * std::sin(a)};
  }

  void extend(Point p) {
    if (!std::isfinite(p.x) || !std::isfinite(p.y)) return;
    min_ = {std::min(min_.x, p.x), std::min(min_.y, p.y)};
    max_ = {std::max(max_.x, p.x), std::max(max_.y, p.y)};
  }

  static constexpr double kInf = std::numeric_limits<double>::infinity();
  Point min_{kInf, kInf};
  Point max_{-kInf, -kInf};
  std::string body_;
};

bool hidden(const std::string& props) {
  const auto hide = get_token(props, "hide");
  return hide && is_true(*hide);
}

// Draws the graphics of `doc` (a schematic, or a symbol placed by
// `placement`), with `keep` choosing the objects.
class Painter {
 public:
  Painter(SvgCanvas& canvas, Placement placement) : canvas_(canvas), placement_(placement) {}

  void graphics(const Document& doc, const std::function<bool(ObjectRef)>& keep) {
    for (std::size_t i = 0; i < doc.lines.size(); ++i) {
      if (keep({ObjectKind::line, i})) seg(doc.lines[i].p1, doc.lines[i].p2, layer_colour(doc.lines[i].layer), 1);
    }
    for (std::size_t i = 0; i < doc.boxes.size(); ++i) {
      if (keep({ObjectKind::box, i})) box(doc.boxes[i]);
    }
    for (std::size_t i = 0; i < doc.arcs.size(); ++i) {
      if (keep({ObjectKind::arc, i})) arc(doc.arcs[i]);
    }
    for (std::size_t i = 0; i < doc.polygons.size(); ++i) {
      if (keep({ObjectKind::polygon, i})) poly(doc.polygons[i].points, layer_colour(doc.polygons[i].layer));
    }
  }

  void text(const TextRecord& t, const std::string& shown) {
    if (hidden(t.props) || shown.empty()) return;
    const TextOrientation o = transform_text(placement_, t.rotation, t.flip);
    canvas_.text(shown, at(t.origin), o.rotation, t.y_scale, layer_colour(int_layer(t.props)));
  }

  void seg(Point a, Point b, const char* colour, double width) { canvas_.line(at(a), at(b), colour, width); }

 private:
  static int int_layer(const std::string& props) {
    const auto layer = get_token(props, "layer");
    return layer ? std::atoi(layer->c_str()) : 3;
  }

  Point at(Point p) const { return transform_point(placement_, p); }

  void box(const BoxRecord& b) {
    poly({b.p1, {b.p2.x, b.p1.y}, b.p2, {b.p1.x, b.p2.y}, b.p1}, layer_colour(b.layer));
  }

  void arc(const ArcRecord& a) {
    canvas_.arc(at(a.centre), a.radius, transform_arc_start(placement_, a.start_angle, a.sweep_angle), a.sweep_angle,
                layer_colour(a.layer));
  }

  void poly(const std::vector<Point>& points, const char* colour) {
    std::vector<Point> placed;
    placed.reserve(points.size());
    for (const Point p : points) placed.push_back(at(p));
    canvas_.polygon(placed, colour);
  }

  SvgCanvas& canvas_;
  Placement placement_;
};

struct ExportJob {
  cmd::CommandContext& ctx;
  Session& session;
  const Document& doc;
  const Selection* only;  // -selection: the objects drawn; nullptr: all

  [[nodiscard]] bool keep(ObjectRef ref) const { return only == nullptr || only->contains(ref); }
};

void draw_instance(const ExportJob& job, SvgCanvas& canvas, std::size_t i, diag::DiagnosticSink& warnings) {
  const InstanceRecord& instance = job.doc.instances[i];
  const ResolveContext context{job.session.search_path, job.ctx.services().files, &warnings,
                               job.ctx.project().compat.xschem_compat};
  const Symbol& symbol = job.session.symbols.resolve(Reference{instance_lookup_reference(instance)}, job.doc, context);
  Painter painter(canvas, Placement{instance.origin, instance.rotation, instance.flip});
  painter.graphics(symbol.document, [](ObjectRef) { return true; });
  TextTokenContext tokens;
  tokens.instance = &instance;
  tokens.symbol = &symbol;
  tokens.index = i;
  tokens.schematic = job.doc.path;
  tokens.top_schematic = job.doc.path;
  tokens.warnings = &warnings;
  for (const TextRecord& t : symbol.document.texts) painter.text(t, substitute_text(t.text, tokens));
}

std::string draw(const ExportJob& job, diag::DiagnosticSink& warnings) {
  SvgCanvas canvas;
  Painter top(canvas, Placement{});
  top.graphics(job.doc, [&job](ObjectRef ref) { return job.keep(ref); });
  for (std::size_t i = 0; i < job.doc.texts.size(); ++i) {
    if (job.keep({ObjectKind::text, i})) top.text(job.doc.texts[i], job.doc.texts[i].text);
  }
  for (std::size_t i = 0; i < job.doc.wires.size(); ++i) {
    if (job.keep({ObjectKind::wire, i})) top.seg(job.doc.wires[i].p1, job.doc.wires[i].p2, kWireColour, 2);
  }
  for (std::size_t i = 0; i < job.doc.instances.size(); ++i) {
    if (job.keep({ObjectKind::instance, i})) draw_instance(job, canvas, i, warnings);
  }
  return canvas.document();
}

}  // namespace

cmd::CommandResult option_export(cmd::CommandContext& ctx, Session& session, std::span<const std::string> args) {
  static constexpr std::array kFlags{FlagSpec{"-selection"}};
  static constexpr std::array<std::string_view, 3> kFormats{"svg", "pdf", "png"};
  // SR9-9: pdf and png fail whatever the other arguments, so the format
  // word (the first argument that is not a flag) is matched before they are
  // counted (review of PR #150).
  const auto word = std::find_if(args.begin(), args.end(), [](const std::string& a) { return !a.starts_with('-'); });
  if (word != args.end()) {
    const auto early = match_keyword(*word, kFormats);
    if (early && early.value() != 0) {
      return fail(not_implemented("schematic export " + std::string{kFormats.at(early.value())} + " (after M8)"));
    }
  }
  const auto parsed = parse_args(args, kFlags, "export");
  if (!parsed) return fail(parsed.error());
  if (parsed.value().positional.size() != 2) return usage("export");
  const auto format = match_keyword(parsed.value().positional[0], kFormats);
  if (!format) return fail(format.error());
  OpenDocument& open = *active_document(session);
  const Selection* only = parsed.value().has(0) ? &session.edit.selections[open.id] : nullptr;
  diag::CollectingSink warnings;
  const std::string svg = draw(ExportJob{ctx, session, open.document, only}, warnings);
  const platform::Path file = absolute_path(parsed.value().positional[1]);
  if (const auto written = ctx.services().files.write_atomic(file, svg); !written) return fail(written.error());
  cmd::CommandResult result = cmd::CommandResult::success(file.generic_string());
  result.diagnostics = warnings.take();
  return result;
}

}  // namespace hefesto::schem::cmdimpl
