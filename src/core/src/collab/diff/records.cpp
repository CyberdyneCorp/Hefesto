// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Keyed comparisons of labels and ports (Q-COLLAB-5), properties and
// elements, and the metadata category (Q-COLLAB-6)
// (openspec/changes/m10-diff-collab design D6).
//
// Owner: DIFF.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "diff_detail.hpp"

namespace hefesto::collab::diff_detail {

namespace {

// Ports are keyed by (text, port index), other labels by (text, type,
// rectangle). The flag keeps the two kinds apart.
using LabelKey = std::tuple<bool, std::string, int, std::string, std::array<std::int64_t, 4>>;

LabelKey key_of(const LabelRec& l) {
  if (l.is_port) {
    return {true, l.text, l.port_index, std::string{}, std::array<std::int64_t, 4>{}};
  }
  return {false, l.text, 0, l.type, l.rect};
}

// Everything that is not part of the key.
bool same_attributes(const LabelRec& x, const LabelRec& y) {
  return std::tie(x.type, x.rect, x.position, x.sticky, x.font, x.size, x.rotation, x.offset_x, x.offset_y,
                  x.port_attrs) == std::tie(y.type, y.rect, y.position, y.sticky, y.font, y.size, y.rotation,
                                            y.offset_x, y.offset_y, y.port_attrs);
}

std::map<LabelKey, std::vector<const LabelRec*>> group(const std::vector<LabelRec>& labels) {
  std::map<LabelKey, std::vector<const LabelRec*>> out;
  for (const LabelRec& l : labels) {
    out[key_of(l)].push_back(&l);
  }
  return out;
}

// The k-th label of a key on one side matches the k-th on the other.
void match_key(const std::vector<const LabelRec*>& a, const std::vector<const LabelRec*>& b,
               std::vector<LabelDiff>& out) {
  const std::size_t n = std::max(a.size(), b.size());
  for (std::size_t k = 0; k < n; ++k) {
    if (k >= b.size()) {
      out.push_back(LabelDiff{RecordChange::removed, *a[k], std::nullopt});
    } else if (k >= a.size()) {
      out.push_back(LabelDiff{RecordChange::added, std::nullopt, *b[k]});
    } else if (!same_attributes(*a[k], *b[k])) {
      out.push_back(LabelDiff{RecordChange::changed, *a[k], *b[k]});
    }
  }
}

std::string property_text(const PropertyRec& p) {
  if (!p.scaled) {
    return p.type + " " + p.value;
  }
  std::string out = p.type;
  for (const std::int64_t v : p.numbers) {
    out += " " + std::to_string(v);
  }
  return out;
}

std::string element_text(const ElementRec& e) {
  std::string out = e.kind + " " + e.styles;
  for (const std::int64_t v : e.coords) {
    out += " " + std::to_string(v);
  }
  return e.rest.empty() ? out : out + " " + e.rest;
}

template <typename Map, typename Text>
std::vector<NamedDiff> diff_named(const Map& a, const Map& b, Text text) {
  std::vector<NamedDiff> out;
  for (const auto& [name, rec] : a) {
    const auto it = b.find(name);
    if (it == b.end()) {
      out.push_back(NamedDiff{name, RecordChange::removed, text(rec), std::nullopt});
    } else if (text(rec) != text(it->second)) {
      out.push_back(NamedDiff{name, RecordChange::changed, text(rec), text(it->second)});
    }
  }
  for (const auto& [name, rec] : b) {
    if (!a.contains(name)) {
      out.push_back(NamedDiff{name, RecordChange::added, std::nullopt, text(rec)});
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const NamedDiff& x, const NamedDiff& y) { return x.name < y.name; });
  return out;
}

std::string box_text(const Box& b) {
  return std::to_string(b.l) + " " + std::to_string(b.b) + " " + std::to_string(b.r) + " " + std::to_string(b.t);
}

std::string grid_text(const Snapshot& s) {
  return s.has_magscale ? std::to_string(s.grid.num) + " " + std::to_string(s.grid.den) : std::string{"none"};
}

void add_if(std::vector<MetadataDiff>& out, std::string item, const std::string& from, const std::string& to) {
  if (from != to) {
    out.push_back(MetadataDiff{std::move(item), from, to});
  }
}

void use_metadata(const UseRec& a, const UseRec& b, std::vector<MetadataDiff>& out) {
  const std::string item = "use " + a.id + " ";
  add_if(out, item + "timestamp", std::to_string(a.timestamp), std::to_string(b.timestamp));
  add_if(out, item + "box", box_text(a.box), box_text(b.box));
  add_if(out, item + "path", a.path, b.path);
  add_if(out, item + "locked", a.locked ? "yes" : "no", b.locked ? "yes" : "no");
}

}  // namespace

std::vector<LabelDiff> diff_labels(const std::vector<LabelRec>& a, const std::vector<LabelRec>& b) {
  const auto ga = group(a);
  const auto gb = group(b);
  static const std::vector<const LabelRec*> kNone;
  std::vector<LabelDiff> out;
  for (const auto& [key, list] : ga) {
    const auto it = gb.find(key);
    match_key(list, it == gb.end() ? kNone : it->second, out);
  }
  for (const auto& [key, list] : gb) {
    if (!ga.contains(key)) {
      match_key(kNone, list, out);
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const LabelDiff& x, const LabelDiff& y) {
    return key_of(x.from ? *x.from : *x.to) < key_of(y.from ? *y.from : *y.to);
  });
  return out;
}

std::vector<NamedDiff> diff_properties(const Snapshot& a, const Snapshot& b) {
  return diff_named(a.properties, b.properties, property_text);
}

std::vector<NamedDiff> diff_elements(const Snapshot& a, const Snapshot& b) {
  return diff_named(a.elements, b.elements, element_text);
}

std::vector<MetadataDiff> diff_metadata(const Snapshot& a, const Snapshot& b) {
  std::vector<MetadataDiff> out;
  add_if(out, "timestamp", std::to_string(a.timestamp), std::to_string(b.timestamp));
  add_if(out, "magscale", grid_text(a), grid_text(b));
  std::map<std::string, const UseRec*, std::less<>> ma;
  std::map<std::string, const UseRec*, std::less<>> mb;
  for (const UseRec& use : a.uses) {
    ma.emplace(use.id, &use);
  }
  for (const UseRec& use : b.uses) {
    mb.emplace(use.id, &use);
  }
  for (const auto& [id, use] : ma) {
    const auto it = mb.find(id);
    if (it != mb.end() && it->second->child == use->child) {
      use_metadata(*use, *it->second, out);
    }
  }
  for (const InstanceDiff& d : diff_instances(a.uses, b.uses)) {
    if (d.change == InstanceChange::renamed) {
      use_metadata(*ma.at(d.from->id), *mb.at(d.to->id), out);
    }
  }
  diff_checkpaint(a.paint, b.paint, out);
  return out;
}

}  // namespace hefesto::collab::diff_detail
