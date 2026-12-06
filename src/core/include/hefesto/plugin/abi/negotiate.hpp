// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// API version negotiation (capability plugin-api, Requirements "API
// versioning", "Provisional API before Desktop 1.0", "Stable C ABI";
// Q-PLUGIN-9; openspec/changes/m13-plugins design D5). Three checks, in the
// order the loader meets them:
//   1. before mapping: the manifest's api.major / api.minorMin against the
//      host's supported majors and their minors -> PLUGIN-LOAD-001
//      "plugin requires API <M>.<m> or later; this Hefesto provides <M>.<n>"
//      (or "... this Hefesto does not support API major <M>; it provides
//      <list>" when the major is unsupported);
//   2. after hf_plugin_entry: a non-OK status -> PLUGIN-LOAD-002, a
//      struct_size below HF_PLUGIN_API_SIZE_1_0 -> PLUGIN-LOAD-003;
//   3. while the host is provisional: the plugin's build_id must equal the
//      host's -> PLUGIN-LOAD-001 "Plugin built from another provisional
//      header: plugin build id 0x..., this Hefesto 0x... (provisional API
//      1.0)". After a refusal no plugin callback is called.
//
// Owner: ABI.

#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin.h"

namespace hefesto::plugin::abi {

/// What the host offers.
struct HostVersion {
  std::uint32_t major = HF_API_VERSION_MAJOR;
  std::uint32_t minor = HF_API_VERSION_MINOR;
  /// (major, minor) for every supported major, current first (at most
  /// HF_HOST_MAX_MAJORS).
  std::vector<std::pair<std::uint32_t, std::uint32_t>> supported{{HF_API_VERSION_MAJOR, HF_API_VERSION_MINOR}};
  bool provisional = HF_API_PROVISIONAL != 0;
  std::uint64_t build_id = HF_API_BUILD_ID;

  /// This build's version.
  [[nodiscard]] static HostVersion current() { return HostVersion{}; }
};

/// The manifest's `api` object.
struct ManifestApi {
  std::uint32_t major = 1;
  std::uint32_t minor_min = 0;
};

/// "0x1a2b3c4d5e6f7081": 16 lowercase hex digits.
[[nodiscard]] std::string format_build_id(std::uint64_t id);

/// Check 1: the manifest against the host (PLUGIN-LOAD-001).
[[nodiscard]] hefesto::diag::Status check_manifest_api(const ManifestApi& api, const HostVersion& host);

/// Checks 2 and 3 on what hf_plugin_entry returned: `entry_status` its
/// return value, `raw` the table it filled (read within its struct_size by
/// the caller into `out`). PLUGIN-LOAD-002, -003 or -001.
[[nodiscard]] hefesto::diag::Status check_plugin_api(hf_status entry_status, const hf_plugin_api& out,
                                                     const HostVersion& host);

/// All three checks (design "Area contracts": negotiate).
[[nodiscard]] hefesto::diag::Status negotiate(const ManifestApi& api, hf_status entry_status,
                                              const hf_plugin_api& out, const HostVersion& host);

}  // namespace hefesto::plugin::abi
