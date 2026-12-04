// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The technology `router` section (capability tech-file-format "Router
// technology section grammar"; Q-LEGACY-150). The channel router that used
// it was removed from scope on 2026-12-03, but technology files keep the
// section, so each line is checked as Magic's RtrTechLine checks it and
// reports Magic's messages; the load never fails because of them. The lines
// stay in the raw section (plot reads the `layer1`/`layer2` widths); the
// values RtrTechFinal derives (contact offset, paint and subcell
// separations) are not computed: only `route tech` printed them.
//
// Numbers follow atoi() on Magic's reference build (glibc, LP64): strtol's
// leading integer, saturated to a long and truncated to an int.
//
// Ported from Magic VLSI 8.3.694 router/rtrTech.c (RtrTechLine), Copyright
// (C) 1985, 1990 Regents of the University of California (see
// THIRD_PARTY_NOTICES.md).
//
// Owner: TECH.

#include <cstdint>
#include <string>

#include "tech/build_state.hpp"

namespace hefesto::tech {

namespace {

constexpr std::string_view kRouterCode = "TECH-ROUTER-001";

int magic_atoi(std::string_view text) noexcept {
  const auto wide = static_cast<unsigned long long>(str_to_int(text));
  return static_cast<int>(static_cast<std::uint32_t>(wide));
}

void router_error(BuildState& s, std::string text) {
  s.r().emit(kRouterCode, std::move(text));
}

void wrong_count(BuildState& s, const std::string& keyword) {
  router_error(s, "Wrong number of arguments in router " + keyword + " statement.");
}

// DBTechNoisyNameType: only the message matters here.
void check_type(BuildState& s, std::string_view name) {
  (void)noisy_name_type(s.d, name, s.rep, Noise::error);
}

void check_width(BuildState& s, std::string_view what, std::string_view value) {
  const int width = magic_atoi(value);
  if (width <= 0) {
    router_error(s, std::string{what} + " width must be positive; " + std::to_string(width) + " is illegal.");
  }
}

// `layer1` / `layer2`: type, width, then (types, separation) pairs. Every
// complete pair is checked before an odd trailing field is reported.
void layer_line(BuildState& s, Tokens t) {
  const bool first = t[0] == "layer1";
  if (t.size() < 3) {
    wrong_count(s, t[0]);
    return;
  }
  check_type(s, t[1]);
  check_width(s, first ? "Layer1" : "Layer2", t[2]);
  std::size_t i = 3;
  for (; i + 1 < t.size(); i += 2) {
    (void)name_mask(s.d, t[i], s.rep, Noise::error);
    const int distance = magic_atoi(t[i + 1]);
    if (distance < 0) {
      // Magic's two messages differ in their punctuation.
      router_error(s, first ? "Layer1 obstacle separation must be positive; " + std::to_string(distance) + " is illegal."
                            : "Layer2 obstacle separation must be positive: " + std::to_string(distance) + " is illegal.");
    }
  }
  if (i < t.size()) {
    wrong_count(s, t[0]);
  }
}

void check_surround(BuildState& s, std::string_view what, const std::string& value) {
  if (!str_is_int(value)) {
    router_error(s, std::string{what} + " contact surround \"" + value + "\" isn't integral.");
  } else if (magic_atoi(value) < 0) {
    router_error(s, std::string{what} + " contact surround \"" + value + "\" mustn't be negative.");
  }
}

void contacts_line(BuildState& s, Tokens t) {
  if (t.size() != 3 && t.size() != 5) {
    wrong_count(s, t[0]);
    return;
  }
  check_type(s, t[1]);
  check_width(s, "Contact", t[2]);
  if (t.size() == 5) {
    check_surround(s, "Metal", t[3]);
    check_surround(s, "Poly", t[4]);
  }
}

void gridspacing_line(BuildState& s, Tokens t) {
  if (t.size() != 2) {
    wrong_count(s, t[0]);
    return;
  }
  const int spacing = magic_atoi(t[1]);
  if (spacing <= 0) {
    router_error(s, "Gridspacing must be positive; " + std::to_string(spacing) + " is illegal.");
  }
}

}  // namespace

void router_line(BuildState& s, Tokens tokens) {
  if (tokens.empty()) {
    return;
  }
  const std::string& keyword = tokens[0];
  if (keyword == "layer1" || keyword == "layer2") {
    layer_line(s, tokens);
  } else if (keyword == "contacts") {
    contacts_line(s, tokens);
  } else if (keyword == "gridspacing") {
    gridspacing_line(s, tokens);
  } else {
    router_error(s, "Unknown router statement \"" + keyword + "\".");
  }
}

}  // namespace hefesto::tech
