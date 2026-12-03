// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Tiny Tapeout pin-template selection ("Tiny Tapeout pin template
// selection"; tt-support-tools @ 9d13ff3e precheck/precheck.py:462-478); see
// tt_template.hpp.
//
// Owner: PROFILE.

#include "hefesto/tapeout/shuttle/profile/tt_template.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "hefesto/tapeout/shuttle/profile/codes.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace codes = profile_codes;

/// The PDKs whose digital tiles use the `_pgvdd` templates (precheck.py:474).
constexpr std::array<std::string_view, 3> kPgvddPdks{"ihp-sg13g2", "ihp-sg13cmos5l", "gf180mcuD"};

diag::Diagnostic no_template(const std::string& what) {
  return diag::make(codes::kTtTemplate, what);
}

std::string text_member(const nlohmann::json& object, const char* key) {
  const auto it = object.find(key);
  return it != object.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

bool has(const TtTemplateData& data, const std::string& file) {
  return std::find(data.templates.begin(), data.templates.end(), file) != data.templates.end();
}

/// The template file under `def_root` the program's precheck picks.
std::string template_file(const TtTemplateData& data, std::string_view pdk, const TtTemplateQuery& query) {
  if (query.analog_pins > 0) {
    const std::string analog = "analog/tt_analog_" + query.tiles;
    if (!query.uses_vapwr) {
      return analog + ".def";
    }
    // gf180's second supply rail is "pgvaa"; the other PDKs name it "_3v3".
    return has(data, analog + "_pgvaa.def") ? analog + "_pgvaa.def" : analog + "_3v3.def";
  }
  const bool pgvdd = std::find(kPgvddPdks.begin(), kPgvddPdks.end(), pdk) != kPgvddPdks.end();
  return "tt_block_" + query.tiles + (pgvdd ? "_pgvdd.def" : "_pg.def");
}

}  // namespace

diag::Outcome<TtTemplateData> tt_template_data(const ProgramProfile& profile) {
  const auto member = std::find_if(profile.extra.begin(), profile.extra.end(),
                                   [](const UnknownMember& m) { return m.path == "/tinytapeout"; });
  if (member == profile.extra.end()) {
    return no_template("profile " + profile.id + " has no Tiny Tapeout pin templates");
  }
  const nlohmann::json object = nlohmann::json::parse(member->json, nullptr, false);
  TtTemplateData data;
  if (!object.is_object()) {
    return no_template("profile " + profile.id + ": the tinytapeout member is not an object");
  }
  data.def_root = text_member(object, "def_root");
  data.bundled = text_member(object, "bundled");
  data.source = text_member(object, "source");
  if (const auto it = object.find("templates"); it != object.end() && it->is_array()) {
    for (const auto& item : *it) {
      if (item.is_string()) {
        data.templates.push_back(item.get<std::string>());
      }
    }
  }
  return data;
}

diag::Outcome<std::string> select_tt_template(const ProgramProfile& profile, const TtTemplateQuery& query) {
  auto data = tt_template_data(profile);
  if (!data) {
    return data.error();
  }
  const std::string pdk =
      !query.pdk.empty() ? query.pdk : (profile.pdk.variants.empty() ? std::string{} : profile.pdk.variants.front());
  if (std::find(profile.pdk.variants.begin(), profile.pdk.variants.end(), pdk) == profile.pdk.variants.end()) {
    return no_template("profile " + profile.id + " has no pin templates for PDK " + pdk);
  }
  const std::string file = template_file(data.value(), pdk, query);
  if (!has(data.value(), file)) {
    return no_template("profile " + profile.id + " has no pin template " + data.value().def_root + "/" + file +
                       " (tiles \"" + query.tiles + "\")");
  }
  return data.value().def_root + "/" + file;
}

}  // namespace hefesto::tapeout::shuttle
