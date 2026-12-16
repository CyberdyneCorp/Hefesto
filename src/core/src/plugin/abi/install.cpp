// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin/abi: the core host functions release, has_fn and host_version, and
// the test-only deprecated test_deprecated (openspec/changes/m13-plugins
// design D5, task 3.5). Owner: ABI.

#include "hefesto/plugin/abi/deprecation.hpp"
#include "hefesto/plugin/abi/host_installers.hpp"
#include "hefesto/version.hpp"

namespace hefesto::plugin::abi {

namespace {

/// Rule 5: a host buffer goes back through the host; anything else is
/// refused (HF_E_INVALID_ARG).
hf_status release_impl(hf_ctx ctx, void* handle) {
  return slot_of(ctx)->allocations.release(handle);
}

hf_status has_fn_impl(hf_ctx ctx, std::uint32_t index, bool* out) {
  if (out == nullptr) {
    return HF_E_INVALID_ARG;
  }
  *out = slot_of(ctx)->functions.implemented(index);
  return HF_OK;
}

hf_status host_version_impl(hf_ctx ctx, std::uint32_t* major, std::uint32_t* minor, hf_str* product_version) {
  const PluginSlot& slot = *slot_of(ctx);
  if (major != nullptr) {
    *major = slot.host_api.version_major;
  }
  if (minor != nullptr) {
    *minor = slot.host_api.version_minor;
  }
  if (product_version != nullptr) {
    const std::string_view text = hefesto::kVersion;  // static storage: valid for the plugin's lifetime
    *product_version = hf_str{text.data(), text.size()};
  }
  return HF_OK;
}

/// The test-only deprecated function (PLUGIN-VER-03): does nothing; the
/// first call per plugin and session reports PLUGIN-DEPR-001.
hf_status test_deprecated_impl(hf_ctx ctx) {
  note_deprecated_call(*slot_of(ctx), "test_deprecated", "has_fn");
  return HF_OK;
}

}  // namespace

void install_host_functions(HostFunctionTable& table) {
  table.set<HF_FN_RELEASE>(&release_impl);
  table.set<HF_FN_HAS_FN>(&has_fn_impl);
  table.set<HF_FN_HOST_VERSION>(&host_version_impl);
  table.set<HF_FN_TEST_DEPRECATED>(&test_deprecated_impl);
}

}  // namespace hefesto::plugin::abi
