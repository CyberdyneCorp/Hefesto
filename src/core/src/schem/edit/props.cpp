// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `setprop` and `replace` (capability schematic-editing "Property editing",
// "Placing instances"; schematic-file-format "Property strings" for the
// update rules of set_token). A new instance `name` is made unique among
// the other instances ("Instance names"). `setprop box` and `setprop
// schematic <text>` (the header text) are the operations behind `xschem
// setprop rect` and `xschem set header_text` (schematic-command "xschem
// compatibility command"): each is one undo step, and none when the value
// is already the same.
//
// Owner: EDIT.

#include <array>
#include <optional>
#include <string>

#include "hefesto/schem/file/properties.hpp"
#include "hefesto/schem/lib/reference.hpp"
#include "hefesto/schem/sym/instance.hpp"
#include "internal.hpp"

namespace hefesto::schem::editimpl {

namespace {

constexpr std::array<std::string_view, 5> kSetpropKinds{"instance", "wire", "schematic", "selection", "box"};
enum SetpropKind : std::size_t { kInstanceKind, kWireKind, kSchematicKind, kSelectionKind, kBoxKind };
constexpr std::array<std::string_view, 6> kGlobalTags{"K", "G", "V", "S", "F", "E"};

std::optional<std::string_view> value_at(std::span<const std::string> args, std::size_t index) {
  return index < args.size() ? std::optional<std::string_view>{args[index]} : std::nullopt;
}

// `name` unique among the instances of `doc` other than `self`.
std::string unique_name(EditContext& ec, std::size_t self, std::string_view name) {
  InstanceNamer names(&ec.session().bus_budget);
  for (std::size_t i = 0; i < ec.doc().instances.size(); ++i) {
    if (i != self) names.add(get_token(ec.doc().instances[i].props, "name").value_or(std::string{}));
  }
  return names.unique(name);
}

cmd::CommandResult set_instance(EditContext& ec, std::span<const std::string> args) {
  if (args.size() < 2 || args.size() > 3) return usage("setprop");
  const auto index = cmdimpl::find_instance(ec.doc(), args[0]);
  if (!index) return fail(cmdimpl::kNoObject, "schematic: no instance \"" + args[0] + "\"");
  std::optional<std::string_view> value = value_at(args, 2);
  std::string name;
  if (args[1] == "name" && value && !value->empty()) {
    name = unique_name(ec, *index, *value);
    value = name;
  }
  std::string& props = ec.doc().instances[*index].props;
  props = set_token(props, args[1], value);
  ec.changed();
  return cmd::CommandResult::success();
}

cmd::CommandResult set_wire(EditContext& ec, std::span<const std::string> args) {
  if (args.size() < 2 || args.size() > 3) return usage("setprop");
  const auto index = index_value(args[0]);
  if (!index || *index >= ec.doc().wires.size()) return fail(cmdimpl::kNoObject, "schematic: no wire \"" + args[0] + "\"");
  std::string& props = ec.doc().wires[*index].props;
  props = set_token(props, args[1], value_at(args, 2));
  ec.changed();
  return cmd::CommandResult::success();
}

// `setprop selection <key> [<value>]`: the change applied to every selected
// instance and wire ("apply to all selected"), one undo step; a `name` is
// made unique per instance as `setprop instance` makes it.
cmd::CommandResult set_selection(EditContext& ec, std::span<const std::string> args) {
  if (args.empty() || args.size() > 2) return usage("setprop");
  const std::optional<std::string_view> value = value_at(args, 1);
  bool any = false;
  for (const ObjectRef& ref : ec.selection()) {
    if (ref.kind == ObjectKind::instance && ref.index < ec.doc().instances.size()) {
      std::optional<std::string_view> written = value;
      std::string name;
      if (args[0] == "name" && value && !value->empty()) {
        name = unique_name(ec, ref.index, *value);
        written = name;
      }
      std::string& props = ec.doc().instances[ref.index].props;
      props = set_token(props, args[0], written);
      any = true;
    } else if (ref.kind == ObjectKind::wire && ref.index < ec.doc().wires.size()) {
      std::string& props = ec.doc().wires[ref.index].props;
      props = set_token(props, args[0], value);
      any = true;
    }
  }
  if (any) ec.changed();
  return cmd::CommandResult::success();
}

// `setprop schematic [<tag>] <text>`: a global property record, or without
// a tag the header text (as `getprop schematic` without a tag reads it),
// which changes the document only when it differs ("xschem set
// header_text").
cmd::CommandResult set_global(EditContext& ec, std::span<const std::string> args) {
  if (args.empty() || args.size() > 2) return usage("setprop");
  if (args.size() == 1) {
    if (ec.doc().header_text == args[0]) return cmd::CommandResult::success();
    ec.doc().header_text = args[0];
    ec.changed();
    return cmd::CommandResult::success();
  }
  const auto tag = cmdimpl::match_keyword(args[0], kGlobalTags);
  if (!tag) return fail(tag.error());
  GlobalProperties& g = ec.doc().globals;
  const std::array<std::string*, 6> texts{&g.k, &g.g, &g.v, &g.s, &g.f, &g.e};
  *texts.at(tag.value()) = args[1];
  ec.changed();
  return cmd::CommandResult::success();
}

// Box `n` (from 0) of layer `layer`; nullptr when there is none.
BoxRecord* layer_box(Document& doc, int layer, std::size_t n) {
  std::size_t seen = 0;
  for (BoxRecord& box : doc.boxes) {
    if (box.layer == layer && seen++ == n) return &box;
  }
  return nullptr;
}

// `setprop box <layer> <n> <key> [<value>]`: an attribute of box `n` of
// layer `layer` set or removed; no change (and no undo step) when the
// property string stays the same.
cmd::CommandResult set_box(EditContext& ec, std::span<const std::string> args) {
  if (args.size() < 3 || args.size() > 4) return usage("setprop");
  const auto layer = int_value(args[0]);
  const auto n = index_value(args[1]);
  BoxRecord* box = layer && n ? layer_box(ec.doc(), *layer, *n) : nullptr;
  if (box == nullptr) {
    return fail(cmdimpl::kNoObject, "schematic: no box " + args[1] + " on layer " + args[0]);
  }
  std::string props = set_token(box->props, args[2], value_at(args, 3));
  if (props == box->props) return cmd::CommandResult::success();
  box->props = std::move(props);
  ec.changed();
  return cmd::CommandResult::success();
}

cmd::CommandResult setprop_body(EditContext& ec, std::span<const std::string> args) {
  if (args.empty()) return usage("setprop");
  const auto kind = cmdimpl::match_keyword(args[0], kSetpropKinds);
  if (!kind) return fail(kind.error());
  const auto rest = args.subspan(1);
  switch (kind.value()) {
    case kInstanceKind:
      return set_instance(ec, rest);
    case kWireKind:
      return set_wire(ec, rest);
    case kSelectionKind:
      return set_selection(ec, rest);
    case kBoxKind:
      return set_box(ec, rest);
    default:
      return set_global(ec, rest);
  }
}

// "Replacing the symbol of selected instances SHALL change only the
// reference and keep the properties."
cmd::CommandResult replace_body(EditContext& ec, std::span<const std::string> args) {
  if (args.size() != 2) return usage("replace");
  const auto index = cmdimpl::find_instance(ec.doc(), args[0]);
  if (!index) return fail(cmdimpl::kNoObject, "schematic: no instance \"" + args[0] + "\"");
  const Symbol& symbol = ec.session().symbols.resolve(Reference{args[1]}, ec.doc(), ec.resolve_context());
  std::string reference = args[1];
  if (!symbol.placeholder && !symbol.file.empty()) {
    const platform::Path folder =
        ec.doc().path.empty() ? cmdimpl::absolute_path(".") : ec.doc().path.parent_path();
    reference = shortest_reference(symbol.file, folder, ec.session().search_path);
  }
  ec.doc().instances[*index].symbol = std::move(reference);
  ec.changed();
  return cmd::CommandResult::success();
}

}  // namespace

cmd::CommandResult op_setprop(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_edit(ctx, inv, setprop_body);
}

cmd::CommandResult op_replace(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_edit(ctx, inv, replace_body);
}

}  // namespace hefesto::schem::editimpl
