// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Review notes (vis/notes.hpp).
//
// Owner: VIS.

#include "hefesto/reliability/vis/notes.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/app/settings_layers.hpp"
#include "hefesto/reliability/codes.hpp"

namespace hefesto::reliability {

namespace {

using json = nlohmann::json;

/// Coordinates beyond this (in µm) do not occur; a file's are clamped.
constexpr double kMaxUm = 1e9;

std::int64_t hundredths(double um) {
  return std::llround(std::clamp(um, -kMaxUm, kMaxUm) * 100.0);
}

diag::Diagnostic malformed(std::size_t index, const std::string& why) {
  return diag::make_native(codes::kVisUnreadable, "review.json: note " + std::to_string(index) + ": " + why);
}

diag::Diagnostic too_large(const Limits& limits) {
  return diag::make_native(codes::kLimitReviewFile, "review.json is larger than the limit of " +
                                                        std::to_string(limits.review_file_bytes) + " bytes");
}

bool text_member(const json& object, const char* name, std::string& out) {
  const auto it = object.find(name);
  if (it == object.end() || !it->is_string()) {
    return false;
  }
  out = it->get<std::string>();
  return true;
}

bool read_key(const json& note, NoteKey& key) {
  const auto k = note.find("key");
  if (k == note.end() || !k->is_object()) {
    return false;
  }
  const auto box = k->find("box");
  if (box == k->end() || !box->is_array() || box->size() != key.box.size()) {
    return false;
  }
  for (std::size_t i = 0; i < key.box.size(); ++i) {
    if (!(*box)[i].is_number()) {
      return false;
    }
    key.box[i] = hundredths((*box)[i].get<double>());
  }
  return text_member(*k, "net", key.net) && text_member(*k, "layer", key.layer) && text_member(*k, "rule", key.rule_id);
}

std::optional<ReviewNote> read_note(const json& value) {
  ReviewNote n;
  if (!value.is_object() || !read_key(value, n.key) || !text_member(value, "status", n.status) ||
      !text_member(value, "comment", n.comment) || !text_member(value, "author", n.author) ||
      !text_member(value, "time", n.time)) {
    return std::nullopt;
  }
  return n;
}

json to_json(const ReviewNote& n) {
  json box = json::array();
  for (const std::int64_t v : n.key.box) {
    box.push_back(static_cast<double>(v) / 100.0);
  }
  return json{{"key", {{"net", n.key.net}, {"layer", n.key.layer}, {"rule", n.key.rule_id}, {"box", std::move(box)}}},
              {"status", n.status},
              {"comment", n.comment},
              {"author", n.author},
              {"time", n.time}};
}

/// The notes of a run folder; none when it has no `review.json`.
diag::Outcome<std::vector<ReviewNote>> read_notes(platform::FileSystem& files, const platform::Path& folder,
                                                  const Limits& limits) {
  const platform::Path path = folder / "review.json";
  if (!files.exists(path)) {
    return std::vector<ReviewNote>{};
  }
  auto text = files.read_at_most(path, limits.review_file_bytes + 1);
  if (!text.ok()) {
    return diag::make_native(codes::kVisUnreadable, "cannot read " + path.generic_string());
  }
  return parse_notes(text.value(), limits);
}

/// Adds the notes of `wanted` keys to `out` and takes them off `wanted`.
void take_notes(std::vector<ReviewNote> notes, const std::string& from_run, std::set<NoteKey>& wanted,
                std::map<NoteKey, ShownNote>& out) {
  for (ReviewNote& n : notes) {
    if (wanted.erase(n.key) > 0) {
      const NoteKey key = n.key;
      out.emplace(key, ShownNote{std::move(n), from_run});
    }
  }
}

}  // namespace

NoteKey note_key(const BrowserRow& row) {
  return NoteKey{row.net,
                 row.device.empty() ? row.layer : row.device,
                 row.rule_id,
                 {hundredths(row.box.x1), hundredths(row.box.y1), hundredths(row.box.x2), hundredths(row.box.y2)}};
}

std::string review_author(const app::SettingsStack& settings) {
  constexpr std::size_t kMaxBytes = 256;
  const std::string value = settings.value_in(app::SettingLayer::user, app::kReviewAuthor).value_or("");
  const auto control = [](char c) { return static_cast<unsigned char>(c) < 0x20U || c == '\x7f'; };
  if (value.size() > kMaxBytes || std::any_of(value.begin(), value.end(), control)) {
    return {};
  }
  const std::size_t first = value.find_first_not_of(' ');
  return first == std::string::npos ? std::string{} : value.substr(first, value.find_last_not_of(' ') - first + 1);
}

diag::Outcome<std::vector<ReviewNote>> parse_notes(std::string_view text, const Limits& limits) {
  if (text.size() > limits.review_file_bytes) {
    return too_large(limits);
  }
  const json doc = json::parse(text, nullptr, false);
  if (!doc.is_array()) {
    return diag::make_native(codes::kVisUnreadable, "review.json is not a JSON array");
  }
  std::vector<ReviewNote> out;
  for (const json& value : doc) {
    auto note = read_note(value);
    if (!note) {
      return malformed(out.size(), "expected key, status, comment, author and time");
    }
    out.push_back(std::move(*note));
  }
  return out;
}

std::string render_notes(const std::vector<ReviewNote>& notes) {
  std::vector<ReviewNote> sorted = notes;
  std::stable_sort(sorted.begin(), sorted.end(),
                   [](const ReviewNote& a, const ReviewNote& b) { return a.key < b.key; });
  json doc = json::array();
  for (const ReviewNote& n : sorted) {
    doc.push_back(to_json(n));
  }
  // A comment that is not UTF-8 is stored with replacement characters.
  return doc.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

diag::Outcome<std::map<NoteKey, ShownNote>> shown_notes(platform::FileSystem& files, const StoredRun& run,
                                                        const std::vector<BrowserRow>& rows, const Limits& limits) {
  std::set<NoteKey> wanted;
  for (const BrowserRow& r : rows) {
    wanted.insert(note_key(r));
  }
  std::map<NoteKey, ShownNote> out;
  auto own = read_notes(files, run.folder, limits);
  if (!own.ok()) {
    return own.error();
  }
  take_notes(std::move(own).value(), {}, wanted, out);
  const platform::Path root = run.folder.parent_path();
  bool earlier = false;  // list_runs gives the newest first
  for (const std::string& id : list_runs(files, root, run.cell, run.kind)) {
    if (wanted.empty()) {
      break;
    }
    if (earlier) {
      auto notes = read_notes(files, root / id, limits);
      take_notes(notes.ok() ? std::move(notes).value() : std::vector<ReviewNote>{}, id, wanted, out);
    }
    earlier = earlier || id == run.id;
  }
  return out;
}

diag::Status mark_reviewed(platform::FileSystem& files, const StoredRun& run, const BrowserRow& row,
                           std::string comment, const app::SettingsStack& settings,
                           std::chrono::system_clock::time_point now,
                           const Limits& limits) {
  auto notes = read_notes(files, run.folder, limits);
  if (!notes.ok()) {
    return notes.error();
  }
  ReviewNote note{note_key(row), "reviewed", std::move(comment), review_author(settings), iso8601_utc(now)};
  std::erase_if(notes.value(), [&](const ReviewNote& n) { return n.key == note.key; });
  notes.value().push_back(std::move(note));
  const std::string text = render_notes(notes.value());
  if (text.size() > limits.review_file_bytes) {
    return too_large(limits);
  }
  const platform::Path path = run.folder / "review.json";
  if (!files.write_atomic(path, text).ok()) {
    return diag::make_native(codes::kStoreWrite, "cannot write " + path.generic_string());
  }
  return diag::Done{};
}

}  // namespace hefesto::reliability
