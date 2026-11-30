// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `iroute spacings` (capability router-maze-iroute "Spacings subcommand";
// design D12): the listing, CLEAR, one spacing, and the setting of type and
// value pairs with Magic's messages. As Magic (Q-LEGACY-46 (2), replicate in
// both modes) a value below -1 ends the command while other bad values are
// skipped, so a set can apply in part, and an odd argument count prints the
// usage line naming `*iroute spacing`. Values are read with the standard
// coordinate parser (Magic's cmdParseCoord after StrIsNumeric), so the `i`
// suffix that saveParameters writes with magic-compat OFF (Q-LEGACY-43)
// reads back in internal units. Listings name the defined tile types only
// (Q-LEGACY-35): Magic also prints the unused type slots as "(null)=0".
//
// Ported from Magic VLSI 8.3.694 irouter/irCommand.c (irSpacingsCmd),
// Copyright (C) 1987, 1990 Michael H. Arnold, Walter S. Scott and the
// Regents of the University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: IROUTE.

#include <array>
#include <string>

#include "db/command_util.hpp"
#include "route/iroute/internal.hpp"

namespace hefesto::route::iroute_detail {

namespace {

constexpr std::array<std::string_view, 4> kNilNames = {"n", "nil", "none", "null"};
constexpr std::array<std::string_view, 1> kSubcell = {"subcell"};

/// irFindRouteType: the route layer or contact of `type`.
RouteType* find_route_type(MazeStyle& style, tech::TileType type) {
  for (const RouteTypeRef ref : style.types) {
    RouteType& route = style.route_type(ref);
    if (route.type == type) {
      return &route;
    }
  }
  return nullptr;
}

/// A spacing target: a tile type, or SUBCELL.
struct Target {
  bool subcell = false;
  tech::TileType type = tech::kSpace;
};

int& spacing_of(RouteType& route, Target target) {
  if (target.subcell) {
    return route.subcell_spacing;
  }
  if (target.type >= route.spacing.size()) {
    route.spacing.resize(static_cast<std::size_t>(target.type) + 1, -1);
  }
  return route.spacing[target.type];
}

/// "<name>:  " then "<type>=<n> " for each spacing >= 0, "SUBCELL=<n> ",
/// and a blank line.
std::string spacing_line(const tech::Technology& tech, const RouteType& route) {
  std::string text = long_name(tech, route.type) + ":  ";
  for (std::size_t i = 0; i < route.spacing.size(); ++i) {
    if (route.spacing[i] >= 0) {
      text += long_name(tech, static_cast<tech::TileType>(i)) + "=" + std::to_string(route.spacing[i]) + " ";
    }
  }
  if (route.subcell_spacing >= 0) {
    text += "SUBCELL=" + std::to_string(route.subcell_spacing) + " ";
  }
  return text + "\n\n";
}

/// The route type argv[2] names, or nullptr after Magic's error.
RouteType* named_route_type(Request& q) {
  const int type = name_type(q.tech, q.argv(2));
  if (type < 0) {
    q.out.error(kUnknownName, "Unrecognized layer (type): \"" + first20(q.argv(2)) + "\"");
    return nullptr;
  }
  RouteType* route = find_route_type(q.style, static_cast<tech::TileType>(type));
  if (route == nullptr) {
    q.out.error(kUnknownName, "Unrecognized route layer or contact: \"" + first20(q.argv(2)) + "\"");
  }
  return route;
}

/// A type name or a prefix of "subcell"; nullopt when neither.
std::optional<Target> target_of(const Request& q, std::string_view word) {
  const int type = name_type(q.tech, word);
  if (type >= 0) {
    return Target{false, static_cast<tech::TileType>(type)};
  }
  if (lookup(word, kSubcell) >= 0) {
    return Target{true, tech::kSpace};
  }
  return std::nullopt;
}

void clear_all(MazeStyle& style) {
  for (const RouteTypeRef ref : style.types) {
    RouteType& route = style.route_type(ref);
    std::fill(route.spacing.begin(), route.spacing.end(), -1);
    route.subcell_spacing = -1;
  }
}

void bad_value_list(Console& out) {
  std::string valid = "Valid spacing values are:  <a nonnegative integer> -1";
  for (const std::string_view name : kNilNames) {
    valid += " ";
    valid += name;
  }
  out.error(kBadValue, std::move(valid));
}

/// What one value word gives: a value, skip the pair, or stop the command.
struct ParsedValue {
  enum class Kind : std::uint8_t { value, skip, stop } kind = Kind::value;
  int value = 0;
};

ParsedValue parse_numeric(Request& q, std::string_view word) {
  diag::Outcome<db::cmdutil::Session> session = db::cmdutil::session(q.ctx);
  if (!session.ok()) {
    q.out.error(kBadValue, session.error().text);
    return {ParsedValue::Kind::stop, 0};
  }
  diag::Outcome<db::Coord> coord = db::cmdutil::parse_distance(session.value(), word, cmd::Axis::y, true);
  if (!coord.ok()) {
    q.out.error(kBadValue, coord.error().text);
    return {ParsedValue::Kind::skip, 0};
  }
  const db::Coord value = coord.value();
  if (value < -1) {
    q.out.error(kBadValue, "\nBad spacing value: " + std::to_string(value));
    bad_value_list(q.out);
    return {ParsedValue::Kind::stop, 0};
  }
  return {ParsedValue::Kind::value, static_cast<int>(value)};
}

ParsedValue parse_value(Request& q, std::string_view word) {
  if (str_is_numeric(word)) {
    return parse_numeric(q, word);
  }
  const int which = lookup(word, kNilNames);
  if (which >= 0) {
    return {ParsedValue::Kind::value, -1};
  }
  if (which == -1) {
    q.out.error(kBadValue, "\nAmbiguous value: \"" + std::string{word} + "\"");
    return {ParsedValue::Kind::skip, 0};
  }
  q.out.error(kBadValue, "Bad spacing value: " + std::string{word});
  bad_value_list(q.out);
  return {ParsedValue::Kind::skip, 0};
}

void show_one(Request& q) {
  RouteType* route = named_route_type(q);
  if (route == nullptr) {
    return;
  }
  const std::optional<Target> target = target_of(q, q.argv(3));
  if (!target) {
    q.out.error(kUnknownName, "Unrecognized layer (type): \"" + first20(q.argv(3)) + "\"");
    return;
  }
  const int value = spacing_of(*route, *target);
  q.out.print(value >= 0 ? "\t" + std::to_string(value) + "\n" : std::string{"\tNIL\n"});
}

void set_pairs(Request& q) {
  RouteType* route = named_route_type(q);
  if (route == nullptr) {
    return;
  }
  q.out.print("\t");
  for (int i = 3; i < q.argc(); i += 2) {
    const std::optional<Target> target = target_of(q, q.argv(i));
    if (!target) {
      q.out.error(kUnknownName, "\nUnrecognized layer (type): \"" + first20(q.argv(i)) + "\"");
      continue;
    }
    const ParsedValue parsed = parse_value(q, q.argv(i + 1));
    if (parsed.kind == ParsedValue::Kind::stop) {
      return;  // Magic returns before ending the echo line
    }
    if (parsed.kind == ParsedValue::Kind::skip) {
      continue;
    }
    spacing_of(*route, *target) = parsed.value;
    const std::string name = target->subcell ? std::string{"SUBCELL"} : long_name(q.tech, target->type);
    q.out.print(parsed.value != -1 ? " " + name + "=" + std::to_string(parsed.value) : " " + name + "=NIL");
  }
  q.out.print("\n");
}

}  // namespace

cmd::CommandResult spacings_cmd(Request& q) {
  const int argc = q.argc();
  if (argc == 2) {
    for (const RouteTypeRef ref : q.style.types) {
      q.out.print(spacing_line(q.tech, q.style.route_type(ref)));
    }
  } else if (argc == 3 && q.argv(2) == "CLEAR") {
    clear_all(q.style);
  } else if (argc == 3) {
    if (const RouteType* route = named_route_type(q)) {
      q.out.print(spacing_line(q.tech, *route));
    }
  } else if (argc == 4) {
    show_one(q);
  } else if (argc % 2 == 0) {
    q.out.error(kSubcommand, "Type and value args don't pair evenly.");
    q.out.error(kSubcommand,
                "Usage:  *iroute spacing [routeType] [type1] [value1] [type2 value2] ... [typen valuen]");
  } else {
    set_pairs(q);
  }
  return cmd::CommandResult::success();
}

}  // namespace hefesto::route::iroute_detail
