/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 *
 * foreign_build_id (org.example.foreign, prefix foreign): reports a provisional build id other than the
 * header's, as a plugin built from another provisional plugin.h would (Requirement "Provisional API before
 * Desktop 1.0", scenario "Plugin built from another provisional header"; PLUGIN-PROV-01). The load must be
 * refused with PLUGIN-LOAD-001 naming both ids and `provisional`, and init must never run: it would register
 * `foreign::ran`.
 */
#define FX_BUILD_ID (HF_API_BUILD_ID ^ UINT64_C(0x99aabbccddeeff00))
#include "../common/fixture.h"

static hf_status foreign_ran(hf_ctx ctx, void* user, const hf_command_call* call, hf_value* result) {
  (void)ctx;
  (void)user;
  (void)call;
  fx_int_result(result, 1);
  return HF_OK;
}

static hf_status fx_init(hf_ctx ctx, void* user) {
  (void)user;
  return fx_register(ctx, "ran", foreign_ran, NULL, 0);
}
