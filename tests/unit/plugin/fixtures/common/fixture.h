/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 *
 * Helpers shared by the C fixture plugins of tests/unit/plugin/fixtures (m13-plugins task 10.4): the entry
 * boilerplate and a one-call command registration. Each fixture is one translation unit that defines
 * fx_init() and includes this header once; HF_PLUGIN_ENTRY becomes hf_plugin_entry_<prefix> when the fixture
 * is built as a static built-in (-DHF_BUILTIN_PREFIX=<prefix>).
 */
#ifndef HEFESTO_TESTS_PLUGIN_FIXTURE_H
#define HEFESTO_TESTS_PLUGIN_FIXTURE_H

#include <hefesto/plugin.h>

#include <string.h>

static const hf_host_api* fx_host;

static inline hf_str fx_str(const char* text) {
  hf_str s;
  s.data = text;
  s.len = (uint64_t)strlen(text);
  return s;
}

/* Registers `<prefix>::<name>` with `arg_count` arguments of `args` (may be NULL). */
static inline hf_status fx_register(hf_ctx ctx, const char* name, hf_command_fn handler, const hf_arg_desc* args,
                             uint32_t arg_count) {
  hf_command_desc d;
  memset(&d, 0, sizeof d);
  d.struct_size = (uint32_t)sizeof d;
  d.name = fx_str(name);
  d.args = args;
  d.arg_count = arg_count;
  d.handler = handler;
  return fx_host->register_command(ctx, &d);
}

static inline hf_arg_desc fx_int_arg(const char* name) {
  hf_arg_desc a;
  memset(&a, 0, sizeof a);
  a.struct_size = (uint32_t)sizeof a;
  a.type = HF_ARG_INT;
  a.name = fx_str(name);
  a.required = 1;
  return a;
}

static inline void fx_int_result(hf_value* result, int64_t value) {
  result->kind = HF_VALUE_INT;
  result->i = value;
}

static hf_status fx_init(hf_ctx ctx, void* user);

static hf_status fx_shutdown(hf_ctx ctx, void* user) {
  (void)ctx;
  (void)user;
  return HF_OK;
}

static hf_status fx_release(void* user, void* ptr) {
  (void)user;
  (void)ptr;
  return HF_OK;
}

/* The build id the fixture reports; foreign_build_id.c overrides it before including this header. */
#ifndef FX_BUILD_ID
#define FX_BUILD_ID HF_API_BUILD_ID
#endif

HF_EXTERN_C HF_EXPORT hf_status HF_PLUGIN_ENTRY(const hf_host_api* host, hf_plugin_api* out) {
  if (host == NULL || out == NULL) return HF_E_INVALID_ARG;
  fx_host = host;
  memset(out, 0, sizeof *out);
  out->struct_size = (uint32_t)sizeof *out;
  out->api_major = HF_API_VERSION_MAJOR;
  out->api_minor = HF_API_VERSION_MINOR;
  out->build_id = FX_BUILD_ID;
  out->init = fx_init;
  out->shutdown = fx_shutdown;
  out->release = fx_release;
  return HF_OK;
}

#endif /* HEFESTO_TESTS_PLUGIN_FIXTURE_H */
