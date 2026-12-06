// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `project new` command line of a request (the wizard's Review step and
// Create action, Q-TAPEOUT-147) and the PDK manager adapter; see
// hefesto/ops/project/project.hpp.
//
// Owner: PROJECT.

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>

#include "hefesto/ops/project/project.hpp"

namespace hefesto::ops::project {

namespace {

bool plain_char(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
         c == '.' || c == '/' || c == '@' || c == ':' || c == '+' || c == ',' || c == '=';
}

bool brace_safe(char c) {
  return c != '{' && c != '}' && c != '\\';
}

/// One Tcl word: as is when plain, in braces when that is exact, else with
/// each special character escaped.
std::string tcl_word(std::string_view word) {
  if (!word.empty() && std::all_of(word.begin(), word.end(), plain_char)) {
    return std::string{word};
  }
  if (std::all_of(word.begin(), word.end(), brace_safe)) {
    return "{" + std::string{word} + "}";
  }
  std::string out;
  for (const char c : word) {
    if (!plain_char(c)) {
      out.push_back('\\');
    }
    out.push_back(c);
  }
  return out;
}

class ManagerPdks final : public PdkVersions {
 public:
  explicit ManagerPdks(const pdk::PdkManager& manager) : manager_(manager) {}

  [[nodiscard]] diag::Outcome<std::string> resolve_variant(std::string_view name) const override {
    auto selection = manager_.catalog().resolve(name);
    if (!selection) {
      return selection.error();
    }
    return selection.value().variant->name;
  }

  [[nodiscard]] diag::Outcome<std::vector<InstalledPdk>> installed() const override {
    auto found = manager_.installed();
    if (!found) {
      return found.error();
    }
    std::vector<InstalledPdk> out;
    for (auto& version : found.value()) {
      out.push_back(InstalledPdk{std::move(version.family), std::move(version.variant), std::move(version.version.hash),
                                 std::move(version.libraries), version.enabled});
    }
    return out;
  }

 private:
  const pdk::PdkManager& manager_;
};

}  // namespace

bool valid_agent_provider(std::string_view name) noexcept {
  const auto rest_ok = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; };
  return !name.empty() && name.size() <= 32 && name.front() >= 'a' && name.front() <= 'z' &&
         std::all_of(name.begin(), name.end(), rest_ok);
}

std::string command_line(const NewProjectRequest& request) {
  std::vector<std::string> words = {"project", "new", "-template", request.template_id, "-pdk",
                                    request.pdk + (request.pdk_version ? "@" + *request.pdk_version : "")};
  if (request.units) {
    words.insert(words.end(), {"-units", *request.units});
  }
  if (request.magic_compat) {
    words.insert(words.end(), {"-magic-compat", *request.magic_compat ? "on" : "off"});
  }
  if (!request.agent_provider.empty() && request.agent_provider != "none") {
    words.insert(words.end(), {"-agent", request.agent_provider});
  }
  words.push_back(request.folder.generic_string());
  std::string out;
  for (const auto& word : words) {
    out += (out.empty() ? "" : " ") + tcl_word(word);
  }
  return out;
}

std::unique_ptr<PdkVersions> make_manager_pdks(const pdk::PdkManager& manager) {
  return std::make_unique<ManagerPdks>(manager);
}

}  // namespace hefesto::ops::project
