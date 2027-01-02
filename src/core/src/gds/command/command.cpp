// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `gds` and `calma` commands (capabilities gds-read, gds-write;
// openspec/changes/archive/2026-11-24-m5-mask-gds-cif/design.md D3, D15): Magic's option
// table and lookup, the window check of `read` and `write`, `gds help`,
// `write` (and a bare `gds`) with the output file naming of Q-MASK-210,
// and the write options (gds-write "Write option settings and defaults").
// The read options, `warning`, `rescale` and `read` are in
// read_options.cpp.
//
// Ported from Magic 8.3.694 (fc5daa9e) commands/CmdCD.c CmdCalma (the
// option table, the lookup, the window check, CALMA_HELP, the write
// options and outputCalma), Copyright (C) 1985, 1990 Regents of the
// University of California (see THIRD_PARTY_NOTICES.md). The option
// queries answer as Magic's Tcl build does (Tcl_SetObjResult).
//
// Owner: GDSW (openspec/changes/archive/2026-11-24-m5-mask-gds-cif/design.md D2).

#include "hefesto/gds/command/command.hpp"

#include <array>
#include <string>
#include <utility>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/gds/write/subtree.hpp"
#include "hefesto/gds/write/write.hpp"
#include "hefesto/tapeout/fill/cell/written.hpp"
#include "options.hpp"

namespace hefesto::gds {

namespace command_detail {

// wrongNumArgs.
cmd::CommandResult wrong_args(const cmd::Invocation& invocation, std::string prefix) {
  return cmd::CommandResult::failure(diag::make(kWrongArgs, prefix + "Wrong number of arguments in \"" +
                                                                invocation.name + "\" command.  Try \":" +
                                                                invocation.name + " help\" for help."));
}

cmd::CommandResult boolean(bool value) {
  return cmd::CommandResult::success(cmd::Value{std::int64_t{value ? 1 : 0}});
}

cmd::CommandResult yes_no_option(const cmd::Invocation& invocation, bool& field, std::size_t arg) {
  if (invocation.args.size() == arg) {
    return boolean(field);
  }
  const auto index =
      invocation.args.size() == arg + 1 ? lookup_index(invocation.args[arg], kYesNo) : std::nullopt;
  if (!index) {
    return wrong_args(invocation);
  }
  field = *index >= 4;
  return cmd::CommandResult::success();
}

}  // namespace command_detail

namespace {

using cmd::CommandResult;
using namespace command_detail;  // NOLINT(google-build-using-namespace): the command's internal helpers

// cmdCalmaOption, in Magic's order (Lookup() reads each entry up to its
// first blank; the help prints the whole entry).
constexpr std::array<std::string_view, 29> kOptions{
    "help\t\tprint this help information",
    "abstract [allow|disallow]\n\t\t[dis]allow writing of GDS with calls to abstract cells",
    "addendum [yes|no]\toutput only cells that are not type \"readonly\"",
    "arrays [yes|no]\toutput arrays as individual subuses (like in CIF)",
    "compress [value]\tcompress output with zlib compression 0 to 6",
    "contacts [yes|no]\t(unimplemented)",
    "datestamp [yes|value]\tuse current time or value as the creation date stamp",
    "drccheck [yes|no]\tmark all cells as needing DRC checking",
    "flatten [yes|no|limit]\tflatten simple cells (e.g., contacts) on input",
    "flatglob [<name>|none]\tflatten cells by name with glob patterning",
    "labels [yes|no]\tcause labels to be output when writing GDS-II",
    "library [yes|no]\tdo not output the top level, only subcells",
    "lower [yes|no]\t\tallow both upper and lower case in labels",
    "magscale [value]\tscale to interpret text magnification 1 in microns",
    "maskhints [yes|no]\tgenerate mask hint properties on input",
    "merge [yes|no]\t\tmerge tiles into polygons in the output",
    "nodatestamp [yes|no]\twrite a zero value creation date stamp",
    "noduplicates [yes|no]\tdo not read cells that exist before reading GDS",
    "ordering [on|off]\tcause cells to be read in post-order",
    "read file\t\tread Calma GDS-II format from \"file\"\n\t\tinto edit cell",
    "readonly [yes|no]\tset cell as read-only and generate output from GDS file",
    "rescale [yes|no]\tallow or disallow internal grid subdivision",
    "savepaths [yes|no]\tsave path centerlines as cell properties",
    "warning [option]\tset warning information level",
    "write file\t\toutput Calma GDS-II format to \"file\"\n\t\tfor the window's root cell",
    "polygon subcells [yes|no]\n\t\tput non-Manhattan polygons into subcells",
    "path subcells [yes|no]\n\t\tput wire paths into individual subcells",
    "undefined [allow|disallow]\n\t\t[dis]allow writing of GDS with calls to undefined cells",
    "unique [yes|no]\trename any cells with names duplicated in the GDS",
};

// CALMA_HELP.
CommandResult help(const cu::Session& s) {
  std::string text = "GDS commands have the form \":gds option\", where option is one of:\n";
  for (const std::string_view entry : kOptions) {
    text += "    " + std::string{entry} + "\n";
  }
  text += "If no option is given, a CALMA GDS-II stream file is\n";
  text += "    produced for the root cell.\n";
  text += "The current CIF output style (\"cif ostyle\") is used\n";
  text += "    to select the mask layers output by :gds write.\n";
  text += "The current CIF input style (\"cif istyle\") is used\n";
  text += "    to select the mask layers read by :gds read.\n";
  cu::print_block(s, std::move(text));
  return CommandResult::success();
}

// An allow/disallow option: allow (index >= 2) sets it.
CommandResult allow_option(const cmd::Invocation& invocation, bool& field) {
  if (invocation.args.size() == 1) {
    return boolean(field);
  }
  const auto index = invocation.args.size() == 2 ? lookup_index(invocation.args[1], kAllowDisallow) : std::nullopt;
  if (!index) {
    return wrong_args(invocation);
  }
  field = *index >= 2;
  return CommandResult::success();
}

CommandResult compress_option(const cmd::Invocation& invocation, GdsSettings& settings) {
  if (invocation.args.size() == 1) {
    return CommandResult::success(cmd::Value{std::int64_t{settings.compress}});
  }
  if (invocation.args.size() != 2) {
    return wrong_args(invocation);
  }
  const std::int32_t value = cu::c_atoi(invocation.args[1]);
  if (value < 0 || value > 9) {
    return CommandResult::failure(diag::make(kBadValue, "Bad compression value " + std::to_string(value) +
                                                            ".  Value must be in the range 0 to 9."));
  }
  settings.compress = value;
  return CommandResult::success();
}

CommandResult contacts_option(cmd::CommandContext& ctx, const cmd::Invocation& invocation) {
  if (invocation.args.size() == 1) {
    return boolean(false);
  }
  const auto index = invocation.args.size() == 2 ? lookup_index(invocation.args[1], kYesNo) : std::nullopt;
  if (!index) {
    return wrong_args(invocation);
  }
  if (*index >= 4) {
    ctx.emit(diag::make(kUnimplemented, "Unimplemented function:  Contacts will be output as individual cuts."));
  }
  return CommandResult::success();
}

CommandResult datestamp_option(const cmd::Invocation& invocation, GdsSettings& settings) {
  if (invocation.args.size() == 1) {
    return settings.datestamp ? CommandResult::success(cmd::Value{*settings.datestamp})
                              : CommandResult::success(cmd::Value{"default"});
  }
  if (invocation.args.size() != 2) {
    return wrong_args(invocation);
  }
  if (const auto index = lookup_index(invocation.args[1], kYesNo)) {
    settings.datestamp = *index >= 4 ? std::nullopt : std::optional<std::int64_t>{0};
    return CommandResult::success();
  }
  if (!cu::str_is_int(invocation.args[1])) {
    return wrong_args(invocation, "Unrecognizable date stamp \"" + invocation.args[1] + "\".\n");
  }
  settings.datestamp = cu::c_atoi(invocation.args[1]);
  return CommandResult::success();
}

// CALMA_NO_STAMP, kept for backward compatibility.
CommandResult nodatestamp_option(const cmd::Invocation& invocation, GdsSettings& settings) {
  if (invocation.args.size() == 1) {
    if (!settings.datestamp) {
      return boolean(false);
    }
    return *settings.datestamp == 0 ? boolean(true) : CommandResult::success(cmd::Value{"fixed"});
  }
  const auto index = invocation.args.size() == 2 ? lookup_index(invocation.args[1], kYesNo) : std::nullopt;
  if (!index) {
    return wrong_args(invocation);
  }
  settings.datestamp = *index >= 4 ? std::optional<std::int64_t>{0} : std::nullopt;
  return CommandResult::success();
}

// The window's root cell, as windCheckOnlyWindow finds it.
db::CellDef* window_root(const cu::Session& s) {
  const view::LayoutWindow* w = s.editor->windows.current();
  return w != nullptr ? w->root() : nullptr;
}

// Keeps what the sign-off checklist can know only from this session: the
// fill status of the written cell and the cells renamed in the file
// (Q-TAPEOUT-344). The file itself is not changed.
void record_output(cmd::CommandContext& ctx, editor::EditorState& editor, const db::CellDef& root,
                   const platform::Path& path, const CommandResult& result) {
  if (!result.ok()) {
    return;
  }
  std::vector<std::string> renamed;
  for (const diag::Diagnostic& d : result.diagnostics) {
    if (d.code == "GDS-WRITE-007") {
      renamed.push_back(d.text);
    }
  }
  tapeout::fill::record_written_layout(editor, root, ctx.services().files, path, std::move(renamed));
}

// outputCalma.
CommandResult write_gds(cmd::CommandContext& ctx, const cu::Session& s, db::CellDef& root, const std::string& name) {
  editor::EditorState& editor = *s.editor;
  GdsWriteOptions options;
  options.settings = editor.mask.gds;
  options.typed_name = name;
  options.loader = command_subtree_loader(ctx, editor);
  options.files = &ctx.services().files;
  options.time_zone = editor.mask.time_zone;
  const platform::Path path{output_file_name(name, options.settings.compress, editor.drc.compat_settings())};
  // The desktop's write host (MaskSession::write_host, design D16) pumps
  // frames while the prepare phase loads the subtree, and its Interrupt
  // stops that loading too; without one the write runs inline.
  const mask::ProgressHost& host = editor.mask.write_host;
  CommandResult result =
      !host ? write(editor, root, path, options)
            : host(path.filename().string(), [&editor, &root, &path, &options](const mask::Progress* progress) {
                return write(editor, root, path, options, progress);
              });
  record_output(ctx, editor, root, path, result);
  return result;
}

CommandResult write_option(cmd::CommandContext& ctx, const cu::Session& s, const cmd::Invocation& invocation) {
  db::CellDef* root = window_root(s);
  if (root == nullptr) {
    return CommandResult::failure(diag::make(kNoWindow, "Point to a window first"));
  }
  if (invocation.args.empty()) {
    const std::string& cell = root->name();
    const std::size_t slash = cell.rfind('/');
    return write_gds(ctx, s, *root, slash == std::string::npos ? cell : cell.substr(slash + 1));
  }
  if (invocation.args.size() != 2) {
    return wrong_args(invocation);
  }
  return write_gds(ctx, s, *root, invocation.args[1]);
}

CommandResult write_settings_option(std::size_t option, const cmd::Invocation& invocation, GdsSettings& g) {
  switch (option) {
    case kAbstract:
      return allow_option(invocation, g.allow_abstract);
    case kUndefined:
      return allow_option(invocation, g.allow_undefined);
    case kAddendum:
      return yes_no_option(invocation, g.addendum);
    case kArrays:
      return yes_no_option(invocation, g.arrays);
    case kLabels:
      return yes_no_option(invocation, g.labels);
    case kLibrary:
      return yes_no_option(invocation, g.library);
    case kLower:
      return yes_no_option(invocation, g.lower);
    case kMerge:
      return yes_no_option(invocation, g.merge);
    case kCompress:
      return compress_option(invocation, g);
    case kDatestamp:
      return datestamp_option(invocation, g);
    case kNoStamp:
      return nodatestamp_option(invocation, g);
    default:
      return CommandResult::success();
  }
}

// The option of a call: a bare `gds` writes; an unknown option prints the
// error and the help (Magic's Lookup() < 0).
std::size_t find_option(const cu::Session& s, const cmd::Invocation& invocation) {
  if (invocation.args.empty()) {
    return kWrite;
  }
  const cmd::LookupResult found = cmd::lookup(invocation.args.front(), kOptions);
  if (found.match != cmd::Match::found) {
    cu::warn(s, "\"" + invocation.args.front() + "\" isn't a valid gds option.");
    return kHelp;
  }
  return found.index;
}

CommandResult gds_command(cmd::CommandContext& ctx, const cmd::Invocation& invocation) {
  auto session = cu::session(ctx);
  if (!session) {
    return cu::fail(session.error());
  }
  const cu::Session& s = session.value();
  const std::size_t option = find_option(s, invocation);
  // Only `read` and `write` check for a window (windCheckOnlyWindow).
  const bool needs_window = option == kRead || option == kWrite;
  if (needs_window && s.editor->windows.size() == 0 && !s.editor->command_point) {
    return CommandResult::failure(diag::make(kNoWindow, "Point to a window first"));
  }
  switch (option) {
    case kHelp:
      return help(s);
    case kWrite:
      return write_option(ctx, s, invocation);
    case kContacts:
      return contacts_option(ctx, invocation);
    case kRead:
      return read_option(ctx, s, invocation);
    default:
      break;
  }
  if (auto handled = read_settings_option(s, option, invocation)) {
    return std::move(*handled);
  }
  return write_settings_option(option, invocation, s.editor->mask.gds);
}

}  // namespace

std::span<const std::string_view> gds_options() noexcept {
  return kOptions;
}

std::string output_file_name(std::string_view name, std::int32_t compress, const compat::CompatSettings& compat) {
  // Magic tests strrchr(name, '.'), so a dot in a directory counts too;
  // with magic-compat OFF only the last path component is tested.
  const std::size_t slash = name.rfind('/');
  const std::string_view tested =
      compat.magic_compat || slash == std::string_view::npos ? name : name.substr(slash + 1);
  std::string file{name};
  if (tested.find('.') == std::string_view::npos) {
    file += compress > 0 ? ".gds.gz" : ".gds";
  }
  return file;
}

// The window command table entries (dbwind/DBWCommands.c:514-520).
bool register_gds_command(cmd::CommandRegistry& registry) {
  const bool calma =
      !registry
           .add(cmd::CommandSpec{"calma", "calma option",
                                 "Calma GDS-II stream file processor; type \"calma help\" for information on options",
                                 gds_command},
                cmd::kLayoutClient)
           .has_value();
  const bool gds = !registry
                        .add(cmd::CommandSpec{"gds", "gds option", "alias for the \"calma\" command", gds_command},
                             cmd::kLayoutClient)
                        .has_value();
  return calma && gds;
}

}  // namespace hefesto::gds
