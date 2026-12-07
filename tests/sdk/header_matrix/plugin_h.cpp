// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
// PLUGIN-SDK-02: hefesto/plugin.h compiles as C++20 with -Wall -Wextra -pedantic -Werror.
#include <hefesto/plugin.h>

extern "C" hf_status hf_sdk_header_probe_cxx(const hf_host_api* host);

extern "C" hf_status hf_sdk_header_probe_cxx(const hf_host_api* host) {
  hf_plugin_api api{};
  api.struct_size = sizeof api;
  api.build_id = HF_API_BUILD_ID;
  return hf_host_has(host, HF_FN_OSTREAM_WRITE) ? HF_OK : HF_E_UNSUPPORTED;
}
