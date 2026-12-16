/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 *
 * deprecated_caller (org.example.deprcaller 1.0.0, prefix deprcall): `deprcall::call -times <n>` calls the
 * test-only deprecated host function test_deprecated n times (capability plugin-api, Requirement "Deprecation
 * policy", scenario "Deprecated call reported once"; PLUGIN-VER-03, m13-plugins task 3.5) and returns how many
 * calls answered HF_OK. The host must emit exactly one PLUGIN-DEPR-001 per plugin, function and session.
 * The deliberate use of a deprecated member is compiled without the deprecation warning.
 */
#include "../common/fixture.h"

static hf_status deprcall_call(hf_ctx ctx, void* user, const hf_command_call* call, hf_value* result) {
  int64_t ok = 0;
  int64_t i;
  (void)user;
  if (call->arg_count < 1 || call->args[0].kind != HF_VALUE_INT) return HF_E_INVALID_ARG;
  for (i = 0; i < call->args[0].i; ++i) {
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
    if (fx_host->test_deprecated(ctx) == HF_OK) ++ok;
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif
  }
  fx_int_result(result, ok);
  return HF_OK;
}

static hf_status fx_init(hf_ctx ctx, void* user) {
  const hf_arg_desc times = fx_int_arg("times");
  (void)user;
  return fx_register(ctx, "call", deprcall_call, &times, 1);
}
