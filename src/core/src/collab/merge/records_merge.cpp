// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The keyed-record merge (capability hefesto-collaboration-and-diff
// "Git-friendly workflow", merge helper, keyed records and metadata;
// Q-COLLAB-4, -5, -11; openspec/changes/m10-diff-collab design D7 step 4).
// Each key takes: theirs when ours did not change it, ours when theirs did
// not or both made the same change, and ours with a conflict otherwise. A
// removed record is a change, so one side removing a key the other changed
// conflicts. Keys are the diff's: instances by id, ports by (text, index),
// other labels by (text, type, rectangle), each with multiplicity (the k-th
// record of a key matches the k-th), properties and elements by name.
//
// Metadata never conflicts (Q-COLLAB-11): the cell timestamp is the larger
// of ours and theirs; a use block takes the timestamp and box of the side
// with the larger child timestamp, and its path from the side that changed
// it (ours when both did).
//
// Owner: MERGE.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "../diff/diff_detail.hpp"
#include "merge_detail.hpp"

namespace hefesto::collab::merge_detail {

namespace {

template <typename V>
struct Slot {
  const V* base = nullptr;
  const V* ours = nullptr;
  const V* theirs = nullptr;
};

template <typename V, typename Eq>
bool same(const V* a, const V* b, const Eq& eq) {
  return a == nullptr || b == nullptr ? a == b : eq(*a, *b);
}

/// The value a key takes; `conflict` is set when both sides changed it
/// differently (the value is then ours).
template <typename V, typename Eq>
const V* pick(const Slot<V>& s, const Eq& eq, bool& conflict) {
  conflict = false;
  if (same(s.ours, s.base, eq)) {
    return s.theirs;
  }
  if (same(s.theirs, s.base, eq) || same(s.ours, s.theirs, eq)) {
    return s.ours;
  }
  conflict = true;
  return s.ours;
}

/// Records of one side keyed with multiplicity, in file order.
template <typename V>
struct Keyed {
  std::vector<std::string> order;
  std::map<std::string, const V*> by_key;
};

template <typename V, typename KeyOf>
Keyed<V> keyed(const std::vector<V>& records, const KeyOf& key_of) {
  Keyed<V> out;
  std::map<std::string, std::size_t> seen;
  for (const V& r : records) {
    const std::string base_key = key_of(r);
    const std::size_t k = seen[base_key]++;
    std::string key = k == 0 ? base_key : base_key + " #" + std::to_string(k + 1);
    out.by_key.emplace(key, &r);
    out.order.push_back(std::move(key));
  }
  return out;
}

template <typename V>
const V* find(const Keyed<V>& side, const std::string& key) {
  const auto it = side.by_key.find(key);
  return it == side.by_key.end() ? nullptr : it->second;
}

/// The result's record order: ours' order (theirs' when ours kept the
/// base's), then the other side's new keys in their order.
template <typename V>
std::vector<std::string> result_order(const Keyed<V>& base, const Keyed<V>& ours, const Keyed<V>& theirs) {
  const bool ours_unchanged = ours.order == base.order;
  const Keyed<V>& first = ours_unchanged ? theirs : ours;
  const Keyed<V>& second = ours_unchanged ? ours : theirs;
  std::vector<std::string> out = first.order;
  const std::set<std::string> listed(out.begin(), out.end());
  for (const std::string& key : second.order) {
    if (!listed.contains(key)) {
      out.push_back(key);
    }
  }
  return out;
}

template <typename V>
ConflictSide record_side(const V* v, const std::function<std::string(const V&)>& text) {
  return ConflictSide{v == nullptr ? std::nullopt : std::optional<std::string>{text(*v)}, {}};
}

// ---- instances ----

std::string instance_key(const UseRec& u) {
  return u.id;
}

bool same_instance(const UseRec& a, const UseRec& b) {
  return std::tie(a.child, a.transform, a.has_array, a.array, a.locked) ==
         std::tie(b.child, b.transform, b.has_array, b.array, b.locked);
}

// Q-COLLAB-11 on the record a key takes.
UseRec with_metadata(UseRec use, const Slot<UseRec>& s) {
  if (s.ours == nullptr || s.theirs == nullptr) {
    return use;
  }
  const UseRec& newer = s.theirs->timestamp > s.ours->timestamp ? *s.theirs : *s.ours;
  use.timestamp = newer.timestamp;
  use.box = newer.box;
  const bool ours_moved_path = s.base == nullptr || s.ours->path != s.base->path;
  use.path = ours_moved_path ? s.ours->path : s.theirs->path;
  return use;
}

std::optional<Box> instance_box(const Slot<UseRec>& s) {
  const UseRec* u = s.ours != nullptr ? s.ours : (s.theirs != nullptr ? s.theirs : s.base);
  return u == nullptr ? std::nullopt : std::optional<Box>{diff_detail::placed_box(*u)};
}

void merge_instances(const Sides& sides, Snapshot& result, std::vector<Conflict>& conflicts) {
  const auto b = keyed(sides.base.uses, instance_key);
  const auto o = keyed(sides.ours.uses, instance_key);
  const auto t = keyed(sides.theirs.uses, instance_key);
  const std::function<std::string(const UseRec&)> text = use_text;
  for (const std::string& key : result_order(b, o, t)) {
    const Slot<UseRec> s{find(b, key), find(o, key), find(t, key)};
    bool conflict = false;
    const UseRec* v = pick(s, same_instance, conflict);
    if (conflict) {
      conflicts.push_back(Conflict{"instance", key, instance_box(s), record_side(s.ours, text),
                                   record_side(s.theirs, text), record_side(s.base, text)});
    }
    if (v != nullptr) {
      result.uses.push_back(with_metadata(*v, s));
    }
  }
}

// ---- labels and ports ----

std::string label_key(const LabelRec& l) {
  if (l.is_port) {
    return l.text + " " + std::to_string(l.port_index);
  }
  return l.text + " " + l.type + " " + std::to_string(l.rect[0]) + " " + std::to_string(l.rect[1]) + " " +
         std::to_string(l.rect[2]) + " " + std::to_string(l.rect[3]);
}

bool same_label(const LabelRec& x, const LabelRec& y) {
  return std::tie(x.text, x.type, x.rect, x.position, x.sticky, x.font, x.size, x.rotation, x.offset_x, x.offset_y,
                  x.is_port, x.port_index, x.port_attrs) ==
         std::tie(y.text, y.type, y.rect, y.position, y.sticky, y.font, y.size, y.rotation, y.offset_x, y.offset_y,
                  y.is_port, y.port_index, y.port_attrs);
}

std::optional<Box> label_box(const Slot<LabelRec>& s) {
  const LabelRec* l = s.ours != nullptr ? s.ours : (s.theirs != nullptr ? s.theirs : s.base);
  return l == nullptr ? std::nullopt : std::optional<Box>{Box{l->rect[0], l->rect[1], l->rect[2], l->rect[3]}};
}

// Ports and labels are keyed apart, as in the diff.
std::string typed_label_key(const LabelRec& l) {
  return (l.is_port ? "port " : "label ") + label_key(l);
}

void merge_labels(const Sides& sides, Snapshot& result, std::vector<Conflict>& conflicts) {
  const auto b = keyed(sides.base.labels, typed_label_key);
  const auto o = keyed(sides.ours.labels, typed_label_key);
  const auto t = keyed(sides.theirs.labels, typed_label_key);
  const std::function<std::string(const LabelRec&)> text = label_text;
  for (const std::string& key : result_order(b, o, t)) {
    const Slot<LabelRec> s{find(b, key), find(o, key), find(t, key)};
    bool conflict = false;
    const LabelRec* v = pick(s, same_label, conflict);
    if (conflict) {
      const bool port = key.starts_with("port ");
      conflicts.push_back(Conflict{port ? "port" : "label", key.substr(port ? 5 : 6), label_box(s),
                                   record_side(s.ours, text), record_side(s.theirs, text),
                                   record_side(s.base, text)});
    }
    if (v != nullptr) {
      result.labels.push_back(*v);
    }
  }
}

// ---- properties and elements ----

bool same_property(const PropertyRec& a, const PropertyRec& b) {
  return std::tie(a.type, a.value, a.scaled, a.numbers) == std::tie(b.type, b.value, b.scaled, b.numbers);
}

bool same_element(const ElementRec& a, const ElementRec& b) {
  return std::tie(a.kind, a.styles, a.coords, a.rest) == std::tie(b.kind, b.styles, b.coords, b.rest);
}

template <typename V>
const V* lookup(const std::map<std::string, V, std::less<>>& m, const std::string& key) {
  const auto it = m.find(key);
  return it == m.end() ? nullptr : &it->second;
}

template <typename V, typename Eq>
void merge_named(const std::string& kind, const std::map<std::string, V, std::less<>>* maps[3], const Eq& eq,
                 const std::function<std::string(const std::string&, const V&)>& text,
                 std::map<std::string, V, std::less<>>& out, std::vector<Conflict>& conflicts) {
  std::set<std::string> names;
  for (int i = 0; i < 3; ++i) {
    for (const auto& [name, v] : *maps[i]) {
      names.insert(name);
    }
  }
  for (const std::string& name : names) {
    const Slot<V> s{lookup(*maps[0], name), lookup(*maps[1], name), lookup(*maps[2], name)};
    bool conflict = false;
    const V* v = pick(s, eq, conflict);
    if (conflict) {
      const std::function<std::string(const V&)> one = [&](const V& r) { return text(name, r); };
      conflicts.push_back(Conflict{kind, name, std::nullopt, record_side(s.ours, one), record_side(s.theirs, one),
                                   record_side(s.base, one)});
    }
    if (v != nullptr) {
      out.emplace(name, *v);
    }
  }
}

}  // namespace

void merge_records(const Sides& sides, Snapshot& result, std::vector<Conflict>& conflicts) {
  merge_instances(sides, result, conflicts);
  merge_labels(sides, result, conflicts);
  const std::map<std::string, PropertyRec, std::less<>>* properties[3] = {
      &sides.base.properties, &sides.ours.properties, &sides.theirs.properties};
  merge_named<PropertyRec>("property", properties, same_property, property_text, result.properties, conflicts);
  const std::map<std::string, ElementRec, std::less<>>* elements[3] = {&sides.base.elements, &sides.ours.elements,
                                                                       &sides.theirs.elements};
  merge_named<ElementRec>("element", elements, same_element, element_text, result.elements, conflicts);
  result.timestamp = std::max(sides.ours.timestamp, sides.theirs.timestamp);
}

}  // namespace hefesto::collab::merge_detail
