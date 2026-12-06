// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// IHP Open-Silicon-MPW doc/info.json merge and validation (design D6;
// Q-TAPEOUT-31; Open-Silicon-MPW @ 18b9e30f gen_structure.py).
//
// Owner: META.

#include "hefesto/tapeout/shuttle/meta/ihp/info_json.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <set>
#include <utility>

#include <nlohmann/json.hpp>

namespace hefesto::tapeout::shuttle::ihp {

namespace {

using Json = nlohmann::ordered_json;

constexpr std::string_view kTooLarge = "TAPEOUT-SHUTTLE-240";
constexpr std::string_view kNotObject = "TAPEOUT-SHUTTLE-241";
constexpr std::string_view kName = "TAPEOUT-SHUTTLE-242";
constexpr std::string_view kTopCell = "TAPEOUT-SHUTTLE-243";
constexpr std::string_view kRelease = "TAPEOUT-SHUTTLE-244";
constexpr std::string_view kDesignType = "TAPEOUT-SHUTTLE-245";
constexpr std::string_view kMissingKey = "TAPEOUT-SHUTTLE-246";

/// The keys the requirement names, in gen_structure.py's order.
constexpr std::array<std::string_view, 15> kRequired{
    "name",       "design_type", "technology", "unique_id",    "license",       "trl",   "sealring_x", "sealring_y",
    "repository", "pdk_version", "process",    "dependencies", "tools",         "top_cell_name", "release"};

/// The profile's extra member `name` parsed, or null.
Json extra_member(const ProgramProfile& profile, std::string_view name) {
  const std::string path = "/" + std::string{name};
  const auto it = std::find_if(profile.extra.begin(), profile.extra.end(),
                               [&path](const UnknownMember& m) { return m.path == path; });
  return it == profile.extra.end() ? Json{} : Json::parse(it->json, nullptr, false);
}

/// The nesting depth of JSON text (strings skipped), stopping past `limit`.
std::size_t nesting_depth(std::string_view text, std::size_t limit) {
  std::size_t depth = 0;
  std::size_t deepest = 0;
  bool in_string = false;
  for (std::size_t i = 0; i < text.size() && deepest <= limit; ++i) {
    const char c = text[i];
    if (in_string) {
      i += c == '\\' ? 1 : 0;
      in_string = c != '"';
    } else if (c == '"') {
      in_string = true;
    } else if (c == '{' || c == '[') {
      deepest = std::max(deepest, ++depth);
    } else if ((c == '}' || c == ']') && depth > 0) {
      --depth;
    }
  }
  return deepest;
}

diag::Outcome<Json> parse_object(std::string_view text, const Limits& limits) {
  if (text.size() > limits.max_bytes) {
    return diag::make(kTooLarge, "doc/info.json is larger than " + std::to_string(limits.max_bytes) + " bytes");
  }
  if (nesting_depth(text, limits.max_depth) > limits.max_depth) {
    return diag::make(kTooLarge, "doc/info.json is nested deeper than " + std::to_string(limits.max_depth));
  }
  Json json = Json::parse(text, nullptr, false);
  if (json.is_discarded() || !json.is_object()) {
    return diag::make(kNotObject, "doc/info.json is not a JSON object");
  }
  return json;
}

std::string string_of(const Json& value) {
  if (value.is_string()) {
    return value.get<std::string>();
  }
  return value.is_null() ? std::string{} : value.dump();
}

std::string text_of(const Json& json) {
  return json.dump(2, ' ', true) + "\n";
}

InfoJson view_of(const Json& json) {
  InfoJson info;
  info.text = text_of(json);
  const auto field = [&json](std::string_view key) {
    const auto it = json.find(std::string{key});
    return it == json.end() ? std::string{} : string_of(*it);
  };
  info.name = field("name");
  info.design_type = field("design_type");
  info.unique_id = field("unique_id");
  info.top_cell_name = field("top_cell_name");
  if (const auto it = json.find("release"); it != json.end() && it->is_object()) {
    for (const auto& [key, value] : it->items()) {
      if (key == "version") {
        info.release_version = string_of(value);
      } else {
        info.release[key] = string_of(value);
      }
    }
  }
  for (const std::string_view key : kRequired) {
    if (!json.contains(std::string{key})) {
      info.missing.emplace_back(key);
    }
  }
  return info;
}

/// The defaults gen_structure.py writes for `input`, in its key order.
Json generator_defaults(const MergeInput& input, const Json& profile_defaults, const Json& existing) {
  const auto pick = [&profile_defaults](const char* key, Json fallback) {
    const auto it = profile_defaults.is_object() ? profile_defaults.find(key) : profile_defaults.end();
    return it != profile_defaults.end() ? *it : fallback;
  };
  const std::string name = input.abbrev + input.digits;
  // The release paths follow the version the file already names.
  const auto release = existing.find("release");
  const bool named = release != existing.end() && release->is_object() && release->contains("version") &&
                     (*release)["version"].is_string();
  const std::string version = named ? (*release)["version"].get<std::string>()
                                    : pick("release_version", "v.1.0.0").get<std::string>();
  Json out = Json::object();
  out["name"] = name;
  out["design_type"] = input.design_type;
  out["technology"] = "IHP";
  out["unique_id"] = input.digits;
  out["license"] = pick("license", "Apache-2.0");
  out["trl"] = pick("trl", 0);
  out["sealring_x"] = pick("sealring_x", 1.0);
  out["sealring_y"] = pick("sealring_y", 1.0);
  out["repository"] = "";
  out["pdk_version"] = "";
  out["process"] = pick("process", "SG13CMOS");
  out["dependencies"] = Json::object();
  out["tools"] = Json::object();
  out["top_cell_name"] = input.top_cell.empty() ? name : input.top_cell;
  out["release"] = Json{{"version", version},
                        {"gds", "release/" + version + "/gds"},
                        {"netlist", "release/" + version + "/netlist"},
                        {"doc", "release/" + version + "/doc"}};
  return out;
}

/// Python's dict.setdefault for every key of `defaults` (one level, and
/// one more inside `release`).
void set_defaults(Json& target, const Json& defaults) {
  for (const auto& [key, value] : defaults.items()) {
    if (!target.contains(key)) {
      target[key] = value;
    } else if (key == "release" && target[key].is_object() && value.is_object()) {
      set_defaults(target[key], value);
    }
  }
}

bool all_digits(std::string_view text) {
  return std::all_of(text.begin(), text.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });
}

void check_name(std::string_view repository, const ProgramProfile& profile, std::vector<diag::Diagnostic>& out) {
  const std::vector<std::string> known = abbreviations(profile);
  const std::string_view rest = repository.starts_with(kRepositoryPrefix) ? repository.substr(kRepositoryPrefix.size())
                                                                          : std::string_view{};
  const bool shaped = rest.size() > 4 && all_digits(rest.substr(rest.size() - 4));
  const std::string abbrev = shaped ? std::string{rest.substr(0, rest.size() - 4)} : std::string{};
  if (!shaped || !std::binary_search(known.begin(), known.end(), abbrev)) {
    out.push_back(diag::make(kName, "repository name \"" + std::string{repository} +
                                        "\" is not IHP__<abbrev><NNNN> with an abbreviation of the category table"));
  }
}

void check_release(const InfoJson& info, std::vector<diag::Diagnostic>& out) {
  for (const char* folder : {"gds", "netlist", "doc"}) {
    const std::string expected = "release/" + info.release_version + "/" + folder;
    const auto it = info.release.find(folder);
    const std::string actual = it == info.release.end() ? std::string{} : it->second;
    if (info.release_version.empty() || actual != expected) {
      out.push_back(diag::make(kRelease, "release." + std::string{folder} + " \"" + actual +
                                             "\" does not name the folder the export writes (" + expected + ")"));
    }
  }
}

}  // namespace

std::vector<std::string> abbreviations(const ProgramProfile& profile) {
  std::set<std::string> out;
  const Json categories = extra_member(profile, "ip_categories");
  if (categories.is_object()) {
    for (const auto& [category, table] : categories.items()) {
      for (const auto& [title, abbrev] : table.items()) {
        if (abbrev.is_string()) {
          out.insert(abbrev.get<std::string>());
        }
      }
    }
  }
  return {out.begin(), out.end()};
}

std::string trl_kind(const ProgramProfile& profile, std::string_view design_type) {
  const Json templates = extra_member(profile, "trl_templates");
  const auto it = templates.is_object() ? templates.find(std::string{design_type}) : templates.end();
  return it != templates.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

diag::Outcome<InfoJson> read(std::string_view text, const Limits& limits) {
  auto json = parse_object(text, limits);
  if (!json) {
    return json.error();
  }
  InfoJson info = view_of(json.value());
  info.text = std::string{text};  // as read
  return info;
}

diag::Outcome<InfoJson> merge(std::string_view existing, const MergeInput& input, const ProgramProfile& profile,
                              const Limits& limits) {
  Json target = Json::object();
  if (!existing.empty()) {
    auto parsed = parse_object(existing, limits);
    if (!parsed) {
      return parsed.error();
    }
    target = std::move(parsed).value();
  }
  set_defaults(target, generator_defaults(input, extra_member(profile, "info_json_defaults"), target));
  target["technology"] = "IHP";
  if (!input.pdk_version.empty()) {
    target["pdk_version"] = input.pdk_version;
  }
  return view_of(target);
}

diag::Outcome<InfoJson> set(std::string_view text, std::string_view key, std::string_view value,
                            const Limits& limits) {
  auto parsed = parse_object(text, limits);
  if (!parsed) {
    return parsed.error();
  }
  Json json = std::move(parsed).value();
  Json* slot = &json;
  std::string leaf{key};
  if (key.starts_with("release.")) {
    if (!json["release"].is_object()) {
      json["release"] = Json::object();
    }
    slot = &json["release"];
    leaf = std::string{key.substr(8)};
  }
  Json number = Json::parse(value, nullptr, false);
  const bool numeric = slot->contains(leaf) && (*slot)[leaf].is_number() && number.is_number();
  (*slot)[leaf] = numeric ? number : Json(std::string{value});
  return view_of(json);
}

std::string get(const InfoJson& info, std::string_view key) {
  auto parsed = parse_object(info.text, Limits{});
  if (!parsed) {
    return {};
  }
  const Json& json = parsed.value();
  if (key.starts_with("release.")) {
    const auto release = json.find("release");
    if (release == json.end() || !release->is_object()) {
      return {};
    }
    const auto it = release->find(std::string{key.substr(8)});
    return it == release->end() ? std::string{} : string_of(*it);
  }
  const auto it = json.find(std::string{key});
  return it == json.end() ? std::string{} : string_of(*it);
}

std::vector<diag::Diagnostic> validate(const InfoJson& info, std::string_view repository, std::string_view gds_top,
                                       const ProgramProfile& profile) {
  std::vector<diag::Diagnostic> out;
  check_name(repository, profile, out);
  if (!gds_top.empty() && info.top_cell_name != gds_top) {
    out.push_back(diag::make(kTopCell, "doc/info.json top_cell_name \"" + info.top_cell_name +
                                           "\" differs from the layout's top cell \"" + std::string{gds_top} + "\""));
  }
  check_release(info, out);
  if (trl_kind(profile, info.design_type).empty()) {
    out.push_back(diag::make(kDesignType, "design_type \"" + info.design_type +
                                              "\" has no TRL template in profile " + profile.id));
  }
  for (const std::string& key : info.missing) {
    out.push_back(diag::make(kMissingKey, "doc/info.json lacks the key \"" + key + "\""));
  }
  return out;
}

std::string propose_digits(const std::function<std::uint32_t()>& random) {
  std::string digits;
  for (int i = 0; i < 4; ++i) {
    digits += static_cast<char>('0' + random() % 10U);
  }
  return digits;
}

}  // namespace hefesto::tapeout::shuttle::ihp
