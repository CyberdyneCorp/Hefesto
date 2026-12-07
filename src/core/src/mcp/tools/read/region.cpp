// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// query_region and list_labels (see region.hpp).
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include "hefesto/mcp/tools/read/region.hpp"

#include <algorithm>
#include <limits>
#include <string>
#include <vector>

#include "hefesto/cmd/value.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/tools/catalogue/support.hpp"
#include "hefesto/mcp/tools/tcl_result_text.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::mcp::read {

namespace {

db::Rect clip(const db::Rect& a, const db::Rect& b) {
  return {std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1)};
}

/// Whether `a` and `b` share a point (labels may be points or lines).
bool touches(const db::Rect& a, const db::Rect& b) {
  return a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1;
}

void paint_items(const db::CellDef& def, const tech::Technology& technology, const RegionQuery& q,
                 std::vector<RegionItem>& out) {
  for (auto p = static_cast<tech::PlaneId>(tech::kFirstUserPlane); p < def.plane_count(); ++p) {
    tech::TypeMask mask = technology.home_plane_types(p) & q.types;
    mask.clear_type(tech::kSpace);
    if (mask.empty()) {
      continue;
    }
    if (out.size() >= q.max_items) {
      return;
    }
    (void)def.plane(p).enumerate(q.region, mask, [&](const db::TileView& t) {
      const db::Rect r = clip(t.area, q.region);
      if (!r.is_null()) {
        out.push_back({"paint", std::string{technology.type_name(t.type)}, r});
      }
      return out.size() < q.max_items;
    });
  }
}

/// Decodes the shared `cell`, `region` and `layers` arguments.
struct RegionArgs {
  db::CellDef* def = nullptr;
  RegionQuery query;
};

diag::Outcome<RegionArgs> region_args(tools::CallContext& ctx, const Json& args) {
  const auto def = support::find_cell(ctx, args.at("cell"));
  if (!def) {
    return def.error();
  }
  if (!ctx.editor->technology) {
    return diag::make(codes::kCommandFailed, "No technology is loaded.");
  }
  RegionArgs out;
  out.def = def.value();
  out.query.region = def.value()->bbox();
  if (args.contains("region")) {
    const auto r = support::rect_arg(ctx, args.at("region"));
    if (!r) {
      return r.error();
    }
    out.query.region = r.value();
  }
  if (args.contains("layers")) {
    const auto types = support::layer_types(ctx, args.at("layers"));
    if (!types) {
      return types.error();
    }
    out.query.types = tech::TypeMask{};
    for (const tech::TileType t : types.value()) {
      out.query.types.set(t);
    }
  }
  return out;
}

std::size_t saturating_add(std::size_t a, std::size_t b) {
  return a > std::numeric_limits<std::size_t>::max() - b ? std::numeric_limits<std::size_t>::max() : a + b;
}

std::string item_line(const RegionItem& item, const cmd::CoordinateUnits& units) {
  return item.kind + '\t' + item.name + '\t' + support::um(item.rect.x0, units) + '\t' +
         support::um(item.rect.y0, units) + '\t' + support::um(item.rect.x1, units) + '\t' +
         support::um(item.rect.y1, units) + '\n';
}

}  // namespace

std::vector<RegionItem> query(const db::CellDef& def, const tech::Technology& technology, const RegionQuery& q) {
  std::vector<RegionItem> out;
  if (q.paint) {
    paint_items(def, technology, q, out);
  }
  if (q.labels) {
    for (const db::Label& l : def.labels()) {
      if (out.size() >= q.max_items) {
        return out;
      }
      if (touches(l.rect, q.region) && (q.types.test(l.type) || l.type == tech::kSpace)) {
        out.push_back({"label", l.text, l.rect});
      }
    }
  }
  if (q.instances) {
    for (const auto& use : def.uses()) {
      if (out.size() >= q.max_items) {
        return out;
      }
      if (touches(use->bbox, q.region)) {
        out.push_back({"instance", use->id, use->bbox});
      }
    }
  }
  return out;
}

tools::ToolResult query_region(tools::CallContext& ctx, const Json& args) {
  auto decoded = region_args(ctx, args);
  if (!decoded) {
    return support::error(decoded.error());
  }
  RegionQuery& q = decoded.value().query;
  if (args.contains("include")) {
    const Json& include = args.at("include");
    const auto has = [&](const char* k) { return std::ranges::find(include, Json(k)) != include.end(); };
    q.paint = has("paint");
    q.labels = has("labels");
    q.instances = has("instances");
  }
  const auto page = support::page_arg(ctx, args, CursorKind::region);
  if (!page) {
    return support::error(page.error());
  }
  // Only the page and one item past it: enough for nextCursor (D20).
  q.max_items = saturating_add(saturating_add(page.value().offset, page.value().limit), 1);
  const std::vector<RegionItem> items = query(*decoded.value().def, *ctx.editor->technology, q);
  const cmd::CoordinateUnits units = support::units(ctx);
  const std::size_t begin = std::min(page.value().offset, items.size());
  const std::size_t end = std::min(begin + page.value().limit, items.size());
  std::string text;
  Json list = Json::array();
  for (std::size_t i = begin; i < end; ++i) {
    text += item_line(items[i], units);
    list.push_back(Json{{"kind", items[i].kind}, {"name", items[i].name}, {"rect", support::rect_json(items[i].rect, units)}});
  }
  Json out{{"items", std::move(list)}};
  if (auto next = support::next_cursor(CursorKind::region, end, items.size())) {
    out["nextCursor"] = *next;
  }
  return support::result(std::move(text), std::move(out));
}

tools::ToolResult list_labels(tools::CallContext& ctx, const Json& args) {
  auto decoded = region_args(ctx, args);
  if (!decoded) {
    return support::error(decoded.error());
  }
  RegionQuery& q = decoded.value().query;
  q.paint = false;
  q.instances = false;
  if (!args.contains("region")) {
    q.region = {-db::kInfinity, -db::kInfinity, db::kInfinity, db::kInfinity};
  }
  const auto page = support::page_arg(ctx, args, CursorKind::labels);
  if (!page) {
    return support::error(page.error());
  }
  const db::CellDef& def = *decoded.value().def;
  const tech::Technology& t = *ctx.editor->technology;
  const cmd::CoordinateUnits units = support::units(ctx);
  std::vector<const db::Label*> labels;
  for (const db::Label& l : def.labels()) {
    if (touches(l.rect, q.region)) {
      labels.push_back(&l);
    }
  }
  const std::size_t begin = std::min(page.value().offset, labels.size());
  const std::size_t end = std::min(begin + page.value().limit, labels.size());
  cmd::Value::List tcl;
  Json list = Json::array();
  for (std::size_t i = begin; i < end; ++i) {
    const db::Label& l = *labels[i];
    const Json rect = support::rect_json(l.rect, units);
    // The label part of `what -list`: {text layer use}, the use empty for
    // the cell's own labels (design D9); the rectangle is in structuredContent.
    tcl.emplace_back(cmd::Value::List{l.text, std::string{t.type_name(l.type)}, cmd::Value{cmd::Value::List{}}});
    list.push_back(Json{{"text", l.text}, {"layer", std::string{t.type_name(l.type)}}, {"rect", rect},
                        {"port", l.is_port()}, {"index", l.port_index}});
  }
  Json out{{"labels", std::move(list)}};
  if (auto next = support::next_cursor(CursorKind::labels, end, labels.size())) {
    out["nextCursor"] = *next;
  }
  return support::result(tools::tcl_result_text(cmd::Value{std::move(tcl)}), std::move(out));
}

}  // namespace hefesto::mcp::read
