/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 *
 * bad_status (org.example.badstatus, prefix badstatus): `badstatus::ret -value <int>` returns its argument,
 * truncated to int32, as the handler's status: values outside the documented set (positive, or below
 * HF_E_LAST such as -13, -99 or INT32_MIN) must count as faults (Requirement "Fault counter and breadcrumbs")
 * and reach the caller as an error, never as success.
 */
#include "../common/fixture.h"

static hf_status badstatus_ret(hf_ctx ctx, void* user, const hf_command_call* call, hf_value* result) {
  (void)ctx;
  (void)user;
  (void)result;
  if (call->arg_count < 1 || call->args[0].kind != HF_VALUE_INT) return HF_E_INVALID_ARG;
  return (hf_status)call->args[0].i;
}

static hf_status fx_init(hf_ctx ctx, void* user) {
  const hf_arg_desc value = fx_int_arg("value");
  (void)user;
  return fx_register(ctx, "ret", badstatus_ret, &value, 1);
}
