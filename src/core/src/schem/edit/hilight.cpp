// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hilight` (capability schematic-editing "Net highlighting"). Highlights
// are session state (Session::edit.highlights), never saved and never an
// undo step. Each is stored at the hierarchy path where it was made; what
// a schematic shows is computed when asked (`hilight list`):
//   - the highlights made at its own path;
//   - going down the descents from the top, the child nets whose port name
//     is a pin of the descended instance on a highlighted parent net, in
//     the parent's colour ("Highlight crosses into child");
//   - the parent nets on the pins of an instance whose schematic, one level
//     down, has a highlighted net named as the pin (highlights made in a
//     child shown when ascending);
//   - highlighted global nets, at every level.
// Through an element of a vector instance only the names connected to its
// pins through that element propagate, each bit of a parent bus on its own
// ("Vector instances"; both modes).
//
// Owner: EDIT.

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>

#include "hefesto/schem/file/properties.hpp"
#include "hefesto/schem/net/bus.hpp"
#include "internal.hpp"

namespace hefesto::schem::editimpl {

namespace {

constexpr std::array<std::string_view, 6> kHilightWhat{"net", "selection", "instance", "clear", "list", "wire"};
enum HilightWhat : std::size_t { kNet, kSelection, kInstance, kClear, kList, kWire };

using Shown = std::map<std::pair<bool, std::string>, int>;  // (instance, name) -> colour

int take_colour(EditSession& edit) {
  const int colour = edit.next_colour;
  if (edit.increment_highlight_colour) edit.next_colour = (edit.next_colour + 1) % kHighlightColours;
  return colour;
}

void add(EditContext& ec, std::string name, bool instance) {
  EditSession& edit = ec.session().edit;
  const std::string path = path_text(hierarchy_path(ec.session()));
  for (const Highlight& h : edit.highlights) {
    if (h.path == path && h.name == name && h.instance == instance) return;
  }
  edit.highlights.insert(Highlight{path, std::move(name), instance, take_colour(edit)});
}

void stored_at(const EditSession& edit, const std::string& path, Shown& shown) {
  for (const Highlight& h : edit.highlights) {
    if (h.path == path) shown.try_emplace({h.instance, h.name}, h.colour);
  }
}

OpenDocument* open_by_id(Session& session, DocumentId id) {
  for (OpenDocument& open : session.documents) {
    if (open.id == id) return &open;
  }
  return nullptr;
}

// The pins and their nets of instance `name` in `d`.
std::vector<std::pair<std::string, std::string>> pin_nets_of(const DocumentNets& d, std::string_view name) {
  std::vector<std::pair<std::string, std::string>> pins;
  for (std::size_t i = 0; i < d.nets.instances.size() && i < d.naming.pin_nets.size(); ++i) {
    if (d.nets.instances[i].name != name) continue;
    for (std::size_t p = 0; p < d.nets.instances[i].pins.size() && p < d.naming.pin_nets[i].size(); ++p) {
      pins.emplace_back(d.nets.instances[i].pins[p].name, d.naming.pin_nets[i][p]);
    }
  }
  return pins;
}

// One pin of a vector-instance element: the bits of the pin and, for each,
// the parent name connected to it through the element ("Vector instances":
// with pin width w, k names on the parent net and the element at position
// i from 1, the names at ((l + w*(i-1)) mod k) + 1 for l = 0..w-1). `net`
// is the parent net on the pin as one name (e.g. the bus `in[3:0]`).
struct ElementPin {
  std::string pin;
  std::string net;
  std::vector<std::string> pin_bits;
  std::vector<std::string> names;
};

std::vector<std::string> bits_or_self(const std::string& name, BusBudget* budget) {
  std::vector<std::string> bits = expand_bus(name, budget);
  if (bits.empty()) bits.push_back(name);
  return bits;
}

ElementPin element_pin(const std::string& pin, const std::string& net, std::size_t index, BusBudget* budget) {
  ElementPin out{pin, net, bits_or_self(pin, budget), {}};
  const std::vector<std::string> names = bits_or_self(net, budget);
  const std::size_t width = out.pin_bits.size();
  for (std::size_t l = 0; l < width; ++l) out.names.push_back(names[(l + width * index) % names.size()]);
  return out;
}

// The position of `element` among the expanded names of instance `name`
// (a vector instance, possibly of one element such as `x1[0:0]`).
std::optional<std::size_t> element_index(const std::string& name, const std::string& element, BusBudget* budget) {
  if (name.find('[') == std::string::npos) return std::nullopt;  // not a vector instance
  const std::vector<std::string> elements = expand_bus(name, budget);
  const auto at = std::find(elements.begin(), elements.end(), element);
  if (at == elements.end()) return std::nullopt;
  return static_cast<std::size_t>(at - elements.begin());
}

// The pins of the vector instance that has `element` among its expanded
// names, restricted to the instance named `instance` when that is given
// (the descended frame knows it); empty when no instance of `d` has it.
std::vector<ElementPin> element_pins(EditContext& ec, const DocumentNets& d, const std::string& instance,
                                     const std::string& element) {
  BusBudget* budget = &ec.session().bus_budget;
  std::vector<ElementPin> pins;
  for (std::size_t i = 0; i < d.nets.instances.size() && i < d.naming.pin_nets.size(); ++i) {
    const std::string& name = d.nets.instances[i].name;
    if (!instance.empty() && name != instance) continue;
    const std::optional<std::size_t> index = element_index(name, element, budget);
    if (!index) continue;
    for (std::size_t p = 0; p < d.nets.instances[i].pins.size() && p < d.naming.pin_nets[i].size(); ++p) {
      pins.push_back(element_pin(d.nets.instances[i].pins[p].name, d.naming.pin_nets[i][p], *index, budget));
    }
    break;
  }
  return pins;
}

// The highlighted parent net names with each bus also by its bits, so a
// whole-bus highlight (`in[3:0]`) reaches the bit an element connects to.
Shown with_bits(EditContext& ec, const Shown& shown) {
  Shown out = shown;
  for (const auto& [key, colour] : shown) {
    if (key.first || key.second.find('[') == std::string::npos) continue;
    for (const std::string& bit : expand_bus(key.second, &ec.session().bus_budget)) {
      out.try_emplace({false, bit}, colour);
    }
  }
  return out;
}

// Down through a vector element: a child bit is shown when the parent name
// connected to it through the element is, or the whole parent net on the
// pin, or a highlighted bus that has that name among its bits.
void propagate_down_element(EditContext& ec, const DocumentNets& d, const HierFrame& frame, const Shown& parent_shown,
                            Shown& child) {
  const Shown shown = with_bits(ec, parent_shown);
  for (const ElementPin& pin : element_pins(ec, d, frame.instance, frame.element)) {
    const auto whole = shown.find({false, pin.net});
    for (std::size_t j = 0; j < pin.names.size(); ++j) {
      const auto it = whole != shown.end() ? whole : shown.find({false, pin.names[j]});
      if (it != shown.end()) child.try_emplace({false, pin.pin_bits[j]}, it->second);
    }
  }
}

// Down one descent: the child nets named as the pins on highlighted nets.
Shown propagate_down(EditContext& ec, const HierFrame& frame, const Shown& parent_shown) {
  Shown child;
  OpenDocument* parent = open_by_id(ec.session(), frame.parent);
  if (parent == nullptr) return child;
  const DocumentNets d = document_nets(ec, *parent);
  if (frame.element != frame.instance) {
    propagate_down_element(ec, d, frame, parent_shown, child);
    return child;
  }
  for (const auto& [pin, net] : pin_nets_of(d, frame.instance)) {
    const auto it = parent_shown.find({false, net});
    if (it != parent_shown.end()) child.try_emplace({false, pin}, it->second);
  }
  return child;
}

// Up from a vector element: the parent names connected through it to the
// highlighted child net (the pin, or one of its bits).
void propagate_up_element(EditContext& ec, const DocumentNets& d, const std::string& element, const Highlight& h,
                          Shown& shown) {
  for (const ElementPin& pin : element_pins(ec, d, "", element)) {
    for (std::size_t j = 0; j < pin.names.size(); ++j) {
      if (h.name == pin.pin || h.name == pin.pin_bits[j]) shown.try_emplace({false, pin.names[j]}, h.colour);
    }
  }
}

// Up one level: the nets of the active document on the pins of instances
// whose child path has a highlight named as the pin.
void propagate_up(EditContext& ec, const DocumentNets& d, const std::string& path, Shown& shown) {
  for (const Highlight& h : ec.session().edit.highlights) {
    if (h.instance || !h.path.starts_with(path) || h.path.size() <= path.size()) continue;
    const std::string element = h.path.substr(path.size(), h.path.size() - path.size() - 1);
    if (element.find('.') != std::string::npos) continue;  // more than one level down
    const auto pins = pin_nets_of(d, element);
    if (pins.empty()) propagate_up_element(ec, d, element, h, shown);
    for (const auto& [pin, net] : pins) {
      if (pin == h.name && !net.empty()) shown.try_emplace({false, net}, h.colour);
    }
  }
}

void globals(EditContext& ec, const DocumentNets& d, Shown& shown) {
  const std::set<std::string> global(d.naming.globals.begin(), d.naming.globals.end());
  for (const Highlight& h : ec.session().edit.highlights) {
    if (!h.instance && global.contains(h.name)) shown.try_emplace({false, h.name}, h.colour);
  }
}

Shown shown_here(EditContext& ec) {
  const std::vector<HierFrame>& stack = ec.session().edit.hierarchy;
  const HierPath path = hierarchy_path(ec.session());
  Shown shown;
  HierPath walked;
  stored_at(ec.session().edit, ".", shown);
  for (std::size_t i = 0; i < path.elements.size() && i < stack.size(); ++i) {
    Shown below = propagate_down(ec, stack[i], shown);
    walked.elements.push_back(path.elements[i]);
    stored_at(ec.session().edit, path_text(walked), below);
    shown = std::move(below);
  }
  const DocumentNets d = document_nets(ec);
  propagate_up(ec, d, path_text(path), shown);
  globals(ec, d, shown);
  return shown;
}

cmd::Value shown_value(const Shown& shown) {
  cmd::Value::List list;
  for (const auto& [key, colour] : shown) {
    list.emplace_back(cmd::Value::List{cmd::Value{key.first ? "instance" : "net"}, cmd::Value{key.second},
                                       cmd::Value{colour}});
  }
  return list;
}

std::set<std::string> nets_of_selection(EditContext& ec) {
  const DocumentNets d = document_nets(ec);
  std::set<std::string> nets;
  for (const ObjectRef& ref : ec.selection()) {
    if (ref.kind == ObjectKind::wire && ref.index < d.naming.wire_nets.size()) nets.insert(d.naming.wire_nets[ref.index]);
    if (ref.kind == ObjectKind::instance && ref.index < d.naming.pin_nets.size()) {
      nets.insert(d.naming.pin_nets[ref.index].begin(), d.naming.pin_nets[ref.index].end());
    }
  }
  nets.erase(std::string{});
  return nets;
}

cmd::CommandResult clear(EditContext& ec, std::span<const std::string> rest) {
  if (rest.size() > 1 || (rest.size() == 1 && rest[0] != "all")) return usage("hilight");
  EditSession& edit = ec.session().edit;
  if (!rest.empty()) {
    edit.highlights.clear();
    edit.next_colour = 0;
    return cmd::CommandResult::success();
  }
  const std::string path = path_text(hierarchy_path(ec.session()));
  const std::set<std::string> nets = nets_of_selection(ec);
  std::erase_if(edit.highlights, [&](const Highlight& h) { return h.path == path && nets.contains(h.name); });
  return cmd::CommandResult::success();
}

// `hilight wire <index>...`: the nets of the given wires, as `hilight
// selection` gives them for selected wires, without touching the selection
// (`xschem search` with select 0; M8 round 9 fix pass). Every index is
// checked before any net is added.
cmd::CommandResult hilight_wires(EditContext& ec, std::span<const std::string> words) {
  if (words.empty()) return usage("hilight");
  const DocumentNets d = document_nets(ec);
  std::set<std::string> nets;
  for (const std::string& word : words) {
    const auto index = index_value(word);
    if (!index || *index >= ec.doc().wires.size()) {
      return fail(cmdimpl::kNoObject, "schematic: no wire \"" + word + "\"");
    }
    if (*index < d.naming.wire_nets.size()) nets.insert(d.naming.wire_nets[*index]);
  }
  nets.erase(std::string{});
  for (const std::string& net : nets) add(ec, net, false);
  return cmd::CommandResult::success();
}

cmd::CommandResult hilight_word(EditContext& ec, std::size_t what, std::span<const std::string> rest) {
  switch (what) {
    case kWire:
      return hilight_wires(ec, rest);
    case kNet:
      if (rest.size() != 1) return usage("hilight");
      add(ec, rest[0], false);
      return cmd::CommandResult::success();
    case kInstance:
      if (rest.size() != 1) return usage("hilight");
      if (!cmdimpl::find_instance(ec.doc(), rest[0])) {
        return fail(cmdimpl::kNoObject, "schematic: no instance \"" + rest[0] + "\"");
      }
      add(ec, rest[0], true);
      return cmd::CommandResult::success();
    case kSelection:
      if (!rest.empty()) return usage("hilight");
      for (const std::string& net : nets_of_selection(ec)) add(ec, net, false);
      return cmd::CommandResult::success();
    case kClear:
      return clear(ec, rest);
    default:
      if (!rest.empty()) return usage("hilight");
      return cmd::CommandResult::success(shown_value(shown_here(ec)));
  }
}

cmd::CommandResult hilight_body(EditContext& ec, std::span<const std::string> args) {
  if (args.empty()) return usage("hilight");
  const auto what = cmdimpl::match_keyword(args[0], kHilightWhat);
  if (!what) return fail(what.error());
  return hilight_word(ec, what.value(), args.subspan(1));
}

}  // namespace

cmd::CommandResult op_hilight(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  return run_view(ctx, inv, hilight_body);
}

}  // namespace hefesto::schem::editimpl
