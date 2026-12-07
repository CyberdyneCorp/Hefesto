/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 * PLUGIN-SDK-02: hefesto/plugin.h compiles as C11 with -Wall -Wextra -pedantic -Werror. */
#include <hefesto/plugin.h>

hf_status hf_sdk_header_probe(const hf_host_api* host);

hf_status hf_sdk_header_probe(const hf_host_api* host) {
  hf_plugin_api api = {0};
  api.struct_size = (uint32_t)sizeof api;
  api.build_id = HF_API_BUILD_ID;
  return hf_host_has(host, HF_FN_OSTREAM_WRITE) ? HF_OK : HF_E_UNSUPPORTED;
}
