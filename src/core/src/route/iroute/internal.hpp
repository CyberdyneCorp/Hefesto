// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private parts of the `iroute` command (route/iroute/commands.hpp;
// capability router-maze-iroute, design D12): Magic's text helpers
// (LookupStruct, StrIsInt, the SetNoisy* setters), the console that stands
// for TxPrintf / TxError with verbosity-0 suppression (TxPrintOff), and the
// request every subcommand handler receives.
//
// Ported from Magic VLSI 8.3.694 irouter/irCommand.c and utils/set.c,
// Copyright (C) 1987, 1990 Michael H. Arnold, Walter S. Scott and the Regents
// of the University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: IROUTE.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/route/iroute/session.hpp"
#include "hefesto/route/tech/styles.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tech {
class Technology;
}

namespace hefesto::route::iroute_detail {

// Diagnostic codes (route/iroute/codes.inc).
inline constexpr std::string_view kReport = "ROUTE-IROUTE-001";
inline constexpr std::string_view kNoStyle = "ROUTE-IROUTE-002";
inline constexpr std::string_view kSubcommand = "ROUTE-IROUTE-003";
inline constexpr std::string_view kUnknownName = "ROUTE-IROUTE-004";
inline constexpr std::string_view kBadValue = "ROUTE-IROUTE-005";
inline constexpr std::string_view kValueCount = "ROUTE-IROUTE-006";
inline constexpr std::string_view kSaveFile = "ROUTE-IROUTE-007";
inline constexpr std::string_view kPenaltyRange = "ROUTE-IROUTE-008";
inline constexpr std::string_view kNoWindow = "ROUTE-IROUTE-009";
inline constexpr std::string_view kRouteOption = "ROUTE-IROUTE-010";
inline constexpr std::string_view kRouteSetup = "ROUTE-IROUTE-011";
inline constexpr std::string_view kRouteFailed = "ROUTE-IROUTE-012";
inline constexpr std::string_view kAlreadyRouted = "ROUTE-IROUTE-013";

/// LookupStruct over `table`: the index of the exact match, else of the
/// only entry `word` is a prefix of (letters compared without case); -1
/// when ambiguous, -2 when none.
[[nodiscard]] int lookup(std::string_view word, std::span<const std::string_view> table) noexcept;

/// StrIsInt: an optional sign, then digits only (the empty word included).
[[nodiscard]] bool str_is_int(std::string_view word) noexcept;
/// StrIsInt then atoi, or nullopt when the word is not an integer or does
/// not fit in an int (Q-LEGACY-120: Magic's atoi wraps).
[[nodiscard]] std::optional<int> magic_int(std::string_view word) noexcept;
/// SetNoisyBool's table (unique prefixes of yes no true false 1 0 on
/// off); nullopt when the word is ambiguous or matches none.
[[nodiscard]] std::optional<bool> magic_bool(std::string_view word) noexcept;
/// StrIsNumeric: strtod reads a number at the start of the word.
[[nodiscard]] bool str_is_numeric(std::string_view word);

/// "%8d ", "%8.8s " of YES/NO, "%.0f " of a double-size integer.
[[nodiscard]] std::string int8(std::int64_t value);
[[nodiscard]] std::string bool8(bool value);
[[nodiscard]] std::string dlong(std::int64_t value);
/// "%.20s".
[[nodiscard]] std::string first20(std::string_view text);
/// The penalty as `%f` prints mantissa / 2^exponent.
[[nodiscard]] std::string penalty_text(const Penalty& penalty);
/// irSetNoisyAutoInt's display: AUTOMATIC for -1, else "%8d ".
[[nodiscard]] std::string auto_int(int value);
/// irWzdSetWindow's display: COMMAND or the window id.
[[nodiscard]] std::string window_text(const std::optional<int>& window);

/// TxPrintf and TxError for one `iroute` command. Report text is collected
/// and emitted as ROUTE-IROUTE-001 info diagnostics line by line (a last
/// partial line with no_newline); with `quiet` (verbosity 0 when the
/// command started, Magic's TxPrintOff) it is dropped. Errors and warnings
/// are emitted at once, whatever the verbosity.
class Console {
 public:
  Console(diag::DiagnosticSink& sink, bool quiet, std::string_view report_code = kReport)
      : sink_(sink), quiet_(quiet), report_code_(report_code) {}
  Console(const Console&) = delete;
  Console& operator=(const Console&) = delete;
  ~Console() { finish(); }

  void print(std::string_view text);
  /// One TxError line (the text has no final line feed).
  void error(std::string_view code, std::string text);
  void warn(std::string_view code, std::string text);
  /// A diagnostic of another layer (the maze engine's lines, a layer-list
  /// error) in order after the text printed so far; an info diagnostic is
  /// dropped at verbosity 0, as Magic's TxPrintf is.
  void emit(const diag::Diagnostic& diagnostic);
  /// Emits the partial line left, if any.
  void finish();

 private:
  void flush_lines();

  diag::DiagnosticSink& sink_;  // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members)
  bool quiet_ = false;
  std::string_view report_code_;
  std::string pending_;
};

/// The SetNoisy* setters: parse `value` when given, report Magic's errors
/// on `out`, and return the text Magic prints for the (new) value. A
/// boolean shown without a value prints no error (Q-LEGACY-36).
[[nodiscard]] std::string noisy_int(Console& out, int& parm, std::optional<std::string_view> value);
[[nodiscard]] std::string noisy_bool(Console& out, bool& parm, std::optional<std::string_view> value);
[[nodiscard]] std::string noisy_dlong(Console& out, std::int64_t& parm, std::optional<std::string_view> value);
/// irSetNoisyAutoInt: nullopt after an error (Magic returns before
/// printing), else the text printed.
[[nodiscard]] std::optional<std::string> noisy_auto_int(Console& out, int& parm,
                                                        std::optional<std::string_view> value);

/// What a subcommand handler works on. argv(0) is "iroute" and argv(1)
/// the subcommand word, as Magic's tx_argv.
struct Request {
  cmd::CommandContext& ctx;
  editor::EditorState& editor;
  const tech::Technology& tech;
  IrouteSession& session;
  MazeStyle& style;  // the session's irouter copy (irMazeParms and its lists)
  Console& out;
  const cmd::Invocation& inv;
  bool magic_compat = true;

  [[nodiscard]] int argc() const noexcept { return static_cast<int>(inv.args.size()) + 1; }
  [[nodiscard]] std::string_view argv(int i) const {
    return i == 0 ? std::string_view{"iroute"} : std::string_view{inv.args[static_cast<std::size_t>(i - 1)]};
  }
};

/// irWindow: the window the command applies to (the one under the
/// pointer, else a session's only layout window, as windCheckOnlyWindow);
/// nullopt when there is none.
[[nodiscard]] std::optional<int> command_window(const editor::EditorState& editor);

/// DBTechNameType: the type a name gives, or -1 when unknown or ambiguous.
[[nodiscard]] int name_type(const tech::Technology& tech, std::string_view name);
/// DBTypeLongNameTbl.
[[nodiscard]] std::string long_name(const tech::Technology& tech, tech::TileType type);

// The subcommands (Magic's irSubcommands procedures).
cmd::CommandResult contacts_cmd(Request& q);
cmd::CommandResult layers_cmd(Request& q);
cmd::CommandResult search_cmd(Request& q);
cmd::CommandResult spacings_cmd(Request& q);
cmd::CommandResult verbosity_cmd(Request& q);
cmd::CommandResult version_cmd(Request& q);
cmd::CommandResult wizard_cmd(Request& q);
cmd::CommandResult save_parameters_cmd(Request& q);
/// `iroute route` (route_command.cpp) and the bare `iroute` (irRoute from
/// the cursor to the box).
cmd::CommandResult route_cmd(Request& q);
cmd::CommandResult route_default(Request& q);

/// The values saveParameters writes after ":iroute contact|layer <name> * "
/// (tables.cpp, in the tables' column order).
[[nodiscard]] std::string contact_values(RouteContact& contact, Console& out);
[[nodiscard]] std::string layer_values(RouteLayer& layer, Console& out);

/// The search and wizard rows saveParameters writes, in Magic's table
/// order: {name, value text} (parameters.cpp).
struct NamedValue {
  std::string_view name;
  std::string text;
};
[[nodiscard]] std::vector<NamedValue> search_values(MazeStyle& style, Console& out);
[[nodiscard]] std::vector<NamedValue> wizard_values(MazeStyle& style, const std::optional<int>& window, Console& out);

}  // namespace hefesto::route::iroute_detail
