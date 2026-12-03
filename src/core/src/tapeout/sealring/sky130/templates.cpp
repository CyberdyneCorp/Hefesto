// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "sky130 seal ring assembly": the templates read from the pinned PDK
// (Q-TAPEOUT-35) under the caps of design D13, stretched in memory by the
// reference's token substitution and slot-array rewrite, and the two top
// cells it writes. Text in, text out: nothing is written here.
// (open_pdks ref: sky130/custom/scripts/seal_ring_generator/
// sky130_gen_sealring.py:63-79, 142-296)
// Owner: SKY.

#include <string>

#include "hefesto/tapeout/sealring/sky130/sky130.hpp"

namespace hefesto::tapeout::sealring::sky130 {

namespace {

// The technology the reference's abstract views name for every variant
// (sky130_gen_sealring.py:263 and the corner abstract template).
constexpr std::string_view kReferenceTech = "sky130A";

// The corner abstract with its `tech` header line naming `tech` (unchanged
// when it already does, so magic-compat ON keeps the template's text).
std::string with_tech(std::string text, std::string_view tech) {
  const std::string from = "magic\ntech " + std::string{kReferenceTech} + "\n";
  if (tech != kReferenceTech && text.starts_with(from)) {
    text.replace(0, from.size(), "magic\ntech " + std::string{tech} + "\n");
  }
  return text;
}

// Python's str.splitlines() boundaries (after the universal-newline read,
// so "\r" and "\r\n" too): the length of the line break at `i`, 0 if none.
std::size_t line_break(std::string_view text, std::size_t i) {
  const char c = text[i];
  if (c == '\r') {
    return i + 1 < text.size() && text[i + 1] == '\n' ? 2 : 1;
  }
  if (c == '\n' || c == '\v' || c == '\f' || c == '\x1c' || c == '\x1d' || c == '\x1e') {
    return 1;
  }
  const std::string_view rest = text.substr(i);
  if (rest.starts_with("\xc2\x85")) {
    return 2;
  }
  return rest.starts_with("\xe2\x80\xa8") || rest.starts_with("\xe2\x80\xa9") ? 3 : 0;
}

// The lines of `text` as str.read().splitlines() gives them.
std::vector<std::string_view> split_lines(std::string_view text) {
  std::vector<std::string_view> lines;
  std::size_t start = 0;
  std::size_t i = 0;
  while (i < text.size()) {
    const std::size_t brk = line_break(text, i);
    if (brk == 0) {
      ++i;
      continue;
    }
    lines.push_back(text.substr(start, i - start));
    i += brk;
    start = i;
  }
  if (start < text.size()) {
    lines.push_back(text.substr(start));
  }
  return lines;
}

// re.sub(token, value, line) for a literal token.
std::string replace_all(std::string line, std::string_view token, std::string_view value) {
  if (token.empty()) {
    return line;
  }
  std::size_t at = 0;
  while ((at = line.find(token, at)) != std::string::npos) {
    line.replace(at, token.size(), value);
    at += value.size();
  }
  return line;
}

std::string use_lines(std::string_view cell, std::string_view id, std::string_view stamp, std::string_view transform,
                      std::string_view box) {
  std::string out = "use " + std::string{cell} + " " + std::string{id} + "\n";
  out += "timestamp " + std::string{stamp} + "\n";
  out += "transform " + std::string{transform} + "\n";
  out += "box " + std::string{box} + "\n";
  return out;
}

std::string str(std::int64_t v) {
  return std::to_string(v);
}

}  // namespace

const std::string* Templates::find(std::string_view name) const {
  for (const auto& [cell, text] : cells) {
    if (cell == name) {
      return &text;
    }
  }
  return nullptr;
}

diag::Outcome<Templates> read_templates(platform::FileSystem& fs, const PdkPaths& pdk) {
  const platform::Path dir = template_dir(pdk);
  limits::FileBudget budget;
  Templates out;
  std::vector<std::string_view> names(kPolygons.begin(), kPolygons.end());
  for (const std::string_view name : {kNikon, kSlots, kSlotsArray, kCorner, kCornerAbstract}) {
    names.push_back(name);
  }
  for (const std::string_view name : names) {
    auto text = limits::read_capped(fs, dir / (std::string{name} + ".mag"), budget);
    if (!text) {
      return text.error();
    }
    out.cells.emplace_back(std::string{name}, std::move(text).value());
  }
  auto tech = limits::read_capped(fs, dir / std::string{kTechFile}, budget);
  if (!tech) {
    return tech.error();
  }
  out.tech = std::move(tech).value();
  return out;
}

std::string substitute_tokens(std::string_view text, const std::vector<std::pair<std::string, std::string>>& tokens) {
  std::string out;
  out.reserve(text.size() + text.size() / 8);
  for (const std::string_view line : split_lines(text)) {
    std::string next{line};
    for (const auto& [token, value] : tokens) {
      next = replace_all(std::move(next), token, value);
    }
    out += next;
    out += '\n';
  }
  return out;
}

std::string rewrite_slot_arrays(std::string_view text, std::int64_t nslots_x, std::int64_t nslots_y) {
  std::string out;
  bool slots_x = false;
  for (const std::string_view line : split_lines(text)) {
    if (line.find("slots_X") != std::string_view::npos) {
      slots_x = true;
      out += line;
    } else if (line.find("array 0") != std::string_view::npos) {
      out += "array 0 " + str(slots_x ? nslots_x : nslots_y) + " 5000 0 0 430";
    } else {
      out += line;
    }
    out += '\n';
  }
  return out;
}

std::string gds_top_text(const Sky130Dims& d) {
  const std::string box = "-30480 -30480 " + str(d.swidth) + " " + str(d.sheight);
  const std::string slots_box = "285 285 " + str(d.swidth) + " " + str(d.sheight);
  const std::string mirror_x = "-1 0 " + str(d.dwidth) + " 0 1 0";
  const std::string mirror_y = "1 0 0 0 -1 " + str(d.dheight);
  const std::string mirror_xy = "-1 0 " + str(d.dwidth) + " 0 -1 " + str(d.dheight);
  std::string out = "magic\ntech sky130seal_ring\nmagscale 1 2\ntimestamp 1584630000\n";
  out += use_lines(kCorner, "seal_ring_corner_0", "1584562315", "1 0 0 0 1 0", box);
  out += use_lines(kCorner, "seal_ring_corner_3", "1584562315", mirror_x, box);
  out += use_lines(kCorner, "seal_ring_corner_1", "1584562315", mirror_y, box);
  out += use_lines(kCorner, "seal_ring_corner_2", "1584562315", mirror_xy, box);
  out += use_lines(kSlotsArray, "seal_ring_slots_array_0", "1584629764", "1 0 0 0 1 0", slots_box);
  out += use_lines(kSlotsArray, "seal_ring_slots_array_1", "1584629764", mirror_xy, slots_box);
  out += "<< end >>\n";
  return out;
}

std::string abstract_top_text(const Sky130Dims& d, std::string_view variant) {
  const std::string box = "0 0 " + str(d.qwidth) + " " + str(d.qheight);
  const std::string x = str(d.swidth);
  const std::string y = str(d.sheight);
  std::string out = "magic\ntech " + std::string{variant} + "\ntimestamp 1584566829\n";
  out += use_lines(kCornerAbstract, "seal_ring_corner_abstract_0", "1584566221", "1 0 0 0 1 0", box);
  out += use_lines(kCornerAbstract, "seal_ring_corner_abstract_3", "1584566221", "-1 0 " + x + " 0 1 0", box);
  out += use_lines(kCornerAbstract, "seal_ring_corner_abstract_1", "1584566221", "1 0 0 0 -1 " + y, box);
  out += use_lines(kCornerAbstract, "seal_ring_corner_abstract_2", "1584566221", "-1 0 " + x + " 0 -1 " + y, box);
  out += "<< properties >>\n";
  out += "string LEFview no_prefix\n";
  out += "string GDS_FILE advSeal_6um_gen.gds\n";
  out += "string GDS_START 0\n";
  out += "string FIXED_BBOX 0 0 " + x + " " + y + "\n";
  out += "<< end >>\n";
  return out;
}

std::string_view abstract_tech(std::string_view variant, bool magic_compat) {
  return magic_compat ? std::string_view{kReferenceTech} : variant;
}

StretchedCells stretch(const Templates& templates, const Sky130Dims& d, std::string_view variant) {
  const std::vector<std::pair<std::string, std::string>> polygon_tokens = {
      {"51200", str(d.swidth)}, {"51210", str(d.sheight)}, {"256000", str(d.swidthx5)}};
  const std::vector<std::pair<std::string, std::string>> corner_tokens = {{"51200", str(d.swidth)},
                                                                          {"51210", str(d.sheight)}};
  const std::vector<std::pair<std::string, std::string>> abstract_tokens = {{"25600", str(d.qwidth)},
                                                                            {"25605", str(d.qheight)}};
  StretchedCells out;
  for (const auto& [name, text] : templates.cells) {
    if (name == kCornerAbstract) {
      out.corner_abstract = with_tech(substitute_tokens(text, abstract_tokens), variant);
    } else if (name == kSlotsArray) {
      out.cells.emplace_back(name, rewrite_slot_arrays(text, d.nslots_x, d.nslots_y));
    } else if (name == kCorner) {
      out.cells.emplace_back(name, substitute_tokens(text, corner_tokens));
    } else if (name.starts_with("sr_polygon")) {
      out.cells.emplace_back(name, substitute_tokens(text, polygon_tokens));
    } else {
      out.cells.emplace_back(name, text);  // copied unchanged (nikon_sealring_shape, sealring_slots)
    }
  }
  out.top = gds_top_text(d);
  out.abstract_top = abstract_top_text(d, variant);
  return out;
}

}  // namespace hefesto::tapeout::sealring::sky130
