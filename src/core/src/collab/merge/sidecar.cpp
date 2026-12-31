// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The conflict sidecar, schema 1 (openspec/changes/m10-diff-collab design
// D7 step 6; the format is described in sidecar.hpp).
//
// Owner: MERGE.

#include "hefesto/collab/merge/sidecar.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/collab/codes.hpp"

namespace hefesto::collab {

namespace {

using Json = nlohmann::ordered_json;

// Schema 1 nests six levels deep (root, conflicts, conflict, side, type,
// rectangle); deeper text is not a sidecar and is never parsed.
constexpr std::size_t kSchemaDepth = 6;

constexpr std::array<std::string_view, 8> kKinds = {"paint",   "instance",   "label",     "port",
                                                     "property", "element", "technology", "no-technology"};

Json box_json(const Box& b) {
  return Json::array({b.l, b.b, b.r, b.t});
}

Json side_json(const Conflict& c, const ConflictSide& side) {
  if (c.kind == "paint") {
    Json out = Json::object();
    for (const auto& [type, boxes] : side.paint) {
      Json list = Json::array();
      for (const Box& b : boxes) {
        list.push_back(box_json(b));
      }
      out[type] = std::move(list);
    }
    for (const auto& [type, tris] : side.tris) {
      Json& list = out[type];
      for (const Tri& t : tris) {
        Json item = box_json(t.box);
        item.push_back(std::string{corner_name(t.corner)});
        list.push_back(std::move(item));
      }
    }
    return out;
  }
  return side.record ? Json(*side.record) : Json(nullptr);
}

Json conflict_json(const Conflict& c) {
  Json out = Json::object();
  out["kind"] = c.kind;
  if (c.kind == "paint") {
    out["plane"] = c.where;
  } else if (!c.where.empty()) {
    out["key"] = c.where;
  }
  if (c.box) {
    out["box"] = box_json(*c.box);
  }
  out["ours"] = side_json(c, c.ours);
  out["theirs"] = side_json(c, c.theirs);
  out["base"] = side_json(c, c.base);
  return out;
}

// True when `text` nests arrays and objects deeper than `limit` (strings
// skipped).
bool too_deep(std::string_view text, std::size_t limit) {
  std::size_t depth = 0;
  bool in_string = false;
  bool escaped = false;
  for (const char ch : text) {
    if (in_string) {
      if (escaped) {
        escaped = false;
      } else if (ch == '\\') {
        escaped = true;
      } else {
        in_string = ch != '"';
      }
      continue;
    }
    in_string = ch == '"';
    if (ch == '[' || ch == '{') {
      if (++depth > limit) {
        return true;
      }
    } else if ((ch == ']' || ch == '}') && depth > 0) {
      --depth;
    }
  }
  return false;
}

/// Reads schema-1 values; the first problem wins.
class Reader {
 public:
  [[nodiscard]] const std::optional<std::string>& error() const noexcept { return error_; }

  void fail(std::string what) {
    if (!error_) {
      error_ = std::move(what);
    }
  }

  std::int64_t integer(const Json& v, const char* what) {
    if (!v.is_number_integer()) {
      fail(std::string{what} + " is not an integer");
      return 0;
    }
    return v.get<std::int64_t>();
  }

  Box box(const Json& v) {
    if (!v.is_array() || v.size() != 4) {
      fail("a box is not four integers");
      return {};
    }
    return Box{integer(v[0], "a box"), integer(v[1], "a box"), integer(v[2], "a box"), integer(v[3], "a box")};
  }

  // `[l, b, r, t, "<corner>"]`.
  Tri triangle(const Json& v) {
    Tri tri;
    tri.box = Box{integer(v[0], "a triangle"), integer(v[1], "a triangle"), integer(v[2], "a triangle"),
                  integer(v[3], "a triangle")};
    for (const Corner corner : {Corner::nw, Corner::sw, Corner::se, Corner::ne}) {
      if (v[4].is_string() && v[4].get<std::string>() == corner_name(corner)) {
        tri.corner = corner;
        return tri;
      }
    }
    fail("a triangle has no corner");
    return tri;
  }

  ConflictSide paint_side(const Json& v) {
    ConflictSide side;
    if (!v.is_object()) {
      fail("a paint side is not an object");
      return side;
    }
    for (const auto& [type, list] : v.items()) {
      if (!list.is_array()) {
        fail("the rectangles of a type are not an array");
        return side;
      }
      for (const Json& b : list) {
        if (b.is_array() && b.size() == 5) {
          side.tris[type].push_back(triangle(b));
        } else {
          side.paint[type].push_back(box(b));
        }
      }
    }
    return side;
  }

  ConflictSide record_side(const Json& v) {
    if (v.is_null()) {
      return {};
    }
    if (!v.is_string()) {
      fail("a record side is neither text nor null");
      return {};
    }
    return ConflictSide{v.get<std::string>(), {}};
  }

  std::string text(const Json& object, const char* key, bool required) {
    const auto it = object.find(key);
    if (it == object.end()) {
      if (required) {
        fail(std::string{"\""} + key + "\" is missing");
      }
      return {};
    }
    if (!it->is_string()) {
      fail(std::string{"\""} + key + "\" is not a string");
      return {};
    }
    return it->get<std::string>();
  }

  ConflictSide side(const Json& object, const char* key, bool paint) {
    const auto it = object.find(key);
    if (it == object.end()) {
      fail(std::string{"\""} + key + "\" is missing");
      return {};
    }
    return paint ? paint_side(*it) : record_side(*it);
  }

  Conflict conflict(const Json& v) {
    Conflict c;
    if (!v.is_object()) {
      fail("a conflict is not an object");
      return c;
    }
    c.kind = text(v, "kind", true);
    if (c.kind.empty() || !known_kind(c.kind)) {
      fail("unknown conflict kind \"" + c.kind + "\"");
      return c;
    }
    const bool paint = c.kind == "paint";
    c.where = text(v, paint ? "plane" : "key", paint);
    if (const auto b = v.find("box"); b != v.end()) {
      c.box = box(*b);
    }
    c.ours = side(v, "ours", paint);
    c.theirs = side(v, "theirs", paint);
    c.base = side(v, "base", paint);
    return c;
  }

  Grid scale(const Json& root) {
    const auto it = root.find("scale");
    if (it == root.end() || !it->is_array() || it->size() != 2) {
      fail("\"scale\" is not two integers");
      return {};
    }
    const Grid g{integer((*it)[0], "scale"), integer((*it)[1], "scale")};
    if (g.num <= 0 || g.den <= 0) {
      fail("\"scale\" is not positive");
    }
    return g;
  }

 private:
  static bool known_kind(std::string_view kind) {
    for (const std::string_view k : kKinds) {
      if (k == kind) {
        return true;
      }
    }
    return false;
  }

  std::optional<std::string> error_;
};

diag::Diagnostic not_a_sidecar(const std::string& why) {
  return diag::make(codes::kMergeSidecar, "The conflict sidecar is not schema 1: " + why);
}

void read_conflicts(const Json& root, Reader& reader, Sidecar& out) {
  const auto list = root.find("conflicts");
  if (list == root.end() || !list->is_array()) {
    reader.fail("\"conflicts\" is not an array");
    return;
  }
  for (const Json& c : *list) {
    out.conflicts.push_back(reader.conflict(c));
    if (reader.error()) {
      return;
    }
  }
}

}  // namespace

std::string sidecar_path(std::string_view file) {
  return std::string{file} + ".conflicts.json";
}

std::string to_sidecar_json(const Sidecar& sidecar) {
  Json root = Json::object();
  root["schema"] = 1;
  root["cell"] = sidecar.cell;
  root["scale"] = Json::array({sidecar.scale.num, sidecar.scale.den});
  Json list = Json::array();
  for (const Conflict& c : sidecar.conflicts) {
    list.push_back(conflict_json(c));
  }
  root["conflicts"] = std::move(list);
  return root.dump(2, ' ', false, Json::error_handler_t::replace) + "\n";
}

diag::Outcome<Sidecar> parse_sidecar(std::string_view text, const Limits& limits) {
  if (text.size() > limits.sidecar_bytes) {
    return diag::make(codes::kLimitSidecar, "The conflict sidecar has " + std::to_string(text.size()) +
                                                " bytes (limit COLLAB-LIMIT-005, conflict sidecar read back, " +
                                                std::to_string(limits.sidecar_bytes) + " bytes); it is not read");
  }
  if (too_deep(text, kSchemaDepth)) {
    return not_a_sidecar("nested deeper than schema 1");
  }
  const Json root = Json::parse(text, nullptr, false);
  if (root.is_discarded() || !root.is_object()) {
    return not_a_sidecar("not a JSON object");
  }
  Reader reader;
  const auto schema = root.find("schema");
  if (schema == root.end() || !schema->is_number_integer() || schema->get<std::int64_t>() != 1) {
    return not_a_sidecar("\"schema\" is not 1");
  }
  Sidecar out;
  out.cell = reader.text(root, "cell", true);
  out.scale = reader.scale(root);
  read_conflicts(root, reader, out);
  if (reader.error()) {
    return not_a_sidecar(*reader.error());
  }
  return out;
}

std::string conflict_line(std::string_view file, const Conflict& c) {
  std::string out = std::string{file} + ": conflict " + c.kind;
  if (!c.where.empty()) {
    out += " " + c.where;
  }
  if (c.box) {
    out += " at (" + std::to_string(c.box->l) + "," + std::to_string(c.box->b) + ")-(" + std::to_string(c.box->r) +
           "," + std::to_string(c.box->t) + ")";
  }
  return out;
}

}  // namespace hefesto::collab
