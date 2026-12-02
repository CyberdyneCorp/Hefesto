// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// mazeroute: native port of the Tcl procedure (see mazeroute.hpp).
// (Magic ref: tcltk/mazeroute.tcl:11-34, :507-516)

#include "hefesto/tools/mazeroute.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <sstream>
#include <utility>

#include "hefesto/cmd/command.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/script/interp.hpp"
#include "hefesto/tools/diag_codes.hpp"
#include "hefesto/ui/state.hpp"
#include "ui/command_util.hpp"

namespace hefesto::tools {

namespace {

using cmd::CommandContext;
using cmd::CommandResult;

// Tcl's `gets` with the default input translation (auto): a line ends at
// `\n`, `\r\n` or `\r`; false at the end of the input with nothing read.
bool tcl_gets(std::istream& in, std::string& line) {
  line.clear();
  bool any = false;
  for (int c = in.get(); c != std::char_traits<char>::eof(); c = in.get()) {
    any = true;
    if (c == '\n') {
      return true;
    }
    if (c == '\r') {
      if (in.peek() == '\n') {
        (void)in.get();
      }
      return true;
    }
    line.push_back(static_cast<char>(c));
  }
  return any;
}

enum class LineKind : unsigned char { separator, comment, terminal };

bool blank(std::string_view line) noexcept {
  return line.find_first_not_of(" \t") == std::string_view::npos;
}

// Q-SCRIPT-60. ON: `if {$line == ""}` (mazeroute.tcl:24), every other
// line is a terminal. OFF: a line of spaces and tabs also separates nets,
// and a line starting with `#` is a comment (as in Magic's netlist files,
// netmenu/NMnetlist.c:484).
LineKind classify(const std::string& line, NetLineRules rules) {
  if (line.empty()) {
    return LineKind::separator;
  }
  if (rules == NetLineRules::netlist && blank(line)) {
    return LineKind::separator;
  }
  if (rules == NetLineRules::netlist && line.front() == '#') {
    return LineKind::comment;
  }
  return LineKind::terminal;
}

// One route of the chain; true when the file goes on.
bool route_pair(const std::string& destination, const std::string& source, CommandRunner& runner,
                const MazeRouteOptions& options, MazeRouteSummary& summary) {
  CommandResult result = runner.run(chain_route_words(destination, source));
  ++summary.routes;
  if (result.ok() && route_result_accepted(result.value.to_string())) {
    ++summary.accepted;
  }
  if (!result.ok() && (result.raises || options.strict)) {
    summary.error = std::move(result);
    return false;
  }
  if (options.stop_after && options.stop_after(result)) {
    summary.stopped = true;
    return false;
  }
  return true;
}

// The command layer seen from `mazeroute`. With the project's interpreter
// the route is a Tcl command evaluated in the procedure's frame, as the
// script's `iroute ...` line is (a script that redefines `iroute` sees its
// own procedure called; a failed command raises only as Tcl decides, so a
// failed result is a Tcl error). Without one (headless sessions with no
// project), the command runs nested with the procedure's origin, its
// messages passed on as they come; a word that names no command is Tcl's
// `invalid command name` error.
class ContextRunner final : public CommandRunner {
 public:
  ContextRunner(CommandContext& ctx, cmd::Origin origin, bool magic_compat)
      : ctx_(ctx), origin_(origin), magic_compat_(magic_compat) {}

  CommandResult run(const std::vector<std::string>& words) override {
    editor::EditorState* editor = ctx_.editor();
    if (magic_compat_ && editor != nullptr) {
      // Q-SCRIPT-61 ON: TxTclDispatch clears SigInterruptPending before
      // every command (textio/txCommands.c:1510).
      ui::state(*editor).interrupt_pending.store(false);
    }
    if (editor != nullptr && editor->script.interp != nullptr) {
      const cmd::Invocation line{words.front(), {words.begin() + 1, words.end()}, origin_, std::nullopt};
      CommandResult result = editor->script.interp->evaluate_in_frame(cmd::format_command_line(line));
      result.raises = !result.ok();
      return result;
    }
    CommandResult result = ui::detail::run_nested(ctx_, words, origin_);
    result.raises = result.raises || (!result.ok() && !result.diagnostics.empty() &&
                                      result.diagnostics.front().code == diag::codes::kCmdDispatch);
    for (const diag::Diagnostic& d : result.diagnostics) {
      ctx_.emit(d);
    }
    result.diagnostics.clear();
    return result;
  }

 private:
  CommandContext& ctx_;
  cmd::Origin origin_;
  bool magic_compat_;
};

// Q-SCRIPT-61 OFF: a user interrupt ends the file: the session's flag is
// pending, or a route counted the interrupt key (`iroute` clears the flag
// after painting a best-before-interrupt path). A route stopped by its
// `-timeout` or the search-memory limit, also `Route interrupted`, is not
// a user interrupt and the file goes on.
std::function<bool(const CommandResult&)> interrupt_stop(const CommandContext& ctx) {
  editor::EditorState* editor = ctx.editor();
  const std::uint64_t before = editor != nullptr ? editor->iroute.user_interrupts : 0;
  return [editor, before](const CommandResult& /*result*/) {
    return editor != nullptr &&
           (ui::state(*editor).interrupt_pending.load() || editor->iroute.user_interrupts != before);
  };
}

std::optional<std::string> read_net_file(platform::FileSystem& files, const platform::Path& cwd,
                                         const std::string& name, bool& too_large) {
  platform::Path path{name};
  if (path.is_relative() && !cwd.empty()) {
    path = cwd / path;
  }
  auto text = files.read_at_most(path, kMaxNetFileBytes + 1);
  if (!text.ok()) {
    return std::nullopt;
  }
  too_large = text.value().size() > kMaxNetFileBytes;
  return std::move(text).value();
}

}  // namespace

bool route_result_accepted(std::string_view result) noexcept {
  static constexpr std::array<std::string_view, 3> kAccepted = {"Route success", "Route best before interrupt",
                                                                "Route already routed"};
  for (const std::string_view accepted : kAccepted) {
    if (result == accepted) {
      return true;
    }
  }
  return false;
}

std::vector<std::string> chain_route_words(const std::string& destination, const std::string& source) {
  return {"iroute", "route", "-dlabel", destination, "-slabel", source, "-timeout", "3"};
}

MazeRouteSummary route_net_file(std::istream& in, CommandRunner& runner, const MazeRouteOptions& options) {
  MazeRouteSummary summary;
  std::string line;
  (void)tcl_gets(in, line);  // the first line is thrown away
  std::optional<std::string> previous;
  while (tcl_gets(in, line)) {
    const LineKind kind = classify(line, options.lines);
    if (kind == LineKind::separator) {
      previous.reset();
    } else if (kind == LineKind::terminal && !previous) {
      previous = line;
      ++summary.nets;
    } else if (kind == LineKind::terminal) {
      if (!route_pair(*previous, line, runner, options, summary)) {
        break;
      }
      previous = line;
    }
  }
  return summary;
}

CommandResult mazeroute(CommandContext& ctx, std::string_view netfile, cmd::Origin origin) {
  const platform::Path cwd =
      ctx.editor() == nullptr ? platform::Path{} : ctx.editor()->cell_session.file_host().current_directory();
  const std::string given{netfile};
  bool too_large = false;
  std::optional<std::string> text = read_net_file(ctx.services().files, cwd, given, too_large);
  if (!text) {
    text = read_net_file(ctx.services().files, cwd, given + ".net", too_large);
  }
  if (!text) {
    ctx.emit(diag::make(codes::kMazeNoFile, "Can't read netlist file " + given));
    return CommandResult::success(cmd::Value{std::int64_t{1}});
  }
  if (too_large) {
    ctx.emit(diag::make(codes::kMazeTooLarge, "Netlist file " + given + " is larger than " +
                                                  std::to_string(kMaxNetFileBytes) + " bytes; nothing routed."));
    return CommandResult::success(cmd::Value{std::int64_t{1}});
  }
  const bool magic_compat = ctx.project().compat.magic_compat;
  MazeRouteOptions options;
  options.lines = magic_compat ? NetLineRules::script : NetLineRules::netlist;
  options.strict = ctx.session().strict;
  if (!magic_compat) {
    options.stop_after = interrupt_stop(ctx);
  }
  ContextRunner runner{ctx, origin, magic_compat};
  std::istringstream in{std::move(*text)};
  MazeRouteSummary summary = route_net_file(in, runner, options);
  if (summary.error) {
    // The procedure fails with the route's error as its Tcl error (a nested
    // command's messages, that error among them, were passed on already).
    CommandResult failed = std::move(*summary.error);
    failed.status = cmd::Status::failed;
    failed.raises = true;
    failed.value = {};
    return failed;
  }
  return CommandResult::success();
}

}  // namespace hefesto::tools
