/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 *
 * crash (org.example.crash 1.0.0, prefix nullcrash): `nullcrash::null` dereferences a null pointer inside its handler, so
 * the host process dies with an open breadcrumb (capability plugin-api, Requirement "Fault handling", scenario
 * "Crash attribution"; PLUGIN-FLT-01, m13-plugins task 12.4). `nullcrash::ok` returns 1. Used by the hefesto-cli test
 * "Crash attribution" (tests/unit/plugin/cli/crash_attribution_tests.cpp), which runs it in a child process.
 */
#include "../common/fixture.h"

static int* volatile crash_target = NULL;

static hf_status crash_null(hf_ctx ctx, void* user, const hf_command_call* call, hf_value* result) {
  (void)ctx;
  (void)user;
  (void)call;
  (void)result;
  *crash_target = 1; /* SIGSEGV: the crash under test */
  return HF_OK;
}

static hf_status crash_ok(hf_ctx ctx, void* user, const hf_command_call* call, hf_value* result) {
  (void)ctx;
  (void)user;
  (void)call;
  fx_int_result(result, 1);
  return HF_OK;
}

static hf_status fx_init(hf_ctx ctx, void* user) {
  hf_status s;
  (void)user;
  s = fx_register(ctx, "null", crash_null, NULL, 0);
  return s != HF_OK ? s : fx_register(ctx, "ok", crash_ok, NULL, 0);
}
