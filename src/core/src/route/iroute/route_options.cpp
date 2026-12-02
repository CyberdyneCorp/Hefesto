// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `iroute route` options and the bare `iroute` (capability
// router-maze-iroute "iroute route options", "Route timeout", "Route
// results"; design D12, D14). The options are matched as Magic's Lookup
// matches them (exact, else a unique prefix, without case); every error
// aborts the command before anything is routed, and the last start or
// destination option wins. `-timeout n` becomes a deadline on this
// invocation's cancel token (Q-LEGACY-41): nothing is armed while the
// options are read, so an option error after `-timeout` leaves no timer
// behind. Coordinates follow Q-LEGACY-45 (parse_route_coord). One
// hardening fix in both settings: a coordinate outside the usable plane is
// refused (Q-LEGACY-122). The scripting result is one of Magic's six
// `Route ...` texts, or empty when nothing was routed (MZ_NO_ACTION).
//
// Ported from Magic VLSI 8.3.694 irouter/irCommand.c (irRouteCmd,
// IRCommand), Copyright (C) 1987, 1990 Michael H. Arnold, Walter S. Scott
// and the Regents of the University of California (see
// THIRD_PARTY_NOTICES.md).
//
// Owner: IROUTE.

#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>

#include "db/command_util.hpp"
#include "hefesto/cmd/coordinates.hpp"
#include "hefesto/db/layer_list.hpp"
#include "hefesto/route/iroute/commands.hpp"
#include "hefesto/tech/commands.hpp"
#include "route/iroute/route.hpp"

namespace hefesto::route {

namespace iroute {

namespace {

/// The number strtod reads at the start of `word`, if any, is finite and
/// no larger than the usable plane, and evaluating the whole word (each
/// operand after its unit, each operator) never leaves 32 bits, which
/// Magic's cmdParseCoord would wrap into an in-plane value.
bool within_plane(std::string_view word, const cmd::CoordinateUnits& units, cmd::Axis axis) {
  const std::string text{word};
  char* end = nullptr;
  const double lead = std::strtod(text.c_str(), &end);
  if (end == text.c_str()) {
    return true;  // not a number: the parsers report it
  }
  return std::isfinite(lead) && std::fabs(lead) <= static_cast<double>(db::kPlaneMax) &&
         !cmd::distance_overflows(word, units, cmd::DistanceRequest{axis, false, 1});
}

}  // namespace

std::optional<db::Coord> parse_route_coord(std::string_view word, const cmd::CoordinateUnits& units, cmd::Axis axis,
                                           bool magic_compat, diag::DiagnosticSink* sink) {
  // Q-LEGACY-122 (both settings): a number beyond the usable plane (or
  // not finite, or an expression that wraps) is refused before the
  // coordinate parser wraps it.
  if (!within_plane(word, units, axis)) {
    return std::nullopt;
  }
  double value = 0.0;
  if (magic_compat) {
    if (!iroute_detail::str_is_numeric(word)) {
      return std::nullopt;
    }
    // cmdParseCoord(w, arg, FALSE, is_x): an unparseable word is 0, with the warning.
    const diag::Outcome<std::int32_t> read = cmd::parse_distance(word, units, cmd::DistanceRequest{axis, false, 1}, sink);
    if (!read.ok()) {
      if (sink != nullptr) {
        sink->emit(read.error());
      }
      return std::nullopt;
    }
    value = read.value();
  } else {
    const diag::Outcome<double> read = cmd::parse_coordinate(word, units, axis, false, nullptr);
    if (!read.ok()) {
      return std::nullopt;
    }
    value = std::round(read.value());
  }
  // Q-LEGACY-122 (both settings): the engine works inside the usable plane.
  if (!(value >= static_cast<double>(db::kPlaneMin) && value <= static_cast<double>(db::kPlaneMax))) {
    return std::nullopt;
  }
  return static_cast<db::Coord>(value);
}

AlreadyRoutedReport report_already_routed(bool magic_compat) {
  if (magic_compat) {
    return {true, "Route Failed."};
  }
  return {false, "Already routed."};
}

}  // namespace iroute

namespace iroute_detail {

namespace {

constexpr std::array<std::string_view, 10> kOptions = {"-dbox",       "-dlabel",  "-dlayers", "-drect",
                                                      "-dselection", "-scursor", "-slabel",  "-slayers",
                                                      "-spoint",     "-timeout"};

/// The option loop's state: argv index `i` of the word being read.
struct OptionParser {
  Request& q;
  RouteOptions& o;
  cmd::CoordinateUnits units;
  int i = 2;

  /// Advances to the option's next argument; reports `missing` when there is none.
  bool next(std::string_view missing) {
    if (++i >= q.argc()) {
      q.out.error(kRouteOption, std::string{missing});
      return false;
    }
    return true;
  }
  [[nodiscard]] std::string_view word() const { return q.argv(i); }
};

/// One coordinate argument (`first` is the first `-dRect` field, whose
/// error Magic words "Non coordinate").
std::optional<db::Coord> coordinate(OptionParser& p, cmd::Axis axis, bool first) {
  if (!p.next("Incomplete coordinates.")) {
    return std::nullopt;
  }
  std::optional<db::Coord> value =
      iroute::parse_route_coord(p.word(), p.units, axis, p.q.magic_compat, &p.q.ctx.sink());
  if (!value) {
    p.q.out.error(kRouteOption, std::string{first ? "Non coordinate: " : "Nonnumeric coordinate: "} +
                                    std::string{p.word()});
  }
  return value;
}

/// `-dLayers` / `-sLayers`: the active route layers of the list, in front
/// of those already given (Magic's LIST_ADD).
bool layer_list(OptionParser& p, LayerList& list, std::string_view which) {
  if (!p.next("Missing layer list.")) {
    return false;
  }
  tech::TypeMask mask;
  diag::Outcome<db::LayerList> parsed = db::parse_layer_list(p.word(), p.q.tech);
  if (parsed.ok()) {
    mask = parsed.value().types;
  } else {
    if (db::is_bad_layer_name(parsed.error())) {
      p.q.out.print(tech::layer_names_text(p.q.tech));
    }
    p.q.out.emit(parsed.error());
  }
  for (std::size_t n = 0; n < p.q.style.layers.size(); ++n) {
    const RouteType& route = p.q.style.layers[n].route;
    if (mask.test(route.type) && route.active) {
      list.insert(list.begin(), n);
    }
  }
  if (list.empty()) {
    p.q.out.error(kRouteOption, "No active route layers in " + std::string{which} + " list!");
    return false;
  }
  return true;
}

bool label_option(OptionParser& p, std::string& label) {
  if (!p.next("Missing label.")) {
    return false;
  }
  label = std::string{p.word()};
  return true;
}

bool rect_option(OptionParser& p) {
  const std::optional<db::Coord> x0 = coordinate(p, cmd::Axis::x, true);
  const std::optional<db::Coord> y0 = x0 ? coordinate(p, cmd::Axis::y, false) : std::nullopt;
  const std::optional<db::Coord> x1 = y0 ? coordinate(p, cmd::Axis::x, false) : std::nullopt;
  const std::optional<db::Coord> y1 = x1 ? coordinate(p, cmd::Axis::y, false) : std::nullopt;
  if (!y1) {
    return false;
  }
  p.o.dest = DestKind::rect;
  p.o.dest_rect = db::Rect{*x0, *y0, *x1, *y1};
  return true;
}

bool point_option(OptionParser& p) {
  const std::optional<db::Coord> x = coordinate(p, cmd::Axis::x, false);
  const std::optional<db::Coord> y = x ? coordinate(p, cmd::Axis::y, false) : std::nullopt;
  if (!y) {
    return false;
  }
  p.o.start = StartKind::point;
  p.o.start_point = db::Point{*x, *y};
  return true;
}

bool timeout_option(OptionParser& p) {
  if (!p.next("No timeout value given.")) {
    return false;
  }
  const std::optional<int> seconds = magic_int(p.word());
  if (!seconds) {
    p.q.out.error(kRouteOption, "Noninteger timeout value: " + std::string{p.word()});
    return false;
  }
  p.o.timeout = seconds;
  return true;
}

/// One option (by its index in kOptions); false after an error.
bool apply_option(OptionParser& p, int which) {
  switch (which) {
    case 0:
      p.o.dest = DestKind::box;
      return true;
    case 1:
      p.o.dest = DestKind::label;
      return label_option(p, p.o.dest_label);
    case 2:
      return layer_list(p, p.o.dest_layers, "destination");
    case 3:
      return rect_option(p);
    case 4:
      p.o.dest = DestKind::selection;
      return true;
    case 5:
      p.o.start = StartKind::cursor;
      return true;
    case 6:
      p.o.start = StartKind::label;
      return label_option(p, p.o.start_label);
    case 7:
      return layer_list(p, p.o.start_layers, "start");
    case 8:
      return point_option(p);
    default:
      return timeout_option(p);
  }
}

cmd::CommandResult route_result(std::optional<maze::ResultCode> code) {
  if (!code) {
    return cmd::CommandResult::success();
  }
  return cmd::CommandResult::success(cmd::Value{result_text(*code)});
}

}  // namespace

std::optional<RouteOptions> parse_route_options(Request& q) {
  RouteOptions o;
  diag::Outcome<db::cmdutil::Session> session = db::cmdutil::session(q.ctx);
  if (!session.ok()) {
    q.out.error(kRouteSetup, session.error().text);
    return std::nullopt;
  }
  OptionParser p{q, o, db::cmdutil::coordinate_units(session.value())};
  for (; p.i < q.argc(); ++p.i) {
    const int which = lookup(p.word(), kOptions);
    if (which == -2) {
      q.out.error(kRouteOption, "Bad option to 'iroute route':  '" + std::string{p.word()} + "'");
      return std::nullopt;
    }
    if (which == -1) {
      q.out.error(kRouteOption, "Ambiguous option to 'iroute route':  '" + std::string{p.word()} + "'");
      return std::nullopt;
    }
    if (!apply_option(p, which)) {
      return std::nullopt;
    }
  }
  return o;
}

std::string result_text(maze::ResultCode code) {
  switch (code) {
    case maze::ResultCode::success:
      return "Route success";
    case maze::ResultCode::best_before_interrupt:
      return "Route best before interrupt";
    case maze::ResultCode::failure:
      return "Route failure";
    case maze::ResultCode::unroutable:
      return "Route unroutable";
    case maze::ResultCode::interrupted:
      return "Route interrupted";
    case maze::ResultCode::already_routed:
      return "Route already routed";
  }
  return {};
}

cmd::CommandResult route_cmd(Request& q) {
  const std::optional<RouteOptions> options = parse_route_options(q);
  if (!options) {
    return cmd::CommandResult::success();
  }
  return route_result(run_route(q, *options));
}

cmd::CommandResult route_default(Request& q) {
  return route_result(run_route(q, RouteOptions{}));
}

}  // namespace iroute_detail

}  // namespace hefesto::route
