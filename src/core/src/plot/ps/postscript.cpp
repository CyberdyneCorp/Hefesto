// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PostScript writer (capability plot-output "PostScript file layout",
// "PostScript label margins", "Plot output safety and limits"; design D8):
// a port of Magic's PlotPS in its order: scale (single precision), label
// margins, header, the embedded prologue, font procedures, colours,
// patterns, page setup, paint (plot/ps/paint.cpp), cell outlines and labels
// (plot/ps/labels.cpp), trailer. Floats are printed as Magic's "%.3f" of
// the value promoted to double (Q-MISC-54). Fixed in both modes: a
// zero-area plot is refused before the scale (Q-MISC-48, PLOT-PS-001); a
// style naming an undefined colour or pattern is reported once per plot
// and skipped (Q-MISC-50 (3), PLOT-PS-002); the fonts come from the plot
// parameters, which always hold a name, so a technology without a `plot`
// section plots with no paint styles instead of crashing as Magic does
// (MISC-PLOT-11, exit 139).
// (Magic ref: plot/plotPS.c:1126-1334)
//
// Owner: PS.

#include "hefesto/plot/ps/postscript.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>

#include "hefesto/diag/diagnostic.hpp"
#include "plot/params/numbers.hpp"
#include "plot/ps/writer.hpp"

namespace hefesto::plot {

namespace {

constexpr std::string_view kZeroArea = "PLOT-PS-001";
constexpr std::string_view kUndefinedReference = "PLOT-PS-002";

using detail::fixed3;

/// The page scale and the label margins (plotPS.c fscale, x/y n/p margins).
struct Layout {
  float scale = 1.0F;
  ps::Margins margins;
  std::int64_t width = 0;   // twidth
  std::int64_t height = 0;  // theight
};

int to_int(float value) noexcept {
  if (value != value) {
    return 0;
  }
  if (value <= static_cast<float>(std::numeric_limits<int>::min())) {
    return std::numeric_limits<int>::min();
  }
  if (value >= static_cast<float>(std::numeric_limits<int>::max())) {
    return std::numeric_limits<int>::max();
  }
  return static_cast<int>(value);
}

float fit_scale(const Params& p, const db::Rect& area, const ps::Margins& m) {
  const auto xsize = static_cast<float>(std::int64_t{area.x1} - area.x0);
  const auto ysize = static_cast<float>(std::int64_t{area.y1} - area.y0);
  const float fscale = static_cast<float>(std::int64_t{p.ps_width} - 2 * std::int64_t{p.ps_margin} - m.nx - m.px) / xsize;
  const float yscale =
      static_cast<float>(std::int64_t{p.ps_height} - 2 * std::int64_t{p.ps_margin} - m.ny - m.py) / ysize;
  return yscale < fscale ? yscale : fscale;
}

Layout layout(const Region& region, const Params& params, const PlotContext& context, int delta) {
  Layout l;
  l.scale = fit_scale(params, region.area, l.margins);
  if (region.labels) {
    ps::for_each_label(region, context.magic_compat, [&](const db::Label& label) {
      const ps::LabelAnchor anchor = ps::label_anchor(label.rect, label.justification, region.area, delta);
      ps::label_overhang(anchor, label.text.size(), region.area, l.scale, delta, params.ps_label_size,
                         context.magic_compat, l.margins);
    });
    l.scale = fit_scale(params, region.area, l.margins);
  }
  const auto xsize = static_cast<float>(std::int64_t{region.area.x1} - region.area.x0);
  const auto ysize = static_cast<float>(std::int64_t{region.area.y1} - region.area.y0);
  // twidth = (xsize * fscale) + xnmargin + xpmargin: float sums, then int.
  l.width = to_int(xsize * l.scale + static_cast<float>(l.margins.nx) + static_cast<float>(l.margins.px));
  l.height = to_int(ysize * l.scale + static_cast<float>(l.margins.ny) + static_cast<float>(l.margins.py));
  return l;
}

void header(std::ostream& out, const Params& p, const Layout& l, bool magic_compat) {
  out << "%!PS-Adobe-3.0 EPSF-3.0\n";
  out << "%%BoundingBox: " << p.ps_margin << ' ' << p.ps_margin << ' ' << l.width + p.ps_margin << ' '
      << l.height + p.ps_margin << '\n';
  out << "%%DocumentNeededResources: font " << p.ps_id_font;
  if (!ps::fonts_match(p.ps_name_font, p.ps_id_font, magic_compat)) {
    out << " font " << p.ps_name_font;
  }
  if (!ps::fonts_match(p.ps_label_font, p.ps_id_font, magic_compat) &&
      !ps::fonts_match(p.ps_label_font, p.ps_name_font, magic_compat)) {
    out << " font " << p.ps_label_font;
  }
  out << "\n%%EndComments\n";
  out << ps::prologue();
}

void procedures(std::ostream& out, const Params& p, float scale) {
  out << "/f1 { " << fixed3(static_cast<float>(p.ps_label_size) / scale) << ' ' << p.ps_label_font << " sf } def\n";
  out << "/f2 { " << fixed3(static_cast<float>(p.ps_name_size) / scale) << ' ' << p.ps_name_font << " sf } def\n";
  out << "/f3 { " << fixed3(static_cast<float>(p.ps_id_size) / scale) << ' ' << p.ps_id_font << " sf } def\n";
}

void colours_and_patterns(std::ostream& out, const PlotTech& tech) {
  for (const PsColor& c : tech.ps_colors) {
    out << "/col" << c.index << " {";
    for (std::size_t i = 0; i < c.cmyk.size(); ++i) {
      out << (i == 0 ? "" : " ") << fixed3(static_cast<double>(static_cast<float>(c.cmyk[i])) / 255.0);
    }
    out << " sc} bind def\n";
  }
  for (const PsPattern& pat : tech.ps_patterns) {
    out << "{<";
    for (const std::uint64_t row : pat.rows) {
      char buffer[48];
      std::snprintf(buffer, sizeof buffer, "%08llx%08llx", static_cast<unsigned long long>(row),
                    static_cast<unsigned long long>(row));
      out << buffer;
    }
    out << ">} " << pat.index << " dp\n";
  }
}

void page_setup(std::ostream& out, const Params& p, const Layout& l, const db::Rect& area) {
  out << "%%EndResource\n%%EndProlog\n\n";
  out << "%%Page: 1 1\n";
  out << "/pgsave save def bop\n";
  out << "% 0 0 offsets\nninit\n";
  out << p.ps_margin + l.margins.nx << ' ' << p.ps_margin + l.margins.ny << " translate\n";
  out << fixed3(l.scale) << ' ' << fixed3(l.scale) << " scale\nminit\n";
  out << "0 0 " << std::int64_t{area.x1} - area.x0 << ' ' << std::int64_t{area.y1} - area.y0
      << " gsave rectclip\n";
  out << "l2\nsp\n\n";
}

bool has_color(const PlotTech& tech, int index) {
  return std::any_of(tech.ps_colors.begin(), tech.ps_colors.end(), [&](const PsColor& c) { return c.index == index; });
}

bool has_pattern(const PlotTech& tech, int index) {
  return std::any_of(tech.ps_patterns.begin(), tech.ps_patterns.end(),
                     [&](const PsPattern& p) { return p.index == index; });
}

/// Q-MISC-50 (3): a style whose colour or pattern is not defined would make
/// the file invalid PostScript; it is reported and skipped (both modes).
bool style_defined(const PlotTech& tech, const PsStyle& style, const PlotContext& context) {
  std::string missing;
  if (!has_color(tech, style.color)) {
    missing = "colour " + std::to_string(style.color);
  } else if (style.stipple >= 0 && !has_pattern(tech, style.stipple)) {
    missing = "pattern " + std::to_string(style.stipple);
  }
  if (missing.empty()) {
    return true;
  }
  if (context.sink != nullptr) {
    context.sink->emit(diag::make(kUndefinedReference,
                                  "PostScript plot style uses undefined " + missing + "; the style is skipped."));
  }
  return false;
}

}  // namespace

diag::Status check_postscript_area(const Region& region) {
  if (region.area.x1 <= region.area.x0 || region.area.y1 <= region.area.y0) {
    return diag::make(kZeroArea, "Nothing to plot: the plotted area has zero width or height.");
  }
  return diag::Done{};
}

diag::Status write_postscript(const Region& region, const PlotTech& plot_tech, const Params& params,
                              const PlotContext& context, std::ostream& out) {
  if (diag::Status area = check_postscript_area(region); !area.ok()) {
    return area;
  }
  const int delta = ps::label_delta(context.router_width);
  const Layout l = layout(region, params, context, delta);
  header(out, params, l, context.magic_compat);
  procedures(out, params, l.scale);
  colours_and_patterns(out, plot_tech);
  page_setup(out, params, l, region.area);

  ps::Writer writer{out, region, params, context, delta};
  for (const PsStyle& style : plot_tech.ps_styles) {
    if (style_defined(plot_tech, style, context)) {
      writer.paint_style(style);
    }
  }
  if (region.subcells) {
    writer.cell_outlines();
  }
  if (region.labels) {
    writer.labels();
  } else {
    out << "grestore\n";
  }
  out << "pgsave restore showpage\n\n";
  out << "%%Trailer\nMAGICsave restore\n%%EOF\n";
  return diag::Done{};
}

std::string escape_ps_text(std::string_view text) {
  std::string escaped;
  escaped.reserve(text.size());
  for (const char c : text) {
    if (c == '(' || c == ')' || c == '\\') {
      escaped += '\\';
    }
    escaped += c;
  }
  return escaped;
}

}  // namespace hefesto::plot
