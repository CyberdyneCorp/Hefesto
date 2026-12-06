// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `block symbol | export` (digital-flow-mixed-signal "Schematic symbols for
// blocks", "Export for top-level digital flows"; Q-DIGITAL-11; tasks.md
// 12.7) and hefesto-cli --macro-export.
//
//   block export <cell> <folder> [-full] [-pinonly] [-spice <file>] [-supply <net>]...
//                         -> the package folder <folder>/<cell>
//   block symbol <name>   -> CORE-NOTIMPL-012 (task 12.3, not landed)
//
// Pre-export warnings are emitted as warnings (DIGITAL-EXPORT-004); an
// error refuses the export and writes nothing. Desktop only.
//
// Owner: MIXED.

#include <string>
#include <utility>
#include <vector>

#include "digital/cmd/subcommands.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/export/cli.hpp"
#include "hefesto/digital/export/export.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/ui/line.hpp"

namespace hefesto::digital::detail {

namespace {

using cmd::CommandContext;
using cmd::CommandResult;
using cmd::Invocation;
using cmd::Value;

constexpr std::string_view kExportUsage =
    "Usage: block export <cell> <folder> [-full] [-pinonly] [-spice <file>] [-supply <net>]...";

struct ExportArgs {
  std::string cell;
  std::string folder;
  macro::ExportOptions options;
  std::string spice_file;
};

std::optional<ExportArgs> parse_export(const std::vector<std::string>& a) {
  if (a.size() < 3) {
    return std::nullopt;
  }
  ExportArgs out{a[1], a[2], {}, {}};
  for (std::size_t i = 3; i < a.size(); ++i) {
    if (a[i] == "-full") {
      out.options.full_lef = true;
    } else if (a[i] == "-pinonly") {
      out.options.pin_only = true;
    } else if (a[i] == "-spice" && i + 1 < a.size()) {
      out.spice_file = a[++i];
    } else if (a[i] == "-supply" && i + 1 < a.size()) {
      out.options.supply_nets.push_back(a[++i]);
    } else {
      return std::nullopt;
    }
  }
  return out;
}

CommandResult export_cmd(CommandContext& ctx, const Invocation& inv) {
  auto args = parse_export(inv.args);
  if (!args) {
    return usage(std::string{kExportUsage});
  }
  editor::EditorState* ed = ctx.editor();
  db::CellDef* cell = ed != nullptr ? ed->cells.find(args->cell) : nullptr;
  if (cell == nullptr) {
    return fail(diag::make(codes::kPreExportError, "Cell " + args->cell + " is not loaded."));
  }
  if (!args->spice_file.empty()) {
    auto text = ctx.services().files.read(args->spice_file);
    if (!text.ok()) {
      return fail(text.error());
    }
    args->options.spice = std::move(text).value();
  }
  args->options.platform = build_platform();
  auto package = macro::plan_macro_export(*ed, *cell, args->options);
  if (!package.ok()) {
    return fail(package.error());
  }
  for (const diag::Diagnostic& w : package.value().warnings) {
    ctx.emit(w);
  }
  if (auto written = macro::write_macro_package(*ed, ctx.services().files, package.value(), args->folder);
      !written.ok()) {
    return fail(written.error());
  }
  return CommandResult::success(Value{(platform::Path{args->folder} / args->cell).generic_string()});
}

std::string braced(const std::string& word) {
  return "{" + word + "}";
}

}  // namespace

std::vector<Subcommand> block_export_subcommands() {
  return {
      {"symbol", "<name>", not_implemented_handler("block", "symbol")},
      {"export", "<cell> <folder> [-full] [-pinonly] [-spice <file>] [-supply <net>]...", export_cmd},
  };
}

}  // namespace hefesto::digital::detail

namespace hefesto::digital {

int run_cli_macro_export(const macro::CliMacroExportOptions& options, editor::EditorState& editor,
                         cmd::Dispatcher& dispatcher) {
  const auto ok = [](const std::vector<cmd::CommandResult>& results) {
    return !results.empty() && results.back().ok();
  };
  if (editor.cells.find(options.cell) == nullptr &&
      !ok(ui::run_command_line(dispatcher, "load " + detail::braced(options.cell), cmd::Origin::script))) {
    return 1;
  }
  const std::string line = "block export " + detail::braced(options.cell) + " " + detail::braced(options.dir);
  return ok(ui::run_command_line(dispatcher, line, cmd::Origin::script)) ? 0 : 1;
}

}  // namespace hefesto::digital
