// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto/plugin.h compiles as C++20 at -Wall -Wextra -pedantic -Werror
// (plus -Wconversion -Wsign-conversion -Wold-style-cast, the core's set)
// (m13-plugins tasks.md 3.1, 3.6). Compiled with -fsyntax-only by
// tests/unit/plugin/abi. With HF_CHECK_DEPRECATED defined it calls an
// HF_DEPRECATED function, which -Werror must refuse (a WILL_FAIL test).

#include "hefesto/plugin.h"

namespace {

hf_status entry_signature(const hf_host_api* host, hf_plugin_api* out) {
  if (host == nullptr || out == nullptr || !hf_host_has(host, HF_FN_RUN_COMMAND)) {
    return HF_E_INVALID_ARG;
  }
  out->struct_size = static_cast<uint32_t>(sizeof(hf_plugin_api));
  out->api_major = HF_API_VERSION_MAJOR;
  out->api_minor = HF_API_VERSION_MINOR;
  out->build_id = HF_API_BUILD_ID;
  return HF_OK;
}

}  // namespace

#if defined(HF_CHECK_DEPRECATED)
HF_DEPRECATED("hf_new_call") int hf_old_call();
int use_old_call();
int use_old_call() {
  return hf_old_call();
}
#endif

extern "C" hf_plugin_entry_fn hefesto_header_check_entry;
hf_plugin_entry_fn hefesto_header_check_entry = entry_signature;
