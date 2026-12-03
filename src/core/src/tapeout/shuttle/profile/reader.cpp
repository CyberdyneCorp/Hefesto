// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The program profile reader (capability tapeout-shuttle-packages "Program
// profile format"; design D5): the bounded parse of limit_parser.cpp, then
// the JSON document mapped onto the model of profile.hpp. Members the model
// does not know are kept in ProgramProfile::extra with their JSON pointer.
//
// Owner: PROFILE.

#include "hefesto/tapeout/shuttle/profile/reader.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/tapeout/shuttle/profile/codes.hpp"
#include "tapeout/shuttle/profile/limit_parser.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

using json = nlohmann::json;
using Known = std::initializer_list<std::string_view>;
namespace codes = profile_codes;

constexpr std::array<std::pair<Generator, std::string_view>, 10> kGenerators{{
    {Generator::gds, "gds"},
    {Generator::gds_gz, "gds.gz"},
    {Generator::oas, "oas"},
    {Generator::lef, "lef"},
    {Generator::def, "def"},
    {Generator::mag, "mag"},
    {Generator::verilog_blackbox, "verilog-blackbox"},
    {Generator::verilog_gl, "verilog-gl"},
    {Generator::metadata, "metadata"},
    {Generator::copy, "copy"},
}};

/// RFC 6901 escaping of one member name.
std::string pointer_token(std::string_view name) {
  std::string out;
  for (const char c : name) {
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

std::string child(const std::string& pointer, std::string_view name) {
  return pointer + "/" + pointer_token(name);
}

std::string child(const std::string& pointer, std::size_t index) {
  return pointer + "/" + std::to_string(index);
}

/// The mapping state: the first schema error and the unknown members.
class Mapper {
 public:
  explicit Mapper(std::vector<UnknownMember>& extra) : extra_(extra) {}

  [[nodiscard]] bool ok() const noexcept { return !error_; }
  [[nodiscard]] std::optional<diag::Diagnostic>& error() noexcept { return error_; }

  bool fail(std::string_view code, const std::string& pointer, const std::string& what) {
    if (!error_) {
      error_ = diag::make(code, "profile member " + (pointer.empty() ? std::string{"/"} : pointer) + ": " + what);
    }
    return false;
  }

  bool expect_object(const json& value, const std::string& pointer) {
    return value.is_object() || fail(codes::kSchema, pointer, "expected an object");
  }

  /// Keeps every member of `object` not named in `known`.
  void keep_unknown(const json& object, const std::string& pointer, Known known) {
    for (const auto& [name, value] : object.items()) {
      if (std::find(known.begin(), known.end(), name) == known.end()) {
        extra_.push_back(UnknownMember{child(pointer, name), value.dump()});
      }
    }
  }

  bool string(const json& object, std::string_view key, const std::string& pointer, std::string& out,
              bool required = false) {
    const auto it = object.find(key);
    if (it == object.end()) {
      return !required || fail(codes::kSchema, child(pointer, key), "missing (a string is required)");
    }
    if (!it->is_string()) {
      return fail(codes::kSchema, child(pointer, key), "expected a string");
    }
    out = it->get<std::string>();
    return true;
  }

  bool optional_string(const json& object, std::string_view key, const std::string& pointer,
                       std::optional<std::string>& out) {
    if (!object.contains(key) || object.at(key).is_null()) {
      return true;
    }
    std::string value;
    if (!string(object, key, pointer, value)) {
      return false;
    }
    out = std::move(value);
    return true;
  }

  bool boolean(const json& object, std::string_view key, const std::string& pointer, bool& out) {
    const auto it = object.find(key);
    if (it == object.end()) {
      return true;
    }
    if (!it->is_boolean()) {
      return fail(codes::kSchema, child(pointer, key), "expected true or false");
    }
    out = it->get<bool>();
    return true;
  }

  bool number(const json& object, std::string_view key, const std::string& pointer, std::optional<double>& out) {
    const auto it = object.find(key);
    if (it == object.end() || it->is_null()) {
      return true;
    }
    if (!it->is_number()) {
      return fail(codes::kSchema, child(pointer, key), "expected a number");
    }
    out = it->get<double>();
    return true;
  }

  bool integer(const json& object, std::string_view key, const std::string& pointer, std::optional<std::int32_t>& out) {
    const auto it = object.find(key);
    if (it == object.end() || it->is_null()) {
      return true;
    }
    if (!it->is_number_integer() || it->get<std::int64_t>() < 0 ||
        it->get<std::int64_t>() > std::numeric_limits<std::int32_t>::max()) {
      return fail(codes::kSchema, child(pointer, key), "expected a non-negative integer");
    }
    out = static_cast<std::int32_t>(it->get<std::int64_t>());
    return true;
  }

  bool strings(const json& object, std::string_view key, const std::string& pointer, std::vector<std::string>& out) {
    return array(object, key, pointer, out, [this](const json& item, const std::string& at, std::string& value) {
      if (!item.is_string()) {
        return fail(codes::kSchema, at, "expected a string");
      }
      value = item.get<std::string>();
      return true;
    });
  }

  /// Maps the array `object[key]` (absent = empty) with `map_item(item, pointer, out)`.
  template <typename T, typename F>
  bool array(const json& object, std::string_view key, const std::string& pointer, std::vector<T>& out, F map_item) {
    const auto it = object.find(key);
    if (it == object.end()) {
      return true;
    }
    const std::string at = child(pointer, key);
    if (!it->is_array()) {
      return fail(codes::kSchema, at, "expected an array");
    }
    out.reserve(it->size());
    for (std::size_t i = 0; i < it->size(); ++i) {
      T value{};
      if (!map_item((*it)[i], child(at, i), value)) {
        return false;
      }
      out.push_back(std::move(value));
    }
    return true;
  }

 private:
  std::vector<UnknownMember>& extra_;
  std::optional<diag::Diagnostic> error_;
};

// --- members -----------------------------------------------------------------

bool map_pdk(Mapper& m, const json& value, const std::string& at, PdkRule& out) {
  if (!m.expect_object(value, at)) {
    return false;
  }
  m.keep_unknown(value, at, {"family", "variants", "version", "min_version"});
  return m.string(value, "family", at, out.family, true) && m.strings(value, "variants", at, out.variants) &&
         m.optional_string(value, "version", at, out.required_version) &&
         m.optional_string(value, "min_version", at, out.minimum_version);
}

bool map_slot(Mapper& m, const json& value, const std::string& at, Slot& out) {
  if (!m.expect_object(value, at)) {
    return false;
  }
  m.keep_unknown(value, at, {"name", "width_um", "height_um", "generator", "template_def"});
  return m.string(value, "name", at, out.name, true) && m.number(value, "width_um", at, out.width_um) &&
         m.number(value, "height_um", at, out.height_um) && m.optional_string(value, "generator", at, out.generator) &&
         m.optional_string(value, "template_def", at, out.template_def);
}

bool map_literals(Mapper& m, const json& value, const std::string& at, std::vector<std::string>& out) {
  if (value.is_string()) {
    out.push_back(value.get<std::string>());
    return true;
  }
  if (!value.is_array()) {
    return m.fail(codes::kSchema, at, "expected a name or a list of names");
  }
  for (std::size_t i = 0; i < value.size(); ++i) {
    if (!value[i].is_string()) {
      return m.fail(codes::kSchema, child(at, i), "expected a string");
    }
    out.push_back(value[i].get<std::string>());
  }
  return true;
}

bool map_top(Mapper& m, const json& value, const std::string& at, TopRule& out) {
  if (!m.expect_object(value, at)) {
    return false;
  }
  m.keep_unknown(value, at, {"literal", "pattern", "from_field", "equals_file_stem", "default"});
  const int forms = static_cast<int>(value.contains("literal")) + static_cast<int>(value.contains("pattern")) +
                    static_cast<int>(value.contains("from_field"));
  if (forms != 1) {
    return m.fail(codes::kTopRule, at, "exactly one of literal, pattern and from_field is required");
  }
  if (!m.boolean(value, "equals_file_stem", at, out.equals_file_stem) ||
      !m.string(value, "default", at, out.default_name)) {
    return false;
  }
  if (value.contains("literal")) {
    out.kind = TopRule::Kind::literal;
    return map_literals(m, value.at("literal"), child(at, "literal"), out.literals);
  }
  if (value.contains("pattern")) {
    out.kind = TopRule::Kind::pattern;
    return m.string(value, "pattern", at, out.pattern);
  }
  out.kind = TopRule::Kind::from_field;
  return m.string(value, "from_field", at, out.from_field);
}

bool map_layer_pair(Mapper& m, const json& value, const std::string& at, LayerRef& out) {
  if (value.size() != 2 || !value[0].is_number_integer() || !value[1].is_number_integer()) {
    return m.fail(codes::kSchema, at, "expected [layer, datatype]");
  }
  const json object{{"layer", value[0]}, {"datatype", value[1]}};
  return m.integer(object, "layer", at, out.layer) && m.integer(object, "datatype", at, out.datatype);
}

bool map_layer(Mapper& m, const json& value, const std::string& at, LayerRef& out) {
  if (value.is_string()) {
    out.name = value.get<std::string>();
    return true;
  }
  if (value.is_array()) {
    return map_layer_pair(m, value, at, out);
  }
  if (!value.is_object()) {
    return m.fail(codes::kSchema, at, "expected a layer name, [layer, datatype] or an object");
  }
  m.keep_unknown(value, at, {"name", "layer", "datatype"});
  return m.string(value, "name", at, out.name) && m.integer(value, "layer", at, out.layer) &&
         m.integer(value, "datatype", at, out.datatype);
}

bool map_power_pin(Mapper& m, const json& value, const std::string& at, PowerPin& out) {
  if (!m.expect_object(value, at)) {
    return false;
  }
  m.keep_unknown(value, at, {"name", "use", "optional"});
  std::string use = "power";
  if (!m.string(value, "name", at, out.name, true) || !m.string(value, "use", at, use) ||
      !m.boolean(value, "optional", at, out.optional)) {
    return false;
  }
  if (use != "power" && use != "ground") {
    return m.fail(codes::kSchema, child(at, "use"), "expected \"power\" or \"ground\", not \"" + use + "\"");
  }
  out.use = use == "power" ? PinUse::power : PinUse::ground;
  return true;
}

bool map_layers(Mapper& m, const json& value, const std::string& at, LayerRules& out) {
  if (!m.expect_object(value, at)) {
    return false;
  }
  m.keep_unknown(value, at, {"valid", "forbidden", "boundary", "pin_layers", "power_pins"});
  const auto layer = [&m](const json& item, const std::string& p, LayerRef& ref) { return map_layer(m, item, p, ref); };
  return m.array(value, "valid", at, out.valid, layer) && m.array(value, "forbidden", at, out.forbidden, layer) &&
         m.string(value, "boundary", at, out.boundary) && m.array(value, "pin_layers", at, out.pin_layers, layer) &&
         m.array(value, "power_pins", at, out.power_pins,
                 [&m](const json& item, const std::string& p, PowerPin& pin) { return map_power_pin(m, item, p, pin); });
}

bool map_requires(Mapper& m, const json& value, const std::string& at, Requires& out) {
  if (!m.expect_object(value, at)) {
    return false;
  }
  m.keep_unknown(value, at,
                 {"seal_ring", "fill", "lvs", "origin_zero", "dbu_0_001", "seal_ring_cell", "fill_cell",
                  "identification_cells", "identification_option"});
  return m.boolean(value, "seal_ring", at, out.seal_ring) && m.boolean(value, "fill", at, out.fill) &&
         m.boolean(value, "lvs", at, out.lvs) && m.boolean(value, "origin_zero", at, out.origin_zero) &&
         m.boolean(value, "dbu_0_001", at, out.dbu_0_001) &&
         m.strings(value, "seal_ring_cell", at, out.seal_ring_cell) &&
         m.strings(value, "fill_cell", at, out.fill_cell) &&
         m.strings(value, "identification_cells", at, out.identification_cells) &&
         m.string(value, "identification_option", at, out.identification_option);
}

bool map_klayout(Mapper& m, const json& value, const std::string& at, KlayoutDeck& out) {
  if (!m.expect_object(value, at)) {
    return false;
  }
  m.keep_unknown(value, at, {"deck", "variables"});
  return m.string(value, "deck", at, out.deck, true) &&
         m.array(value, "variables", at, out.variables,
                 [&m](const json& item, const std::string& p, KlayoutVariable& variable) {
                   if (!m.expect_object(item, p)) {
                     return false;
                   }
                   m.keep_unknown(item, p, {"name", "value"});
                   return m.string(item, "name", p, variable.name, true) &&
                          m.string(item, "value", p, variable.value, true);
                 });
}

bool map_severity(Mapper& m, const json& value, const std::string& at, CheckSeverity& out) {
  std::string severity = "error";
  if (!m.string(value, "severity", at, severity)) {
    return false;
  }
  if (severity != "error" && severity != "warning") {
    return m.fail(codes::kSchema, child(at, "severity"), "expected \"error\" or \"warning\", not \"" + severity + "\"");
  }
  out = severity == "error" ? CheckSeverity::error : CheckSeverity::warning;
  return true;
}

bool map_check(Mapper& m, const json& value, const std::string& at, CheckItem& out) {
  if (!m.expect_object(value, at)) {
    return false;
  }
  m.keep_unknown(value, at, {"id", "program_name", "severity", "waivable", "external", "klayout", "pdk_variants"});
  if (!m.string(value, "id", at, out.id, true) || !m.string(value, "program_name", at, out.program_name, true) ||
      !map_severity(m, value, at, out.severity) || !m.boolean(value, "waivable", at, out.waivable) ||
      !m.optional_string(value, "external", at, out.external) ||
      !m.strings(value, "pdk_variants", at, out.pdk_variants)) {
    return false;
  }
  if (!value.contains("klayout") || value.at("klayout").is_null()) {
    return true;
  }
  KlayoutDeck deck;
  if (!map_klayout(m, value.at("klayout"), child(at, "klayout"), deck)) {
    return false;
  }
  out.klayout = std::move(deck);
  return true;
}

bool map_package_entry(Mapper& m, const json& value, const std::string& at, PackageEntry& out) {
  if (!m.expect_object(value, at)) {
    return false;
  }
  m.keep_unknown(value, at, {"path", "generator", "required", "source"});
  std::string generator;
  if (!m.string(value, "path", at, out.path, true) || !m.string(value, "generator", at, generator, true) ||
      !m.boolean(value, "required", at, out.required) || !m.optional_string(value, "source", at, out.source)) {
    return false;
  }
  for (const auto& [kind, name] : kGenerators) {
    if (name == generator) {
      out.generator = kind;
      return true;
    }
  }
  return m.fail(codes::kSchema, child(at, "generator"), "unknown generator \"" + generator + "\"");
}

bool map_metadata(Mapper& m, const json& value, const std::string& at, MetadataSchema& out) {
  if (!m.expect_object(value, at)) {
    return false;
  }
  m.keep_unknown(value, at, {"kind", "path", "schema_version"});
  std::string kind;
  if (!m.string(value, "kind", at, kind, true) || !m.string(value, "path", at, out.path, true) ||
      !m.string(value, "schema_version", at, out.schema_version)) {
    return false;
  }
  if (kind == "tinytapeout-info-yaml") {
    out.kind = MetadataKind::tinytapeout_info_yaml;
    return true;
  }
  if (kind == "ihp-info-json") {
    out.kind = MetadataKind::ihp_info_json;
    return true;
  }
  return m.fail(codes::kSchema, child(at, "kind"), "unknown metadata kind \"" + kind + "\"");
}

bool map_template_marker(Mapper& m, const json& value, const std::string& at, TemplateMarker& out) {
  if (!m.expect_object(value, at)) {
    return false;
  }
  m.keep_unknown(value, at, {"paths", "template_url"});
  return m.strings(value, "paths", at, out.paths) && m.string(value, "template_url", at, out.template_url);
}

bool map_verification(Mapper& m, const json& value, const std::string& at, Verification& out) {
  if (!m.expect_object(value, at)) {
    return false;
  }
  m.keep_unknown(value, at, {"sources", "unverified", "last_confirmed"});
  const auto source = [&m](const json& item, const std::string& p, VerificationSource& s) {
    if (!m.expect_object(item, p)) {
      return false;
    }
    m.keep_unknown(item, p, {"url", "commit", "date_read"});
    return m.string(item, "url", p, s.url, true) && m.string(item, "commit", p, s.commit) &&
           m.string(item, "date_read", p, s.date_read);
  };
  const auto fact = [&m](const json& item, const std::string& p, UnverifiedFact& f) {
    if (!m.expect_object(item, p)) {
      return false;
    }
    m.keep_unknown(item, p, {"fact", "check_against"});
    return m.string(item, "fact", p, f.fact, true) && m.string(item, "check_against", p, f.check_against);
  };
  return m.array(value, "sources", at, out.sources, source) && m.array(value, "unverified", at, out.unverified, fact) &&
         m.string(value, "last_confirmed", at, out.last_confirmed);
}

/// Maps `root[key]` with `map` when present.
template <typename T, typename F>
bool member(Mapper& m, const json& root, std::string_view key, T& out, F map) {
  if (!root.contains(key)) {
    return true;
  }
  return map(m, root.at(key), child(std::string{}, key), out);
}

bool map_version(Mapper& m, const json& root, std::uint32_t& out) {
  const auto it = root.find("version");
  if (it == root.end()) {
    return m.fail(codes::kSchema, "/version", "missing (a positive integer is required)");
  }
  if (!it->is_number_unsigned() || it->get<std::uint64_t>() == 0 ||
      it->get<std::uint64_t>() > std::numeric_limits<std::uint32_t>::max()) {
    return m.fail(codes::kSchema, "/version", "expected a positive integer");
  }
  out = static_cast<std::uint32_t>(it->get<std::uint64_t>());
  return true;
}

bool map_header(Mapper& m, const json& root, ProgramProfile& out) {
  const std::string at;
  return m.string(root, "id", at, out.id, true) && map_version(m, root, out.version) &&
         m.string(root, "title", at, out.title) && m.string(root, "url", at, out.url) &&
         m.strings(root, "aliases", at, out.aliases) && m.string(root, "notes", at, out.notes) &&
         m.strings(root, "external_steps", at, out.external_steps);
}

bool map_lists(Mapper& m, const json& root, ProgramProfile& out) {
  const std::string at;
  return m.array(root, "slots", at, out.slots,
                 [&m](const json& item, const std::string& p, Slot& slot) { return map_slot(m, item, p, slot); }) &&
         m.array(root, "checks", at, out.checks,
                 [&m](const json& item, const std::string& p, CheckItem& check) { return map_check(m, item, p, check); }) &&
         m.array(root, "package", at, out.package, [&m](const json& item, const std::string& p, PackageEntry& entry) {
           return map_package_entry(m, item, p, entry);
         });
}

bool map_metadata_member(Mapper& m, const json& root, ProgramProfile& out) {
  if (!root.contains("metadata_schema") || root.at("metadata_schema").is_null()) {
    return true;
  }
  MetadataSchema schema;
  if (!map_metadata(m, root.at("metadata_schema"), "/metadata_schema", schema)) {
    return false;
  }
  out.metadata = std::move(schema);
  return true;
}

bool map_profile(Mapper& m, const json& root, ProgramProfile& out) {
  if (!root.is_object()) {
    return m.fail(codes::kSchema, "", "a profile is a JSON object");
  }
  m.keep_unknown(root, "",
                 {"id", "version", "title", "url", "aliases", "pdk", "slots", "top", "layers", "requires", "checks",
                  "package", "metadata_schema", "template_marker", "external_steps", "verification", "notes"});
  if (!root.contains("top")) {
    return m.fail(codes::kTopRule, "/top", "missing (one of literal, pattern and from_field is required)");
  }
  if (!root.contains("pdk")) {
    return m.fail(codes::kSchema, "/pdk", "missing (an object with family and variants is required)");
  }
  return map_header(m, root, out) && member(m, root, "pdk", out.pdk, map_pdk) &&
         member(m, root, "top", out.top, map_top) && member(m, root, "layers", out.layers, map_layers) &&
         member(m, root, "requires", out.requirements, map_requires) && map_lists(m, root, out) &&
         map_metadata_member(m, root, out) &&
         member(m, root, "template_marker", out.template_marker, map_template_marker) &&
         member(m, root, "verification", out.verification, map_verification);
}

}  // namespace

std::string_view generator_name(Generator generator) noexcept {
  for (const auto& [kind, name] : kGenerators) {
    if (kind == generator) {
      return name;
    }
  }
  return "copy";
}

diag::Outcome<ProgramProfile> read_profile(std::string_view json_text, const ProfileLimits& limits) {
  json root;
  if (auto error = detail::parse_bounded(json_text, limits, root)) {
    return std::move(*error);
  }
  ProgramProfile profile;
  Mapper mapper(profile.extra);
  if (!map_profile(mapper, root, profile)) {
    return std::move(*mapper.error());
  }
  return profile;
}

}  // namespace hefesto::tapeout::shuttle
