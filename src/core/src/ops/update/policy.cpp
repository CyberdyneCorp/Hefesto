// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Update policy (design D9; Q-TAPEOUT-138, -139): rollback and freeze
// refusal, artifact checks, install plans and the feed-check request bytes.
//
// Owner: UPDATE.

#include "hefesto/ops/update/policy.hpp"

#include <algorithm>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/ops/net/endpoints.hpp"
#include "hefesto/ops/update/codes.hpp"
#include "hefesto/ops/update/semver.hpp"

namespace hefesto::ops::update {

namespace {

const Artifact* artifact_for(const Manifest& manifest, const InstalledState& installed) {
  const auto it = std::find_if(manifest.artifacts.begin(), manifest.artifacts.end(), [&](const Artifact& a) {
    return a.platform == installed.platform && a.arch == installed.arch && a.kind == installed.kind;
  });
  return it == manifest.artifacts.end() ? nullptr : &*it;
}

bool os_supported(const Manifest& manifest, const InstalledState& installed) {
  const auto it = manifest.minimum_os.find(platform_name(installed.platform));
  if (it == manifest.minimum_os.end()) {
    return true;
  }
  const auto order = compare_dotted(installed.os_version, it->second);
  return order.has_value() && *order >= 0;
}

bool is_published(std::string_view t) {
  return t.size() == 20 && t[4] == '-' && t[10] == 'T' && t.back() == 'Z';
}

}  // namespace

diag::Outcome<Offer> evaluate(const Manifest& manifest, const InstalledState& installed) {
  if (manifest.channel != consent::channel_name(installed.channel)) {
    return diag::make(codes::kWrongChannel, "update manifest of channel '" + manifest.channel + "' refused; '" +
                                                std::string{consent::channel_name(installed.channel)} +
                                                "' was requested");
  }
  if (installed.last_published && manifest.published < *installed.last_published) {
    return diag::make(codes::kStale, "update manifest published " + manifest.published +
                                         " refused: the last accepted manifest was published " +
                                         *installed.last_published);
  }
  const auto offered = parse_semver(manifest.version);
  const auto current = parse_semver(installed.version);
  if (!offered || !current || compare(*offered, *current) <= 0) {
    return diag::make(codes::kNotNewer, "no update: " + manifest.version + " is not newer than the installed " +
                                            installed.version);
  }
  const Artifact* artifact = artifact_for(manifest, installed);
  if (artifact == nullptr || !os_supported(manifest, installed)) {
    return diag::make(codes::kNoArtifact, "no update " + manifest.version + " for " +
                                              std::string{platform_name(installed.platform)} + " " + installed.arch +
                                              " " + std::string{kind_name(installed.kind)} + " on OS " +
                                              installed.os_version);
  }
  return Offer{manifest.version, manifest.published, manifest.notes_url, *artifact};
}

UpdateState read_update_state(std::optional<std::string_view> text, std::vector<diag::Diagnostic>& warnings) {
  UpdateState state;
  if (!text) {
    return state;
  }
  const auto json = text->size() > 64 * 1024 ? nlohmann::json(nlohmann::json::value_t::discarded)
                                             : nlohmann::json::parse(text->begin(), text->end(), nullptr, false);
  // Member types are checked before reading (json.value() throws on a wrong-typed member).
  bool shaped = json.is_object() && json.contains("version") && json["version"].is_number_integer() &&
                json["version"] == 1 && json.contains("last_published") && json["last_published"].is_object();
  if (shaped) {
    for (const auto& [channel, published] : json["last_published"].items()) {
      if ((channel == "stable" || channel == "beta") && published.is_string() &&
          is_published(published.get<std::string>())) {
        state.last_published.emplace(channel, published.get<std::string>());
        continue;
      }
      shaped = false;
    }
  }
  if (!shaped) {
    warnings.push_back(diag::make(codes::kStateMalformed, "update state is malformed and treated as empty"));
    state.last_published.clear();
  }
  return state;
}

std::string update_state_text(const UpdateState& state) {
  nlohmann::ordered_json json;
  json["version"] = 1;
  json["last_published"] = nlohmann::ordered_json::object();
  for (const auto& [channel, published] : state.last_published) {
    json["last_published"][channel] = published;
  }
  return json.dump() + "\n";
}

void accept(UpdateState& state, const Manifest& manifest) {
  auto it = state.last_published.find(manifest.channel);
  if (it == state.last_published.end()) {
    state.last_published.emplace(manifest.channel, manifest.published);
  } else if (manifest.published > it->second) {
    it->second = manifest.published;
  }
}

diag::Status verify_artifact(const Artifact& artifact, std::span<const std::byte> bytes, const CryptoPort& crypto) {
  if (!crypto.available()) {
    return diag::make(codes::kNoCrypto, "update discarded: no digest service in this build");
  }
  if (bytes.size() != artifact.size) {
    return diag::make(codes::kTampered, "update discarded: " + std::to_string(bytes.size()) +
                                            " bytes downloaded, the signed size is " + std::to_string(artifact.size));
  }
  const std::span<const std::uint8_t> data{reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()};
  if (crypto.sha256(data) != artifact.sha256) {
    return diag::make(codes::kTampered, "update discarded: its SHA-256 differs from the signed value");
  }
  return diag::Done{};
}

InstallPlan plan_install(const Offer& offer, PackageKind kind) {
  using enum InstallStep;
  InstallPlan plan;
  plan.kind = kind;
  plan.size = offer.artifact.size;
  plan.sha256 = offer.artifact.sha256;
  switch (kind) {
    case PackageKind::macos_zip:
      plan.download_url = offer.artifact.url;
      plan.steps = {confirm_download, download,        verify,      unpack_to_staging,
                    verify_code_signature, confirm_restart, swap_at_quit};
      break;
    case PackageKind::appimage:
      plan.download_url = offer.artifact.url;
      plan.steps = {confirm_download, download, verify, confirm_restart, rename_over_running};
      break;
    case PackageKind::deb:
      plan.steps = {notify_package_manager};
      plan.message = "Hefesto " + offer.version + " is available; update it with your package manager "
                     "(for example `sudo apt install --only-upgrade hefesto`).";
      break;
  }
  return plan;
}

std::optional<std::string> feed_request_text(std::string_view feed_url, consent::Channel channel,
                                             std::string_view user_agent) {
  if (feed_url.empty() || !net::validate_endpoint(feed_url).ok()) {
    return std::nullopt;
  }
  const auto scheme_end = feed_url.find("://") + 3;
  const auto path_start = feed_url.find('/', scheme_end);
  const std::string_view authority = feed_url.substr(scheme_end, path_start - scheme_end);
  std::string base{path_start == std::string_view::npos ? std::string_view{} : feed_url.substr(path_start)};
  while (!base.empty() && base.back() == '/') {
    base.pop_back();
  }
  const std::string manifest = base + "/channels/" + std::string{consent::channel_name(channel)} + ".json";
  const auto request = [&](const std::string& path, std::string_view accept) {
    return "GET " + path + " HTTP/1.1\r\nHost: " + std::string{authority} + "\r\nUser-Agent: " +
           std::string{user_agent} + "\r\nAccept: " + std::string{accept} + "\r\n\r\n";
  };
  return request(manifest, "application/json") + request(manifest + ".sig", "text/plain");
}

std::string user_agent(std::string_view version, std::string_view os_name, std::string_view arch) {
  return "Hefesto/" + std::string{version} + " (" + std::string{os_name} + "; " + std::string{arch} + ")";
}

}  // namespace hefesto::ops::update
