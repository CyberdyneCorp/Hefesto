// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `schematic lvs` (capability schematic-command "Subcommand table" row
// `lvs`; capability schematic-simulation-integration "Schematic-driven LVS
// command", "Schematic to layout cross-probing"):
//
//   lvs [-layout <cell>] [<setup> [<log>]] [-list] [-json] [-blackbox] [-noflatten=<v>]
//       runs `lvs -layout <cell> <document.sch> ...` through the command
//       registry, as a script would; the result is the `lvs` command's.
//   lvs -tolayout <net>|-selection
//       the layout places of the partners of a net of the level shown, or of
//       the selected objects, from the last run: `{{<use path>} <x> <y> <type>}`.
//   lvs -toschematic net|device <name> [<cell>]
//       the schematic object matched to a layout net or device of the last
//       run, `<file> wire|instance <index>`; selected and highlighted when it
//       is in the active document.
//
// Added in M9 R9 (SCHEM workstream, task 16.3; no netgen reader).
// Owner: SCHEM (M9 R9).

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/lvs/cmd/lvs_command.hpp"
#include "hefesto/schem/lvs/schematic_lvs.hpp"
#include "hefesto/schem/sim/deck.hpp"
#include "schem/cmd/internal.hpp"

namespace hefesto::schem::cmdimpl {

namespace {

// The top schematic of the hierarchy shown: the parent of the first
// descent, else the active document.
platform::Path top_schematic(Session& session) {
  if (!session.edit.hierarchy.empty()) {
    const DocumentId top = session.edit.hierarchy.front().parent;
    for (const OpenDocument& open : session.documents) {
      if (open.id == top) return open.document.path;
    }
  }
  return active_document(session)->document.path;
}

// The netgen setup file of the active PDK, when the PDK has one.
std::string pdk_setup(cmd::CommandContext& ctx, const Session& session) {
  const std::string pdk = active_pdk(ctx, session);
  if (pdk.empty()) return {};
  const auto path = lvs::resolve_setup(ctx.services().files, pdk, pdk, ctx.services().pdks.roots());
  return path ? path->string() : std::string{};
}

cmd::CommandResult run_lvs(cmd::CommandContext& ctx, Session& session, std::span<const std::string> args) {
  const auto parsed = parse_schematic_lvs(args);
  if (!parsed) return usage("lvs");
  const Document& document = active_document(session)->document;
  if (document.path.empty() || document.modified) return fail(kUnsaved, "schematic: unsaved changes");
  const cmd::CommandSpec* lvs = ctx.registry().find("lvs");
  if (lvs == nullptr) return fail(kNetlistFailed, "schematic lvs: the lvs command is not available");
  const cmd::Invocation call{"lvs", schematic_lvs_words(*parsed, document.path, pdk_setup(ctx, session)),
                             cmd::Origin::script, std::nullopt};
  cmd::CommandResult result = lvs->handler(ctx, call);
  result.raises = result.raises || !result.ok();
  return result;
}

cmd::Value place_value(const netlist::LayoutPoint& place) {
  cmd::Value::List path;
  for (const std::string& use : place.use_path) path.emplace_back(use);
  return cmd::Value{cmd::Value::List{cmd::Value{std::move(path)}, cmd::Value{static_cast<std::int64_t>(place.point.x)},
                                     cmd::Value{static_cast<std::int64_t>(place.point.y)}, cmd::Value{place.type}}};
}

// The schematic object of a selected wire, label, port or instance of the
// active document.
SchematicObject selected_object(const Session& session, const Document& document, const ObjectRef& object) {
  SchematicObject out{document.path.generic_string(), object, {}};
  if (object.kind == ObjectKind::wire) {
    out.net = wire_net(session, document, object.index);
  } else if (object.kind == ObjectKind::instance && object.index < document.instances.size()) {
    out.net = single_pin_net(session, document, object.index);
  }
  return out;
}

std::vector<SchematicObject> probed_objects(Session& session, std::span<const std::string> args) {
  const OpenDocument& open = *active_document(session);
  if (args[0] != "-selection") {
    return {SchematicObject{open.document.path.generic_string(), {ObjectKind::wire, 0}, args[0]}};
  }
  std::vector<SchematicObject> objects;
  const auto selection = session.edit.selections.find(open.id);
  if (selection == session.edit.selections.end()) return objects;
  for (const ObjectRef& object : selection->second) {
    objects.push_back(selected_object(session, open.document, object));
  }
  return objects;
}

cmd::CommandResult to_layout(cmd::CommandContext& ctx, Session& session, std::span<const std::string> args) {
  if (args.size() != 1) return usage("lvs");
  const platform::Path top = top_schematic(session);
  cmd::Value::List places;
  for (const SchematicObject& object : probed_objects(session, args)) {
    const auto found = show_in_layout(ctx.editor()->lvs, top, object);
    if (!found.ok()) {
      ctx.emit(found.error());
      continue;
    }
    for (const netlist::LayoutPoint& place : found.value()) places.push_back(place_value(place));
  }
  return cmd::CommandResult::success(cmd::Value{std::move(places)});
}

std::optional<lvs::ObjectRef::Kind> layout_kind(std::string_view word) {
  if (word == "net") return lvs::ObjectRef::Kind::net;
  if (word == "device") return lvs::ObjectRef::Kind::device;
  return std::nullopt;
}

// Selects and highlights `object` in the active document (EDIT's `hilight
// selection`).
void select_in_active(cmd::CommandContext& ctx, Session& session, const ObjectRef& object) {
  const OpenDocument& open = *active_document(session);
  session.edit.selections[open.id] = Selection{object};
  if (const cmd::CommandSpec* schematic = ctx.registry().find("schematic")) {
    const cmd::CommandResult shown =
        schematic->handler(ctx, cmd::Invocation{"schematic", {"hilight", "selection"}, cmd::Origin::script, {}});
    for (const diag::Diagnostic& d : shown.diagnostics) ctx.emit(d);
  }
}

cmd::CommandResult to_schematic(cmd::CommandContext& ctx, Session& session, std::span<const std::string> args) {
  if (args.size() < 2 || args.size() > 3) return usage("lvs");
  const auto kind = layout_kind(args[0]);
  if (!kind) return usage("lvs");
  const platform::Path top = top_schematic(session);
  const auto view = schematic_lvs_view(ctx.editor()->lvs, top);
  const std::string cell = args.size() == 3 ? args[2] : (view ? view->sides.layout_top : std::string{});
  const auto found = show_in_schematic(ctx.editor()->lvs, top, LayoutObject{*kind, cell, args[1]});
  if (!found.ok()) {
    ctx.emit(found.error());
    return cmd::CommandResult::success();
  }
  const netlist::SchematicRef& ref = found.value();
  const platform::Path active = active_document(session)->document.path;
  if (active.lexically_normal() == platform::Path{ref.schematic}.lexically_normal()) {
    select_in_active(ctx, session, ref.object);
  }
  const bool wire = ref.object.kind == ObjectKind::wire;
  return cmd::CommandResult::success(cmd::Value{cmd::Value::List{
      cmd::Value{ref.schematic}, cmd::Value{std::string{wire ? "wire" : "instance"}},
      cmd::Value{static_cast<std::int64_t>(ref.object.index)}}});
}

}  // namespace

// `lvs ...` (M9 R9, task 16.3): see the file comment.
cmd::CommandResult option_lvs(cmd::CommandContext& ctx, Session& session, std::span<const std::string> args) {
  if (!args.empty() && args[0] == "-tolayout") return to_layout(ctx, session, args.subspan(1));
  if (!args.empty() && args[0] == "-toschematic") return to_schematic(ctx, session, args.subspan(1));
  return run_lvs(ctx, session, args);
}

}  // namespace hefesto::schem::cmdimpl
