// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: ABI (openspec/changes/m13-plugins design D5, Q-PLUGIN-9).

#include "hefesto/plugin/abi/negotiate.hpp"

#include <array>
#include <cstdio>

#include "hefesto/plugin/abi/codes.hpp"

namespace hefesto::plugin::abi {

namespace {

std::string version_text(std::uint32_t major, std::uint32_t minor) {
  return std::to_string(major) + "." + std::to_string(minor);
}

std::string supported_list(const HostVersion& host) {
  std::string out;
  for (const auto& [major, minor] : host.supported) {
    out += (out.empty() ? "" : ", ") + version_text(major, minor);
  }
  return out;
}

}  // namespace

std::string format_build_id(std::uint64_t id) {
  std::array<char, 19> buffer{};
  std::snprintf(buffer.data(), buffer.size(), "0x%016llx", static_cast<unsigned long long>(id));
  return std::string{buffer.data()};
}

hefesto::diag::Status check_manifest_api(const ManifestApi& api, const HostVersion& host) {
  for (const auto& [major, minor] : host.supported) {
    if (major != api.major) {
      continue;
    }
    if (minor >= api.minor_min) {
      return hefesto::diag::Done{};
    }
    return hefesto::diag::make(codes::kLoadApiVersion, "plugin requires API " + version_text(api.major, api.minor_min) +
                                                           " or later; this Hefesto provides " +
                                                           version_text(major, minor));
  }
  return hefesto::diag::make(codes::kLoadApiVersion, "plugin requires API " + version_text(api.major, api.minor_min) +
                                                         " or later; this Hefesto does not support API major " +
                                                         std::to_string(api.major) + " (it provides " +
                                                         supported_list(host) + ")");
}

hefesto::diag::Status check_plugin_api(hf_status entry_status, const hf_plugin_api& out, const HostVersion& host) {
  if (entry_status != HF_OK) {
    return hefesto::diag::make(codes::kLoadEntryFailed,
                               "hf_plugin_entry returned status " + std::to_string(entry_status));
  }
  if (out.struct_size < HF_PLUGIN_API_SIZE_1_0) {
    return hefesto::diag::make(codes::kLoadShortPluginApi,
                               "hf_plugin_api.struct_size is " + std::to_string(out.struct_size) +
                                   " bytes; API 1.0 needs at least " + std::to_string(HF_PLUGIN_API_SIZE_1_0));
  }
  if (host.provisional && out.build_id != host.build_id) {
    return hefesto::diag::make(codes::kLoadApiVersion,
                               "Plugin built from another provisional header: plugin build id " +
                                   format_build_id(out.build_id) + ", this Hefesto " +
                                   format_build_id(host.build_id) + " (provisional API " +
                                   version_text(host.major, host.minor) + "; rebuild the plugin)");
  }
  return hefesto::diag::Done{};
}

hefesto::diag::Status negotiate(const ManifestApi& api, hf_status entry_status, const hf_plugin_api& out,
                                const HostVersion& host) {
  auto manifest = check_manifest_api(api, host);
  if (!manifest) {
    return manifest;
  }
  return check_plugin_api(entry_status, out, host);
}

}  // namespace hefesto::plugin::abi
