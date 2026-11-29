// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `plot parameters` (capability plot-output "Plot parameters"; design D7):
// Magic's listing (PlotPrintParams) without the HP/Versatec group and the
// `pnmplotRTL` line (Q-MISC-51 (a)), and Magic's PlotSetParam with its
// constraint messages; `pnmmaxmem` is limited to 1..4 194 304 KB (Q-MISC-49,
// design D18): below 1 Magic's message, above the cap "pnmmaxmem must be an
// integer 1-4194304.". The name is looked up with Magic's Lookup (cmd::lookup:
// unique prefix, letters compared without case, as `plot parameters PS_Width
// 612` shows in MISC-PLOT-05).
// (Magic ref: plot/plotMain.c:280-650)
//
// Owner: PLOTCMD.

#include "hefesto/plot/params/params.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>

#include "hefesto/cmd/keywords.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "plot/params/numbers.hpp"

namespace hefesto::plot {

namespace {

constexpr std::string_view kUnknownName = "PLOT-PARAM-001";
constexpr std::string_view kBadValue = "PLOT-PARAM-002";

/// pnmmaxmem's upper bound in KB (4 GiB; Q-MISC-49, design D18).
constexpr int kMaxPnmMaxmem = 4 * 1024 * 1024;

enum class Name : std::uint8_t {
  show_cell_names,
  ps_id_font,
  ps_name_font,
  ps_label_font,
  ps_id_size,
  ps_name_size,
  ps_label_size,
  ps_boundary,
  ps_width,
  ps_height,
  ps_margin,
  pnm_maxmem,
  pnm_downsample,
  pnm_background,
};

constexpr std::array<std::string_view, 14> kNames = {
    "showcellnames", "ps_cellidfont", "ps_namefont", "ps_labelfont", "ps_cellidsize",
    "ps_namesize",   "ps_labelsize",  "ps_boundary", "ps_width",     "ps_height",
    "ps_margin",     "pnmmaxmem",     "pnmdownsample", "pnmbackground",
};

constexpr std::array<std::string_view, 2> kTrueFalse = {"false", "true"};

std::string inches(int points) {
  return std::to_string(points) + " (" + detail::fixed3(static_cast<float>(points) / 72) + " in)";
}

std::string true_false(bool value) { return value ? "true" : "false"; }

diag::Diagnostic bad_value(std::string text) { return diag::make(kBadValue, std::move(text)); }

/// A true/false value (Lookup in Magic's tfNames); nullopt otherwise.
std::optional<bool> parse_true_false(std::string_view value) {
  const cmd::LookupResult found = cmd::lookup(value, kTrueFalse);
  if (found.match != cmd::Match::found) {
    return std::nullopt;
  }
  return found.index == 1;
}

struct IntParam {
  int Params::*field;
  int low;
  int high;
  std::string_view message;            // Magic's message: not an integer, or below `low`
  std::string_view high_message = {};  // above `high`: only pnmmaxmem has a Hefesto cap (Q-MISC-49)
};

/// An integer value checked against the parameter's range (Magic's StrIsInt
/// + atoi); the message of the violated bound otherwise.
diag::Outcome<int> parse_int(std::string_view value, const IntParam& p) {
  if (!detail::magic_is_int(value)) {
    return bad_value(std::string{p.message});
  }
  const int i = detail::magic_atoi(value);
  if (i < p.low) {
    return bad_value(std::string{p.message});
  }
  if (i > p.high) {
    return bad_value(std::string{p.high_message.empty() ? p.message : p.high_message});
  }
  return i;
}

std::optional<IntParam> int_param(Name name) {
  constexpr int kMax = std::numeric_limits<int>::max();
  switch (name) {
    case Name::ps_id_size:
      return IntParam{&Params::ps_id_size, 1, kMax, "PS_cellIdSize must be an integer greater than zero."};
    case Name::ps_name_size:
      return IntParam{&Params::ps_name_size, 1, kMax, "PS_cellNameSize must be an integer greater than zero."};
    case Name::ps_label_size:
      return IntParam{&Params::ps_label_size, 1, kMax, "PS_labelSize must be an integer greater than zero."};
    case Name::ps_width:
      return IntParam{&Params::ps_width, 1, kMax, "PS_Width must be an integer greater than zero."};
    case Name::ps_height:
      return IntParam{&Params::ps_height, 1, kMax, "PS_Height must be an integer greater than zero."};
    case Name::ps_margin:
      return IntParam{&Params::ps_margin, 0, kMax, "PS_Margin must be an integer greater than or equal to zero."};
    case Name::pnm_maxmem:
      return IntParam{&Params::pnm_maxmem, 1, kMaxPnmMaxmem, "pnmmaxmem must be an integer greater than zero.",
                      "pnmmaxmem must be an integer 1-4194304."};
    case Name::pnm_downsample:
      return IntParam{&Params::pnm_downsample, 0, kMax, "pnmdownsample must be an integer zero or larger."};
    case Name::pnm_background:
      return IntParam{&Params::pnm_background, 0, 255, "pnmbackground must be an integer 0-255."};
    default:
      return std::nullopt;
  }
}

}  // namespace

void Params::print(std::ostream& out) const {
  out << "General plotting parameters are:\n";
  out << "    showCellNames: " << true_false(show_cell_names) << "\n";
  out << "\n";
  out << "Postscript plotting parameters are:\n";
  out << "    PS_cellIdFont:  \"" << ps_id_font << "\"\n";
  out << "    PS_cellNameFont:\"" << ps_name_font << "\"\n";
  out << "    PS_labelFont:   \"" << ps_label_font << "\"\n";
  out << "    PS_cellIdSize:  " << ps_id_size << "\n";
  out << "    PS_cellNameSize:" << ps_name_size << "\n";
  out << "    PS_labelSize:   " << ps_label_size << "\n";
  out << "    PS_boundary:   " << true_false(ps_boundary) << "\n";
  out << "    PS_width:       " << inches(ps_width) << "\n";
  out << "    PS_height:      " << inches(ps_height) << "\n";
  out << "    PS_margin:      " << inches(ps_margin) << "\n";
  out << "\n";
  out << "PNM plotting parameters are:\n";
  out << "    pnmmaxmem: " << pnm_maxmem << " KB\n";
  out << "    pnmdownsample: " << pnm_downsample << "\n";
  out << "    pnmbackground: " << pnm_background << "\n";
}

diag::Status Params::set(std::string_view name, std::string_view value) {
  const cmd::LookupResult found = cmd::lookup(name, kNames);
  if (found.match != cmd::Match::found) {
    return diag::make(kUnknownName, "\"" + std::string{name} + "\" isn't a valid plot parameter.");
  }
  const auto which = static_cast<Name>(found.index);
  if (const std::optional<IntParam> p = int_param(which)) {
    diag::Outcome<int> parsed = parse_int(value, *p);
    if (!parsed.ok()) {
      return parsed.error();
    }
    this->*(p->field) = parsed.value();
    return diag::Done{};
  }
  switch (which) {
    case Name::show_cell_names:
    case Name::ps_boundary: {
      const std::optional<bool> on = parse_true_false(value);
      if (!on) {
        return bad_value(which == Name::show_cell_names ? "ShowCellNames can only be \"true\" or \"false\"."
                                                        : "PS_boundary can only be \"true\" or \"false\".");
      }
      (which == Name::show_cell_names ? show_cell_names : ps_boundary) = *on;
      return diag::Done{};
    }
    case Name::ps_id_font:
      ps_id_font = value;
      break;
    case Name::ps_name_font:
      ps_name_font = value;
      break;
    default:  // Name::ps_label_font: the integer parameters returned above
      ps_label_font = value;
      break;
  }
  return diag::Done{};
}

bool is_unknown_parameter(const diag::Diagnostic& d) noexcept { return d.code == kUnknownName; }

}  // namespace hefesto::plot
