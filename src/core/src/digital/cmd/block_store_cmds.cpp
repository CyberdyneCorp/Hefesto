// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `block import | update | detach | list | info | representation |
// extraction` and
// `hefesto-cli --block-import` (digital-flow-block-import "Block commands";
// Q-DIGITAL-11). `list` and `info` answer Tcl lists; every failure is a
// coded diagnostic raised as a Tcl error; warnings (abstract-only, checks
// 3-5, unlabelled pins, subcell clashes, PDK version) travel with the result.
// When no project was opened, the commands index the current folder's
// `blocks/` first. Native commands: no magic-compat branch.
//
// Owner: BLOCK/IMPORT (core workstream).

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "digital/cmd/subcommands.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/digital/block/attach/attach.hpp"
#include "hefesto/digital/block/import/macros.hpp"
#include "hefesto/digital/block/rep/rep.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/block/update/update.hpp"
#include "hefesto/digital/cmd/commands.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace hefesto::digital {

namespace {

using cmd::CommandResult;

// The session's store, indexing the current folder when no project opened it.
BlockStore& session_store(cmd::CommandContext& ctx, editor::EditorState& editor) {
  BlockStore* store = find_block_store(editor);
  if (store == nullptr || !store->indexed()) {
    std::error_code ec;
    (void)open_project_blocks(editor, std::filesystem::current_path(ec), &ctx.services().files);
  }
  return block_store(editor);
}

CommandResult with_notes(CommandResult result, const std::vector<diag::Diagnostic>& notes) {
  result.diagnostics.insert(result.diagnostics.end(), notes.begin(), notes.end());
  return result;
}

// --- import ----------------------------------------------------------------------

// The kind of a positional source: a folder (run final/), a configuration
// file (MACROS entry) or a loose file.
void classify_source(const std::filesystem::path& path, ImportSource& source) {
  std::error_code ec;
  if (std::filesystem::is_directory(path, ec)) {
    source.kind = ImportKind::run_final;
    source.path = path;
  } else if (config_syntax(path)) {
    source.kind = ImportKind::macro;
    source.path = path;
  } else {
    source.files.push_back(path);
  }
}

// One `-macro <name>`, `-name <n>` or `-view <file> <view id>` option at
// args[i] (`i` moves past its values); false when unknown or incomplete.
bool import_option(const std::vector<std::string>& args, std::size_t& i, ImportSource& source) {
  const std::string& word = args[i];
  const std::size_t left = args.size() - i - 1;
  if ((word == "-macro" || word == "-name") && left >= 1) {
    (word == "-macro" ? source.macro_key : source.name) = args[++i];
    return true;
  }
  if (word == "-view" && left >= 2) {
    source.overrides.push_back({args[i + 1], args[i + 2], {}});
    i += 2;
    return true;
  }
  return false;
}

diag::Outcome<ImportSource> import_source(const cmd::Invocation& inv) {
  ImportSource source;
  std::vector<std::string> positional;
  for (std::size_t i = 1; i < inv.args.size(); ++i) {
    const std::string& word = inv.args[i];
    if (word.empty() || word.front() != '-') {
      positional.push_back(word);
    } else if (!import_option(inv.args, i, source)) {
      return diag::make(hefesto::diag::codes::kCmdUsage, "block import: unknown or incomplete option \"" + word + "\"");
    }
  }
  if (positional.size() > 1 || (positional.empty() && source.overrides.empty())) {
    return diag::make(hefesto::diag::codes::kCmdUsage,
                      "Usage: block import <source> [-macro <name>] [-view <file> <view id>]... [-name <n>]");
  }
  if (!positional.empty()) {
    classify_source(positional.front(), source);
  }
  return source;
}

CommandResult run_import(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return detail::fail(editor.error());
  }
  auto source = import_source(inv);
  if (!source) {
    return detail::fail(source.error());
  }
  BlockStore& store = session_store(ctx, *editor.value());
  std::vector<diag::Diagnostic> refused;
  auto plan = plan_import(source.value(), project_view(*editor.value(), store.files()), store.limits(), &refused);
  if (!plan) {
    return with_notes(detail::fail(plan.error()), refused);
  }
  if (auto committed = commit_import(*editor.value(), plan.value()); !committed) {
    return with_notes(detail::fail(committed.error()), plan.value().warnings);
  }
  const BlockRecord* record = store.find(plan.value().name);
  CommandResult result = CommandResult::success(cmd::Value{plan.value().name});
  result = with_notes(std::move(result), plan.value().warnings);
  return record != nullptr ? with_notes(std::move(result), record->notes) : result;
}

// --- list, info, representation -----------------------------------------------------------

cmd::Value::List view_list(const Manifest& manifest) {
  cmd::Value::List views;
  for (const auto& entry : manifest.views) {
    views.emplace_back(entry.first);
  }
  return views;
}

cmd::Value::List info_of(const BlockRecord& record) {
  cmd::Value::List out{"name", record.name};
  if (!record.manifest) {
    out.insert(out.end(), {"error", record.error ? record.error->code + ": " + record.error->text : std::string{}});
    return out;
  }
  const Manifest& m = *record.manifest;
  out.insert(out.end(), {"representation", std::string{representation_name(record.loaded ? record.active
                                                                                         : m.representation)},
                         "pdk", m.pdk.name, "pdk_version", m.pdk.version, "source", std::string{source_kind_name(m.source.kind)},
                         "origin", m.source.origin, "views", view_list(m), "halo", m.halo, "extraction",
                         std::string{extraction_name(m.extraction)}, "loaded", std::int64_t{record.loaded ? 1 : 0}});
  return out;
}

CommandResult run_list(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return detail::fail(editor.error());
  }
  if (inv.args.size() != 1) {
    return detail::usage("Usage: block list");
  }
  cmd::Value::List names;
  for (const std::string& name : session_store(ctx, *editor.value()).names()) {
    names.emplace_back(name);
  }
  return CommandResult::success(cmd::Value{std::move(names)});
}

diag::Outcome<BlockRecord*> named_block(cmd::CommandContext& ctx, editor::EditorState& editor, const std::string& name) {
  BlockRecord* record = session_store(ctx, editor).find(name);
  if (record == nullptr) {
    return diag::make(codes::kBadName, "no block named " + name + " in the project");
  }
  return record;
}

CommandResult run_info(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return detail::fail(editor.error());
  }
  if (inv.args.size() != 2) {
    return detail::usage("Usage: block info <name>");
  }
  auto record = named_block(ctx, *editor.value(), inv.args[1]);
  if (!record) {
    return detail::fail(record.error());
  }
  // "Attached views": the inspector's data verifies the attachment hashes
  // (DIGITAL-BLOCK-009 warnings; the block itself stays usable).
  return with_notes(CommandResult::success(cmd::Value{info_of(*record.value())}),
                    verify_block_attachments(block_store(*editor.value()), inv.args[1]));
}

CommandResult run_representation(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return detail::fail(editor.error());
  }
  const auto wanted = inv.args.size() == 3 ? parse_representation(inv.args[2]) : std::nullopt;
  if (!wanted) {
    return detail::usage("Usage: block representation <name> abstract|full");
  }
  auto record = named_block(ctx, *editor.value(), inv.args[1]);
  if (!record) {
    return detail::fail(record.error());
  }
  if (auto set = set_representation(*editor.value(), inv.args[1], *wanted); !set) {
    return detail::fail(set.error());
  }
  return with_notes(CommandResult::success(), record.value()->notes);
}

CommandResult run_extraction(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return detail::fail(editor.error());
  }
  const bool set = inv.args.size() == 3;
  if ((inv.args.size() != 2 && !set) || (set && inv.args[2] != "abstract" && inv.args[2] != "transistor")) {
    return detail::usage("Usage: block extraction <name> [abstract|transistor]");
  }
  auto record = named_block(ctx, *editor.value(), inv.args[1]);
  if (!record) {
    return detail::fail(record.error());
  }
  if (set) {
    const Extraction wanted = inv.args[2] == "transistor" ? Extraction::transistor : Extraction::abstract;
    if (auto changed = set_extraction(*editor.value(), inv.args[1], wanted); !changed) {
      return detail::fail(changed.error());
    }
  }
  const BlockRecord& now = *record.value();
  const std::string name = now.manifest ? std::string{extraction_name(now.manifest->extraction)} : "abstract";
  return with_notes(CommandResult::success(cmd::Value{name}), set ? now.notes : std::vector<diag::Diagnostic>{});
}

// --- update, detach ----------------------------------------------------------------------

cmd::Value::List update_summary(const UpdatePlan& plan) {
  const auto list = [](const std::vector<std::string>& names) {
    cmd::Value::List out;
    for (const std::string& n : names) {
      out.emplace_back(n);
    }
    return out;
  };
  cmd::Value::List renamed;
  for (const auto& [from, to] : plan.pins.renamed) {
    renamed.emplace_back(cmd::Value::List{from, to});
  }
  return {"views_added", list(plan.views_added), "views_removed", list(plan.views_removed), "views_changed",
          list(plan.views_changed), "pins_added", list(plan.pins.added), "pins_removed", list(plan.pins.removed),
          "pins_renamed", std::move(renamed), "pins_moved", list(plan.pins.moved)};
}

CommandResult run_update(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return detail::fail(editor.error());
  }
  const bool yes = inv.args.size() == 3 && inv.args[2] == "-yes";
  if (inv.args.size() != 2 && !yes) {
    return detail::usage("Usage: block update <name> [-yes]");
  }
  (void)session_store(ctx, *editor.value());
  auto plan = plan_update(*editor.value(), inv.args[1]);
  if (!plan) {
    return detail::fail(plan.error());
  }
  CommandResult result = CommandResult::success(cmd::Value{update_summary(plan.value())});
  result = with_notes(std::move(result), plan.value().import.warnings);
  if (yes) {
    auto committed = commit_update(*editor.value(), plan.value());
    if (!committed) {
      return detail::fail(committed.error());
    }
    result = with_notes(std::move(result), committed.value());
  }
  return result;
}

CommandResult run_detach(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return detail::fail(editor.error());
  }
  if (inv.args.size() != 3) {
    return detail::usage("Usage: block detach <name> <new name>");
  }
  (void)session_store(ctx, *editor.value());
  if (auto detached = detach(*editor.value(), inv.args[1], inv.args[2]); !detached) {
    return detail::fail(detached.error());
  }
  return CommandResult::success(cmd::Value{inv.args[2]});
}

}  // namespace

namespace detail {

std::vector<Subcommand> block_store_subcommands() {
  return {
      {"import", "<source> [-macro <name>] [-view <file> <view id>]... [-name <n>]", run_import},
      {"update", "<name> [-yes]", run_update},
      {"detach", "<name> <new name>", run_detach},
      {"list", "", run_list},
      {"info", "<name>", run_info},
      {"representation", "<name> abstract|full", run_representation},
      {"extraction", "<name> [abstract|transistor]", run_extraction},
  };
}

}  // namespace detail

int run_cli_block_import(const CliBlockImportOptions& options, editor::EditorState& editor,
                         diag::DiagnosticSink& sink) {
  const std::filesystem::path project =
      options.project.empty() ? std::filesystem::current_path() : std::filesystem::path{options.project};
  for (const diag::Diagnostic& d : open_project_blocks(editor, project)) {
    sink.emit(d);
  }
  cmd::Invocation inv{"block", {"import", options.source}, cmd::Origin::cli, std::nullopt};
  if (options.name) {
    inv.args.insert(inv.args.end(), {"-name", *options.name});
  }
  auto source = import_source(inv);
  if (!source) {
    sink.emit(source.error());
    return 1;
  }
  BlockStore& store = block_store(editor);
  std::vector<diag::Diagnostic> refused;
  auto plan = plan_import(source.value(), project_view(editor, store.files()), store.limits(), &refused);
  if (!plan) {
    for (const diag::Diagnostic& d : refused) {
      sink.emit(d);
    }
    sink.emit(plan.error());
    return 1;
  }
  for (const diag::Diagnostic& d : plan.value().warnings) {
    sink.emit(d);
  }
  auto committed = commit_import(editor, plan.value());
  if (!committed) {
    sink.emit(committed.error());
    return 1;
  }
  return 0;
}

}  // namespace hefesto::digital
