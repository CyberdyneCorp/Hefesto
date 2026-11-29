// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `iroute search`, `verbosity`, `version` and `wizard` (capability
// router-maze-iroute "Search, verbosity, version and wizard parameters";
// design D12), with Magic's messages and print formats. Two fixes in both
// magic-compat settings:
//   - `wizard penalty` refuses a value whose mantissa |p x 2| does not fit
//     in 32 bits, NaN included (Q-LEGACY-47; Magic's float-to-int
//     conversion is undefined there); negative values stay legal, as Magic;
//   - integers that do not fit in an int are refused as non-integers
//     (Q-LEGACY-120).
// `wizard window .` takes the window the command applies to (Magic's
// irWindow): the window under the pointer, or a session's only layout
// window (headless runs).
//
// Ported from Magic VLSI 8.3.694 irouter/irCommand.c (irSearchCmd,
// irVerbosityCmd, irVersionCmd, irWizardCmd, irSrSet*, irWzdSet*),
// Copyright (C) 1987, 1990 Michael H. Arnold, Walter S. Scott and the
// Regents of the University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: IROUTE.

#include <array>
#include <cmath>
#include <cstdlib>
#include <string>

#include "hefesto/editor/editor_state.hpp"
#include "route/iroute/internal.hpp"

namespace hefesto::route::iroute_detail {

namespace {

/// What a wizard setter changes. `window` is the `wizard window` setting;
/// `pointer` the id of the window the command applies to (for `.`).
struct WizardTarget {
  MazeStyle& style;
  std::optional<int>& window;
  Console& out;
  std::optional<int> pointer;
};

/// Sets (when `value` is given) and returns the printed value; nullopt when
/// Magic returns after an error without printing it.
using WizardSetter = std::optional<std::string> (*)(WizardTarget&, std::optional<std::string_view>);

std::optional<std::string> set_bloom(WizardTarget& t, std::optional<std::string_view> value) {
  return noisy_dlong(t.out, t.style.bloom_delta_cost, value);
}

std::optional<std::string> set_bloom_limit(WizardTarget& t, std::optional<std::string_view> value) {
  return noisy_int(t.out, t.style.bloom_limit, value);
}

std::optional<std::string> set_bounds(WizardTarget& t, std::optional<std::string_view> value) {
  return noisy_auto_int(t.out, t.style.bounds_increment, value);
}

std::optional<std::string> set_estimate(WizardTarget& t, std::optional<std::string_view> value) {
  return noisy_bool(t.out, t.style.estimate, value);
}

std::optional<std::string> set_expand(WizardTarget& t, std::optional<std::string_view> value) {
  return noisy_bool(t.out, t.style.expand_endpoints, value);
}

// irWzdSetPenalty: sscanf("%f"), then (int)(value * 2^exponent).
std::optional<std::string> set_penalty(WizardTarget& t, std::optional<std::string_view> value) {
  if (value) {
    const std::string text{*value};
    char* end = nullptr;
    const float parsed = std::strtof(text.c_str(), &end);
    const float mantissa = parsed * static_cast<float>(std::int64_t{1} << t.style.penalty.exponent);
    constexpr float kLimit = 2147483648.0F;  // 2^31
    if (end == text.c_str()) {
      t.out.error(kBadValue, "Bad penalty value: " + text);
    } else if (!(std::fabs(mantissa) < kLimit)) {
      t.out.error(kPenaltyRange, "Penalty value out of range: " + text);  // Q-LEGACY-47
    } else {
      t.style.penalty.mantissa = static_cast<std::int64_t>(static_cast<int>(mantissa));
    }
  }
  return penalty_text(t.style.penalty);
}

std::optional<std::string> set_penetration(WizardTarget& t, std::optional<std::string_view> value) {
  return noisy_auto_int(t.out, t.style.max_walk_length, value);
}

std::optional<std::string> set_window(WizardTarget& t, std::optional<std::string_view> value) {
  constexpr std::array<std::string_view, 2> kSpecial = {"command", "."};
  if (value) {
    const int which = lookup(*value, kSpecial);
    const std::optional<int> id = which == -2 ? magic_int(*value) : std::nullopt;
    if (which == -1) {
      t.out.error(kBadValue, "Ambiguous argument: '" + std::string{*value} + "'");
      t.out.error(kBadValue, "Argument must 'COMMAND', '.', or a nonneg. integer");
      return std::nullopt;
    }
    if (which == 0) {
      t.window.reset();
    } else if (which == 1) {
      if (!t.pointer) {
        t.out.error(kNoWindow, "Point to a layout window first!");
        return std::nullopt;
      }
      t.window = t.pointer;
    } else if (id && *id >= 0) {
      t.window = id;
    } else {
      t.out.error(kBadValue, "Bad argument: \"" + std::string{*value} + "\"");
      t.out.error(kBadValue, "Argument must be 'COMMAND', '.', or a nonneg. integer");
      return std::nullopt;
    }
  }
  return window_text(t.window);
}

constexpr std::array<std::string_view, 8> kWizardNames = {
    "bloom", "bloomLimit", "boundsIncrement", "estimate", "expandEndpoints", "penalty", "penetration", "window"};
constexpr std::array<WizardSetter, 8> kWizardSetters = {set_bloom,    set_bloom_limit, set_bounds,      set_estimate,
                                                        set_expand,   set_penalty,     set_penetration, set_window};

constexpr std::array<std::string_view, 2> kSearchNames = {"rate", "width"};

std::string search_value(MazeStyle& style, Console& out, std::size_t which, std::optional<std::string_view> value) {
  return noisy_dlong(out, which == 0 ? style.window_rate : style.window_width, value);
}

/// irWindow: the window the command applies to (the one under the pointer,
/// else the only layout window, as windCheckOnlyWindow).
std::optional<int> command_window(const editor::EditorState& editor) {
  const view::LayoutWindow* window = nullptr;
  if (editor.command_point) {
    window = editor.windows.find(editor.command_point->window);
  }
  if (window == nullptr && editor.windows.size() == 1) {
    window = editor.windows.current();
  }
  return window != nullptr ? std::optional<int>{window->id()} : std::nullopt;
}

/// "Unrecognized parameter: <p>" and the list of valid names.
void unknown_parameter(Console& out, std::string_view word, std::string_view valid,
                       std::span<const std::string_view> names) {
  std::string list{valid};
  for (const std::string_view name : names) {
    list += " ";
    list += name;
  }
  out.error(kUnknownName, "Unrecognized parameter: " + std::string{word});
  out.error(kUnknownName, std::move(list));
}

/// The table lookup of `search` and `wizard`; nullopt after an error.
std::optional<std::size_t> find_parameter(Request& q, std::span<const std::string_view> names,
                                          std::string_view valid) {
  const int which = lookup(q.argv(2), names);
  if (which == -1) {
    q.out.error(kUnknownName, "Ambiguous parameter: \"" + std::string{q.argv(2)} + "\"");
    return std::nullopt;
  }
  if (which < 0) {
    unknown_parameter(q.out, q.argv(2), valid, names);
    return std::nullopt;
  }
  return static_cast<std::size_t>(which);
}

std::optional<std::string_view> new_value(const Request& q) {
  return q.argc() == 4 ? std::optional<std::string_view>{q.argv(3)} : std::nullopt;
}

}  // namespace

cmd::CommandResult search_cmd(Request& q) {
  if (q.argc() == 2) {
    for (std::size_t n = 0; n < kSearchNames.size(); ++n) {
      q.out.print("  " + std::string{kSearchNames[n]} + "=" + search_value(q.style, q.out, n, std::nullopt));
    }
    q.out.print("\n");
  } else if (q.argc() == 3 || q.argc() == 4) {
    if (const std::optional<std::size_t> which = find_parameter(q, kSearchNames, "Valid search parameters are:  ")) {
      q.out.print("  " + std::string{kSearchNames[*which]} + "=");
      q.out.print(search_value(q.style, q.out, *which, new_value(q)) + "\n");
    }
  } else {
    q.out.error(kSubcommand, "Too many args on 'iroute search'");
  }
  return cmd::CommandResult::success();
}

cmd::CommandResult verbosity_cmd(Request& q) {
  if (q.argc() > 3) {
    q.out.error(kSubcommand, "'iroute verbosity' only takes one arg!");
    return cmd::CommandResult::success();
  }
  if (q.argc() == 3) {
    const std::optional<int> level = magic_int(q.argv(2));
    if (!level || *level < 0) {
      q.out.error(kBadValue, "Bad argument: \"" + std::string{q.argv(2)} + "\"");
      q.out.error(kBadValue, "Argument must be a nonnegative integer");
      return cmd::CommandResult::success();
    }
    q.style.verbosity = *level;
  }
  if (q.style.verbosity == 1) {
    q.out.print("\t1 (Brief messages)\n");
  } else if (q.style.verbosity >= 2) {
    q.out.print("\t" + std::to_string(q.style.verbosity) + " (Lots of statistics)\n");
  }
  return cmd::CommandResult::success();
}

cmd::CommandResult version_cmd(Request& q) {
  if (q.argc() == 2) {
    q.out.print("\tIrouter version 1.0\n");
  } else {
    q.out.error(kSubcommand, "Too many args on 'iroute version'");
  }
  return cmd::CommandResult::success();
}

cmd::CommandResult wizard_cmd(Request& q) {
  WizardTarget target{q.style, q.session.wizard_window, q.out, command_window(q.editor)};
  if (q.argc() == 2) {
    for (std::size_t n = 0; n < kWizardNames.size(); ++n) {
      q.out.print("  " + std::string{kWizardNames[n]} + "=");
      q.out.print(kWizardSetters[n](target, std::nullopt).value_or(std::string{}) + "\n");
    }
  } else if (q.argc() == 3 || q.argc() == 4) {
    if (const std::optional<std::size_t> which = find_parameter(q, kWizardNames, "Valid wizard parameters are:  ")) {
      q.out.print("  " + std::string{kWizardNames[*which]} + "=");
      q.out.print(kWizardSetters[*which](target, new_value(q)).value_or(std::string{}) + "\n");
    }
  } else {
    q.out.error(kSubcommand, "Too many args on 'iroute wizard'");
  }
  return cmd::CommandResult::success();
}

std::vector<NamedValue> search_values(MazeStyle& style, Console& out) {
  std::vector<NamedValue> rows;
  for (std::size_t n = 0; n < kSearchNames.size(); ++n) {
    rows.push_back({kSearchNames[n], search_value(style, out, n, std::nullopt)});
  }
  return rows;
}

std::vector<NamedValue> wizard_values(MazeStyle& style, const std::optional<int>& window, Console& out) {
  std::optional<int> copy = window;
  WizardTarget target{style, copy, out, std::nullopt};
  std::vector<NamedValue> rows;
  for (std::size_t n = 0; n < kWizardNames.size(); ++n) {
    rows.push_back({kWizardNames[n], kWizardSetters[n](target, std::nullopt).value_or(std::string{})});
  }
  return rows;
}

}  // namespace hefesto::route::iroute_detail
