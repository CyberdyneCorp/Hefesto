// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The report tree and JSON schema 1 (openspec/changes/m10-diff-collab
// design D6, Q-COLLAB-7): keys in a fixed order, two-space indentation, LF,
// no trailing spaces; arrays of scalars on one line. The printer is our own
// so that the bytes never depend on a library's formatting.
//
// Owner: DIFF.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/collab/report/report.hpp"

namespace hefesto::collab {

namespace {

Node object() {
  Node n;
  n.kind = Node::Kind::object;
  return n;
}

Node array() {
  Node n;
  n.kind = Node::Kind::array;
  return n;
}

Node string(std::string s) {
  Node n;
  n.kind = Node::Kind::string;
  n.text = std::move(s);
  return n;
}

Node number(std::string text) {
  Node n;
  n.kind = Node::Kind::number;
  n.text = std::move(text);
  return n;
}

Node number(std::int64_t v) {
  return number(std::to_string(v));
}

Node boolean(bool v) {
  Node n;
  n.kind = Node::Kind::boolean;
  n.text = v ? "true" : "false";
  return n;
}

void put(Node& o, std::string key, Node value) {
  o.fields.push_back(NodeField{std::move(key), std::move(value)});
}

template <std::size_t N>
Node numbers(const std::array<std::int64_t, N>& values) {
  Node n = array();
  for (const std::int64_t v : values) {
    n.items.push_back(number(v));
  }
  return n;
}

Node box_node(const Box& b) {
  return numbers(std::array<std::int64_t, 4>{b.l, b.b, b.r, b.t});
}

Node tri_node(const Tri& t) {
  Node n = box_node(t.box);
  n.items.push_back(string(std::string{corner_name(t.corner)}));
  return n;
}

Node shapes(const std::vector<Box>& boxes, const std::vector<Tri>& tris) {
  Node n = array();
  for (const Box& b : boxes) {
    n.items.push_back(box_node(b));
  }
  for (const Tri& t : tris) {
    n.items.push_back(tri_node(t));
  }
  return n;
}

Node paint_node(const PaintDiff& p) {
  Node n = object();
  put(n, "type", string(p.type));
  put(n, "added", shapes(p.added, p.added_tris));
  put(n, "removed", shapes(p.removed, p.removed_tris));
  put(n, "addedArea", number(half_text(p.added_area2)));
  put(n, "removedArea", number(half_text(p.removed_area2)));
  return n;
}

std::string_view instance_change_name(InstanceChange c) {
  switch (c) {
    case InstanceChange::added:
      return "added";
    case InstanceChange::removed:
      return "removed";
    case InstanceChange::moved:
      return "moved";
    case InstanceChange::transformed:
      return "transformed";
    case InstanceChange::array:
      return "array";
    case InstanceChange::renamed:
      return "renamed";
  }
  return "added";
}

std::string_view record_change_name(RecordChange c) {
  switch (c) {
    case RecordChange::added:
      return "added";
    case RecordChange::removed:
      return "removed";
    case RecordChange::changed:
      return "changed";
  }
  return "added";
}

Node instance_state(const std::optional<InstanceState>& s) {
  if (!s) {
    return Node{};
  }
  Node n = object();
  put(n, "id", string(s->id));
  put(n, "child", string(s->child));
  put(n, "transform", numbers(s->transform));
  put(n, "array", s->has_array ? numbers(s->array) : Node{});
  return n;
}

Node instance_node(const InstanceDiff& d) {
  Node n = object();
  put(n, "id", string(d.id));
  put(n, "change", string(std::string{instance_change_name(d.change)}));
  put(n, "from", instance_state(d.from));
  put(n, "to", instance_state(d.to));
  return n;
}

Node label_state(const std::optional<LabelRec>& l) {
  if (!l) {
    return Node{};
  }
  Node n = object();
  put(n, "type", string(l->type));
  put(n, "rect", numbers(l->rect));
  put(n, "position", number(l->position));
  put(n, "sticky", boolean(l->sticky));
  put(n, "font", string(l->font));
  put(n, "size", number(l->size));
  put(n, "rotation", number(l->rotation));
  put(n, "offset", numbers(std::array<std::int64_t, 2>{l->offset_x, l->offset_y}));
  put(n, "port", l->is_port ? number(l->port_index) : Node{});
  put(n, "portAttrs", string(l->port_attrs));
  return n;
}

Node label_node(const LabelDiff& d) {
  Node n = object();
  put(n, "change", string(std::string{record_change_name(d.change)}));
  put(n, "text", string(d.from ? d.from->text : d.to->text));
  put(n, "from", label_state(d.from));
  put(n, "to", label_state(d.to));
  return n;
}

Node optional_string(const std::optional<std::string>& s) {
  return s ? string(*s) : Node{};
}

Node named_node(const NamedDiff& d) {
  Node n = object();
  put(n, "name", string(d.name));
  put(n, "change", string(std::string{record_change_name(d.change)}));
  put(n, "from", optional_string(d.from));
  put(n, "to", optional_string(d.to));
  return n;
}

Node metadata_node(const MetadataDiff& d) {
  Node n = object();
  put(n, "item", string(d.item));
  put(n, "from", string(d.from));
  put(n, "to", string(d.to));
  return n;
}

Node region_node(const RegionDiff& r) {
  Node n = object();
  put(n, "box", box_node(r.box));
  put(n, "paint", number(static_cast<std::int64_t>(r.paint)));
  put(n, "instances", number(static_cast<std::int64_t>(r.instances)));
  return n;
}

std::string_view status_name(CellStatus s) {
  switch (s) {
    case CellStatus::same:
      return "same";
    case CellStatus::changed:
      return "changed";
    case CellStatus::added:
      return "added";
    case CellStatus::removed:
      return "removed";
  }
  return "same";
}

template <typename T, typename F>
Node list(const std::vector<T>& items, F make) {
  Node n = array();
  for (const T& item : items) {
    n.items.push_back(make(item));
  }
  return n;
}

Node cell_node(const CellReport& c, bool metadata) {
  Node n = object();
  put(n, "name", string(c.name));
  put(n, "status", string(std::string{status_name(c.status)}));
  put(n, "paint", list(c.paint, paint_node));
  put(n, "instances", list(c.instances, instance_node));
  put(n, "labels", list(c.labels, label_node));
  put(n, "properties", list(c.properties, named_node));
  put(n, "elements", list(c.elements, named_node));
  if (metadata) {
    put(n, "metadata", list(c.metadata, metadata_node));
  }
  put(n, "regions", list(c.regions, region_node));
  return n;
}

void quote(std::string_view s, std::string& out) {
  out += '"';
  for (const char c : s) {
    const auto u = static_cast<unsigned char>(c);
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (c == '\t') {
      out += "\\t";
    } else if (u < 0x20) {
      char buf[8];
      std::snprintf(buf, sizeof buf, "\\u%04x", u);
      out += buf;
    } else {
      out += c;
    }
  }
  out += '"';
}

bool scalar(const Node& n) {
  return n.kind != Node::Kind::object && n.kind != Node::Kind::array;
}

void print(const Node& n, std::size_t indent, std::string& out);

void print_object(const Node& n, std::size_t indent, std::string& out) {
  if (n.fields.empty()) {
    out += "{}";
    return;
  }
  out += "{\n";
  for (std::size_t i = 0; i < n.fields.size(); ++i) {
    out.append(indent + 2, ' ');
    quote(n.fields[i].key, out);
    out += ": ";
    print(n.fields[i].value, indent + 2, out);
    out += i + 1 < n.fields.size() ? ",\n" : "\n";
  }
  out.append(indent, ' ');
  out += '}';
}

void print_array(const Node& n, std::size_t indent, std::string& out) {
  if (n.items.empty()) {
    out += "[]";
    return;
  }
  if (std::all_of(n.items.begin(), n.items.end(), scalar)) {
    out += '[';
    for (std::size_t i = 0; i < n.items.size(); ++i) {
      out += i > 0 ? ", " : "";
      print(n.items[i], indent, out);
    }
    out += ']';
    return;
  }
  out += "[\n";
  for (std::size_t i = 0; i < n.items.size(); ++i) {
    out.append(indent + 2, ' ');
    print(n.items[i], indent + 2, out);
    out += i + 1 < n.items.size() ? ",\n" : "\n";
  }
  out.append(indent, ' ');
  out += ']';
}

void print(const Node& n, std::size_t indent, std::string& out) {
  switch (n.kind) {
    case Node::Kind::object:
      print_object(n, indent, out);
      return;
    case Node::Kind::array:
      print_array(n, indent, out);
      return;
    case Node::Kind::string:
      quote(n.text, out);
      return;
    case Node::Kind::number:
    case Node::Kind::boolean:
      out += n.text;
      return;
    case Node::Kind::null:
      out += "null";
      return;
  }
}

}  // namespace

Node to_node(const Report& report) {
  Node n = object();
  put(n, "schema", number(1));
  put(n, "scope", string(std::string{scope_name(report.scope)}));
  put(n, "scale", numbers(std::array<std::int64_t, 2>{report.scale.num, report.scale.den}));
  put(n, "a", string(report.a));
  put(n, "b", string(report.b));
  put(n, "truncated", boolean(report.truncated));
  Node cells = array();
  for (const CellReport& c : report.cells) {
    cells.items.push_back(cell_node(c, report.metadata));
  }
  put(n, "cells", std::move(cells));
  return n;
}

std::string to_json(const Report& report) {
  std::string out;
  print(to_node(report), 0, out);
  out += '\n';
  return out;
}

std::string half_text(std::int64_t twice) {
  const std::string whole = std::to_string(twice / 2);
  return twice % 2 == 0 ? whole : whole + ".5";
}

}  // namespace hefesto::collab
