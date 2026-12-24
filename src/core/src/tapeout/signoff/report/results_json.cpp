// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// results.json, schema 1 (spec "Sign-off reports", "Run folders and report
// details"; design D11, Q-TAPEOUT-66): fixed key order through
// nlohmann::ordered_json, every timestamp, duration and host name inside a
// `timing` object (one per run, one per item). Invalid UTF-8 in a message
// is written as U+FFFD. The reader takes back what the writer writes,
// refusing anything over 256 MiB, deeper than 64 levels or off-schema.
//
// Owner: REPORT.

#include <array>
#include <chrono>
#include <sstream>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/signoff/report/report.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"
#include "tapeout/signoff/model/json_text.hpp"
#include "tapeout/signoff/report/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

using Json = nlohmann::ordered_json;

constexpr std::array<std::string_view, 7> kGeometryNames = {"box",  "polygon", "edge", "edge-pair",
                                                            "path", "text",    "point"};

double milliseconds(std::chrono::nanoseconds duration) {
  return static_cast<double>(duration.count()) / 1e6;
}

Json point_json(const Point& p) {
  return Json::array({p.x, p.y});
}

Json location_json(const std::optional<MessageLocation>& location) {
  if (!location) {
    return nullptr;
  }
  Json out;
  out["cell"] = location->cell;
  out["x"] = location->at.x;
  out["y"] = location->at.y;
  return out;
}

Json marker_json(const Marker& marker) {
  Json out;
  out["rule"] = marker.rule;
  out["cell"] = marker.cell;
  out["layer"] = marker.layer ? Json::array({marker.layer->layer, marker.layer->datatype}) : Json(nullptr);
  Json geometry;
  geometry["kind"] = kGeometryNames.at(static_cast<std::size_t>(marker.geometry.kind));
  geometry["points"] = Json::array();
  for (const auto& p : marker.geometry.points) {
    geometry["points"].push_back(point_json(p));
  }
  geometry["width"] = marker.geometry.width;
  geometry["text"] = marker.geometry.text;
  out["geometry"] = std::move(geometry);
  return out;
}

// The item's waivers with their state (Q-TAPEOUT-56; round 3: lapsed
// waivers are listed as well as covered ones).
Json waivers_json(const WaiverEvaluation& waivers, std::string_view item_id) {
  Json out = Json::array();
  if (const auto* state = waivers.item_state(item_id)) {
    for (const auto& id : state->active) {
      out.push_back(Json{{"id", id}, {"state", "active"}});
    }
    for (const auto& id : state->lapsed) {
      out.push_back(Json{{"id", id}, {"state", "lapsed"}});
    }
  }
  return out;
}

Json item_json(const ItemResult& item, const WaiverEvaluation& waivers) {
  Json out;
  out["id"] = item.id;
  out["title"] = item.title;
  out["category"] = to_string(item.category);
  out["severity"] = to_string(item.severity);
  out["program_name"] = item.program_name;
  out["waivable"] = item.waivable;
  // An item whose failures are all covered by waivers reads `waived`; the
  // evaluated result is kept for the waiver re-evaluation (Q-TAPEOUT-321).
  out["result"] = to_string(reported_result(item, waivers));
  out["evaluated_result"] = to_string(item.result);
  out["stale"] = false;  // fresh when written; staleness() decides later
  out["fingerprint"] = Json::object();
  for (const auto& [name, value] : item.fingerprint.entries) {
    out["fingerprint"][name] = value;
  }
  out["waived"] = waivers.covers(item.id);
  out["waivers"] = waivers_json(waivers, item.id);
  out["messages"] = Json::array();
  for (const auto& m : item.messages) {
    out["messages"].push_back(Json{{"code", m.code}, {"text", m.text}, {"location", location_json(m.location)}});
  }
  out["markers"] = Json::array();
  for (const auto& marker : item.markers) {
    out["markers"].push_back(marker_json(marker));
  }
  out["unlisted_markers"] = item.unlisted_markers;
  out["evidence"] = item.evidence;
  out["timing"] = Json{{"duration_ms", milliseconds(item.timing.duration)}};
  return out;
}

Json run_json(const RunResult& run, const ChecklistProfile& profile, const WaiverEvaluation& waivers) {
  const Readiness readiness = evaluate_ready(run, profile, waivers);
  Json doc;
  doc["schema"] = 1;
  doc["run_id"] = run.run_id;
  doc["input"] = Json{{"name", run.input_name},
                      {"size", run.input_size},
                      {"sha256", run.key.input_sha256},
                      {"decompressed_sha256", run.key.decompressed_sha256 ? Json(*run.key.decompressed_sha256)
                                                                          : Json(nullptr)}};
  doc["pdk"] = Json{{"family", run.key.pdk.family},
                    {"variant", run.key.pdk.variant},
                    {"version_hash", run.key.pdk.version_hash}};
  doc["profile"] = Json{{"id", run.key.profile.id}, {"version", run.key.profile.version}};
  doc["hefesto_version"] = run.hefesto_version;
  doc["top"] = run.top;
  doc["state"] = to_string(run.state);
  doc["incomplete_reason"] = run.incomplete_reason;
  doc["ready"] = readiness.ready;
  doc["blocking"] = readiness.blocking;
  doc["items"] = Json::array();
  for (const auto& item : run.items) {
    doc["items"].push_back(item_json(item, waivers));
  }
  doc["timing"] = Json{{"started", run.timing.started_utc},
                       {"finished", run.timing.finished_utc},
                       {"duration_ms", milliseconds(run.timing.duration)},
                       {"host", run.timing.host}};
  return doc;
}

// ---- reading back -------------------------------------------------------

struct Refusal {
  std::string text;
};

[[noreturn]] void refuse(const std::string& path, std::string_view what) {
  throw Refusal{path + ": " + std::string{what}};
}

// `path` is taken by value in the reference-returning helpers: GCC's
// -Wdangling-reference flags a returned reference when a temporary is bound
// to a reference parameter.
const Json& field(const Json& object, std::string_view key, std::string_view path) {
  if (!object.is_object()) {
    refuse(std::string{path}, "expected an object");
  }
  const auto it = object.find(std::string{key});
  if (it == object.end()) {
    refuse(std::string{path} + "." + std::string{key}, "missing");
  }
  return *it;
}

std::string text(const Json& object, std::string_view key, const std::string& path) {
  const Json& value = field(object, key, path);
  if (!value.is_string()) {
    refuse(path + "." + std::string{key}, "expected a string");
  }
  return value.get<std::string>();
}

// An integer that fits `Int` exactly; anything else is refused rather than
// narrowed or wrapped (a negative size, a profile version past 2^32).
template <typename Int>
Int integer(const Json& value, const std::string& path) {
  if (!value.is_number_integer()) {
    refuse(path, "expected an integer");
  }
  const bool fits = value.is_number_unsigned() ? std::in_range<Int>(value.get<std::uint64_t>())
                                               : std::in_range<Int>(value.get<std::int64_t>());
  if (!fits) {
    refuse(path, "integer out of range");
  }
  return value.is_number_unsigned() ? static_cast<Int>(value.get<std::uint64_t>())
                                    : static_cast<Int>(value.get<std::int64_t>());
}

bool boolean(const Json& object, std::string_view key, const std::string& path) {
  const Json& value = field(object, key, path);
  if (!value.is_boolean()) {
    refuse(path + "." + std::string{key}, "expected true or false");
  }
  return value.get<bool>();
}

const Json& array(const Json& object, std::string_view key, std::string_view path) {
  const Json& value = field(object, key, path);
  if (!value.is_array()) {
    refuse(std::string{path} + "." + std::string{key}, "expected an array");
  }
  return value;
}

template <typename Enum>
Enum enum_field(const Json& object, std::string_view key, const std::string& path,
                std::optional<Enum> (*parse)(std::string_view) noexcept) {
  const auto parsed = parse(text(object, key, path));
  if (!parsed) {
    refuse(path + "." + std::string{key}, "unknown value");
  }
  return *parsed;
}

// The largest duration_ms read back: its nanoseconds fit in int64 (about
// 9.22e18), so the conversion below is defined (about 292 years).
constexpr double kMaxDurationMs = 9.2e12;

std::chrono::nanoseconds duration(const Json& timing, const std::string& path) {
  const Json& value = field(timing, "duration_ms", path);
  if (!value.is_number() || !(value.get<double>() >= 0 && value.get<double>() <= kMaxDurationMs)) {
    refuse(path + ".duration_ms", "expected a duration from 0 to 9.2e12 ms");
  }
  return std::chrono::nanoseconds{static_cast<std::int64_t>(value.get<double>() * 1e6)};
}

Point read_point(const Json& value, const std::string& path) {
  if (!value.is_array() || value.size() != 2) {
    refuse(path, "expected [x, y]");
  }
  return Point{integer<std::int64_t>(value[0], path), integer<std::int64_t>(value[1], path)};
}

std::optional<MessageLocation> read_location(const Json& value, const std::string& path) {
  if (value.is_null()) {
    return std::nullopt;
  }
  return MessageLocation{text(value, "cell", path),
                         Point{integer<std::int64_t>(field(value, "x", path), path + ".x"),
                               integer<std::int64_t>(field(value, "y", path), path + ".y")}};
}

GeometryKind geometry_kind(const std::string& name, const std::string& path) {
  for (std::size_t i = 0; i < kGeometryNames.size(); ++i) {
    if (kGeometryNames[i] == name) {
      return static_cast<GeometryKind>(i);
    }
  }
  refuse(path, "unknown geometry kind");
}

Marker read_marker(const Json& value, const std::string& path) {
  Marker marker;
  marker.rule = text(value, "rule", path);
  marker.cell = text(value, "cell", path);
  const Json& layer = field(value, "layer", path);
  if (!layer.is_null()) {
    if (!layer.is_array() || layer.size() != 2) {
      refuse(path + ".layer", "expected [layer, datatype]");
    }
    marker.layer = LayerPair{integer<std::int32_t>(layer[0], path + ".layer"),
                             integer<std::int32_t>(layer[1], path + ".layer")};
  }
  const Json& geometry = field(value, "geometry", path);
  const std::string gpath = path + ".geometry";
  marker.geometry.kind = geometry_kind(text(geometry, "kind", gpath), gpath + ".kind");
  for (const auto& p : array(geometry, "points", gpath)) {
    marker.geometry.points.push_back(read_point(p, gpath + ".points"));
  }
  marker.geometry.width = integer<std::int64_t>(field(geometry, "width", gpath), gpath + ".width");
  marker.geometry.text = text(geometry, "text", gpath);
  return marker;
}

void read_item_lists(const Json& value, const std::string& path, ItemResult& item) {
  for (const auto& m : array(value, "messages", path)) {
    item.messages.push_back(
        Message{text(m, "code", path + ".messages"), text(m, "text", path + ".messages"),
                read_location(field(m, "location", path + ".messages"), path + ".messages.location")});
  }
  for (const auto& marker : array(value, "markers", path)) {
    item.markers.push_back(read_marker(marker, path + ".markers"));
  }
  for (const auto& evidence : array(value, "evidence", path)) {
    if (!evidence.is_string()) {
      refuse(path + ".evidence", "expected strings");
    }
    item.evidence.push_back(evidence.get<std::string>());
  }
  const Json& fingerprint = field(value, "fingerprint", path);
  if (!fingerprint.is_object()) {
    refuse(path + ".fingerprint", "expected an object");
  }
  for (const auto& [name, entry] : fingerprint.items()) {
    if (!entry.is_string()) {
      refuse(path + ".fingerprint", "expected string values");
    }
    item.fingerprint.set(name, entry.get<std::string>());
  }
}

ItemResult read_item(const Json& value, const std::string& path) {
  ItemResult item;
  item.id = text(value, "id", path);
  item.title = text(value, "title", path);
  item.category = enum_field(value, "category", path, &parse_category);
  item.severity = enum_field(value, "severity", path, &parse_severity);
  item.program_name = text(value, "program_name", path);
  item.waivable = boolean(value, "waivable", path);
  item.result = enum_field(value, "result", path, &parse_result);
  // `result` is what the reports show (`waived` for a covered failure,
  // Q-TAPEOUT-321); `evaluated_result`, when present, is what the run found.
  if (value.contains("evaluated_result")) {
    const Result shown = item.result;
    item.result = enum_field(value, "evaluated_result", path, &parse_result);
    if (shown != item.result && shown != Result::waived) {
      refuse(path + ".result", "differs from evaluated_result");
    }
  }
  read_item_lists(value, path, item);
  item.unlisted_markers = integer<std::uint64_t>(field(value, "unlisted_markers", path), path + ".unlisted_markers");
  item.timing.duration = duration(field(value, "timing", path), path + ".timing");
  return item;
}

void read_header(const Json& doc, RunResult& run) {
  const Json& input = field(doc, "input", "");
  run.input_name = text(input, "name", "input");
  run.input_size = integer<std::uint64_t>(field(input, "size", "input"), "input.size");
  run.key.input_sha256 = text(input, "sha256", "input");
  if (const Json& inner = field(input, "decompressed_sha256", "input"); !inner.is_null()) {
    run.key.decompressed_sha256 = text(input, "decompressed_sha256", "input");
  }
  const Json& pdk = field(doc, "pdk", "");
  run.key.pdk = PdkPin{text(pdk, "family", "pdk"), text(pdk, "variant", "pdk"), text(pdk, "version_hash", "pdk")};
  const Json& profile = field(doc, "profile", "");
  run.key.profile = ProfileRef{text(profile, "id", "profile"),
                               integer<std::uint32_t>(field(profile, "version", "profile"), "profile.version")};
  run.hefesto_version = text(doc, "hefesto_version", "");
  run.top = text(doc, "top", "");
  run.state = enum_field(doc, "state", "", &parse_run_state);
  run.incomplete_reason = text(doc, "incomplete_reason", "");
  const Json& timing = field(doc, "timing", "");
  run.timing = RunTiming{text(timing, "started", "timing"), text(timing, "finished", "timing"),
                         duration(timing, "timing"), text(timing, "host", "timing")};
}

ResultsFile read_document(const Json& doc) {
  if (!doc.is_object() || doc.find("schema") == doc.end() || doc["schema"] != 1) {
    refuse("schema", "expected 1");
  }
  ResultsFile file;
  file.run.run_id = text(doc, "run_id", "");
  if (!is_valid_run_id(file.run.run_id)) {
    refuse("run_id", "invalid run id");
  }
  read_header(doc, file.run);
  file.ready = boolean(doc, "ready", "");
  for (const auto& id : array(doc, "blocking", "")) {
    if (!id.is_string()) {
      refuse("blocking", "expected strings");
    }
    file.blocking.push_back(id.get<std::string>());
  }
  const Json& items = array(doc, "items", "");
  for (std::size_t i = 0; i < items.size(); ++i) {
    file.run.items.push_back(read_item(items[i], "items[" + std::to_string(i) + "]"));
  }
  return file;
}

}  // namespace

void write_results_json(const RunResult& run, const ChecklistProfile& profile, const WaiverEvaluation& waivers,
                        std::ostream& out) {
  out << run_json(run, profile, waivers).dump(2, ' ', false, nlohmann::json::error_handler_t::replace) << '\n';
}

diag::Outcome<ResultsFile> read_results_json(std::string_view json, const ResultsLimits& limits) {
  if (json.size() > limits.max_bytes) {
    return diag::make(report_codes::kTooLarge,
                      "results.json is over the limit of " + std::to_string(limits.max_bytes) + " bytes");
  }
  if (detail::json_too_deep(json)) {
    return diag::make(report_codes::kResults, "results.json nests deeper than " +
                                                  std::to_string(detail::kMaxJsonDepth) + " levels");
  }
  const Json doc = Json::parse(json, nullptr, false);
  if (doc.is_discarded()) {
    return diag::make(report_codes::kResults, "results.json is not valid JSON");
  }
  try {
    return read_document(doc);
  } catch (const Refusal& refusal) {
    return diag::make(report_codes::kResults, "results.json: " + refusal.text);
  } catch (const nlohmann::json::exception& error) {
    return diag::make(report_codes::kResults, std::string{"results.json: "} + error.what());
  }
}

diag::Outcome<ResultsFile> load_results_json(platform::FileSystem& files, const platform::Path& path,
                                             const ResultsLimits& limits) {
  auto text = files.read_at_most(path, limits.max_bytes + 1);
  if (!text.ok()) {
    return text.error();
  }
  return read_results_json(text.value(), limits);
}

diag::Status write_reports(const RunFolder& folder, const RunResult& run, const ChecklistProfile& profile,
                           const WaiverEvaluation& waivers) {
  std::ostringstream json;
  write_results_json(run, profile, waivers, json);
  std::ostringstream md;
  write_results_md(run, profile, waivers, md);
  std::ostringstream xml;
  write_results_xml(run, profile, waivers, xml);
  for (const auto& [name, data] : {std::pair{"results.json", json.str()}, std::pair{"results.md", md.str()},
                                   std::pair{"results.xml", xml.str()}}) {
    auto status = folder.write_atomic(name, data);
    if (!status.ok()) {
      return status;
    }
  }
  return diag::Done{};
}

}  // namespace hefesto::tapeout::signoff
