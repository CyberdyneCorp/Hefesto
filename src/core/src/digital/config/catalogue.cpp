// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The bundled variable catalogue and the editor's checked edits
// (catalogue.hpp; Q-DIGITAL-20, -59). The catalogue files are trusted data
// built into the core; each is read once with nlohmann/json and kept for the
// process lifetime.
//
// Owner: CONFIG.

#include "hefesto/digital/config/catalogue.hpp"

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/digital/codes.hpp"

namespace hefesto::digital::config {

namespace {

using Json = nlohmann::json;

VariableInfo variable_from(const std::string& name, const Json& body) {
  VariableInfo info;
  info.name = name;
  const auto text = [&](const char* member) {
    return body.contains(member) && body.at(member).is_string() ? body.at(member).get<std::string>() : std::string{};
  };
  info.type = text("type");
  info.units = text("units");
  info.description = text("description");
  info.default_text = body.contains("default") ? body.at("default").dump() : "null";
  info.optional = body.value("optional", false);
  info.pdk = body.value("pdk", false);
  if (body.contains("deprecated_names") && body.at("deprecated_names").is_array()) {
    for (const Json& old : body.at("deprecated_names")) {
      if (old.is_string()) {
        info.deprecated_names.push_back(old.get<std::string>());
      }
    }
  }
  return info;
}

}  // namespace

const VariableInfo* VariableCatalogue::find(std::string_view name) const {
  if (const auto it = variables_.find(name); it != variables_.end()) {
    return &it->second;
  }
  if (const auto old = deprecated_.find(name); old != deprecated_.end()) {
    return find(old->second);
  }
  return nullptr;
}

const VariableCatalogue* load_catalogue(std::string_view version, std::string_view flow) {
  static std::mutex mutex;
  static std::map<std::string, std::unique_ptr<VariableCatalogue>, std::less<>> cache;
  const std::lock_guard<std::mutex> lock(mutex);
  const std::string key = std::string{version} + "/" + std::string{flow};
  if (const auto it = cache.find(key); it != cache.end()) {
    return it->second.get();
  }
  std::unique_ptr<VariableCatalogue>& slot = cache[key];  // nullptr remembered too
  const auto text = bundled_digital_asset("librelane-" + std::string{version} + "-variables.json");
  if (!text) {
    return nullptr;
  }
  const Json json = Json::parse(*text, nullptr, /*allow_exceptions=*/false);
  if (!json.is_object() || !json.contains("variables") || !json.contains("flows") ||
      !json.at("flows").contains(flow)) {
    return nullptr;
  }
  auto catalogue = std::make_unique<VariableCatalogue>();
  catalogue->version_ = std::string{version};
  catalogue->flow_ = std::string{flow};
  for (const auto& [name, body] : json.at("variables").items()) {
    VariableInfo info = variable_from(name, body);
    for (const std::string& old : info.deprecated_names) {
      catalogue->deprecated_.emplace(old, name);
    }
    catalogue->variables_.emplace(name, std::move(info));
  }
  for (const Json& name : json.at("flows").at(flow)) {
    if (const VariableInfo* info = name.is_string() ? catalogue->find(name.get<std::string>()) : nullptr) {
      catalogue->flow_variables_.push_back(info);
    }
  }
  slot = std::move(catalogue);
  return slot.get();
}

std::string config_flow(const ConfigDocument& doc) {
  const ConfigNode* flow = doc.get({"meta", "flow"});
  return flow != nullptr && flow->kind == NodeKind::string && !flow->text.empty() ? flow->text
                                                                                  : std::string{kDefaultFlow};
}

namespace {

bool is_section(std::string_view key) noexcept {
  return key.starts_with("pdk::") || key.starts_with("scl::");
}

void validate_mapping(const ConfigNode& mapping, const VariableCatalogue& catalogue,
                      std::vector<diag::Diagnostic>& out) {
  for (const ConfigNode& member : mapping.items) {
    if (member.key == "meta") {
      continue;
    }
    if (is_section(member.key) && member.kind == NodeKind::mapping) {
      validate_mapping(member, catalogue, out);
    } else if (const VariableInfo* info = catalogue.find(member.key)) {
      if (auto ok = check_value(*info, member); !ok) {
        out.push_back(ok.error());
      }
    } else {
      out.push_back(diag::make(codes::kConfigUnknownKey, "configuration key " + member.key +
                                                             " is not a variable of LibreLane " +
                                                             catalogue.version()));
    }
  }
}

}  // namespace

std::vector<diag::Diagnostic> validate(const ConfigDocument& doc, const VariableCatalogue* catalogue) {
  std::vector<diag::Diagnostic> out;
  if (catalogue != nullptr && doc.root() != nullptr) {
    validate_mapping(*doc.root(), *catalogue, out);
  }
  return out;
}

diag::Outcome<std::vector<diag::Diagnostic>> set_variable(ConfigDocument& doc, const ConfigPath& path,
                                                          const ConfigNode& value,
                                                          const VariableCatalogue* catalogue) {
  std::vector<diag::Diagnostic> warnings;
  const bool variable = !path.empty() && path.back() != "meta" && !is_section(path.back());
  if (catalogue != nullptr && variable) {
    if (const VariableInfo* info = catalogue->find(path.back())) {
      if (auto ok = check_value(*info, value); !ok) {
        return ok.error();
      }
    } else {
      warnings.push_back(diag::make(codes::kConfigUnknownKey, "configuration key " + path.back() +
                                                                  " is not a variable of LibreLane " +
                                                                  catalogue->version()));
    }
  }
  if (auto ok = doc.set(path, value); !ok) {
    return ok.error();
  }
  return warnings;
}

}  // namespace hefesto::digital::config
