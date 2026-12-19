// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The waiver store and its evaluation (see
// hefesto/tapeout/signoff/waivers/waivers.hpp; design D11, Q-TAPEOUT-56, -63).
//
// Owner: WAIVE.

#include "hefesto/tapeout/signoff/waivers/waivers.hpp"

#include <algorithm>
#include <array>
#include <nlohmann/json.hpp>
#include <string>
#include <tuple>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/pdk/sha256.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "tapeout/signoff/model/json_text.hpp"
#include "tapeout/signoff/waivers/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

using Json = nlohmann::ordered_json;

constexpr std::array<std::string_view, 7> kKinds = {"box", "polygon", "edge", "edge_pair", "path", "text", "point"};

Json geometry_json(const Geometry& g) {
  Json out;
  out["kind"] = kKinds.at(static_cast<std::size_t>(g.kind));
  out["points"] = Json::array();
  for (const Point& p : g.points) {
    out["points"].push_back(Json::array({p.x, p.y}));
  }
  out["width"] = g.width;
  out["text"] = g.text;
  return out;
}

std::string geometry_text(const std::optional<Geometry>& g) { return g ? geometry_json(*g).dump() : std::string{}; }

diag::Diagnostic malformed(std::string what) {
  return diag::make(waiver_codes::kMalformed, "waivers.json is malformed: " + std::move(what));
}

diag::Outcome<Point> point_of(const nlohmann::json& j) {
  if (!j.is_array() || j.size() != 2 || !j[0].is_number_integer() || !j[1].is_number_integer()) {
    return malformed("a point is not [x, y] in integers");
  }
  return Point{j[0].get<std::int64_t>(), j[1].get<std::int64_t>()};
}

diag::Outcome<Geometry> geometry_of(const nlohmann::json& j) {
  if (!j.is_object() || !j.contains("kind") || !j["kind"].is_string() || !j.contains("points") || !j["points"].is_array()) {
    return malformed("a marker has no kind or points");
  }
  const auto kind = std::find(kKinds.begin(), kKinds.end(), j["kind"].get<std::string>());
  if (kind == kKinds.end()) {
    return malformed("unknown marker kind");
  }
  Geometry g;
  g.kind = static_cast<GeometryKind>(kind - kKinds.begin());
  for (const auto& p : j["points"]) {
    auto point = point_of(p);
    if (!point.ok()) {
      return point.error();
    }
    g.points.push_back(point.value());
  }
  if (j.contains("width") && j["width"].is_number_integer()) {
    g.width = j["width"].get<std::int64_t>();
  }
  if (j.contains("text") && j["text"].is_string()) {
    g.text = j["text"].get<std::string>();
  }
  return g;
}

std::string text_field(const nlohmann::json& j, const char* key) {
  return j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : std::string{};
}

diag::Outcome<Waiver> waiver_of(const nlohmann::json& j) {
  if (!j.is_object() || text_field(j, "item").empty()) {
    return malformed("an entry has no item");
  }
  Waiver w;
  w.id = text_field(j, "id");
  w.item = text_field(j, "item");
  if (j.contains("rule") && j["rule"].is_string()) {
    w.rule = j["rule"].get<std::string>();
  }
  if (j.contains("marker")) {
    auto g = geometry_of(j["marker"]);
    if (!g.ok()) {
      return g.error();
    }
    w.geometry = std::move(g).value();
  }
  w.messages_sha256 = text_field(j, "messages_sha256");
  w.reason = text_field(j, "reason");
  w.author = text_field(j, "author");
  w.created = text_field(j, "created");
  return w;
}

Json waiver_json(const Waiver& w) {
  Json out;
  out["id"] = w.id;
  out["item"] = w.item;
  if (w.rule) {
    out["rule"] = *w.rule;
  }
  if (w.geometry) {
    out["marker"] = geometry_json(*w.geometry);
  }
  if (!w.messages_sha256.empty()) {
    out["messages_sha256"] = w.messages_sha256;
  }
  out["reason"] = w.reason;
  out["author"] = w.author;
  out["created"] = w.created;
  return out;
}

auto sort_key(const Waiver& w) {
  return std::make_tuple(w.item, w.rule.value_or(std::string{}), geometry_text(w.geometry), w.id);
}

const ItemSpec* find_spec(const ChecklistProfile& profile, std::string_view id) {
  const auto it = std::find_if(profile.checks.begin(), profile.checks.end(), [id](const ItemSpec& s) { return s.id == id; });
  return it == profile.checks.end() ? nullptr : &*it;
}

bool waivable(const ChecklistProfile& profile, const ItemResult& item) {
  const ItemSpec* spec = find_spec(profile, item.id);
  return spec != nullptr ? spec->waivable : item.waivable;
}

bool marker_matches(const Waiver& w, const Marker& m) {
  return w.geometry && *w.geometry == m.geometry && (!w.rule || *w.rule == m.rule);
}

// The waivers of one item: which match, and whether they cover it.
struct ItemWaivers {
  bool covered = false;
  std::vector<std::string> active;
  std::vector<std::string> lapsed;
};

ItemWaivers evaluate_item(const std::vector<const Waiver*>& waivers, const ItemResult& item) {
  ItemWaivers out;
  const std::string hash = messages_sha256(item.messages);
  bool item_level = false;
  std::vector<bool> matched(item.markers.size(), false);
  for (const Waiver* w : waivers) {
    bool active = false;
    if (w->geometry) {
      for (std::size_t i = 0; i < item.markers.size(); ++i) {
        if (marker_matches(*w, item.markers[i])) {
          matched[i] = true;
          active = true;
        }
      }
    } else {
      active = w->messages_sha256 == hash;
      item_level = item_level || active;
    }
    (active ? out.active : out.lapsed).push_back(w->id);
  }
  const bool failing = item.result == Result::fail || item.result == Result::warning || item.result == Result::waived;
  const bool all_markers = !item.markers.empty() && item.unlisted_markers == 0 &&
                           std::all_of(matched.begin(), matched.end(), [](bool b) { return b; });
  out.covered = failing && (item_level || all_markers);
  return out;
}

}  // namespace

bool WaiverEvaluation::covers(std::string_view item_id) const noexcept {
  return std::find(covered.begin(), covered.end(), item_id) != covered.end();
}

const WaiverEvaluation::ItemState* WaiverEvaluation::item_state(std::string_view item_id) const noexcept {
  const auto it = std::find_if(items.begin(), items.end(), [item_id](const ItemState& s) { return s.item == item_id; });
  return it == items.end() ? nullptr : &*it;
}

std::string waiver_id(const Waiver& waiver) {
  pdk::Sha256 hash;
  hash.update(waiver.item + "|" + waiver.rule.value_or(std::string{}) + "|" + geometry_text(waiver.geometry) + "|" +
              waiver.created);
  return hash.finish_hex().substr(0, 16);
}

std::string messages_sha256(const std::vector<Message>& messages) {
  std::vector<std::string> lines;
  lines.reserve(messages.size());
  for (const Message& m : messages) {
    lines.push_back(m.code + " " + m.text);
  }
  std::sort(lines.begin(), lines.end());
  pdk::Sha256 hash;
  for (const auto& line : lines) {
    hash.update(line);
    hash.update("\n");
  }
  return hash.finish_hex();
}

diag::Outcome<WaiverStore> WaiverStore::parse(std::string_view json, const WaiverLimits& limits) {
  if (json.size() > limits.max_bytes) {
    return diag::make(waiver_codes::kTooLarge, "waivers.json is larger than " + std::to_string(limits.max_bytes) + " bytes");
  }
  if (detail::json_too_deep(json)) {
    return malformed("nested deeper than 64 levels");
  }
  const auto doc = nlohmann::json::parse(json, nullptr, false);
  if (doc.is_discarded() || !doc.is_object() || !detail::has_schema(doc, 1) || !doc.contains("waivers") ||
      !doc["waivers"].is_array()) {
    return malformed("not JSON with schema 1 and a waivers array");
  }
  if (doc["waivers"].size() > limits.max_entries) {
    return diag::make(waiver_codes::kTooMany, "waivers.json has more than " + std::to_string(limits.max_entries) + " entries");
  }
  WaiverStore store;
  store.limits_ = limits;
  for (const auto& entry : doc["waivers"]) {
    auto w = waiver_of(entry);
    if (!w.ok()) {
      return w.error();
    }
    if (auto s = store.add(std::move(w).value()); !s.ok()) {
      return s.error();
    }
  }
  return store;
}

diag::Outcome<WaiverStore> WaiverStore::load(gds::ByteSource& source, const WaiverLimits& limits) {
  auto read = detail::read_capped(source, limits.max_bytes);
  if (!read.ok()) {
    return read.error();
  }
  if (read.value().over_cap) {
    return diag::make(waiver_codes::kTooLarge, "waivers.json is larger than " + std::to_string(limits.max_bytes) + " bytes");
  }
  return parse(read.value().bytes, limits);
}

diag::Status WaiverStore::add(Waiver waiver) {
  if (waiver.reason.empty() || waiver.reason.size() > limits_.max_reason_bytes) {
    return diag::make(waiver_codes::kReason, "a waiver of " + waiver.item + " needs a reason of 1 to " +
                                                 std::to_string(limits_.max_reason_bytes) + " bytes");
  }
  if (waivers_.size() >= limits_.max_entries) {
    return diag::make(waiver_codes::kTooMany, "more than " + std::to_string(limits_.max_entries) + " waivers");
  }
  if (waiver.id.empty()) {
    waiver.id = waiver_id(waiver);
  }
  if (find(waiver.id) != nullptr) {
    return diag::make(waiver_codes::kUnknownId, "waiver " + waiver.id + " already exists");
  }
  const auto at = std::upper_bound(waivers_.begin(), waivers_.end(), waiver,
                                   [](const Waiver& a, const Waiver& b) { return sort_key(a) < sort_key(b); });
  waivers_.insert(at, std::move(waiver));
  return diag::Done{};
}

diag::Status WaiverStore::remove(std::string_view waiver_id) {
  const auto it = std::find_if(waivers_.begin(), waivers_.end(), [waiver_id](const Waiver& w) { return w.id == waiver_id; });
  if (it == waivers_.end()) {
    return diag::make(waiver_codes::kUnknownId, "no waiver " + std::string{waiver_id});
  }
  waivers_.erase(it);
  return diag::Done{};
}

const Waiver* WaiverStore::find(std::string_view waiver_id) const noexcept {
  const auto it = std::find_if(waivers_.begin(), waivers_.end(), [waiver_id](const Waiver& w) { return w.id == waiver_id; });
  return it == waivers_.end() ? nullptr : &*it;
}

std::string WaiverStore::to_json() const {
  Json doc;
  doc["schema"] = 1;
  doc["waivers"] = Json::array();
  for (const Waiver& w : waivers_) {
    doc["waivers"].push_back(waiver_json(w));
  }
  return doc.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
}

diag::Status WaiverStore::save(platform::FileSystem& files, const platform::Path& path) const {
  (void)files.create_directories(path.parent_path());
  auto written = files.write_atomic(path, to_json());
  if (!written.ok()) {
    return diag::make(waiver_codes::kMalformed, "cannot write " + path.generic_string() + ": " + written.error().text);
  }
  return diag::Done{};
}

diag::Outcome<WaiverEvaluation> evaluate(const WaiverStore& store, const RunResult& run, const ChecklistProfile& profile) {
  WaiverEvaluation out;
  for (const ItemResult& item : run.items) {
    std::vector<const Waiver*> mine;
    for (const Waiver& w : store.waivers()) {
      if (w.item == item.id) {
        mine.push_back(&w);
      }
    }
    if (mine.empty()) {
      continue;
    }
    if (!waivable(profile, item)) {
      for (const Waiver* w : mine) {
        out.refused.push_back(w->id);
      }
      continue;
    }
    ItemWaivers result = evaluate_item(mine, item);
    out.active.insert(out.active.end(), result.active.begin(), result.active.end());
    out.lapsed.insert(out.lapsed.end(), result.lapsed.begin(), result.lapsed.end());
    if (!result.lapsed.empty()) {
      out.lapsed_items.push_back(item.id);
    }
    out.items.push_back(WaiverEvaluation::ItemState{item.id, result.active, result.lapsed});
    if (result.covered) {
      out.covered.push_back(item.id);
    }
  }
  std::sort(out.covered.begin(), out.covered.end());
  return out;
}

std::optional<diag::Diagnostic> refuse_waiver(const ChecklistProfile& profile, const RunResult& run,
                                              std::string_view item_id) {
  const auto it = std::find_if(run.items.begin(), run.items.end(), [item_id](const ItemResult& r) { return r.id == item_id; });
  if (it == run.items.end()) {
    return diag::make(waiver_codes::kRefused, std::string{item_id} + " is not an item of run " + run.run_id);
  }
  if (!waivable(profile, *it)) {
    return diag::make(waiver_codes::kRefused, std::string{item_id} +
                                                  " cannot be waived: the program's precheck enforces it");
  }
  return std::nullopt;
}

}  // namespace hefesto::tapeout::signoff
