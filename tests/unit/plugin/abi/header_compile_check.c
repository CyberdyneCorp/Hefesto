/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 *
 * hefesto/plugin.h compiles as C11 at -Wall -Wextra -pedantic -Werror
 * (m13-plugins tasks.md 3.1, 3.6; capability plugin-api, Requirement
 * "Stable C ABI"). Compiled with -fsyntax-only by tests/unit/plugin/abi. */

#include "hefesto/plugin.h"

static hf_status entry_signature(const hf_host_api* host, hf_plugin_api* out) {
  if (host == NULL || out == NULL || !hf_host_has(host, HF_FN_RUN_COMMAND)) {
    return HF_E_INVALID_ARG;
  }
  out->struct_size = (uint32_t)sizeof(hf_plugin_api);
  out->api_major = HF_API_VERSION_MAJOR;
  out->api_minor = HF_API_VERSION_MINOR;
  out->build_id = HF_API_BUILD_ID;
  return HF_OK;
}

hf_plugin_entry_fn hefesto_header_check_entry = entry_signature;
