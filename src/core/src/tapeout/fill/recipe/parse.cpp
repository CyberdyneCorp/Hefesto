// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The fill recipe and rule-set data file reader (capability
// tapeout-fill-and-density "Fill recipe and rule-set data", "Fill and
// density input limits"; Q-TAPEOUT-45, Q-TAPEOUT-46; design D15). Schema 1:
// unknown fields, a wrong schema, a missing required field, a wrong type or
// a value out of range reject the whole file with TAPEOUT-FILLGEN-002 (paths
// under /rule_sets: TAPEOUT-DENSITY-002), naming the file, the JSON path and
// the problem. Every limit is checked before the value is used; a count
// limit stops the load with TAPEOUT-FILLGEN-003 or TAPEOUT-DENSITY-007. The
// same in both magic-compat modes. The field layout is documented in
// assets/tapeout/fill/README.md.
//
// Owner: RECIPE.

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/recipe/catalog.hpp"

namespace hefesto::tapeout::fill {

namespace {

using json = nlohmann::json;

/// A rejected file: the JSON path, the problem, and whether it is a count
/// limit (which stops the load) rather than an invalid value.
struct FileError : std::runtime_error {
  FileError(std::string at, const std::string& problem, std::string_view limit_code = {})
      : std::runtime_error(problem), path(std::move(at)), limit(limit_code) {}
  std::string path;
  std::string_view limit;
};

[[noreturn]] void fail(const std::string& path, const std::string& problem) {
  throw FileError(path, problem);
}

[[noreturn]] void fail_limit(std::string_view code, const std::string& path, const std::string& problem) {
  throw FileError(path, problem, code);
}

// JSON pointer escaping of one reference token (RFC 6901).
std::string escape_token(std::string_view key) {
  std::string out;
  for (const char c : key) {
    if (c == '~') {
      out += "~0";
    } else if (c == '/') {
      out += "~1";
    } else {
      out += c;
    }
  }
  return out;
}

std::string child(const std::string& path, std::string_view key) {
  return path + "/" + escape_token(key);
}

std::string child(const std::string& path, std::size_t index) {
  return path + "/" + std::to_string(index);
}

// The deepest nesting of arrays and objects, strings skipped.
std::size_t nesting_depth(std::string_view text) {
  std::size_t depth = 0;
  std::size_t deepest = 0;
  bool in_string = false;
  bool escaped = false;
  for (const char c : text) {
    if (in_string) {
      in_string = escaped || c != '"';
      escaped = !escaped && c == '\\';
      continue;
    }
    if (c == '"') {
      in_string = true;
    } else if (c == '[' || c == '{') {
      deepest = std::max(deepest, ++depth);
    } else if ((c == ']' || c == '}') && depth > 0) {
      --depth;
    }
  }
  return deepest;
}

// The object at `path`, with every field in `known`.
const json& object_at(const json& value, const std::string& path, std::initializer_list<std::string_view> known) {
  if (!value.is_object()) {
    fail(path, "expected an object");
  }
  for (const auto& item : value.items()) {
    if (std::find(known.begin(), known.end(), item.key()) == known.end()) {
      fail(child(path, item.key()), "unknown field '" + item.key() + "'");
    }
  }
  return value;
}

const json* field(const json& object, std::string_view key) {
  const auto it = object.find(key);
  return it == object.end() ? nullptr : &*it;
}

const json& required(const json& object, const std::string& path, std::string_view key) {
  const json* value = field(object, key);
  if (value == nullptr) {
    fail(child(path, key), "missing required field '" + std::string{key} + "'");
  }
  return *value;
}

std::string string_value(const json& value, const std::string& path) {
  if (!value.is_string()) {
    fail(path, "expected a string");
  }
  return value.get<std::string>();
}

std::string required_string(const json& object, const std::string& path, std::string_view key) {
  std::string text = string_value(required(object, path, key), child(path, key));
  if (text.empty()) {
    fail(child(path, key), "must not be empty");
  }
  return text;
}

std::string optional_string(const json& object, const std::string& path, std::string_view key) {
  const json* value = field(object, key);
  return value == nullptr ? std::string{} : string_value(*value, child(path, key));
}

bool optional_bool(const json& object, const std::string& path, std::string_view key, bool fallback) {
  const json* value = field(object, key);
  if (value == nullptr) {
    return fallback;
  }
  if (!value->is_boolean()) {
    fail(child(path, key), "expected true or false");
  }
  return value->get<bool>();
}

std::optional<double> optional_number(const json& object, const std::string& path, std::string_view key) {
  const json* value = field(object, key);
  if (value == nullptr) {
    return std::nullopt;
  }
  if (!value->is_number()) {
    fail(child(path, key), "expected a number");
  }
  return value->get<double>();
}

std::optional<double> optional_fraction(const json& object, const std::string& path, std::string_view key) {
  const auto value = optional_number(object, path, key);
  if (value && !(*value >= 0.0 && *value <= 1.0)) {
    fail(child(path, key), "density must be between 0 and 1");
  }
  return value;
}

// A length in micrometres, as whole nanometres in [lo, hi].
Nm length_nm(double um, const std::string& path, Nm lo, Nm hi) {
  const double nm = um * 1000.0;
  if (!std::isfinite(nm) || nm < static_cast<double>(lo) || nm > static_cast<double>(hi)) {
    fail(path, "value " + json(um).dump() + " um is out of range (" + std::to_string(lo) + " nm to " +
                   std::to_string(hi) + " nm)");
  }
  const double rounded = std::round(nm);
  if (std::fabs(nm - rounded) > 1e-6) {
    fail(path, "value " + json(um).dump() + " um is not a whole number of nanometres");
  }
  return static_cast<Nm>(rounded);
}

// A tile, window, step or lattice size: 1 µm to 100 mm (Q-TAPEOUT-46).
std::optional<Nm> optional_size(const json& object, const std::string& path, std::string_view key,
                                const Limits& limits) {
  const auto um = optional_number(object, path, key);
  if (!um) {
    return std::nullopt;
  }
  return length_nm(*um, child(path, key), limits.min_size, limits.max_size);
}

// A halo or spacing: 0 to 100 mm.
Nm optional_distance(const json& object, const std::string& path, std::string_view key, const Limits& limits) {
  const auto um = optional_number(object, path, key);
  return um ? length_nm(*um, child(path, key), 0, limits.max_size) : 0;
}

Nm required_size(const json& object, const std::string& path, std::string_view key, const Limits& limits) {
  static_cast<void>(required(object, path, key));
  return *optional_size(object, path, key, limits);
}

const json& array_at(const json& value, const std::string& path) {
  if (!value.is_array()) {
    fail(path, "expected an array");
  }
  return value;
}

std::vector<std::string> string_list(const json& object, const std::string& path, std::string_view key,
                                     bool needed) {
  const json* value = needed ? &required(object, path, key) : field(object, key);
  std::vector<std::string> out;
  if (value == nullptr) {
    return out;
  }
  const std::string at = child(path, key);
  for (std::size_t i = 0; i < array_at(*value, at).size(); ++i) {
    out.push_back(string_value((*value)[i], child(at, i)));
  }
  if (needed && out.empty()) {
    fail(at, "must not be empty");
  }
  return out;
}

GdsPair gds_pair(const json& value, const std::string& path) {
  const bool ok = value.is_array() && value.size() == 2 && value[0].is_number_integer() &&
                  value[1].is_number_integer();
  if (!ok) {
    fail(path, "expected [layer, datatype] integers");
  }
  const auto layer = value[0].get<std::int64_t>();
  const auto datatype = value[1].get<std::int64_t>();
  if (layer < 0 || layer > 65535 || datatype < 0 || datatype > 65535) {
    fail(path, "GDS layer and datatype must be between 0 and 65535");
  }
  return GdsPair{static_cast<int>(layer), static_cast<int>(datatype)};
}

std::optional<GdsPair> optional_gds(const json& object, const std::string& path, std::string_view key) {
  const json* value = field(object, key);
  return value == nullptr ? std::nullopt : std::optional{gds_pair(*value, child(path, key))};
}

SourceTrace parse_trace(const json& value, const std::string& path) {
  object_at(value, path, {"file", "ref", "rule", "lines"});
  return SourceTrace{required_string(value, path, "file"), required_string(value, path, "ref"),
                     optional_string(value, path, "rule"), optional_string(value, path, "lines")};
}

SourceTrace optional_trace(const json& object, const std::string& path, std::string_view key) {
  const json* value = field(object, key);
  return value == nullptr ? SourceTrace{} : parse_trace(*value, child(path, key));
}

// ---- recipes --------------------------------------------------------------

RecipeKind recipe_kind(const std::string& text, const std::string& path) {
  if (text == "magic-tiled-style") {
    return RecipeKind::magic_tiled_style;
  }
  if (text == "magic-paint-style") {
    return RecipeKind::magic_paint_style;
  }
  if (text != "native") {
    fail(path, "unknown kind '" + text + "' (magic-tiled-style, magic-paint-style or native)");
  }
  return RecipeKind::native;
}

Lattice parse_lattice(const json& value, const std::string& path, const Limits& limits) {
  object_at(value, path, {"cell_um", "pitch_um", "drawn_spacing_um", "source"});
  Lattice out;
  out.cell = required_size(value, path, "cell_um", limits);
  out.pitch = required_size(value, path, "pitch_um", limits);
  out.drawn_spacing = optional_distance(value, path, "drawn_spacing_um", limits);
  out.source = parse_trace(required(value, path, "source"), child(path, "source"));
  if (out.pitch < out.cell) {
    fail(child(path, "pitch_um"), "pitch must be at least the cell size");
  }
  return out;
}

std::vector<Keepout> parse_keepouts(const json& layer, const std::string& path, const Limits& limits) {
  std::vector<Keepout> out;
  const json* list = field(layer, "keepouts");
  if (list == nullptr) {
    return out;
  }
  const std::string at = child(path, "keepouts");
  const std::size_t count = array_at(*list, at).size();
  if (count > limits.max_keepouts) {
    fail_limit(codes::kFillLimit, at,
               "keepouts per fill layer: " + std::to_string(count) + " exceeds the limit of " +
                   std::to_string(limits.max_keepouts));
  }
  for (std::size_t i = 0; i < count; ++i) {
    const std::string row = child(at, i);
    const json& item = (*list)[i];
    object_at(item, row, {"gds", "spacing_um", "mode", "rule"});
    Keepout k;
    k.gds = gds_pair(required(item, row, "gds"), child(row, "gds"));
    k.spacing = optional_distance(item, row, "spacing_um", limits);
    k.rule = required_string(item, row, "rule");
    const std::string mode = optional_string(item, row, "mode");
    if (!mode.empty() && mode != "area" && mode != "edge") {
      fail(child(row, "mode"), "unknown mode '" + mode + "' (area or edge)");
    }
    k.mode = mode == "edge" ? KeepoutMode::edge : KeepoutMode::area;
    out.push_back(std::move(k));
  }
  return out;
}

FillLayer fill_layer(const json& value, const std::string& path, const Limits& limits) {
  object_at(value, path,
            {"name", "paint_type", "gds", "drawn", "target", "lattice", "keepouts", "on", "on_request", "source",
             "note"});
  FillLayer out;
  out.name = required_string(value, path, "name");
  out.paint_type = optional_string(value, path, "paint_type");
  out.gds = gds_pair(required(value, path, "gds"), child(path, "gds"));
  out.drawn = optional_gds(value, path, "drawn");
  out.target = optional_fraction(value, path, "target");
  if (const json* l = field(value, "lattice")) {
    out.lattice = parse_lattice(*l, child(path, "lattice"), limits);
  }
  out.keepouts = parse_keepouts(value, path, limits);
  out.on = optional_string(value, path, "on");
  out.on_request = optional_bool(value, path, "on_request", false);
  out.source = optional_trace(value, path, "source");
  return out;
}

std::vector<FillLayer> fill_layers(const json& recipe, const std::string& path, const Limits& limits) {
  const std::string at = child(path, "layers");
  const json& list = array_at(required(recipe, path, "layers"), at);
  if (list.empty()) {
    fail(at, "a recipe needs at least one fill layer");
  }
  if (list.size() > limits.max_layers) {
    fail_limit(codes::kFillLimit, at,
               "fill layers per recipe: " + std::to_string(list.size()) + " exceeds the limit of " +
                   std::to_string(limits.max_layers));
  }
  std::vector<FillLayer> out;
  for (std::size_t i = 0; i < list.size(); ++i) {
    out.push_back(fill_layer(list[i], child(at, i), limits));
  }
  return out;
}

// One row per fill layer at most, so the table is capped like the layers
// (Q-TAPEOUT-46); duplicates are found through a set, not a scan per row.
std::vector<GdsRemap> remap_table(const json& recipe, const std::string& path, const Limits& limits) {
  std::vector<GdsRemap> out;
  const json* value = field(recipe, "x28_map");
  if (value == nullptr) {
    return out;
  }
  const std::string at = child(path, "x28_map");
  const std::size_t rows = array_at(*value, at).size();
  if (rows > limits.max_layers) {
    fail_limit(codes::kFillLimit, at,
               "x28_map rows per recipe: " + std::to_string(rows) + " exceeds the limit of " +
                   std::to_string(limits.max_layers));
  }
  std::set<std::pair<int, int>> seen;
  for (std::size_t i = 0; i < rows; ++i) {
    const std::string row = child(at, i);
    object_at((*value)[i], row, {"from", "to"});
    const GdsPair from = gds_pair(required((*value)[i], row, "from"), child(row, "from"));
    if (!seen.emplace(from.layer, from.datatype).second) {
      fail(child(row, "from"), "GDS " + std::to_string(from.layer) + "/" + std::to_string(from.datatype) +
                                   " is remapped twice");
    }
    out.push_back(GdsRemap{from, gds_pair(required((*value)[i], row, "to"), child(row, "to"))});
  }
  return out;
}

RecipeOptions recipe_options(const json& recipe, const std::string& path) {
  RecipeOptions out;
  const json* value = field(recipe, "options");
  if (value == nullptr) {
    return out;
  }
  const std::string at = child(path, "options");
  object_at(*value, at, {"clamp", "gds_layers", "layers", "keep_tiles"});
  const std::string clamp = optional_string(*value, at, "clamp");
  if (!clamp.empty() && clamp != "reference" && clamp != "extent") {
    fail(child(at, "clamp"), "unknown clamp '" + clamp + "' (reference or extent)");
  }
  out.clamp = clamp == "extent" ? Clamp::extent : Clamp::reference;
  const std::string layers = optional_string(*value, at, "gds_layers");
  if (!layers.empty() && layers != "x99" && layers != "x28") {
    fail(child(at, "gds_layers"), "unknown gds_layers '" + layers + "' (x99 or x28)");
  }
  out.gds_layers = layers == "x28" ? GdsLayers::x28 : GdsLayers::x99;
  out.layers = string_list(*value, at, "layers", false);
  out.keep_tiles = optional_bool(*value, at, "keep_tiles", false);
  return out;
}

void check_tiled(const Recipe& recipe, const json& value, const std::string& path, const Limits& limits) {
  if (recipe.tile == 0) {
    static_cast<void>(required_size(value, path, "tile_um", limits));
  }
  if (recipe.halo * 2 > recipe.tile) {
    fail(child(path, "halo_um"), "halo must be at most half the tile");
  }
}

// A single GDS layer/datatype, `L/D` (a native recipe's blockage).
bool is_gds_term(const std::string& text) {
  int layer = 0;
  int datatype = 0;
  const char* const end = text.data() + text.size();
  const auto first = std::from_chars(text.data(), end, layer);
  if (first.ec != std::errc{} || first.ptr == end || *first.ptr != '/') {
    return false;
  }
  const auto second = std::from_chars(first.ptr + 1, end, datatype);
  return second.ec == std::errc{} && second.ptr == end && layer >= 0 && layer <= 65535 && datatype >= 0 &&
         datatype <= 65535;
}

// `on` names an earlier layer with the same pitch, so a site of one is a
// site of the other (their cells are concentric).
void check_base_layer(const Recipe& recipe, std::size_t index, const std::string& path) {
  const FillLayer& layer = recipe.layers[index];
  if (layer.on.empty()) {
    return;
  }
  const auto end = recipe.layers.begin() + static_cast<std::ptrdiff_t>(index);
  const auto base = std::find_if(recipe.layers.begin(), end, [&](const FillLayer& l) { return l.name == layer.on; });
  if (base == end) {
    fail(child(path, "on"), "'" + layer.on + "' is not an earlier fill layer of this recipe");
  }
  if (base->lattice->pitch != layer.lattice->pitch) {
    fail(child(path, "on"), "'" + layer.on + "' has a different pitch");
  }
}

void check_native(const Recipe& recipe, const json& value, const std::string& path, const Limits& limits) {
  if (recipe.window == 0 || recipe.step == 0) {
    static_cast<void>(required_size(value, path, recipe.window == 0 ? "window_um" : "step_um", limits));
  }
  if (recipe.step > recipe.window) {
    fail(child(path, "step_um"), "the step must be at most the window");
  }
  for (std::size_t i = 0; i < recipe.layers.size(); ++i) {
    const FillLayer& layer = recipe.layers[i];
    const std::string at = child(child(path, "layers"), i);
    if (!layer.lattice || !layer.target || !layer.drawn) {
      fail(at, "a native fill layer needs a lattice, a target and its drawn layer");
    }
    check_base_layer(recipe, i, at);
  }
  for (std::size_t i = 0; i < recipe.blockages.size(); ++i) {
    if (!is_gds_term(recipe.blockages[i])) {
      fail(child(child(path, "blockages"), i), "a native recipe's blockage is a GDS layer/datatype");
    }
  }
}

// Recipe-level checks across fields.
void check_recipe(const Recipe& recipe, const json& value, const std::string& path, const Limits& limits) {
  if (recipe.kind == RecipeKind::magic_tiled_style) {
    check_tiled(recipe, value, path, limits);
  } else if (recipe.halo != 0) {
    fail(child(path, "halo_um"), "halo applies to magic-tiled-style recipes only");
  }
  if (recipe.kind == RecipeKind::native) {
    check_native(recipe, value, path, limits);
  } else if (recipe.style.empty()) {
    fail(child(path, "style"), "a magic-tiled-style or magic-paint-style recipe needs a style");
  }
  if (recipe.options.gds_layers == GdsLayers::x28 && recipe.x28_map.empty()) {
    fail(child(child(path, "options"), "gds_layers"), "gds_layers x28 needs an x28_map");
  }
  for (const std::string& name : recipe.options.layers) {
    const bool known = std::any_of(recipe.layers.begin(), recipe.layers.end(),
                                   [&](const FillLayer& l) { return l.name == name && l.on_request; });
    if (!known) {
      fail(child(child(path, "options"), "layers"), "'" + name + "' is not an on-request layer of this recipe");
    }
  }
}

Recipe parse_recipe(const json& value, const std::string& path, const Limits& limits) {
  object_at(value, path,
            {"id", "pdks", "default", "kind", "tech", "style", "variant", "tile_um", "halo_um", "window_um",
             "step_um", "layers", "blockages", "x28_map", "x28_source", "options", "rule_set", "provisional",
             "source", "note"});
  Recipe out;
  out.id = required_string(value, path, "id");
  out.pdks = string_list(value, path, "pdks", true);
  out.is_default = optional_bool(value, path, "default", false);
  out.kind = recipe_kind(required_string(value, path, "kind"), child(path, "kind"));
  out.tech = optional_string(value, path, "tech");
  out.style = optional_string(value, path, "style");
  out.variant = optional_string(value, path, "variant");
  out.tile = optional_size(value, path, "tile_um", limits).value_or(0);
  out.halo = optional_distance(value, path, "halo_um", limits);
  out.window = optional_size(value, path, "window_um", limits).value_or(0);
  out.step = optional_size(value, path, "step_um", limits).value_or(0);
  out.layers = fill_layers(value, path, limits);
  out.blockages = string_list(value, path, "blockages", false);
  out.x28_map = remap_table(value, path, limits);
  out.x28_source = optional_trace(value, path, "x28_source");
  out.options = recipe_options(value, path);
  out.rule_set = optional_string(value, path, "rule_set");
  out.provisional = optional_bool(value, path, "provisional", false);
  out.source = optional_trace(value, path, "source");
  check_recipe(out, value, path, limits);
  return out;
}

// ---- layer expressions ----------------------------------------------------

// A rule's layer: terms joined by `+` or `-`; a term is a density-style
// layer name (`m1_all`) or GDS layers `L/D`, D a comma list of datatypes and
// ranges `a-b` or `a-*` (`67/0-4,6-9,45-*`); numbers 0 to 65535.
class LayerExpression {
 public:
  explicit LayerExpression(std::string_view text) : text_(text) {}

  /// Empty when the expression is well formed, else the problem.
  std::string problem() {
    for (;;) {
      spaces();
      if (!term()) {
        return "expected a layer name or GDS layer/datatype at offset " + std::to_string(pos_) + " of '" +
               std::string{text_} + "'";
      }
      spaces();
      if (pos_ == text_.size()) {
        return {};
      }
      if (peek() != '+' && peek() != '-') {
        return "expected + or - at offset " + std::to_string(pos_) + " of '" + std::string{text_} + "'";
      }
      ++pos_;
    }
  }

 private:
  [[nodiscard]] char peek(std::size_t ahead = 0) const {
    return pos_ + ahead < text_.size() ? text_[pos_ + ahead] : '\0';
  }
  static bool is_digit(char c) { return c >= '0' && c <= '9'; }
  static bool is_name(char c) {
    return is_digit(c) || c == '_' || c == '.' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  }

  void spaces() {
    while (peek() == ' ') {
      ++pos_;
    }
  }

  bool term() {
    if (is_digit(peek())) {
      return gds();
    }
    if (!is_name(peek())) {
      return false;
    }
    while (is_name(peek())) {
      ++pos_;
    }
    return true;
  }

  bool number(long& out) {
    const std::size_t start = pos_;
    out = 0;
    while (is_digit(peek()) && pos_ - start < 6) {
      out = out * 10 + (peek() - '0');
      ++pos_;
    }
    return pos_ > start && out <= 65535 && !is_digit(peek());
  }

  bool gds() {
    long layer = 0;
    if (!number(layer) || peek() != '/') {
      return false;
    }
    for (;;) {
      ++pos_;  // the '/' or ','
      if (!datatypes()) {
        return false;
      }
      if (peek() != ',') {
        return true;
      }
    }
  }

  // `a`, `a-b` (b >= a) or `a-*`.
  bool datatypes() {
    long low = 0;
    if (!number(low)) {
      return false;
    }
    if (peek() != '-' || (peek(1) != '*' && !is_digit(peek(1)))) {
      return true;
    }
    ++pos_;
    if (peek() == '*') {
      ++pos_;
      return true;
    }
    long high = 0;
    return number(high) && high >= low;
  }

  std::string_view text_;
  std::size_t pos_ = 0;
};

// ---- rule sets ------------------------------------------------------------

RuleScope rule_scope(const std::string& text, const std::string& path) {
  if (text == "global") {
    return RuleScope::global;
  }
  if (text == "window") {
    return RuleScope::window;
  }
  if (text == "region") {  // Q-TAPEOUT-135
    return RuleScope::region;
  }
  fail(path, "unknown scope '" + text + "' (global, window or region)");
}

void check_rule(const DensityRule& rule, const json& value, const std::string& path, const Limits& limits) {
  const bool sized = field(value, "window_um") != nullptr || field(value, "step_um") != nullptr;
  if (rule.scope != RuleScope::window && sized) {
    fail(path, "window_um and step_um apply to window rules only");
  }
  if (rule.scope == RuleScope::window && (rule.window == 0 || rule.step == 0)) {
    static_cast<void>(required_size(value, path, rule.window == 0 ? "window_um" : "step_um", limits));
  }
  if (rule.step > rule.window) {
    fail(child(path, "step_um"), "the step must be at most the window");
  }
  if (const std::string problem = LayerExpression(rule.layer).problem(); !problem.empty()) {
    fail(child(path, "layer"), problem);
  }
  if (rule.exclusive && !rule.min && !rule.max) {
    fail(child(path, "exclusive"), "exclusive needs min or max");
  }
  if (rule.min && rule.max && *rule.min > *rule.max) {
    fail(child(path, "min"), "min is greater than max");
  }
}

DensityRule parse_rule(const json& value, const std::string& path, const Limits& limits) {
  object_at(value, path,
            {"id", "layer", "scope", "window_um", "step_um", "min", "max", "blocking", "exclusive", "source", "note"});
  DensityRule out;
  out.id = required_string(value, path, "id");
  out.layer = required_string(value, path, "layer");
  out.scope = rule_scope(required_string(value, path, "scope"), child(path, "scope"));
  out.window = optional_size(value, path, "window_um", limits).value_or(0);
  out.step = optional_size(value, path, "step_um", limits).value_or(0);
  out.min = optional_fraction(value, path, "min");
  out.max = optional_fraction(value, path, "max");
  out.blocking = optional_bool(value, path, "blocking", out.min.has_value() || out.max.has_value());
  out.exclusive = optional_bool(value, path, "exclusive", false);
  out.source = parse_trace(required(value, path, "source"), child(path, "source"));
  check_rule(out, value, path, limits);
  return out;
}

RuleSetKind rule_set_kind(const std::string& text, const std::string& path) {
  if (text != "check-density" && text != "native") {
    fail(path, "unknown kind '" + text + "' (check-density or native)");
  }
  return text == "check-density" ? RuleSetKind::check_density : RuleSetKind::native;
}

std::vector<BoundaryLayer> boundary_layers(const json& value, const std::string& path) {
  std::vector<BoundaryLayer> out;
  const json* list = field(value, "boundary");
  if (list == nullptr) {
    return out;
  }
  const std::string at = child(path, "boundary");
  for (std::size_t i = 0; i < array_at(*list, at).size(); ++i) {
    const std::string row = child(at, i);
    object_at((*list)[i], row, {"name", "gds"});
    out.push_back(BoundaryLayer{required_string((*list)[i], row, "name"),
                                gds_pair(required((*list)[i], row, "gds"), child(row, "gds"))});
  }
  return out;
}

RuleSet parse_rule_set(const json& value, const std::string& path, const Limits& limits) {
  object_at(value, path, {"id", "pdks", "default", "kind", "boundary", "rules", "note"});
  RuleSet out;
  out.id = required_string(value, path, "id");
  out.pdks = string_list(value, path, "pdks", true);
  out.is_default = optional_bool(value, path, "default", false);
  out.kind = rule_set_kind(required_string(value, path, "kind"), child(path, "kind"));
  out.boundary = boundary_layers(value, path);
  const std::string at = child(path, "rules");
  const json& rules = array_at(required(value, path, "rules"), at);
  for (std::size_t i = 0; i < rules.size(); ++i) {
    out.rules.push_back(parse_rule(rules[i], child(at, i), limits));
  }
  return out;
}

// ---- the file -------------------------------------------------------------

template <typename T>
void check_unique_ids(const std::vector<T>& items, const std::string& path) {
  std::set<std::string, std::less<>> seen;
  for (std::size_t i = 0; i < items.size(); ++i) {
    if (!seen.insert(items[i].id).second) {
      fail(child(child(path, i), "id"), "duplicate id '" + items[i].id + "'");
    }
  }
}

void read_recipes(const json& doc, CatalogFile& file, const Limits& limits) {
  const json* list = field(doc, "recipes");
  if (list == nullptr) {
    return;
  }
  array_at(*list, "/recipes");
  if (list->size() > limits.max_recipes) {
    fail_limit(codes::kFillLimit, "/recipes",
               "recipes per file: " + std::to_string(list->size()) + " exceeds the limit of " +
                   std::to_string(limits.max_recipes));
  }
  for (std::size_t i = 0; i < list->size(); ++i) {
    file.recipes.push_back(parse_recipe((*list)[i], child("/recipes", i), limits));
  }
  check_unique_ids(file.recipes, "/recipes");
}

// The rules of every rule set, counted before any is read (Q-TAPEOUT-46).
void check_rule_count(const json& rule_sets, const Limits& limits) {
  std::size_t count = 0;
  for (const json& set : rule_sets) {
    const json* rules = set.is_object() ? field(set, "rules") : nullptr;
    count += rules != nullptr && rules->is_array() ? rules->size() : 0;
  }
  if (count > limits.max_rules) {
    fail_limit(codes::kDensityLimit, "/rule_sets",
               "density rules per file: " + std::to_string(count) + " exceeds the limit of " +
                   std::to_string(limits.max_rules));
  }
}

void read_rule_sets(const json& doc, CatalogFile& file, const Limits& limits) {
  const json* list = field(doc, "rule_sets");
  if (list == nullptr) {
    return;
  }
  array_at(*list, "/rule_sets");
  check_rule_count(*list, limits);
  for (std::size_t i = 0; i < list->size(); ++i) {
    file.rule_sets.push_back(parse_rule_set((*list)[i], child("/rule_sets", i), limits));
  }
  check_unique_ids(file.rule_sets, "/rule_sets");
}

CatalogFile read_file(std::string_view text, const Limits& limits) {
  if (text.size() > limits.max_file_bytes) {
    fail_limit(codes::kFillLimit, "",
               "data file size: " + std::to_string(text.size()) + " bytes exceeds the limit of " +
                   std::to_string(limits.max_file_bytes));
  }
  const std::size_t depth = nesting_depth(text);
  if (depth > limits.max_json_depth) {
    fail_limit(codes::kFillLimit, "",
               "data file nesting depth: " + std::to_string(depth) + " exceeds the limit of " +
                   std::to_string(limits.max_json_depth));
  }
  const json doc = json::parse(text, nullptr, false);
  if (doc.is_discarded()) {
    fail("", "not valid JSON");
  }
  object_at(doc, "", {"schema", "family", "recipes", "rule_sets", "note"});
  const json schema = required(doc, "", "schema");  // a copy: GCC 13 -Wdangling-reference
  if (!schema.is_number_integer() || schema.get<std::int64_t>() != kRecipeSchema) {
    fail("/schema", "unsupported schema (this build reads schema " + std::to_string(kRecipeSchema) + ")");
  }
  CatalogFile file;
  file.family = required_string(doc, "", "family");
  read_recipes(doc, file, limits);
  read_rule_sets(doc, file, limits);
  return file;
}

diag::Diagnostic file_diagnostic(const FileError& error, std::string_view origin) {
  const bool rules = error.path.starts_with("/rule_sets");
  std::string_view code = error.limit;
  if (code.empty()) {
    code = rules ? codes::kInvalidRuleFile : codes::kInvalidRecipeFile;
  }
  const std::string what = rules ? "density rule-set file '" : "fill recipe file '";
  const std::string at = error.path.empty() ? std::string{} : " at " + error.path;
  return diag::make(code, what + std::string{origin} + "'" + at + ": " + error.what(),
                    diag::SourceLocation{std::string{origin}, 0});
}

}  // namespace

diag::Outcome<CatalogFile> parse_catalog_json(std::string_view text, std::string_view origin,
                                              const Limits& limits) {
  try {
    CatalogFile file = read_file(text, limits);
    file.origin = std::string{origin};
    for (Recipe& r : file.recipes) {
      r.origin = file.origin;
    }
    for (RuleSet& r : file.rule_sets) {
      r.origin = file.origin;
    }
    return file;
  } catch (const FileError& error) {
    return file_diagnostic(error, origin);
  }
}

}  // namespace hefesto::tapeout::fill
