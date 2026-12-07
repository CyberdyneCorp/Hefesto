/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 *
 * many_commands (org.example.manycmds, prefix many): init registers 1025 commands `many::c0000` ..
 * `many::c1024` and keeps going after a refusal (Requirement "Plugin input limits", scenario "Too many
 * commands"; PLUGIN-LIM-01). `many::c0000` returns the status the 1025th registration got (HF_E_LIMIT, -8,
 * expected) and `many::c0001` how many registrations succeeded (1024 expected).
 */
#include "../common/fixture.h"

#include <stdio.h>

static hf_status g_last_status;
static int64_t g_registered;

static hf_status many_last_status(hf_ctx ctx, void* user, const hf_command_call* call, hf_value* result) {
  (void)ctx;
  (void)user;
  (void)call;
  fx_int_result(result, g_last_status);
  return HF_OK;
}

static hf_status many_registered(hf_ctx ctx, void* user, const hf_command_call* call, hf_value* result) {
  (void)ctx;
  (void)user;
  (void)call;
  fx_int_result(result, g_registered);
  return HF_OK;
}

static hf_status fx_init(hf_ctx ctx, void* user) {
  char name[16];
  int i;
  (void)user;
  g_registered = 0;
  for (i = 0; i < 1025; ++i) {
    hf_command_fn fn = i == 0 ? many_last_status : many_registered;
    snprintf(name, sizeof name, "c%04d", i);
    g_last_status = fx_register(ctx, name, fn, NULL, 0);
    if (g_last_status == HF_OK) ++g_registered;
  }
  return HF_OK; /* the plugin stays active with its first 1024 commands */
}
