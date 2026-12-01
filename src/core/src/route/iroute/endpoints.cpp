// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// irRoute's context and endpoints (capability router-maze-iroute "Route
// context and endpoints"; design D14): the reference window (`wizard
// window`, else the command's window), its root and expansion, the start
// point (`-sPoint` in edit coordinates, the cursor, or a label found among
// the selected labels first and then in the route cell's hierarchy), the
// destination (the box, `-dRect`, a label, or the selection through each
// permitted active route layer's connectivity), and irChooseEndPtLayers
// with its question. Magic's List order is kept wherever it decides the
// order of the start and destination terms.
//
// Several nodes at the start point (Q-LEGACY-40, replicate as LEG-MZ-28
// shows): the lines are printed and each question goes to the session's
// prompt host (cmd::PromptHost::try_ask); a session that cannot ask (no
// host, or a host that has nobody to ask) takes the empty answer, `yes`,
// so the first candidate is connected and nothing waits for input.
//
// Ported from Magic VLSI 8.3.694 irouter/irRoute.c (irRoute,
// irGetStartPoint, irGetDestRect, irSelLabelsFunc, irAllLabelsFunc,
// irSelectedTileFunc, LayerInTouchingContact, irChooseEndPtLayers),
// utils/touchtypes.c (TouchingTypes) and database/DBlabel2.c
// (DBSrLabelLoc), Copyright (C) 1985, 1987, 1990 Michael H. Arnold, Walter
// S. Scott and the Regents of the University of California (see
// THIRD_PARTY_NOTICES.md).
//
// Owner: IROUTE.

#include <algorithm>
#include <array>
#include <string>

#include "db/edit_util.hpp"
#include "hefesto/cell/hier.hpp"
#include "hefesto/cmd/prompt.hpp"
#include "hefesto/editor/edit_frame.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/view/window.hpp"
#include "route/iroute/route.hpp"
#include "route/maze/layout.hpp"

namespace hefesto::route::iroute_detail {

namespace {

enum class LabelResult : std::uint8_t { not_found, not_unique, found };

/// Magic's LabelSearchData.
struct LabelSearch {
  LabelResult result = LabelResult::not_found;
  db::Rect rect;
  tech::TileType type = tech::kSpace;
};

/// irSelLabelsFunc over the selected labels (root coordinates).
void search_selected_labels(const editor::EditorState& editor, std::string_view name, LabelSearch& s) {
  const db::CellDef* sel = editor.selection.def();
  if (sel == nullptr) {
    return;
  }
  for (const db::Label& label : sel->labels()) {
    if (label.text != name) {
      continue;
    }
    if (s.result == LabelResult::found) {
      s.result = LabelResult::not_unique;
      return;
    }
    s = LabelSearch{LabelResult::found, label.rect, label.type};
  }
}

/// DBSrLabelLoc with irAllLabelsFunc: the labels named `name` (a path of
/// use ids then the label text) in the route cell.
void search_all_labels(db::CellDef& root, std::string_view name, LabelSearch& s) {
  const db::CellDef* def = &root;
  db::Transform to_root = db::kIdentity;
  std::string_view leaf = name;
  if (const std::size_t slash = name.rfind('/'); slash != std::string_view::npos) {
    const std::optional<cell::InstanceRef> inst = cell::find_instance(root, name.substr(0, slash));
    if (!inst || inst->use == nullptr || inst->use->def == nullptr) {
      return;
    }
    def = inst->use->def;
    to_root = inst->to_root;
    leaf = name.substr(slash + 1);
  }
  for (const db::Label& label : def->labels()) {
    if (label.text != leaf) {
      continue;
    }
    const db::Rect rect = db::apply(to_root, label.rect);
    if (s.result == LabelResult::found) {
      if (rect == s.rect) {
        continue;
      }
      s.result = LabelResult::not_unique;
      return;
    }
    s = LabelSearch{LabelResult::found, rect, label.type};
  }
}

/// The label search of irGetStartPoint / irGetDestRect; nullopt after
/// "... label '%s' not found." (`role` is "Start" or "Destination").
std::optional<LabelSearch> find_label(Request& q, db::CellDef& root, std::string_view name, std::string_view role) {
  LabelSearch s;
  search_selected_labels(q.editor, name, s);
  if (s.result == LabelResult::not_found) {
    search_all_labels(root, name, s);
    if (s.result == LabelResult::not_found) {
      q.out.error(kRouteSetup, std::string{role} + " label '" + std::string{name} + "' not found.");
      return std::nullopt;
    }
  }
  if (s.result == LabelResult::not_unique) {
    q.out.error(kRouteSetup, "Warning: " + std::string{role} + " label '" + std::string{name} + "' not unique.");
  }
  return s;
}

/// TouchingTypes: the paint types of the route cell and its expanded uses
/// whose tiles contain `point` (TT_SUBCELL is left out: no route type is
/// a subcell, so irChooseEndPtLayers never tests it).
tech::TypeMask touching_types(const RouteFrame& f, db::Point point) {
  tech::TypeMask types = tech::TypeMask::all();
  for (const tech::TileType t : {tech::kSpace, tech::kCheckPaint, tech::kCheckSubcell, tech::kErrorP,
                                 tech::kErrorS, tech::kErrorPS}) {
    types.set(t, false);
  }
  const db::Rect area{point.x - 1, point.y - 1, point.x + 1, point.y + 1};
  tech::TypeMask found;
  maze::detail::search_tiles(f.view, area, types, false, [&](const maze::detail::LayoutTile& tile) {
    if (db::encloses(tile.root, point)) {
      found.set(tile.type);
    }
  });
  return found;
}

bool contains(const LayerList& list, std::size_t layer) {
  return std::find(list.begin(), list.end(), layer) != list.end();
}

/// MZPrintRLListNames / MZPrintRCListNames (`*iroute debug endpts`).
void print_names(Request& q, std::string_view heading, const std::vector<tech::TileType>& types) {
  std::string line = "----- " + std::string{heading} + ":\n\t";
  for (const tech::TileType t : types) {
    line += long_name(q.tech, t) + " ";
  }
  q.out.print(line + "\n");
}

void debug_layers(Request& q, std::string_view heading, const LayerList& list) {
  if (!q.session.iroute_debug.end_points) {
    return;
  }
  std::vector<tech::TileType> types;
  for (const std::size_t n : list) {
    types.push_back(q.style.layers[n].route.type);
  }
  print_names(q, heading, types);
}

/// The candidates at an endpoint (irChooseEndPtLayers' lists).
struct Candidates {
  LayerList active;
  std::vector<std::size_t> contacts;  // indices into MazeStyle::contacts
  LayerList contact_layers;
  LayerList layers;
};

/// activeLayers: the active layers of `arg` (or of the style), LIST_ADD order.
LayerList active_layers(const MazeStyle& style, const LayerList& arg) {
  LayerList all;
  if (arg.empty()) {
    for (std::size_t n = 0; n < style.layers.size(); ++n) {
      all.push_back(n);
    }
  }
  const LayerList& source = arg.empty() ? all : arg;
  LayerList active;
  for (const std::size_t n : source) {
    if (style.layers[n].route.active) {
      active.insert(active.begin(), n);
    }
  }
  return active;
}

/// LayerInTouchingContact.
bool in_touching_contact(const MazeStyle& style, std::size_t layer, const tech::TypeMask& touching) {
  return std::any_of(style.contacts.begin(), style.contacts.end(), [&](const RouteContact& c) {
    return touching.test(c.route.type) && (c.layer1 == layer || c.layer2 == layer);
  });
}

Candidates candidates_at(const MazeStyle& style, const LayerList& active, const tech::TypeMask& touching) {
  Candidates c;
  c.active = active;
  for (std::size_t n = 0; n < style.contacts.size(); ++n) {
    const RouteContact& rc = style.contacts[n];
    if (touching.test(rc.route.type) && contains(active, rc.layer1) && contains(active, rc.layer2)) {
      c.contacts.insert(c.contacts.begin(), n);
      c.contact_layers.insert(c.contact_layers.begin(), rc.layer1);
      c.contact_layers.insert(c.contact_layers.begin(), rc.layer2);
    }
  }
  for (const std::size_t n : active) {
    const bool present = touching.test(style.layers[n].route.type) || in_touching_contact(style, n, touching);
    if (present && !contains(c.contact_layers, n)) {
      c.layers.insert(c.layers.begin(), n);
    }
  }
  return c;
}

/// One "Connect to %s? [yes] " question: printed, then asked through the
/// prompt host; no host, or one that cannot ask, gives the empty answer.
bool ask_connect(Request& q, tech::TileType type) {
  const std::string name = long_name(q.tech, type);
  q.out.print("Connect to " + name + "? [yes] ");
  if (q.editor.prompt == nullptr) {
    return true;
  }
  static const std::array<std::string, 2> kAnswers = {"no", "yes"};
  const std::optional<std::size_t> answer = q.editor.prompt->try_ask("Connect to " + name + "?", kAnswers, 1);
  return !answer || *answer == 1;
}

/// The question loop of irChooseEndPtLayers; an empty list when nothing
/// was picked.
LayerList ask_candidates(Request& q, const Candidates& c, std::string_view end_name) {
  std::string line = "Multiple nodes present at " + std::string{end_name} + " point:";
  for (const std::size_t n : c.contacts) {
    line += "  " + long_name(q.tech, q.style.contacts[n].route.type);
  }
  for (const std::size_t n : c.layers) {
    line += "  " + long_name(q.tech, q.style.layers[n].route.type);
  }
  q.out.print(line + "\n");
  for (std::size_t i = 0; i < c.contacts.size(); ++i) {
    const RouteContact& rc = q.style.contacts[c.contacts[i]];
    const bool last = i + 1 == c.contacts.size() && c.layers.empty();
    if (last || ask_connect(q, rc.route.type)) {
      return LayerList{rc.layer2, rc.layer1};
    }
  }
  for (std::size_t i = 0; i < c.layers.size(); ++i) {
    const std::size_t n = c.layers[i];
    if (i + 1 == c.layers.size() || ask_connect(q, q.style.layers[n].route.type)) {
      return LayerList{n};
    }
  }
  return {};
}

void debug_candidates(Request& q, const Candidates& c) {
  if (!q.session.iroute_debug.end_points) {
    return;
  }
  std::vector<tech::TileType> contacts;
  for (const std::size_t n : c.contacts) {
    contacts.push_back(q.style.contacts[n].route.type);
  }
  print_names(q, "presentContacts", contacts);
  debug_layers(q, "presentContactLayers", c.contact_layers);
  debug_layers(q, "presentLayers", c.layers);
}

/// The first active route layer connecting to `type` (irRoute's `break`).
std::optional<tech::TileType> first_connecting_layer(const Request& q, tech::TileType type) {
  const tech::TypeMask& connects = q.tech.connects_to(type);
  for (const RouteLayer& layer : q.style.layers) {
    if (layer.route.active && connects.test(layer.route.type)) {
      return layer.route.type;
    }
  }
  return std::nullopt;
}

std::optional<StartPoint> cursor_start(Request& q, const RouteFrame& f) {
  const view::LayoutWindow* window =
      q.editor.command_point ? q.editor.windows.find(q.editor.command_point->window) : nullptr;
  if (window == nullptr) {
    q.out.error(kRouteSetup, "Can not use cursor as start:  cursor not in layout window.");
    return std::nullopt;
  }
  if (window->root() != f.root) {
    q.out.error(kRouteSetup, "Can not use cursor as start:cursor not in routecell.");
    return std::nullopt;
  }
  return StartPoint{q.editor.command_point->point, tech::kSpace};
}

std::optional<DestRect> box_dest(Request& q, const RouteFrame& f) {
  const db::CellDef* box_def = db::edit::box_root(q.editor);
  if (box_def == nullptr || !q.editor.box) {
    q.out.error(kRouteSetup, "Can not use box for dest:  No Box.");
    return std::nullopt;
  }
  if (box_def != f.root) {
    q.out.error(kRouteSetup, "Can not use box for dest:  box not in route cell.");
    return std::nullopt;
  }
  return DestRect{*q.editor.box, tech::kSpace};
}

}  // namespace

std::optional<RouteFrame> route_frame(Request& q) {
  const view::LayoutWindow* window = nullptr;
  if (q.session.wizard_window) {
    window = q.editor.windows.find(*q.session.wizard_window);
    if (window == nullptr) {
      q.out.error(kRouteSetup, "Couldn't find route window (" + std::to_string(*q.session.wizard_window) +
                                   "),using command window as reference.");
    }
  }
  if (window == nullptr) {
    const std::optional<int> id = command_window(q.editor);
    window = id ? q.editor.windows.find(*id) : nullptr;
  }
  if (window == nullptr || window->root() == nullptr) {
    q.out.error(kRouteSetup, "Point to a layout window first.");
    return std::nullopt;
  }
  if (q.editor.edit_cell == nullptr || db::edit::edit_root(q.editor) != window->root()) {
    q.out.error(kRouteSetup, "Nothing being edited in route window.");
    return std::nullopt;
  }
  RouteFrame f;
  f.window = window;
  f.root = window->root();
  f.view.root = f.root;
  f.view.technology = &q.tech;
  f.view.reference_area = window->mapping().surface;
  f.view.expanded = [window](const db::CellUse& use) { return window->is_expanded(use); };
  return f;
}

std::optional<StartPoint> start_point(Request& q, const RouteOptions& o, const RouteFrame& f) {
  switch (o.start) {
    case StartKind::point:
      return StartPoint{editor::to_root(q.editor, o.start_point), tech::kSpace};
    case StartKind::cursor:
      return cursor_start(q, f);
    case StartKind::label:
      break;
  }
  const std::optional<LabelSearch> s = find_label(q, *f.root, o.start_label, "Start");
  if (!s) {
    return std::nullopt;
  }
  return StartPoint{db::Point{s->rect.x0, s->rect.y0}, s->type};
}

std::optional<DestRect> dest_rect(Request& q, const RouteOptions& o, const RouteFrame& f) {
  switch (o.dest) {
    case DestKind::rect:
      return DestRect{editor::to_root(q.editor, o.dest_rect), tech::kSpace};
    case DestKind::box:
      return box_dest(q, f);
    case DestKind::label:
    case DestKind::selection:
      break;
  }
  const std::optional<LabelSearch> s = find_label(q, *f.root, o.dest_label, "Destination");
  if (!s) {
    return std::nullopt;
  }
  return DestRect{s->rect, s->type};
}

std::vector<maze::DestArea> selection_dests(Request& q, const LayerList& dest_layers) {
  std::vector<maze::DestArea> out;
  const db::CellDef* sel = q.editor.selection.def();
  LayerList layers = dest_layers;
  if (layers.empty()) {
    for (std::size_t n = 0; n < q.style.layers.size(); ++n) {
      layers.push_back(n);
    }
  }
  for (const std::size_t n : layers) {
    const RouteType& route = q.style.layers[n].route;
    if (!route.active || sel == nullptr) {
      continue;
    }
    const tech::TypeMask& types = q.tech.connects_to(route.type);
    for (std::size_t p = tech::kPlaneMHint; p < sel->plane_count(); ++p) {
      sel->plane(static_cast<tech::PlaneId>(p)).enumerate(db::whole_plane(), types, [&](const db::TileView& v) {
        out.push_back(maze::DestArea{v.area, route.type});
        return true;
      });
    }
  }
  return out;
}

std::vector<maze::DestArea> rect_dests(Request& q, const DestRect& d, const LayerList& dest_layers) {
  std::vector<maze::DestArea> out;
  if (d.label_type != tech::kSpace) {
    if (const std::optional<tech::TileType> layer = first_connecting_layer(q, d.label_type)) {
      out.push_back(maze::DestArea{d.rect, *layer});
    }
    return out;
  }
  if (dest_layers.empty()) {
    for (const RouteLayer& layer : q.style.layers) {
      if (layer.route.active) {
        out.push_back(maze::DestArea{d.rect, layer.route.type});
      }
    }
    return out;
  }
  for (const std::size_t n : dest_layers) {
    if (q.style.layers[n].route.active) {
      out.push_back(maze::DestArea{d.rect, q.style.layers[n].route.type});
    }
  }
  return out;
}

LayerList choose_endpoint_layers(Request& q, const RouteFrame& f, db::Point point, const LayerList& arg_layers) {
  debug_layers(q, "argLayers", arg_layers);
  const LayerList active = active_layers(q.style, arg_layers);
  debug_layers(q, "activeLayers", active);
  const Candidates c = candidates_at(q.style, active, touching_types(f, point));
  debug_candidates(q, c);
  if (c.layers.empty() && c.contacts.empty()) {
    return active;
  }
  if (c.layers.size() == 1 && c.contacts.empty()) {
    return LayerList{c.layers.front()};  // not a vector copy: GCC 14 -O2 reports a bogus -Warray-bounds on it
  }
  if (c.layers.empty() && c.contacts.size() == 1) {
    const RouteContact& rc = q.style.contacts[c.contacts.front()];
    return LayerList{rc.layer2, rc.layer1};
  }
  return ask_candidates(q, c, "start");
}

std::vector<maze::StartTerm> start_terms(Request& q, const RouteFrame& f, const StartPoint& s,
                                         const LayerList& start_layers) {
  std::vector<maze::StartTerm> out;
  if (s.label_type != tech::kSpace) {
    if (const std::optional<tech::TileType> layer = first_connecting_layer(q, s.label_type)) {
      out.push_back(maze::StartTerm{s.point, *layer});
    }
    return out;
  }
  const LayerList layers = choose_endpoint_layers(q, f, s.point, start_layers);
  debug_layers(q, "startLayers", layers);
  for (const std::size_t n : layers) {
    out.push_back(maze::StartTerm{s.point, q.style.layers[n].route.type});
  }
  return out;
}

}  // namespace hefesto::route::iroute_detail
