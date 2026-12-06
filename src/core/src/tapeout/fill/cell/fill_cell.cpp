// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fill digest and status (design D10; Q-TAPEOUT-48; tasks.md 7.2).
// The digest is SHA-256 over a canonical walk of the drawn geometry
// reachable from the top cell: per cell, the paint of every user plane as
// sorted tiles (type, rectangle, split side), then its uses as sorted
// (child digest, transform, array) records; each cell's digest is memoised
// for one walk. Labels, the built-in planes (DRC, hints), use ids and the
// fill cell with its tiles are not part of it, so a label edit or a fill
// regeneration keeps the digest. apply() lands with the fill flows
// (tasks.md 7.1); it answers CORE-NOTIMPL-011 until then.
//
// Owner: FILLCELL.

#include "hefesto/tapeout/fill/cell/fill_cell.hpp"

#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/pdk/sha256.hpp"
#include "hefesto/tapeout/fill/not_implemented.hpp"

namespace hefesto::tapeout::fill {

namespace {

template <typename T>
void put(std::string& out, T value) {
  char bytes[sizeof(T)];
  std::memcpy(bytes, &value, sizeof(T));
  out.append(bytes, sizeof(T));
}

using TileKey = std::tuple<tech::TileType, db::Coord, db::Coord, db::Coord, db::Coord, int>;

std::vector<TileKey> plane_tiles(const db::Plane& plane) {
  std::vector<TileKey> tiles;
  tech::TypeMask paint = tech::TypeMask::all();
  paint.set(tech::kSpace, false);
  (void)plane.enumerate(db::whole_plane(), paint, [&](const db::TileView& t) {
    const int split = t.split ? (t.diagonal == db::Diagonal::nw_se ? 2 : 4) + (t.right_side ? 1 : 0) : 0;
    tiles.emplace_back(t.type, t.area.x0, t.area.y0, t.area.x1, t.area.y1, split);
    return true;
  });
  std::sort(tiles.begin(), tiles.end());
  return tiles;
}

class DigestWalk {
 public:
  explicit DigestWalk(const db::CellDef& top) : top_(top) {}

  Digest digest(const db::CellDef& def) {
    const auto found = memo_.find(&def);
    if (found != memo_.end()) {
      return found->second;
    }
    pdk::Sha256 h;
    h.update("hefesto.fill-digest/1");
    paint_part(def, h);
    uses_part(def, h);
    const Digest d = h.finish();
    memo_.emplace(&def, d);
    return d;
  }

 private:
  static void paint_part(const db::CellDef& def, pdk::Sha256& h) {
    for (std::size_t p = tech::kFirstUserPlane; p < def.plane_count(); ++p) {
      std::string bytes;
      put(bytes, static_cast<std::uint32_t>(p));
      for (const TileKey& t : plane_tiles(def.plane(static_cast<tech::PlaneId>(p)))) {
        put(bytes, static_cast<std::int32_t>(std::get<0>(t)));
        put(bytes, std::get<1>(t));
        put(bytes, std::get<2>(t));
        put(bytes, std::get<3>(t));
        put(bytes, std::get<4>(t));
        put(bytes, static_cast<std::int32_t>(std::get<5>(t)));
      }
      put(bytes, std::int32_t{-1});  // end of plane
      h.update(bytes);
    }
  }

  void uses_part(const db::CellDef& def, pdk::Sha256& h) {
    std::vector<std::string> records;
    for (const auto& use : def.uses()) {
      if (use->def == nullptr || is_fill_cell(top_, *use->def)) {
        continue;
      }
      const Digest child = digest(*use->def);
      std::string r(reinterpret_cast<const char*>(child.data()), child.size());
      const db::Transform& t = use->transform;
      for (const std::int32_t v : {t.a, t.b, t.c, t.d, t.e, t.f, use->array.xlo, use->array.xhi, use->array.ylo,
                                   use->array.yhi, use->array.xsep, use->array.ysep}) {
        put(r, v);
      }
      records.push_back(std::move(r));
    }
    std::sort(records.begin(), records.end());
    for (const std::string& r : records) {
      h.update(r);
    }
  }

  const db::CellDef& top_;
  std::map<const db::CellDef*, Digest> memo_;
};

const db::CellUse* fill_use(const db::CellDef& top) {
  for (const auto& use : top.uses()) {
    if (use->def != nullptr && is_fill_cell(top, *use->def)) {
      return use.get();
    }
  }
  return nullptr;
}

}  // namespace

bool is_fill_cell(const db::CellDef& top, const db::CellDef& def) {
  const std::string& name = def.name();
  return name == top.name() + "_fill" || name == top.name() + "_fill_pattern";
}

Digest fill_digest(const editor::EditorState& /*session*/, const db::CellDef& top) {
  return DigestWalk(top).digest(top);
}

std::string digest_property_value(const Digest& digest, std::string_view recipe_id) {
  static constexpr char kHex[] = "0123456789abcdef";
  std::string out = "sha256:";
  for (const std::uint8_t b : digest) {
    out += kHex[b >> 4U];
    out += kHex[b & 0x0FU];
  }
  return out + " recipe:" + std::string{recipe_id};
}

FillStatus status(const editor::EditorState& session, const db::CellDef& top) {
  if (fill_use(top) == nullptr) {
    return FillStatus::none;
  }
  const db::PropertyValue* stored = top.properties().find(kFillDigestProperty);
  const auto* text = stored != nullptr ? std::get_if<std::string>(stored) : nullptr;
  if (text == nullptr || text->size() > Limits{}.max_property_bytes) {
    return FillStatus::stale;
  }
  const std::size_t recipe = text->find(" recipe:");
  if (recipe == std::string::npos) {
    return FillStatus::stale;
  }
  const std::string expected = digest_property_value(fill_digest(session, top), text->substr(recipe + 8));
  return expected == *text ? FillStatus::current : FillStatus::stale;
}

diag::Status apply(editor::EditorState& /*session*/, db::CellDef& /*top*/, FillResult&& /*result*/) {
  return not_implemented("fill apply");
}

}  // namespace hefesto::tapeout::fill
