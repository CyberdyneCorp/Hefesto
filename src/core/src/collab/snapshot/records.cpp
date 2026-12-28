// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The record sections of the snapshot reader: labels and ports, elements
// and properties (capability cell-file-format "Label records", "Port
// records", "Element records", "Properties section records"). A malformed
// record is skipped with cell-file-format's message and reading continues.
// Only what the diff compares is kept; values that "Coordinate scaling on
// read" scales are kept as integers so that rescale() can put them on the
// common grid.
//
// Owner: SNAPSHOT.

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "reader_detail.hpp"

namespace hefesto::collab::snapshot_detail {

namespace {

// `rlabel <layer> [s] x1 y1 x2 y2 pos text`; `flabel` adds font size rot ox
// oy before the text. Returns false for a malformed record.
bool parse_rect_label(std::string_view line, bool font_label, LabelRec& label) {
  const auto w = words(line);
  if (w.size() < 3) {
    return false;
  }
  label.type = std::string{w[1]};
  std::size_t at = 2;
  if (w[2].starts_with('s')) {
    label.sticky = true;
    at = 3;
  }
  std::int64_t v[5] = {0, 0, 0, 0, 0};
  if (!to_ints(w, at, 5, v)) {
    return false;
  }
  label.rect = {v[0], v[1], v[2], v[3]};
  label.position = static_cast<int>(v[4]);
  at += 5;
  if (font_label) {
    std::int64_t f[4] = {0, 0, 0, 0};
    if (w.size() < at + 5 || !to_ints(w, at + 1, 4, f)) {
      return false;
    }
    label.font = std::string{w[at]};
    label.size = f[0];
    label.rotation = static_cast<int>(f[1]);
    label.offset_x = f[2];
    label.offset_y = f[3];
    at += 5;
  }
  label.text = std::string{rest_after(line, at)};
  return !label.text.empty();
}

// `label <layer> x y pos text`: a point label.
bool parse_point_label(std::string_view line, LabelRec& label) {
  const auto w = words(line);
  std::int64_t v[3] = {0, 0, 0};
  if (w.size() < 6 || !to_ints(w, 2, 3, v)) {
    return false;
  }
  label.type = std::string{w[1]};
  label.rect = {v[0], v[1], v[0], v[1]};
  label.position = static_cast<int>(v[2]);
  label.text = std::string{rest_after(line, 5)};
  return true;
}

// `port <index> <dirs> [<use> <class> [<shape>]]` on the label before it.
bool parse_port(std::string_view line, std::vector<LabelRec>& labels) {
  const auto w = words(line);
  std::int64_t index = 0;
  if (labels.empty() || labels.back().is_port || w.size() < 3 || w.size() > 6 || !to_ints(w, 1, 1, &index)) {
    return false;
  }
  LabelRec& label = labels.back();
  label.is_port = true;
  label.port_index = static_cast<int>(index);
  std::string attrs;
  for (std::size_t k = 2; k < w.size(); ++k) {
    attrs += (k > 2 ? " " : "") + std::string{w[k]};
  }
  label.port_attrs = std::move(attrs);
  return true;
}

std::string_view label_kind(char first) {
  switch (first) {
    case 'r':
      return "rlabel";
    case 'f':
      return "flabel";
    case 'p':
      return "port";
    default:
      return "label";
  }
}

bool read_label_record(std::string_view line, std::vector<LabelRec>& labels) {
  if (line.front() == 'p') {
    return parse_port(line, labels);
  }
  LabelRec label;
  const bool ok = line.front() == 'l' ? parse_point_label(line, label) : parse_rect_label(line, line.front() == 'f', label);
  if (ok) {
    labels.push_back(std::move(label));
  }
  return ok;
}

// `rectangle|line <name> <styles> x1 y1 x2 y2 [flags]`, `text <name>
// <styles> x y "text" [flags]`.
bool parse_element(std::string_view line, std::string& name, ElementRec& element) {
  const auto w = words(line);
  const bool text = w[0] == "text";
  const std::size_t count = text ? 2 : 4;
  if (w.size() < 3 + count || (!text && w[0] != "rectangle" && w[0] != "line")) {
    return false;
  }
  element.coords.assign(count, 0);
  if (!to_ints(w, 3, count, element.coords.data())) {
    return false;
  }
  name = std::string{w[1]};
  element.kind = std::string{w[0]};
  element.styles = std::string{w[2]};
  element.rest = std::string{rest_after(line, 3 + count)};
  return true;
}

constexpr std::array<std::string_view, 4> kPropertyTypes = {"string", "integer", "dimension", "double"};

// Magic's case-insensitive unique-prefix lookup of the property type; -1
// when it matches none or several.
int property_type(std::string_view word) {
  int found = -1;
  for (std::size_t i = 0; i < kPropertyTypes.size(); ++i) {
    const std::string_view name = kPropertyTypes[i];
    const bool prefix = word.size() <= name.size() &&
                        std::equal(word.begin(), word.end(), name.begin(), [](char a, char b) {
                          return std::tolower(static_cast<unsigned char>(a)) == b;
                        });
    if (prefix && word.size() == name.size()) {
      return static_cast<int>(i);
    }
    if (prefix) {
      found = found == -1 ? static_cast<int>(i) : -2;
    }
  }
  return found < 0 ? -1 : found;
}

// The values that "Coordinate scaling on read" scales: every `dimension`
// value, and FIXED_BBOX, OBS_BBOX and MASKHINTS_* strings of integers.
bool scaled_property(std::string_view type, std::string_view key) {
  return type == "dimension" || key == "FIXED_BBOX" || key == "OBS_BBOX" || key.starts_with("MASKHINTS_");
}

void fill_numbers(PropertyRec& property) {
  std::vector<std::int64_t> numbers;
  for (const std::string_view word : words(property.value)) {
    const auto v = to_int(word);
    if (!v) {
      return;  // kept as a string, compared as written
    }
    numbers.push_back(*v);
  }
  property.scaled = true;
  property.numbers = std::move(numbers);
}

}  // namespace

void read_labels(Lines& lines, ReadState& state) {
  for (auto line = lines.peek(); line; line = lines.peek()) {
    const char first = line->front();
    if (first != 'r' && first != 'f' && first != 'p' && first != 'l') {
      return;
    }
    if (!read_label_record(*line, state.snapshot.labels)) {
      state.warn("Skipping bad \"" + std::string{label_kind(first)} + "\" line: " + std::string{*line});
    }
    lines.next();
  }
}

void read_elements(Lines& lines, ReadState& state) {
  for (auto line = lines.peek(); line; line = lines.peek()) {
    const char first = line->front();
    if (first != 'r' && first != 'l' && first != 't') {
      return;
    }
    std::string name;
    ElementRec element;
    if (parse_element(*line, name, element)) {
      state.snapshot.elements[name] = std::move(element);
    } else {
      state.warn("Skipping bad \"" + std::string{words(*line)[0]} + "\" element line: " + std::string{*line});
    }
    lines.next();
  }
}

void read_properties(Lines& lines, ReadState& state) {
  for (auto line = lines.peek(); line; line = lines.peek()) {
    const auto w = words(*line);
    const int type = property_type(w[0]);
    if (type < 0) {
      return;  // ends the section; the line is read as a body line
    }
    if (w.size() < 3) {
      state.warn("Skipping bad property line: " + std::string{*line});
      lines.next();
      continue;
    }
    PropertyRec property;
    property.type = std::string{kPropertyTypes[static_cast<std::size_t>(type)]};
    property.value = std::string{rest_after(*line, 2)};
    if (scaled_property(property.type, w[1])) {
      fill_numbers(property);
    }
    state.snapshot.properties[std::string{w[1]}] = std::move(property);
    lines.next();
  }
}

}  // namespace hefesto::collab::snapshot_detail
