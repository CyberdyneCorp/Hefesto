// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The native `import` and `export` commands for plugin formats (see
// io_commands.hpp). Owner: IO (openspec/changes/m13-plugins design D3,
// D11).

#include "hefesto/plugin/cmd/io_commands.hpp"

#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/cmd/context.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/plugin/bridge/handler.hpp"
#include "hefesto/plugin/bridge/session.hpp"
#include "hefesto/plugin/io/codes.hpp"
#include "hefesto/plugin/io/format_registry.hpp"
#include "hefesto/plugin/io/streams.hpp"
#include "hefesto/plugin/snapshot/snapshot.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::plugin::io_cmd {

namespace {

namespace codes = io::codes;

std::mutex& attachments_mutex() {
  static std::mutex mutex;
  return mutex;
}

std::map<const editor::EditorState*, IoServices*>& attachments() {
  static std::map<const editor::EditorState*, IoServices*> map;
  return map;
}

constexpr std::string_view kImportSynopsis = "import -format <id> <file> | -list";
constexpr std::string_view kExportSynopsis = "export -format <id> [-cell <name>] <file> | -list";

hefesto::cmd::CommandResult usage(std::string_view synopsis) {
  return hefesto::cmd::CommandResult::failure(hefesto::diag::make(codes::kUsage, "usage: " + std::string{synopsis}));
}

struct Request {
  std::string format;
  std::string cell;  // export only; empty: the edit cell
  std::string file;
};

// `-format <id> [-cell <name>] <file>`; `allow_cell` for export.
std::optional<Request> parse_request(const std::vector<std::string>& args, bool allow_cell) {
  Request request;
  std::size_t i = 0;
  while (i + 1 < args.size() && args[i].size() > 1 && args[i].front() == '-') {
    if (args[i] == "-format" && request.format.empty()) {
      request.format = args[i + 1];
    } else if (args[i] == "-cell" && allow_cell && request.cell.empty()) {
      request.cell = args[i + 1];
    } else {
      return std::nullopt;
    }
    i += 2;
  }
  if (request.format.empty() || i + 1 != args.size()) {
    return std::nullopt;
  }
  request.file = args[i];
  return request;
}

std::string list_text(const io::FormatRegistry* formats, io::Direction direction) {
  std::string out;
  if (formats == nullptr) {
    return out;
  }
  for (const io::FormatInfo& info : formats->list(direction)) {
    std::string extensions;
    for (const std::string& e : info.extensions) {
      extensions += (extensions.empty() ? "" : " ") + e;
    }
    out += (out.empty() ? "" : "\n") + info.id + '\t' + info.display_name + '\t' + extensions + '\t' +
           std::string{io::data_kind_name(info.kind)};
  }
  return out;
}

hefesto::cmd::CommandResult unknown_format(std::string_view command, std::string_view id, io::Direction direction) {
  std::string text = std::string{command} + ": no plugin format has id \"" + std::string{id} + "\"";
  if (const io::BuiltinFormat* builtin = io::find_builtin_format(id)) {
    const std::string_view use = direction == io::Direction::import ? builtin->read_command : builtin->write_command;
    text += "; \"" + std::string{id} + "\" is a built-in format: use `" + std::string{use} + "`";
  }
  return hefesto::cmd::CommandResult::failure(hefesto::diag::make(codes::kUnknownFormat, std::move(text)));
}

hefesto::cmd::CommandResult plugin_failed(std::string text, bridge::PluginReply reply) {
  hefesto::cmd::CommandResult result = hefesto::cmd::CommandResult::failure(hefesto::diag::make(codes::kPluginFailed, std::move(text)));
  result.diagnostics.insert(result.diagnostics.begin(), std::make_move_iterator(reply.diagnostics.begin()),
                            std::make_move_iterator(reply.diagnostics.end()));
  return result;
}

// --- import ---------------------------------------------------------------

hefesto::cmd::CommandResult run_import(hefesto::cmd::CommandContext& context, const Request& request, IoServices& services) {
  const io::FormatRegistry::Importer* importer = services.formats->find_importer(request.format);
  if (importer == nullptr) {
    return unknown_format("import", request.format, io::Direction::import);
  }
  editor::EditorState* editor = context.editor();
  const std::uint64_t cap =
      io::byte_cap(editor != nullptr ? &editor->settings : nullptr, io::kImportMaxBytesSetting, io::kDefaultImportMaxBytes);
  auto source = io::FileSource::open(context.services().files, request.file, cap);
  if (!source.ok()) {
    return hefesto::cmd::CommandResult::failure(source.error());
  }
  io::HostIStream input{*source.value()};
  std::optional<undo::StepMark> mark;
  if (editor != nullptr) {
    mark = editor->undo.mark();
  }
  std::optional<bridge::Session::Callback> callback;  // the importer's command budget
  if (services.session != nullptr) {
    callback.emplace(*services.session);
  }
  bridge::PluginReply reply = importer->run(input, context);
  callback.reset();
  const bool succeeded = reply.ok && reply.value.ok();
  bool rolled_back = true;
  if (editor != nullptr && mark) {
    if (succeeded) {
      (void)editor->undo.merge_since(*mark, undo::command_label("import", {"-format", request.format, request.file}));
    } else {
      rolled_back = bridge::roll_back_since(*editor, *mark, context.project().compat.magic_compat);
    }
  }
  if (!succeeded) {
    return plugin_failed("import: importer \"" + request.format + "\" failed with status " +
                             std::to_string(reply.status) +
                             (rolled_back ? "; its edits were undone"
                                          : "; its edits could not be undone because a command it ran cleared "
                                            "the undo history"),
                         std::move(reply));
  }
  hefesto::cmd::CommandResult result = hefesto::cmd::CommandResult::success();
  result.diagnostics = std::move(reply.diagnostics);
  return result;
}

hefesto::cmd::CommandResult import_command(hefesto::cmd::CommandContext& context, const hefesto::cmd::Invocation& invocation) {
  IoServices* services = attached(context.editor());
  io::FormatRegistry* formats = services != nullptr ? services->formats : nullptr;
  if (invocation.args.size() == 1 && invocation.args.front() == "-list") {
    return hefesto::cmd::CommandResult::success(list_text(formats, io::Direction::import));
  }
  const std::optional<Request> request = parse_request(invocation.args, false);
  if (!request) {
    return usage(kImportSynopsis);
  }
  if (formats == nullptr) {
    return unknown_format("import", request->format, io::Direction::import);
  }
  return run_import(context, *request, *services);
}

// --- export ---------------------------------------------------------------

hefesto::diag::Outcome<const db::CellDef*> export_cell(const hefesto::cmd::CommandContext& context, const Request& request) {
  const editor::EditorState* editor = context.editor();
  const db::CellDef* def = nullptr;
  if (editor != nullptr) {
    def = request.cell.empty() ? editor->edit_cell : editor->cells.find(request.cell);
  }
  if (def == nullptr || def->flags().internal) {
    return hefesto::diag::make(codes::kNoCell, request.cell.empty() ? "export: there is no edit cell; use -cell <name>"
                                                           : "export: \"" + request.cell + "\" is not a loaded cell");
  }
  return def;
}

// The exporter call: its own command budget (Q-PLUGIN-16) and read-only
// scope, so `run_command` from it admits only `read`-class commands; on a
// delegate thread of its own when the services delegate exporters
// (Q-PLUGIN-51; never a worker plugin tasks share, which could starve it),
// the command thread serving its run_command calls meanwhile; a script plugin's
// exporter stays on the command thread (its interpreter is bound to it).
bridge::PluginReply run_exporter(const io::FormatRegistry::Exporter& exporter, const snapshot::Snapshot& snap,
                                 io::HostOStream& stream, const IoServices& services) {
  if (services.session == nullptr) {
    return exporter.run(snap, *snap.data().root, stream);
  }
  const bridge::Session::Callback callback{*services.session};
  const bridge::Session::ReadOnly read_only{*services.session};
  if (!services.delegate_exporters || exporter.command_thread) {
    return exporter.run(snap, *snap.data().root, stream);
  }
  bridge::PluginReply reply;
  services.session->run_delegated([&] { reply = exporter.run(snap, *snap.data().root, stream); });
  return reply;
}

hefesto::cmd::CommandResult run_export(hefesto::cmd::CommandContext& context, const Request& request, IoServices& services) {
  const io::FormatRegistry::Exporter* exporter = services.formats->find_exporter(request.format);
  if (exporter == nullptr) {
    return unknown_format("export", request.format, io::Direction::export_);
  }
  const auto def = export_cell(context, request);
  if (!def.ok()) {
    return hefesto::cmd::CommandResult::failure(def.error());
  }
  editor::EditorState& editor = *context.editor();
  const snapshot::Snapshot snap = snapshot::take(editor, def.value());
  auto output = io::AtomicOutput::create(context.services().files, request.file);
  if (!output.ok()) {
    return hefesto::cmd::CommandResult::failure(output.error());
  }
  io::HostOStream stream{*output.value(), io::byte_cap(&editor.settings, io::kExportMaxBytesSetting,
                                                       io::kDefaultExportMaxBytes)};
  bridge::PluginReply reply = run_exporter(*exporter, snap, stream, services);
  if (stream.failure()) {
    output.value()->abort();
    hefesto::cmd::CommandResult result = hefesto::cmd::CommandResult::failure(*stream.failure());
    result.diagnostics.insert(result.diagnostics.begin(), reply.diagnostics.begin(), reply.diagnostics.end());
    return result;
  }
  if (!reply.ok || !reply.value.ok()) {
    output.value()->abort();
    return plugin_failed("export: exporter \"" + request.format + "\" failed with status " +
                             std::to_string(reply.status) + "; \"" + request.file + "\" was not changed",
                         std::move(reply));
  }
  if (auto committed = output.value()->commit(); !committed.ok()) {
    return hefesto::cmd::CommandResult::failure(committed.error());
  }
  hefesto::cmd::CommandResult result = hefesto::cmd::CommandResult::success();
  result.diagnostics = std::move(reply.diagnostics);
  return result;
}

hefesto::cmd::CommandResult export_command(hefesto::cmd::CommandContext& context, const hefesto::cmd::Invocation& invocation) {
  IoServices* services = attached(context.editor());
  io::FormatRegistry* formats = services != nullptr ? services->formats : nullptr;
  if (invocation.args.size() == 1 && invocation.args.front() == "-list") {
    return hefesto::cmd::CommandResult::success(list_text(formats, io::Direction::export_));
  }
  const std::optional<Request> request = parse_request(invocation.args, true);
  if (!request) {
    return usage(kExportSynopsis);
  }
  if (formats == nullptr) {
    return unknown_format("export", request->format, io::Direction::export_);
  }
  return run_export(context, *request, *services);
}

}  // namespace

void attach(const editor::EditorState& editor, IoServices* services) {
  const std::scoped_lock lock{attachments_mutex()};
  if (services == nullptr) {
    attachments().erase(&editor);
  } else {
    attachments()[&editor] = services;
  }
}

IoServices* attached(const editor::EditorState* editor) {
  if (editor == nullptr) {
    return nullptr;
  }
  const std::scoped_lock lock{attachments_mutex()};
  const auto it = attachments().find(editor);
  return it == attachments().end() ? nullptr : it->second;
}

bool register_import_command(hefesto::cmd::CommandRegistry& registry) {
  return !registry
              .add(hefesto::cmd::CommandSpec{"import", std::string{kImportSynopsis},
                                    "Reads a file with a plugin importer (plugin formats only; built-in formats "
                                    "keep their own commands). -list prints the plugin import formats: id, name, "
                                    "extensions, data kind.",
                                    import_command})
              .has_value();
}

bool register_export_command(hefesto::cmd::CommandRegistry& registry) {
  return !registry
              .add(hefesto::cmd::CommandSpec{"export", std::string{kExportSynopsis},
                                    "Writes a cell (default: the edit cell) and its hierarchy with a plugin "
                                    "exporter, atomically. -list prints the plugin export formats: id, name, "
                                    "extensions, data kind.",
                                    export_command})
              .has_value();
}

}  // namespace hefesto::plugin::io_cmd
