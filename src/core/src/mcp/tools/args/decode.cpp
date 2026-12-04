// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Argument decoding (design D10, Q-AGENT-15): exact decimal microns, unit
// strings, points, rectangles, layers, cells, page sizes and cursors.
//
// A number (microns) and a string with the suffix i, l, nm, um, mm or cm
// are converted exactly: value * k * e / (10 * s) internal units for the
// metric suffixes (k nanometres per unit; s and e the CIF output style's
// scale factor and expander, the rule of cmd::parse_distance), value *
// internal_per / lambda_per for `l`; a remainder is MCP-ARG-002. Grid
// units (`g`) depend on the window grid and go through cmd::parse_distance.
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#include "hefesto/mcp/tools/args/decode.hpp"

#include <cctype>
#include <numeric>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/tech/technology.hpp"
#include "mcp/json/decimal.hpp"

namespace hefesto::mcp::tools {

namespace {

__extension__ typedef __int128 Int;  // NOLINT(modernize-use-using): __extension__ needs the typedef form

// value = numerator / denominator internal units per unit of the suffix.
struct Ratio {
  Int numerator = 1;
  Int denominator = 1;
};

diag::Diagnostic off_grid(std::string text) {
  return diag::make(codes::kOffGrid, std::move(text));
}

diag::Diagnostic out_of_range(std::string text) {
  return diag::make(codes::kOutOfRange, std::move(text));
}

std::optional<Ratio> metric_ratio(std::int64_t nm_per_unit, const cmd::CoordinateUnits& units) {
  if (!units.cif_scale) {
    return std::nullopt;
  }
  const auto [s, e] = *units.cif_scale;
  if (s <= 0 || e <= 0) {
    return std::nullopt;
  }
  return Ratio{Int{nm_per_unit} * e, Int{10} * s};
}

// The ratio of a unit suffix; nullopt for `g` and unknown suffixes.
diag::Outcome<std::optional<Ratio>> suffix_ratio(std::string_view suffix, const cmd::CoordinateUnits& units) {
  if (suffix == "i") {
    return std::optional<Ratio>{Ratio{}};
  }
  if (suffix == "l") {
    if (units.lambda_per <= 0) {
      return off_grid("The technology has no lambda scale.");
    }
    return std::optional<Ratio>{Ratio{units.internal_per, units.lambda_per}};
  }
  std::int64_t k = 0;
  if (suffix == "nm") {
    k = 1;
  } else if (suffix == "um") {
    k = 1000;
  } else if (suffix == "mm") {
    k = 1'000'000;
  } else if (suffix == "cm") {
    k = 10'000'000;
  } else {
    return std::optional<Ratio>{};
  }
  const std::optional<Ratio> ratio = metric_ratio(k, units);
  if (!ratio) {
    return off_grid("Metric units need the technology's CIF/GDS output style.");
  }
  return std::optional<Ratio>{*ratio};
}

// Int power of ten for 0 <= n <= 36.
Int pow10(std::int64_t n) {
  Int result = 1;
  for (std::int64_t i = 0; i < n; ++i) {
    result *= 10;
  }
  return result;
}

// The exact value of `decimal` * `ratio` as an internal coordinate.
diag::Outcome<db::Coord> exact_internal(const detail::Decimal& decimal, const Ratio& ratio, std::string_view text) {
  if (decimal.is_zero()) {
    return db::Coord{0};
  }
  constexpr std::int64_t kMaxDigits = 24;
  const auto digit_count = static_cast<std::int64_t>(decimal.digits.size());
  if (digit_count > kMaxDigits || digit_count + std::max<std::int64_t>(decimal.exponent, 0) > kMaxDigits) {
    return out_of_range("The value " + std::string{text} + " is outside the coordinate range.");
  }
  if (decimal.exponent < -kMaxDigits) {
    return off_grid("The value " + std::string{text} + " is not on the internal grid.");
  }
  Int n = 0;
  for (const char c : decimal.digits) {
    n = n * 10 + (c - '0');
  }
  Int numerator = n * ratio.numerator;
  Int denominator = ratio.denominator;
  if (decimal.exponent >= 0) {
    numerator *= pow10(decimal.exponent);
  } else {
    denominator *= pow10(-decimal.exponent);
  }
  if (numerator % denominator != 0) {
    return off_grid("The value " + std::string{text} + " is not on the internal grid (nothing is rounded).");
  }
  const Int value = (decimal.negative ? -1 : 1) * (numerator / denominator);
  if (value > db::kPlaneMax || value < db::kPlaneMin) {
    return out_of_range("The value " + std::string{text} + " is outside the coordinate range.");
  }
  return static_cast<db::Coord>(value);
}

// "<number><suffix>": the split point between them.
std::size_t suffix_start(std::string_view text) {
  std::size_t i = text.size();
  while (i > 0 && std::isalpha(static_cast<unsigned char>(text[i - 1])) != 0) {
    --i;
  }
  // An exponent's 'e' belongs to the number only when digits follow it.
  return i;
}

diag::Outcome<db::Coord> grid_length(std::string_view text, const cmd::CoordinateUnits& units, cmd::Axis axis,
                                     bool relative) {
  const cmd::DistanceRequest request{axis, relative, 1};
  if (cmd::distance_overflows(text, units, request)) {
    return out_of_range("The value " + std::string{text} + " is outside the coordinate range.");
  }
  diag::CollectingSink warnings;
  diag::Outcome<std::int32_t> parsed = cmd::parse_distance(text, units, request, &warnings);
  if (!parsed.ok()) {
    return off_grid(parsed.error().text);
  }
  if (!warnings.take().empty()) {
    return off_grid("The value " + std::string{text} + " is malformed.");
  }
  return parsed.value();
}

diag::Outcome<db::Coord> string_length(std::string_view text, const cmd::CoordinateUnits& units, cmd::Axis axis,
                                       bool relative) {
  const std::size_t split = suffix_start(text);
  const std::string_view number = text.substr(0, split);
  const std::string_view suffix = text.substr(split);
  if (suffix == "g") {
    return grid_length(text, units, axis, relative);
  }
  diag::Outcome<std::optional<Ratio>> ratio = suffix_ratio(suffix, units);
  if (!ratio.ok()) {
    return ratio.error();
  }
  // JSON's number grammar plus a leading '+' or '.', as typed commands read.
  std::string normalized{number.starts_with('+') ? number.substr(1) : number};
  if (normalized.starts_with('.') || normalized.starts_with("-.")) {
    normalized.insert(normalized.find('.'), "0");
  }
  if (normalized.ends_with('.')) {
    normalized += '0';
  }
  const std::optional<detail::Decimal> decimal = detail::parse_decimal(normalized);
  if (!ratio.value() || !decimal) {
    return off_grid("The value \"" + std::string{text} +
                    "\" is not a number with a unit suffix (i, l, g, nm, um, mm, cm).");
  }
  return exact_internal(*decimal, *ratio.value(), text);
}

}  // namespace

diag::Outcome<db::Coord> decode_length(const Json& value, const cmd::CoordinateUnits& units, cmd::Axis axis,
                                       bool relative) {
  if (value.is_string()) {
    return string_length(value.get_ref<const std::string&>(), units, axis, relative);
  }
  const std::optional<std::string> text = number_text(value);
  if (!text) {
    return off_grid("A coordinate must be a number of microns or a string with a unit.");
  }
  const std::optional<detail::Decimal> decimal = detail::parse_decimal(*text);
  const std::optional<Ratio> ratio = metric_ratio(1000, units);
  if (!decimal || !ratio) {
    return off_grid(!decimal ? "The value " + *text + " is malformed."
                             : std::string{"Microns need the technology's CIF/GDS output style."});
  }
  return exact_internal(*decimal, *ratio, *text);
}

diag::Outcome<db::Point> decode_point(const Json& value, const cmd::CoordinateUnits& units) {
  if (!value.is_array() || value.size() != 2) {
    return off_grid("A point must be [x, y].");
  }
  diag::Outcome<db::Coord> x = decode_length(value[0], units, cmd::Axis::x, false);
  if (!x.ok()) {
    return x.error();
  }
  diag::Outcome<db::Coord> y = decode_length(value[1], units, cmd::Axis::y, false);
  if (!y.ok()) {
    return y.error();
  }
  return db::Point{x.value(), y.value()};
}

diag::Outcome<db::Rect> decode_rect(const Json& value, const cmd::CoordinateUnits& units) {
  if (!value.is_array() || value.size() != 4) {
    return off_grid("A rectangle must be [x1, y1, x2, y2].");
  }
  std::array<db::Coord, 4> c{};
  for (std::size_t i = 0; i < 4; ++i) {
    diag::Outcome<db::Coord> v = decode_length(value[i], units, i % 2 == 0 ? cmd::Axis::x : cmd::Axis::y, false);
    if (!v.ok()) {
      return v.error();
    }
    c.at(i) = v.value();
  }
  const db::Rect rect = db::canonical(db::Rect{c[0], c[1], c[2], c[3]});
  if (rect.is_null()) {
    return off_grid("The rectangle " + write_json(value) + " is empty.");
  }
  return rect;
}

diag::Outcome<std::vector<std::string>> decode_layers(const Json& value, const tech::Technology& technology) {
  std::vector<std::string> names;
  if (value.is_string()) {
    names.push_back(value.get<std::string>());
  } else if (value.is_array()) {
    for (const Json& name : value) {
      if (!name.is_string()) {
        return diag::make(codes::kUnknownLayer, "A layer must be named by a string.");
      }
      names.push_back(name.get<std::string>());
    }
  } else {
    return diag::make(codes::kUnknownLayer, "Layers must be a name or an array of names.");
  }
  const auto aliases = technology.aliases();
  for (const std::string& name : names) {
    const bool alias = std::any_of(aliases.begin(), aliases.end(), [&](const auto& a) { return a.first == name; });
    const tech::Lookup<tech::TileType> type = technology.find_type(name);
    if (!alias && !type.ok()) {
      return diag::make(codes::kUnknownLayer, "Unknown layer \"" + name + "\"" +
                                                  (type.error == tech::LookupError::ambiguous ? " (ambiguous)." : "."));
    }
  }
  return names;
}

diag::Outcome<std::string> decode_cell(const Json& value, const db::CellLibrary* library) {
  constexpr std::size_t kMaxName = 1024;
  if (!value.is_string()) {
    return off_grid("A cell must be named by a string.");
  }
  const auto& name = value.get_ref<const std::string&>();
  const bool bad_char = std::any_of(name.begin(), name.end(), [](char c) {
    return std::isspace(static_cast<unsigned char>(c)) != 0 || std::iscntrl(static_cast<unsigned char>(c)) != 0;
  });
  if (name.empty() || name.size() > kMaxName || bad_char) {
    return off_grid("\"" + name + "\" is not a cell name.");
  }
  if (library != nullptr && library->find(name) == nullptr) {
    return diag::make(codes::kNoSuchCell, "No cell named \"" + name + "\".");
  }
  return name;
}

diag::Outcome<std::size_t> decode_limit(const Json& value, const Limits& limits) {
  if (value.is_null()) {
    return limits.default_page;
  }
  const std::optional<std::int64_t> n = number_as_int64(value);
  if (!n || *n < 1 || static_cast<std::uint64_t>(*n) > limits.max_page) {
    return out_of_range("limit must be an integer from 1 to " + std::to_string(limits.max_page) + ".");
  }
  return static_cast<std::size_t>(*n);
}

diag::Outcome<std::optional<Cursor>> decode_cursor(const Json& value, CursorKind kind) {
  if (value.is_null()) {
    return std::optional<Cursor>{};
  }
  if (!value.is_string()) {
    return diag::make(codes::kInvalidParams, "Invalid cursor: the cursor must be a string.");
  }
  diag::Outcome<Cursor> cursor = Cursor::decode(value.get<std::string>(), kind);
  if (!cursor.ok()) {
    return cursor.error();
  }
  return std::optional<Cursor>{std::move(cursor).value()};
}

std::string format_microns(db::Coord internal, const cmd::CoordinateUnits& units) {
  if (!units.cif_scale || (*units.cif_scale)[0] <= 0 || (*units.cif_scale)[1] <= 0) {
    return std::to_string(internal) + "i";
  }
  const auto [s, e] = *units.cif_scale;
  // microns = internal * s / (100 * e)
  Int numerator = Int{internal} * s;
  Int denominator = Int{100} * e;
  const bool negative = numerator < 0;
  if (negative) {
    numerator = -numerator;
  }
  std::string text = (negative ? "-" : "") + std::to_string(static_cast<long long>(numerator / denominator));
  Int remainder = numerator % denominator;
  constexpr int kMaxFraction = 12;  // a non-terminating fraction is cut here
  if (remainder != 0) {
    text += '.';
    for (int i = 0; i < kMaxFraction && remainder != 0; ++i) {
      remainder *= 10;
      text += static_cast<char>('0' + static_cast<int>(remainder / denominator));
      remainder %= denominator;
    }
  }
  return text == "-0" ? "0" : text;
}

Json coordinate_json(db::Coord internal, const cmd::CoordinateUnits& units) {
  Json out = Json::object();
  out["um"] = format_microns(internal, units);
  out["iu"] = internal;
  return out;
}

}  // namespace hefesto::mcp::tools
