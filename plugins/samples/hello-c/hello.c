/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 *
 * hello-c: the C11 sample plugin (capability plugin-sdk, Requirement "Sample plugins"; m13-plugins task 10.1).
 * It shows the whole C ABI contract in one file:
 *   - the one exported symbol hf_plugin_entry (HF_PLUGIN_ENTRY: hf_plugin_entry_hello as a built-in);
 *   - a command `hello::greet -name <string>` registered in init, returning the string `hi <name>`;
 *   - a result buffer the plugin allocates and frees in its release callback (rule 5, ownership);
 *   - an info diagnostic with a code under the plugin's prefix (HELLO-GREET-001).
 */

#include <hefesto/plugin.h>

#include <stdlib.h>
#include <string.h>

static const hf_host_api* g_host; /* the host's table, kept from hf_plugin_entry */

static hf_str hello_str(const char* text) {
  hf_str s;
  s.data = text;
  s.len = (uint64_t)strlen(text);
  return s;
}

static void hello_info(hf_ctx ctx, const char* text, size_t len) {
  hf_diagnostic d;
  memset(&d, 0, sizeof d);
  d.struct_size = (uint32_t)sizeof d;
  d.severity = HF_SEVERITY_INFO;
  d.code = hello_str("HELLO-GREET-001");
  d.text.data = text;
  d.text.len = (uint64_t)len;
  g_host->emit_diagnostic(ctx, &d);
}

/* hello::greet -name <string>: the host validated the schema, so args[0] is the STRING `name`. */
static hf_status hello_greet(hf_ctx ctx, void* user, const hf_command_call* call, hf_value* result) {
  static const char greeting[] = "hi ";
  const hf_value* name = call->arg_count > 0 ? &call->args[0] : NULL;
  size_t len;
  char* text;
  (void)user;
  if (name == NULL || name->kind != HF_VALUE_STRING) return HF_E_INVALID_ARG;
  len = sizeof greeting - 1 + (size_t)name->s.len;
  text = (char*)malloc(len + 1);
  if (text == NULL) return HF_E_INTERNAL;
  memcpy(text, greeting, sizeof greeting - 1);
  memcpy(text + sizeof greeting - 1, name->s.data, (size_t)name->s.len);
  text[len] = '\0';
  hello_info(ctx, text, len);
  result->kind = HF_VALUE_STRING;
  result->s.data = text;
  result->s.len = (uint64_t)len;
  result->owner_token = text; /* the host copies the value, then calls hello_release(user, text) */
  return HF_OK;
}

static hf_status hello_init(hf_ctx ctx, void* user) {
  hf_arg_desc name;
  hf_command_desc greet;
  (void)user;
  memset(&name, 0, sizeof name);
  name.struct_size = (uint32_t)sizeof name;
  name.type = HF_ARG_STRING;
  name.name = hello_str("name");
  name.help = hello_str("who to greet");
  name.required = 1;
  memset(&greet, 0, sizeof greet);
  greet.struct_size = (uint32_t)sizeof greet;
  greet.name = hello_str("greet");
  greet.help = hello_str("returns hi <name>");
  greet.args = &name;
  greet.arg_count = 1;
  greet.handler = hello_greet;
  return g_host->register_command(ctx, &greet);
}

static hf_status hello_shutdown(hf_ctx ctx, void* user) {
  (void)ctx;
  (void)user;
  return HF_OK;
}

static hf_status hello_release(void* user, void* ptr) {
  (void)user;
  free(ptr);
  return HF_OK;
}

HF_EXTERN_C HF_EXPORT hf_status HF_PLUGIN_ENTRY(const hf_host_api* host, hf_plugin_api* out) {
  if (host == NULL || out == NULL) return HF_E_INVALID_ARG;
  g_host = host;
  memset(out, 0, sizeof *out);
  out->struct_size = (uint32_t)sizeof *out;
  out->api_major = HF_API_VERSION_MAJOR;
  out->api_minor = HF_API_VERSION_MINOR;
  out->build_id = HF_API_BUILD_ID;
  out->init = hello_init;
  out->shutdown = hello_shutdown;
  out->release = hello_release;
  return HF_OK;
}
