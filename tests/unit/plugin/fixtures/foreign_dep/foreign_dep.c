/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 *
 * foreign_dep (org.example.foreigndep, prefix foreigndep): links libgeom, a shared library that is NOT in the
 * plugin's bin/<platform>/ (it is built into planted/ next to the fixture's staging root, with no run path).
 * Requirement "Native library dependency resolution", scenario "Dependency outside the plugin"
 * (PLUGIN-LOAD-06) and PLUGIN-SEC-06: the load must be refused with PLUGIN-LOAD-006 naming libgeom, and the
 * planted copy must not be mapped even when LD_LIBRARY_PATH / DYLD_LIBRARY_PATH points at planted/.
 * `foreigndep::area` would return geom_area(3, 4) = 12 if it ever ran.
 */
#include "../common/fixture.h"

extern int64_t geom_area(int64_t w, int64_t h);

static hf_status foreigndep_area(hf_ctx ctx, void* user, const hf_command_call* call, hf_value* result) {
  (void)ctx;
  (void)user;
  (void)call;
  fx_int_result(result, geom_area(3, 4));
  return HF_OK;
}

static hf_status fx_init(hf_ctx ctx, void* user) {
  (void)user;
  return fx_register(ctx, "area", foreigndep_area, NULL, 0);
}
