// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `hefesto://` resources (see catalogue.hpp).
// Owner: TOOLS round 1, RES (openspec/changes/m11-agent-mcp-server design D3).

#include "hefesto/mcp/resources/catalogue.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <string>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/lock.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/editor/coordinate_units.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/server/cursor.hpp"
#include "hefesto/mcp/tools/catalogue/catalogue.hpp"
#include "hefesto/mcp/tools/catalogue/support.hpp"
#include "hefesto/mcp/tools/read/read_tools.hpp"
#include "mcp/resources/change_tracker.hpp"

namespace hefesto::mcp::resources {

namespace {

constexpr std::string_view kScheme = "hefesto://";
constexpr std::size_t kMaxUriPath = 4096;

struct Static {
  std::string_view path;
  std::string_view title;
  std::string_view description;
};

// In key (URI) order.
constexpr std::array<Static, 5> kStatic = {{
    {"cells", "Cells", "The cells of the session, paged (`?cursor=...&limit=...`, 1,000 by default)."},
    {"session", "Session", "Project, technology, edit cell, units, the granted tool classes and the limits."},
    {"tech", "Technology", "Technology summary: name, version, internal unit, planes and contacts."},
    {"tech/layers", "Layers", "The layers with their aliases, plane and whether each is a contact."},
    {"tech/rules", "Design rules", "The compiled rule table of the loaded DRC style, in exact microns."},
}};

std::uint64_t fnv1a(std::string_view text) {
  std::uint64_t h = 1469598103934665603ULL;
  for (const char c : text) {
    h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
  }
  return h;
}

diag::Diagnostic not_subscribable(std::string_view uri, std::string_view why) {
  return diag::make(codes::kNotSubscribable,
                    "The resource " + std::string{uri} + " cannot be subscribed to: " + std::string{why});
}

diag::Diagnostic unknown(std::string_view uri) {
  return diag::make(codes::kUnknownResource, "Unknown resource " + std::string{uri});
}

int hex_value(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

std::optional<std::string> percent_decode(std::string_view text) {
  std::string out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] != '%') {
      out += text[i];
      continue;
    }
    if (i + 2 >= text.size()) {
      return std::nullopt;
    }
    const int hi = hex_value(text[i + 1]);
    const int lo = hex_value(text[i + 2]);
    if (hi < 0 || lo < 0) {
      return std::nullopt;
    }
    out += static_cast<char>(hi * 16 + lo);
    i += 2;
  }
  return out;
}

/// Applies one `key=value` query parameter; false when it is malformed.
bool apply_param(std::string_view param, ParsedUri& out) {
  const std::size_t eq = param.find('=');
  if (eq == std::string_view::npos) {
    return false;
  }
  const std::string_view key = param.substr(0, eq);
  const auto value = percent_decode(param.substr(eq + 1));
  if (!value) {
    return false;
  }
  if (key == "cursor") {
    out.cursor = *value;
    return true;
  }
  if (key == "limit") {
    std::size_t n = 0;
    const auto [end, ec] = std::from_chars(value->data(), value->data() + value->size(), n);
    if (ec != std::errc{} || end != value->data() + value->size() || n == 0 || n > catalogue::kMaxPage) {
      return false;
    }
    out.limit = n;
    return true;
  }
  return false;
}

std::string text_of(const Json& value) {
  return write_json(value);
}

std::vector<ResourceContents> json_contents(std::string_view uri, const Json& value) {
  return {ResourceContents{std::string{uri}, "application/json", text_of(value)}};
}

Json limits_json() {
  return Json{{"rects_per_call", catalogue::kMaxRects},
              {"labels_per_call", catalogue::kMaxLabels},
              {"page_default", catalogue::kDefaultPage},
              {"page_max", catalogue::kMaxPage},
              {"inline_netlist_bytes", catalogue::kMaxInlineNetlist},
              {"result_text_bytes", catalogue::kMaxResultText},
              {"timeout_read_edit_s", 30},
              {"timeout_run_s", 600}};
}

/// The error tiles of `def` as last checked (no new check is run).
Json drc_json(const db::CellDef& def, const cmd::CoordinateUnits& units) {
  std::size_t count = 0;
  Json boxes = Json::array();
  tech::TypeMask errors;
  errors.set(tech::kErrorP);
  errors.set(tech::kErrorS);
  errors.set(tech::kErrorPS);
  if (tech::kPlaneDrcError < def.plane_count()) {
    const db::Rect all{-db::kInfinity, -db::kInfinity, db::kInfinity, db::kInfinity};
    (void)def.plane(tech::kPlaneDrcError).enumerate(all, errors, [&](const db::TileView& t) {
      if (count++ < catalogue::kDefaultPage) {
        boxes.push_back(support::rect_json(t.area, units));
      }
      return true;
    });
  }
  return Json{{"cell", def.name()}, {"error_tiles", count}, {"boxes", std::move(boxes)},
              {"truncated", count > catalogue::kDefaultPage}};
}

}  // namespace

Catalogue::Catalogue(editor::EditorState& editor, SessionInfo info)
    : editor_(editor), info_(std::move(info)), tracker_(std::make_unique<ChangeTracker>(editor)) {
  ResultStore::attach(editor_, &results_);
}

Catalogue::~Catalogue() {
  if (ResultStore::of(editor_) == &results_) {
    ResultStore::attach(editor_, nullptr);
  }
}

std::string Catalogue::canonical_uri(std::string_view uri) {
  const auto parsed = parse_uri(uri);
  return parsed ? std::string{kScheme} + parsed->path : std::string{uri};
}

std::optional<std::uint64_t> Catalogue::fingerprint(std::string_view uri) {
  auto contents = read(uri);
  if (!contents.ok()) {
    return std::nullopt;
  }
  std::uint64_t h = fnv1a(uri);
  for (const ResourceContents& c : contents.value()) {
    h ^= fnv1a(c.text) + 0x9E3779B97F4A7C15ULL + (h << 6U) + (h >> 2U);
  }
  return h;
}

diag::Outcome<std::string> Catalogue::subscribe(std::string_view uri, RefreshState& state) {
  const auto parsed = parse_uri(uri);
  if (!parsed) {
    return unknown(uri);
  }
  if (parsed->cursor || parsed->limit) {
    return not_subscribable(uri, "subscribe hefesto://cells, not one page of it.");
  }
  if (parsed->path.starts_with("diagnostics/")) {
    return not_subscribable(uri, "the text of a diagnostic code never changes.");
  }
  const std::string canonical = std::string{kScheme} + parsed->path;
  const db::DatabaseLock::Shared lock{editor_.database_lock};
  const std::optional<std::uint64_t> fp = fingerprint(canonical);
  if (!fp) {
    return unknown(uri);
  }
  state.fingerprints[canonical] = *fp;
  return canonical;
}

void Catalogue::add_listener(ResourceListener& listener) {
  tracker_->add_listener(listener);
}

void Catalogue::remove_listener(ResourceListener& listener) {
  tracker_->remove_listener(listener);
}

RefreshResult Catalogue::refresh(RefreshState& state, ResourceListener* self) {
  RefreshResult out;
  const db::DatabaseLock::Shared lock{editor_.database_lock};
  for (auto& [uri, last] : state.fingerprints) {
    const std::uint64_t now = fingerprint(uri).value_or(0);  // a deleted cell reads as 0
    if (now != last) {
      out.changed.push_back(uri);
      last = now;
    }
  }
  out.list_changed = tracker_->names_changed();
  if (out.list_changed) {
    tracker_->broadcast_list_changed(self);
  }
  return out;
}

std::optional<ParsedUri> parse_uri(std::string_view uri) {
  if (!uri.starts_with(kScheme) || uri.size() > kScheme.size() + kMaxUriPath) {
    return std::nullopt;
  }
  std::string_view rest = uri.substr(kScheme.size());
  ParsedUri out;
  const std::size_t q = rest.find('?');
  std::string_view query = q == std::string_view::npos ? std::string_view{} : rest.substr(q + 1);
  const auto path = percent_decode(rest.substr(0, q));
  if (!path || path->empty()) {
    return std::nullopt;
  }
  out.path = *path;
  while (!query.empty()) {
    const std::size_t amp = query.find('&');
    if (!apply_param(query.substr(0, amp), out)) {
      return std::nullopt;
    }
    query = amp == std::string_view::npos ? std::string_view{} : query.substr(amp + 1);
  }
  return out;
}

diag::Outcome<ResourcePage> Catalogue::list(const std::optional<std::string>& after, std::size_t limit) {
  ResourcePage page;
  for (const Static& s : kStatic) {
    const std::string uri = std::string{kScheme} + std::string{s.path};
    if (after && uri <= *after) {
      continue;
    }
    if (page.resources.size() == limit) {
      page.next_after = page.resources.back().uri;
      break;
    }
    page.resources.push_back(Resource{uri, std::string{s.path}, std::string{s.title}, std::string{s.description},
                                      "application/json"});
  }
  return page;
}

std::vector<ResourceTemplate> Catalogue::templates() {
  return {
      {"hefesto://cell/{name}", "cell", "Cell", "Bounding box, ports, label count, children and properties.",
       "application/json"},
      {"hefesto://drc/{cell}", "drc", "DRC results",
       "The cell's DRC error tiles as last checked: count and the first 1,000 boxes.", "application/json"},
      {"hefesto://lvs/{cell}", "lvs", "LVS result",
       "The last LVS result summary of the cell, as the `lvs` tool recorded it (`result` null before).",
       "application/json"},
      {"hefesto://diagnostics/{code}", "diagnostics", "Diagnostic code", "The summary of a Hefesto diagnostic code.",
       "text/plain"},
  };
}

diag::Outcome<std::vector<ResourceContents>> Catalogue::read(std::string_view uri) {
  const auto parsed = parse_uri(uri);
  if (!parsed) {
    return unknown(uri);
  }
  const std::string& path = parsed->path;
  if (path == "session") {
    Json session{{"project", info_.project},
                 {"technology", editor_.technology ? Json(editor_.technology->name()) : Json(nullptr)},
                 {"edit_cell", editor_.edit_cell != nullptr ? Json(editor_.edit_cell->name()) : Json(nullptr)},
                 {"units", "microns"},
                 {"internal_unit_um", support::um(1, editor::coordinate_units(editor_))},
                 {"classes", tools::grant_text(info_.grant)},
                 {"limits", limits_json()}};
    return json_contents(uri, session);
  }
  if (path == "tech") {
    return json_contents(uri, read::tech_summary(editor_));
  }
  if (path == "tech/layers") {
    return json_contents(uri, read::layers_json(editor_));
  }
  if (path == "tech/rules") {
    return json_contents(uri, read::rules_json(editor_));
  }
  if (path == "cells") {
    return read_cells(uri, *parsed);
  }
  return read_template(uri, path);
}

diag::Outcome<std::vector<ResourceContents>> Catalogue::read_cells(std::string_view uri, const ParsedUri& parsed) {
  const std::vector<std::string> names = read::cell_names(editor_);
  std::size_t offset = 0;
  if (parsed.cursor) {
    const auto cursor = Cursor::decode(*parsed.cursor, CursorKind::cells);
    if (!cursor) {
      return unknown(uri);
    }
    const auto it = std::ranges::find(names, cursor.value().last_key);
    offset = it == names.end() ? names.size() : static_cast<std::size_t>(it - names.begin()) + 1;
  }
  const std::size_t end = std::min(names.size(), offset + parsed.limit.value_or(catalogue::kDefaultPage));
  Json out{{"cells", std::vector<std::string>(names.begin() + static_cast<std::ptrdiff_t>(offset),
                                              names.begin() + static_cast<std::ptrdiff_t>(end))}};
  if (end < names.size() && end > 0) {
    out["nextCursor"] = Cursor{CursorKind::cells, names[end - 1]}.encode();
  }
  return json_contents(uri, out);
}

diag::Outcome<std::vector<ResourceContents>> Catalogue::read_template(std::string_view uri, const std::string& path) {
  const std::size_t slash = path.find('/');
  if (slash == std::string::npos) {
    return unknown(uri);
  }
  const std::string kind = path.substr(0, slash);
  const std::string arg = path.substr(slash + 1);
  if (kind == "diagnostics") {
    const auto info = diag::find_code(arg);
    if (!info) {
      return unknown(uri);
    }
    return std::vector<ResourceContents>{
        {std::string{uri}, "text/plain", std::string{info->code} + ": " + std::string{info->summary}}};
  }
  const db::CellDef* def = arg.empty() ? nullptr : editor_.cells.find(arg);
  if (def == nullptr || def->flags().internal) {
    return unknown(uri);
  }
  const cmd::CoordinateUnits units = editor::coordinate_units(editor_);
  if (kind == "cell") {
    return json_contents(uri, read::cell_json(editor_, *def, units));
  }
  if (kind == "drc") {
    return json_contents(uri, drc_json(*def, units));
  }
  if (kind == "lvs") {
    const std::optional<Json> last = results_.lvs(def->name());
    return json_contents(uri, Json{{"cell", def->name()}, {"result", last ? *last : Json(nullptr)}});
  }
  return unknown(uri);
}

}  // namespace hefesto::mcp::resources
