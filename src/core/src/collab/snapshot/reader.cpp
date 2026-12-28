// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The snapshot reader: the cell-file grammar of capability cell-file-format
// ("Overall file grammar", "Header parsing", "Body section dispatch",
// "Rectangle and triangle records", "Use block parsing", "Instance
// identifiers on read", "Format errors and partial reads") read into the
// technology-free snapshot (openspec/changes/m10-diff-collab design D5).
// The messages are cell-file-format's. Paint is kept per written type name;
// no tile plane is built.
//
// Owner: SNAPSHOT.

#include "hefesto/collab/snapshot/snapshot.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/regions/region.hpp"
#include "reader_detail.hpp"

namespace hefesto::collab {

std::string_view corner_name(Corner corner) noexcept {
  switch (corner) {
    case Corner::nw:
      return "nw";
    case Corner::sw:
      return "sw";
    case Corner::se:
      return "se";
    case Corner::ne:
      return "ne";
  }
  return "nw";
}

Snapshot empty_snapshot(std::string cell) {
  Snapshot s;
  s.cell = std::move(cell);
  return s;
}

namespace snapshot_detail {

std::optional<std::string_view> Lines::peek() {
  while (!pending_) {
    if (pos_ >= text_.size()) {
      return std::nullopt;
    }
    const std::size_t end = std::min(text_.find('\n', pos_), text_.size());
    std::string line{text_.substr(pos_, end - pos_)};
    pos_ = end + 1;
    ++line_;
    std::erase(line, '\r');
    if (line.find_first_not_of(" \t") != std::string::npos && line.front() != '#') {
      pending_ = std::move(line);
    }
  }
  return std::string_view{*pending_};
}

std::vector<std::string_view> words(std::string_view line) {
  std::vector<std::string_view> out;
  std::size_t i = 0;
  while (i < line.size()) {
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
      ++i;
    }
    const std::size_t start = i;
    while (i < line.size() && line[i] != ' ' && line[i] != '\t') {
      ++i;
    }
    if (i > start) {
      out.push_back(line.substr(start, i - start));
    }
  }
  return out;
}

std::string_view rest_after(std::string_view line, std::size_t n) {
  std::size_t i = 0;
  for (std::size_t k = 0; k < n; ++k) {
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
      ++i;
    }
    if (i >= line.size()) {
      return {};
    }
    while (i < line.size() && line[i] != ' ' && line[i] != '\t') {
      ++i;
    }
  }
  while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
    ++i;
  }
  return line.substr(std::min(i, line.size()));
}

std::optional<std::int64_t> to_int(std::string_view word) {
  std::int64_t v = 0;
  const auto [end, ec] = std::from_chars(word.data(), word.data() + word.size(), v);
  if (ec != std::errc{} || end != word.data() + word.size()) {
    return std::nullopt;
  }
  return v;
}

bool to_ints(const std::vector<std::string_view>& w, std::size_t first, std::size_t count, std::int64_t* out) {
  if (w.size() < first + count) {
    return false;
  }
  for (std::size_t k = 0; k < count; ++k) {
    const auto v = to_int(w[first + k]);
    if (!v) {
      return false;
    }
    out[k] = *v;
  }
  return true;
}

void ReadState::format_error(std::string text) {
  diagnostics.push_back(diag::make(codes::kSnapFormat, std::move(text)));
  if (!snapshot.partial) {
    diagnostics.push_back(diag::make(codes::kSnapFormat, "File " + snapshot.cell + " contained format error"));
  }
  snapshot.partial = true;
}

void ReadState::warn(std::string text) {
  diag::Diagnostic d = diag::make(codes::kSnapRecord, std::move(text));
  d.severity = diag::Severity::warning;
  diagnostics.push_back(std::move(d));
}

}  // namespace snapshot_detail

namespace {

using snapshot_detail::Lines;
using snapshot_detail::ReadState;
using snapshot_detail::rest_after;
using snapshot_detail::to_int;
using snapshot_detail::to_ints;
using snapshot_detail::words;

std::int64_t gcd64(std::int64_t a, std::int64_t b) {
  while (b != 0) {
    a = std::exchange(b, a % b);
  }
  return a;
}

// "Header parsing" steps 3 and 4.
void read_scale_and_stamp(Lines& lines, ReadState& state) {
  auto line = lines.peek();
  if (line && line->starts_with('m')) {
    const auto w = words(*line);
    std::int64_t v[2] = {0, 0};
    if (line->starts_with("maxlabscale")) {
      state.warn("Deprecated keyword \"maxlabscale\" in input file.");
    } else if (!w.empty() && w[0] == "magscale" && to_ints(w, 1, 2, v) && v[0] > 0 && v[1] > 0) {
      const std::int64_t g = gcd64(v[0], v[1]);
      state.snapshot.grid = Grid{v[0] / g, v[1] / g};
      state.snapshot.has_magscale = true;
    } else if (!w.empty() && w[0] == "magscale") {
      state.warn("Expected two arguments to magscale;  ignoring");
    } else {
      state.warn("Expected magscale but got: " + std::string{*line});
    }
    lines.next();
    line = lines.peek();
  }
  if (line && line->starts_with('t')) {
    const auto w = words(*line);
    std::int64_t v = 0;
    if (w.size() >= 2 && w[0] == "timestamp" && to_ints(w, 1, 1, &v)) {
      state.snapshot.timestamp = v;
    } else {
      state.warn("Expected timestamp but got: " + std::string{*line});
    }
    lines.next();
  }
}

// "Header parsing"; false when the read cannot continue.
bool read_header(Lines& lines, ReadState& state) {
  const auto first = lines.peek();
  if (!first || !first->starts_with("magic")) {
    state.format_error("First line in file must be \"magic\"; instead saw: " + std::string{first.value_or("")});
    return false;
  }
  lines.next();
  const auto second = lines.peek();
  if (!second || second->starts_with('<')) {
    return true;
  }
  const auto w = words(*second);
  if (w.size() < 2 || w[0] != "tech") {
    state.format_error("Malformed \"tech\" line: " + std::string{*second});
    return false;
  }
  state.snapshot.tech = std::string{w[1].substr(0, 49)};
  lines.next();
  read_scale_and_stamp(lines, state);
  return true;
}

// Reads an integer at `i` the way Magic's fast scanner does: an optional
// `-` and decimal digits, no digits reading as 0.
std::int64_t scan_int(std::string_view s, std::size_t& i) {
  bool negative = false;
  if (i < s.size() && s[i] == '-') {
    negative = true;
    ++i;
  }
  // Magic does not check overflow; a crafted file saturates here instead
  // of overflowing (no file Magic writes comes near it).
  std::int64_t v = 0;
  while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
    if (__builtin_mul_overflow(v, 10, &v) || __builtin_add_overflow(v, s[i] - '0', &v)) {
      v = INT64_MAX;
    }
    ++i;
  }
  return negative ? -v : v;
}

bool is_space(char c) {
  return c == ' ' || c == '\t';
}

// "Rectangle and triangle records" with magic-compat ON: the fixed prefix
// skipped, four integers, a whitespace after each of the first three.
bool scan_record_magic(std::string_view line, std::int64_t* v, std::string_view& tail) {
  std::size_t i = line.front() == 'r' ? 5 : 4;
  for (int k = 0; k < 4; ++k) {
    if (k > 0) {
      if (i >= line.size() || !is_space(line[i])) {
        return false;
      }
      while (i < line.size() && is_space(line[i])) {
        ++i;
      }
    }
    v[k] = scan_int(line, i);
  }
  tail = line.substr(std::min(i, line.size()));
  return true;
}

// The same with magic-compat OFF: the record's own words.
bool scan_record_words(std::string_view line, std::int64_t* v, std::string_view& tail) {
  const auto w = words(line);
  const bool tri = line.front() == 't';
  if ((w[0] != "rect" && w[0] != "tri") || w.size() != (tri ? 6U : 5U) || !to_ints(w, 1, 4, v)) {
    return false;
  }
  tail = tri ? w[5] : std::string_view{};
  return true;
}

Corner corner_of(std::string_view tail) {
  const bool s = tail.find('s') != std::string_view::npos;
  const bool e = tail.find('e') != std::string_view::npos;
  if (s) {
    return e ? Corner::se : Corner::sw;
  }
  return e ? Corner::ne : Corner::nw;
}

// One `rect` or `tri` record of the section `type`; false on a format
// error or when the rectangle limit is reached.
bool read_paint_record(std::string_view line, TypePaint& paint, ReadState& state) {
  std::int64_t v[4] = {0, 0, 0, 0};
  std::string_view tail;
  const bool ok = state.options.magic_compat ? scan_record_magic(line, v, tail) : scan_record_words(line, v, tail);
  if (!ok) {
    state.format_error("Malformed paint record: " + std::string{line});
    return false;
  }
  if (++state.paint_records > state.options.limits.rects_per_cell) {
    state.diagnostics.push_back(diag::make(
        codes::kLimitRects, "Cell " + state.snapshot.cell + " has more than " +
                                std::to_string(state.options.limits.rects_per_cell) +
                                " rectangles (limit COLLAB-LIMIT-001, rectangles per side per cell, " +
                                std::to_string(state.options.limits.rects_per_cell) + "); nothing past it is read"));
    state.snapshot.truncated = true;
    return false;
  }
  const Box box{v[0], v[1], v[2], v[3]};
  if (box.l >= box.r || box.b >= box.t) {
    return true;  // a degenerate record is silently ignored
  }
  if (line.front() == 't') {
    paint.tris.push_back(Tri{box, corner_of(tail)});
  } else {
    paint.rects.push_back(box);
  }
  return true;
}

// A paint section: records until a line that does not start with `r` or `t`.
bool read_paint_section(Lines& lines, ReadState& state, std::string_view type) {
  TypePaint& paint = state.snapshot.paint[std::string{type}];
  for (auto line = lines.peek(); line && (line->front() == 'r' || line->front() == 't'); line = lines.peek()) {
    const std::string copy{*line};
    lines.next();
    if (!read_paint_record(copy, paint, state)) {
      return false;
    }
  }
  return true;
}

bool manhattan(const std::array<std::int64_t, 6>& t) {
  const bool rotated = t[0] == 0 && t[4] == 0 && (t[1] == 1 || t[1] == -1) && (t[3] == 1 || t[3] == -1);
  const bool straight = t[1] == 0 && t[3] == 0 && (t[0] == 1 || t[0] == -1) && (t[4] == 1 || t[4] == -1);
  return rotated || straight;
}

// The optional `array` and `timestamp` lines of a use block.
bool read_use_options(Lines& lines, ReadState& state, UseRec& use) {
  for (auto line = lines.peek(); line; line = lines.peek()) {
    const auto w = words(*line);
    if (w[0] == "array") {
      if (!to_ints(w, 1, 6, use.array.data())) {
        state.format_error("Malformed \"array\" line: " + std::string{*line});
        return false;
      }
      use.has_array = true;
    } else if (w[0] == "timestamp") {
      if (!to_ints(w, 1, 1, &use.timestamp)) {
        state.format_error("Malformed \"timestamp\" line: " + std::string{*line});
        return false;
      }
    } else {
      return true;
    }
    lines.next();
  }
  return true;
}

// The mandatory `transform` and `box` lines.
bool read_use_placement(Lines& lines, ReadState& state, UseRec& use) {
  auto line = lines.peek();
  auto w = line ? words(*line) : std::vector<std::string_view>{};
  if (!line || w[0] != "transform" || !to_ints(w, 1, 6, use.transform.data()) || !manhattan(use.transform)) {
    state.format_error("Malformed or illegal \"transform\" line: " + std::string{line.value_or("")});
    return false;
  }
  lines.next();
  line = lines.peek();
  w = line ? words(*line) : std::vector<std::string_view>{};
  std::int64_t b[4] = {0, 0, 0, 0};
  if (!line || w[0] != "box" || !to_ints(w, 1, 4, b)) {
    state.format_error("Malformed \"box\" line: " + std::string{line.value_or("")});
    return false;
  }
  use.box = Box{b[0], b[1], b[2], b[3]};
  lines.next();
  return true;
}

// "Use block parsing".
bool read_use_block(Lines& lines, ReadState& state, std::string_view use_line) {
  const auto w = words(use_line);
  if (w.size() < 2) {
    state.format_error("Malformed \"use\" line: " + std::string{use_line});
    return false;
  }
  UseRec use;
  use.child = std::string{w[1]};
  if (w.size() >= 3) {
    use.locked = w[2].starts_with('*');
    use.id = std::string{use.locked ? w[2].substr(1) : w[2]};
  }
  if (w.size() >= 4 && w[3].size() < 1024) {
    use.path = std::string{w[3]};
  }
  lines.next();
  if (!read_use_options(lines, state, use) || !read_use_placement(lines, state, use)) {
    return false;
  }
  state.snapshot.uses.push_back(std::move(use));
  return true;
}

enum class Section : std::uint8_t { paint, labels, elements, properties, end };

Section section_of(std::string_view token) {
  if (token == "labels") {
    return Section::labels;
  }
  if (token == "elements") {
    return Section::elements;
  }
  if (token == "properties") {
    return Section::properties;
  }
  return token == "end" ? Section::end : Section::paint;
}

// One section header line; false when the read ends (end, error, limit).
bool read_section(Lines& lines, ReadState& state, std::string_view header, bool& ended) {
  const auto w = words(header.substr(2));
  const std::string token = w.empty() ? std::string{} : std::string{w[0]};
  lines.next();
  switch (section_of(token)) {
    case Section::labels:
      snapshot_detail::read_labels(lines, state);
      return true;
    case Section::elements:
      snapshot_detail::read_elements(lines, state);
      return true;
    case Section::properties:
      snapshot_detail::read_properties(lines, state);
      return true;
    case Section::end:
      ended = true;
      return false;
    case Section::paint:
      return read_paint_section(lines, state, token);
  }
  return true;
}

// "Body section dispatch" until `<< end >>`, a format error or a limit.
void read_body(Lines& lines, ReadState& state) {
  bool ended = false;
  for (auto line = lines.peek(); line; line = lines.peek()) {
    const std::string copy{*line};
    if (copy.starts_with("<<")) {
      if (!read_section(lines, state, copy, ended)) {
        return;
      }
    } else if (copy.starts_with("use")) {
      if (!read_use_block(lines, state, copy)) {
        return;
      }
    } else {
      state.format_error("Expected \"use\" line but saw: " + copy);
      return;
    }
  }
  if (!ended) {
    state.format_error("Unexpected end of file in cell " + state.snapshot.cell);
  }
}

// "Instance identifiers on read": a repeated id is cleared (the later one,
// in file order), then every instance without an id gets <child>_<k>.
void unique_ids(std::vector<UseRec>& uses) {
  std::set<std::string, std::less<>> used;
  for (UseRec& use : uses) {
    if (!use.id.empty() && !used.insert(use.id).second) {
      use.id.clear();
    }
  }
  std::map<std::string, int, std::less<>> counter;
  for (UseRec& use : uses) {
    if (!use.id.empty()) {
      continue;
    }
    int& k = counter[use.child];
    while (used.contains(use.child + "_" + std::to_string(k))) {
      ++k;
    }
    use.id = use.child + "_" + std::to_string(k++);
    used.insert(use.id);
  }
}

void canonicalize(Snapshot& snapshot) {
  for (auto& [type, paint] : snapshot.paint) {
    paint.rects = regions::canonical(paint.rects);
    std::sort(paint.tris.begin(), paint.tris.end());
    paint.tris.erase(std::unique(paint.tris.begin(), paint.tris.end()), paint.tris.end());
  }
  std::erase_if(snapshot.paint, [](const auto& entry) { return entry.second.rects.empty() && entry.second.tris.empty(); });
}

}  // namespace

SnapshotRead read_snapshot(std::string_view mag_text, const ReadOptions& options) {
  ReadState state{options};
  Lines lines{mag_text};
  if (read_header(lines, state)) {
    read_body(lines, state);
  }
  unique_ids(state.snapshot.uses);
  canonicalize(state.snapshot);
  return SnapshotRead{std::move(state.snapshot), std::move(state.diagnostics)};
}

}  // namespace hefesto::collab
