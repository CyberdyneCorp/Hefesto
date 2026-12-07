/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 *
 * undeclared (org.example.undeclared, prefix undecl): the manifest declares only `command`, and init also
 * registers an importer (Requirement "Extension points", scenario "Undeclared extension point"; R1 has no
 * overlay registration, so the importer stands in). The importer registration must fail with
 * HF_E_UNDECLARED and PLUGIN-REG-001 while the command stays registered: `undecl::status` returns the
 * status the importer registration got (-4 expected).
 */
#include "../common/fixture.h"

static hf_status g_importer_status;

static hf_status undecl_status(hf_ctx ctx, void* user, const hf_command_call* call, hf_value* result) {
  (void)ctx;
  (void)user;
  (void)call;
  fx_int_result(result, g_importer_status);
  return HF_OK;
}

static hf_status undecl_import(hf_ctx ctx, void* user, hf_istream in) {
  (void)ctx;
  (void)user;
  (void)in;
  return HF_OK;
}

static hf_status fx_init(hf_ctx ctx, void* user) {
  hf_importer_desc importer;
  static const char* const ext = "undecl";
  hf_str extension;
  hf_status status;
  (void)user;
  status = fx_register(ctx, "status", undecl_status, NULL, 0);
  if (status != HF_OK) return status;
  extension = fx_str(ext);
  memset(&importer, 0, sizeof importer);
  importer.struct_size = (uint32_t)sizeof importer;
  importer.format.struct_size = (uint32_t)sizeof importer.format;
  importer.format.id = fx_str("undecl.fmt");
  importer.format.display_name = fx_str("Undeclared");
  importer.format.extensions = &extension;
  importer.format.extension_count = 1;
  importer.run = undecl_import;
  g_importer_status = fx_host->register_importer(ctx, &importer);
  return HF_OK; /* a refused registration does not fail init */
}
