/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 *
 * hefesto/plugin.h: the C ABI between Hefesto and its native plugins
 * (capability plugin-api, Requirements "Stable C ABI", "API versioning",
 * "Provisional API before Desktop 1.0"; openspec/changes/m13-plugins
 * design D5, Q-PLUGIN-1, Q-PLUGIN-9).
 *
 * Rules every declaration below follows:
 *   - C11 and C++20; only <stdint.h>, <stddef.h> and <stdbool.h>.
 *   - Fixed-width integers, double, bool, opaque handles, plain structs of
 *     these and function pointers. No size_t, long, bit-field or enum type in
 *     a struct: enumerations are int32_t with #define constants.
 *   - Every struct that crosses the boundary starts with uint32_t
 *     struct_size, except hf_str (the frozen two-field string view of rule 4).
 *     The receiver reads only fields that lie entirely within struct_size;
 *     fields beyond take their documented default (zero unless stated). New
 *     fields are only ever appended.
 *   - An array of structs is read with the stride given by its first
 *     element's struct_size; every element carries the same struct_size.
 *   - Strings are UTF-8 hf_str, not NUL-terminated; embedded NUL bytes are
 *     refused with HF_E_INVALID_ARG.
 *   - Memory is freed by the side that allocated it: host buffers through
 *     hf_host_api.release, plugin buffers through hf_plugin_api.release.
 *     Borrowed pointers are valid until the callback that received them
 *     returns, unless the function says otherwise.
 *   - Every function returns hf_status; HF_OK is 0 and errors are negative.
 *     No C++ exception, longjmp or signal crosses the boundary.
 *
 * Every host function's comment names its thread class (command-thread,
 * any-thread, init-only), the permission it requires (capability
 * plugin-security-and-platforms, Requirement "Permissions") and the API
 * version that added it ("since"). The SDK reference is generated from
 * these comments.
 *
 * Owner: ABI (openspec/changes/m13-plugins design D3).
 */

#ifndef HEFESTO_PLUGIN_H
#define HEFESTO_PLUGIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ---------------------------------------------------------------- versions */

#define HF_API_VERSION_MAJOR 1
#define HF_API_VERSION_MINOR 0

/* While HF_API_PROVISIONAL is 1 (until the M13 exit), layouts may change
 * between Hefesto builds without a version change, and a plugin loads only
 * into a host built from the same header: it passes back HF_API_BUILD_ID, an
 * FNV-1a 64 hash of this file computed by cmake/plugin_build_id.cmake into
 * the generated hefesto/plugin_build_id.h (Q-PLUGIN-9). */
#define HF_API_PROVISIONAL 1

#if HF_API_PROVISIONAL
#include "hefesto/plugin_build_id.h"
#endif
#ifndef HF_API_BUILD_ID
#define HF_API_BUILD_ID 0
#endif

/* The size of hf_plugin_api in API 1.0; a plugin that answers a smaller
 * struct_size is refused with PLUGIN-LOAD-003. */
#define HF_PLUGIN_API_SIZE_1_0 56u

/* ------------------------------------------------------------ attributes */

#if defined(_WIN32)
#define HF_EXPORT __declspec(dllexport)
#elif defined(__GNUC__) || defined(__clang__)
#define HF_EXPORT __attribute__((visibility("default")))
#else
#define HF_EXPORT
#endif

#if defined(__cplusplus)
#define HF_EXTERN_C extern "C"
#else
#define HF_EXTERN_C
#endif

/* HF_DEPRECATED("<replacement>") marks an item the next major may remove
 * (Requirement "Deprecation policy"); compilers report its use. */
#if defined(__cplusplus)
#define HF_DEPRECATED(replacement) [[deprecated("use " replacement)]]
#elif defined(__GNUC__) || defined(__clang__)
#define HF_DEPRECATED(replacement) __attribute__((deprecated("use " replacement)))
#else
#define HF_DEPRECATED(replacement)
#endif

/* ---------------------------------------------------------------- statuses */

typedef int32_t hf_status;

#define HF_OK 0
#define HF_E_INVALID_ARG (-1)
#define HF_E_INTERNAL (-2)
#define HF_E_STATE (-3)
#define HF_E_UNDECLARED (-4)
#define HF_E_PERMISSION (-5)
#define HF_E_WRONG_THREAD (-6)
#define HF_E_RECURSION (-7)
#define HF_E_LIMIT (-8)
#define HF_E_NOT_FOUND (-9)
#define HF_E_CANCELLED (-10)
#define HF_E_UNSUPPORTED (-11)
#define HF_E_IO (-12)
/* The most negative documented status; anything below it is undocumented. */
#define HF_E_LAST HF_E_IO

/* ----------------------------------------------------------------- handles */

typedef struct hf_ctx_s* hf_ctx;
typedef struct hf_snapshot_s* hf_snapshot;
typedef struct hf_cell_s* hf_cell;
typedef struct hf_paint_iter_s* hf_paint_iter;
typedef struct hf_istream_s* hf_istream;
typedef struct hf_ostream_s* hf_ostream;
typedef struct hf_task_s* hf_task;
typedef struct hf_cancel_s* hf_cancel;
typedef struct hf_buffer_s* hf_buffer;

/* --------------------------------------------------------------- constants */

/* hf_diagnostic.severity. Any other value is recorded as error. */
#define HF_SEVERITY_INFO 0
#define HF_SEVERITY_WARNING 1
#define HF_SEVERITY_ERROR 2

/* hf_value.kind. */
#define HF_VALUE_NONE 0
#define HF_VALUE_INT 1
#define HF_VALUE_DOUBLE 2
#define HF_VALUE_STRING 3
#define HF_VALUE_BOOL 4
#define HF_VALUE_LIST 5

/* hf_arg_desc.type (Requirement "Plugin command arguments and results"). */
#define HF_ARG_INT 1
#define HF_ARG_DOUBLE 2
#define HF_ARG_STRING 3
#define HF_ARG_BOOL 4
#define HF_ARG_COORD 5
#define HF_ARG_LAYER 6
#define HF_ARG_CELL 7
#define HF_ARG_ENUM 8

/* hf_command_desc.flags. */
#define HF_COMMAND_MUTATES 1u

/* hf_format_desc.data_kind. */
#define HF_DATA_LAYOUT 0
#define HF_DATA_SCHEMATIC 1
#define HF_DATA_NETLIST 2

/* ----------------------------------------------------------------- structs */

/* A UTF-8 string view, not NUL-terminated (rule 4). Frozen: never extended. */
typedef struct hf_str {
  const char* data;
  uint64_t len;
} hf_str;

/* A rectangle in internal units, lower-left inclusive, upper-right exclusive. */
typedef struct hf_rect {
  uint32_t struct_size;
  uint32_t reserved0;
  int64_t x0;
  int64_t y0;
  int64_t x1;
  int64_t y1;
} hf_rect;

typedef struct hf_point {
  uint32_t struct_size;
  uint32_t reserved0;
  int64_t x;
  int64_t y;
} hf_point;

/* Magic's transform: x' = a*x + b*y + c, y' = d*x + e*y + f. */
typedef struct hf_transform {
  uint32_t struct_size;
  uint32_t reserved0;
  int64_t a;
  int64_t b;
  int64_t c;
  int64_t d;
  int64_t e;
  int64_t f;
} hf_transform;

/* A diagnostic record (Requirement "Diagnostics from plugins"): code
 * <PREFIX>-<WORD>-<nnn>, otherwise rewritten to PLUGIN-DIAG-001. */
typedef struct hf_diagnostic {
  uint32_t struct_size;
  int32_t severity;
  hf_str code;
  hf_str text;
  /* Optional layout location: used when has_location is non-zero. */
  hf_str cell;
  int64_t x;
  int64_t y;
  uint32_t has_location;
  uint32_t reserved0;
} hf_diagnostic;

/* A tagged value: arguments, defaults and results. A LIST holds `count`
 * values at `items`. When a plugin returns a value whose memory it owns, it
 * sets owner_token; the host copies the value and then calls the plugin's
 * release(user, owner_token). */
typedef struct hf_value {
  uint32_t struct_size;
  int32_t kind;
  int64_t i;    /* INT, BOOL (0 or 1) */
  double d;     /* DOUBLE */
  hf_str s;     /* STRING */
  const struct hf_value* items; /* LIST */
  uint64_t count;               /* LIST */
  void* owner_token;
} hf_value;

/* One command argument of a schema. */
typedef struct hf_arg_desc {
  uint32_t struct_size;
  int32_t type;
  hf_str name;
  hf_str help;
  uint32_t required;
  uint32_t enum_count;
  const hf_str* enum_values; /* HF_ARG_ENUM only */
  hf_value default_value;    /* used when required is 0 */
} hf_arg_desc;

/* The values of one call, in schema order, defaults applied. */
typedef struct hf_command_call {
  uint32_t struct_size;
  uint32_t arg_count;
  const hf_value* args;
  hf_str name;
} hf_command_call;

/* A command handler: runs on the command thread; fills *result (kind NONE
 * when left untouched). */
typedef hf_status (*hf_command_fn)(hf_ctx ctx, void* user, const hf_command_call* call, hf_value* result);

/* A command `<prefix>::<name>`. */
typedef struct hf_command_desc {
  uint32_t struct_size;
  uint32_t flags; /* HF_COMMAND_MUTATES */
  hf_str name;
  hf_str help;
  const hf_arg_desc* args;
  uint32_t arg_count;
  uint32_t reserved0;
  hf_command_fn handler;
  void* user;
} hf_command_desc;

/* A plugin file format (Requirement "Importers and exporters"). */
typedef struct hf_format_desc {
  uint32_t struct_size;
  int32_t data_kind;
  hf_str id;
  hf_str display_name;
  const hf_str* extensions; /* each a dot plus 1-16 of [a-z0-9_-] (".csv"); at most 32 (Q-PLUGIN-36, -37) */
  uint32_t extension_count;
  uint32_t reserved0;
} hf_format_desc;

typedef hf_status (*hf_import_fn)(hf_ctx ctx, void* user, hf_istream in);
typedef hf_status (*hf_export_fn)(hf_ctx ctx, void* user, hf_snapshot snapshot, hf_cell cell, hf_ostream out);

typedef struct hf_importer_desc {
  uint32_t struct_size;
  uint32_t reserved0;
  hf_format_desc format;
  hf_import_fn run;
  void* user;
} hf_importer_desc;

typedef struct hf_exporter_desc {
  uint32_t struct_size;
  uint32_t reserved0;
  hf_format_desc format;
  hf_export_fn run;
  void* user;
} hf_exporter_desc;

/* The body of a task submitted with host->submit_task (Requirement
 * "Threading rules"): runs once on a host background worker. The host calls
 * it exactly once for every task it accepted (submit_task returned HF_OK),
 * also when the task is cancelled before it starts (host->task_cancelled then
 * answers true from the first call), so `user`, which the host never frees,
 * can always be released here. `task` is valid until the function returns; the task reports progress with
 * host->task_progress and checks host->task_cancelled, returning
 * HF_E_CANCELLED when it stops early. The status counts for the plugin's
 * fault counter like any callback's (Requirement "Fault counter and
 * breadcrumbs"). since 1.0 (provisional). */
typedef hf_status (*hf_task_fn)(hf_ctx ctx, void* user, hf_task task);

/* ------------------------------------------------------- the host's table */

/* Indices of the function pointers of hf_host_api, in table order, for
 * hf_host_has() and has_fn. Later minors append. */
#define HF_FN_RELEASE 0u
#define HF_FN_EMIT_DIAGNOSTIC 1u
#define HF_FN_HAS_FN 2u
#define HF_FN_HOST_VERSION 3u
#define HF_FN_REGISTER_COMMAND 4u
#define HF_FN_REGISTER_IMPORTER 5u
#define HF_FN_REGISTER_EXPORTER 6u
#define HF_FN_RUN_COMMAND 7u
#define HF_FN_SNAPSHOT_OPEN 8u
#define HF_FN_SNAPSHOT_TECH 9u
#define HF_FN_SNAPSHOT_CELL_FIND 10u
#define HF_FN_SNAPSHOT_CELL_INFO 11u
#define HF_FN_SNAPSHOT_CHILDREN 12u
#define HF_FN_SNAPSHOT_PAINT_BEGIN 13u
#define HF_FN_PAINT_ITER_NEXT 14u
#define HF_FN_SNAPSHOT_LABELS 15u
#define HF_FN_SNAPSHOT_PROPERTIES 16u
#define HF_FN_SNAPSHOT_SELECTION 17u
#define HF_FN_ISTREAM_READ 18u
#define HF_FN_ISTREAM_SEEK 19u
#define HF_FN_ISTREAM_SIZE 20u
#define HF_FN_OSTREAM_WRITE 21u
/* Round 2 of the provisional 1.0 table (openspec/changes/m13-plugins
 * design "As landed (R2): THREAD and FAULT"): appended, every earlier index
 * kept. While HF_API_PROVISIONAL is 1 the 1.0 table may still grow; the build
 * id tells plugins built from an older header apart (Q-PLUGIN-9). */
#define HF_FN_POST_COMMAND 22u
#define HF_FN_SUBMIT_TASK 23u
#define HF_FN_TASK_PROGRESS 24u
#define HF_FN_TASK_CANCELLED 25u
#define HF_FN_REGISTER_PANEL 26u
#define HF_FN_PANEL_SET 27u
#define HF_FN_OVERLAY_PUBLISH 28u
#define HF_FN_OVERLAY_CLEAR 29u
#define HF_FN_TEST_DEPRECATED 30u
/* The number of host functions of API 1.0 (provisional: 22 in round 1, 31
 * since round 2). */
#define HF_FN_COUNT_1_0 31u

#define HF_HOST_MAX_MAJORS 4

typedef struct hf_host_api {
  uint32_t struct_size;
  uint32_t version_major;
  uint32_t version_minor;
  uint32_t supported_major_count;
  /* The majors this host loads, current first; the rest are zero. */
  uint32_t supported_majors[HF_HOST_MAX_MAJORS];
  uint64_t build_id; /* HF_API_BUILD_ID of the host while provisional */

  /* -- core -- */

  /* Releases a buffer or handle the host returned to this plugin.
   * any-thread; no permission; since 1.0. */
  hf_status (*release)(hf_ctx ctx, void* handle);
  /* Records a diagnostic with origin plugin:<id>@<version>; at most 10 000
   * per callback, then one PLUGIN-DIAG-002.
   * any-thread; no permission; since 1.0. */
  hf_status (*emit_diagnostic)(hf_ctx ctx, const hf_diagnostic* diagnostic);
  /* *out = whether the function at `index` (HF_FN_*) is implemented.
   * any-thread; no permission; since 1.0. */
  hf_status (*has_fn)(hf_ctx ctx, uint32_t index, bool* out);
  /* The host's API version and its product version text (borrowed until the
   * plugin is unloaded). any-thread; no permission; since 1.0. */
  hf_status (*host_version)(hf_ctx ctx, uint32_t* major, uint32_t* minor, hf_str* product_version);

  /* -- registration (only while init runs; HF_E_STATE otherwise) -- */

  /* Registers `<prefix>::<name>`. The kind `command` must be declared.
   * init-only; no permission; since 1.0. */
  hf_status (*register_command)(hf_ctx ctx, const hf_command_desc* desc);
  /* Registers an importer. The kind `importer` must be declared.
   * init-only; no permission; since 1.0. */
  hf_status (*register_importer)(hf_ctx ctx, const hf_importer_desc* desc);
  /* Registers an exporter. The kind `exporter` must be declared.
   * init-only; no permission; since 1.0. */
  hf_status (*register_exporter)(hf_ctx ctx, const hf_exporter_desc* desc);

  /* -- commands -- */

  /* Runs one command line through the command API, as part of the calling
   * command's undo group. *result (may be null) borrows host text valid
   * until release(ctx, *result_owner).
   * command-thread; layout.read, layout.write or project.write by the
   * command's class (Requirement "Built-in command classes for plugins");
   * since 1.0. */
  hf_status (*run_command)(hf_ctx ctx, hf_str line, hf_str* result, hf_buffer* result_owner);

  /* -- snapshots (read-only views; released with release) -- */

  /* Takes a snapshot of the session's design data (the edit cell and its
   * hierarchy); the snapshot is then readable from any thread.
   * command-thread (HF_E_WRONG_THREAD elsewhere); layout.read; since 1.0. */
  hf_status (*snapshot_open)(hf_ctx ctx, hf_snapshot* out);
  /* The technology as a LIST value (layers, planes, scale), borrowed until
   * release(ctx, *owner). any-thread; layout.read; since 1.0. */
  hf_status (*snapshot_tech)(hf_ctx ctx, hf_snapshot snapshot, hf_value* out, hf_buffer* owner);
  /* Finds a cell by name; HF_E_NOT_FOUND when absent.
   * any-thread; layout.read; since 1.0. */
  hf_status (*snapshot_cell_find)(hf_ctx ctx, hf_snapshot snapshot, hf_str name, hf_cell* out);
  /* The cell's name, bounding box and edit state as a LIST value.
   * any-thread; layout.read; since 1.0. */
  hf_status (*snapshot_cell_info)(hf_ctx ctx, hf_snapshot snapshot, hf_cell cell, hf_value* out, hf_buffer* owner);
  /* The cell's children (use id, cell, transform, array) as a LIST value.
   * any-thread; layout.read; since 1.0. */
  hf_status (*snapshot_children)(hf_ctx ctx, hf_snapshot snapshot, hf_cell cell, hf_value* out, hf_buffer* owner);
  /* Opens a paint iterator over the cell's own tiles of one layer type,
   * clipped to *clip when it is not null (Requirement "Snapshot paint
   * enumeration"). any-thread; layout.read; since 1.0. */
  hf_status (*snapshot_paint_begin)(hf_ctx ctx, hf_snapshot snapshot, hf_cell cell, hf_str layer,
                                    const hf_rect* clip, hf_paint_iter* out);
  /* Copies up to `capacity` rectangles into `buffer` (stride
   * buffer[0].struct_size) in canonical tile order; *count 0 at the end.
   * any-thread; layout.read; since 1.0. */
  hf_status (*paint_iter_next)(hf_ctx ctx, hf_paint_iter iter, hf_rect* buffer, uint32_t capacity, uint32_t* count);
  /* The cell's labels and ports as a LIST value.
   * any-thread; layout.read; since 1.0. */
  hf_status (*snapshot_labels)(hf_ctx ctx, hf_snapshot snapshot, hf_cell cell, hf_value* out, hf_buffer* owner);
  /* The cell's properties as a LIST value.
   * any-thread; layout.read; since 1.0. */
  hf_status (*snapshot_properties)(hf_ctx ctx, hf_snapshot snapshot, hf_cell cell, hf_value* out, hf_buffer* owner);
  /* The selection, box and edit cell as a LIST value.
   * any-thread; layout.read; since 1.0. */
  hf_status (*snapshot_selection)(hf_ctx ctx, hf_snapshot snapshot, hf_value* out, hf_buffer* owner);

  /* -- streams (given to importers and exporters by the host) -- */

  /* Reads up to `capacity` bytes; *got 0 at the end.
   * command-thread; no permission; since 1.0. */
  hf_status (*istream_read)(hf_ctx ctx, hf_istream stream, void* buffer, uint64_t capacity, uint64_t* got);
  /* Seeks to an absolute offset. command-thread; no permission; since 1.0. */
  hf_status (*istream_seek)(hf_ctx ctx, hf_istream stream, uint64_t offset);
  /* The total size in bytes. command-thread; no permission; since 1.0. */
  hf_status (*istream_size)(hf_ctx ctx, hf_istream stream, uint64_t* size);
  /* Writes `len` bytes; HF_E_LIMIT past plugins.export.maxBytes.
   * command-thread (an exporter's worker may write its own stream);
   * no permission; since 1.0. */
  hf_status (*ostream_write)(hf_ctx ctx, hf_ostream stream, const void* data, uint64_t len);

  /* -- threads (Requirement "Threading rules") -- */

  /* Queues one command line to run later on the command thread, between two
   * commands, as its own undo group, logged with origin plugin:<id>@<version>.
   * The line is checked now (UTF-8, no NUL, at most 1 MiB: PLUGIN-CMD-002)
   * and its command class when it runs (PLUGIN-SEC-001 then); at most 10 000
   * lines wait per plugin (HF_E_LIMIT, PLUGIN-THR-002). Lines still waiting
   * when the plugin is disabled are dropped (PLUGIN-THR-004).
   * any-thread; layout.read, layout.write or project.write by the command's
   * class, checked when it runs; since 1.0 (provisional). */
  hf_status (*post_command)(hf_ctx ctx, hf_str line);
  /* Runs run(ctx, user, task) exactly once on a host background worker,
   * also when the task is cancelled before it starts; `name`
   * (at most 4 KiB) labels its progress. At most 64 tasks per plugin are
   * queued or running (HF_E_LIMIT, PLUGIN-THR-003). Tasks are cancelled and
   * joined before the plugin's shutdown runs.
   * any-thread; no permission; since 1.0 (provisional). */
  hf_status (*submit_task)(hf_ctx ctx, hf_task_fn run, void* user, hf_str name);
  /* Reports progress of the running task: `fraction` in [0, 1] and a short
   * message (at most 4 KiB). HF_E_INVALID_ARG for a task that is not running
   * for this plugin (PLUGIN-THR-005).
   * any-thread; no permission; since 1.0 (provisional). */
  hf_status (*task_progress)(hf_ctx ctx, hf_task task, double fraction, hf_str message);
  /* *out = whether the host asked the task to stop (plugin disabled, session
   * ending); the task then returns HF_E_CANCELLED soon.
   * any-thread; no permission; since 1.0 (provisional). */
  hf_status (*task_cancelled)(hf_ctx ctx, hf_task task, bool* out);

  /* -- panels and overlays (Requirements "Panels and views", "Overlays";
   *    design D20: trees of hf_value LISTs, copied before the call returns) -- */

  /* Registers a declarative panel: `panel` is the panel tree. The kind
   * `panel` must be declared.
   * init-only; ui.panel; since 1.0 (provisional). */
  hf_status (*register_panel)(hf_ctx ctx, const hf_value* panel);
  /* Updates a registered panel: one variable's value, or a new tree (the
   * layout of `update` is defined with the panel tree, design D20).
   * any-thread (applied on the UI thread); ui.panel; since 1.0 (provisional). */
  hf_status (*panel_set)(hf_ctx ctx, const hf_value* update);
  /* Publishes (adds or replaces) an overlay dataset. The kind `overlay` must
   * be declared. any-thread; ui.overlay; since 1.0 (provisional). */
  hf_status (*overlay_publish)(hf_ctx ctx, const hf_value* dataset);
  /* Clears one overlay dataset (a STRING value naming it) or all of the
   * plugin's (a NONE value or null).
   * any-thread; ui.overlay; since 1.0 (provisional). */
  hf_status (*overlay_clear)(hf_ctx ctx, const hf_value* which);

  /* -- test only -- */

  /* Test-only and deprecated on purpose: it exists only so that the
   * deprecation path (Requirement "Deprecation policy", golden case
   * PLUGIN-VER-03) runs end to end. It does nothing and returns HF_OK; the
   * first call per plugin and session emits PLUGIN-DEPR-001 naming has_fn as
   * the replacement. Plugins never call it.
   * any-thread; no permission; since 1.0 (provisional). */
  HF_DEPRECATED("has_fn") hf_status (*test_deprecated)(hf_ctx ctx);
} hf_host_api;

/* Whether the host's table is large enough to hold the function at `index`
 * (HF_FN_*): a plugin built for minor m that calls a function added after
 * its api.minorMin checks this first. Every slot within struct_size is set. */
static inline bool hf_host_has(const hf_host_api* host, uint32_t index) {
  return host != NULL &&
         offsetof(hf_host_api, release) + (index + 1u) * sizeof(hf_status (*)(hf_ctx, void*)) <= host->struct_size;
}

/* ------------------------------------------------------ the plugin's table */

typedef struct hf_plugin_api {
  uint32_t struct_size;
  uint32_t api_major; /* HF_API_VERSION_MAJOR the plugin was built against */
  uint32_t api_minor; /* HF_API_VERSION_MINOR the plugin was built against */
  uint32_t reserved0;
  uint64_t build_id; /* HF_API_BUILD_ID the plugin was built against */
  void* user;
  /* Registers the plugin's extensions; main thread, before the first
   * document. A non-OK status leaves the plugin failed. */
  hf_status (*init)(hf_ctx ctx, void* user);
  /* Stops the plugin's work; registrations are removed by the host. */
  hf_status (*shutdown)(hf_ctx ctx, void* user);
  /* Frees a buffer the plugin returned (an hf_value owner_token). */
  hf_status (*release)(void* user, void* ptr);
} hf_plugin_api;

/* The one exported symbol of a native plugin. */
typedef hf_status (*hf_plugin_entry_fn)(const hf_host_api* host, hf_plugin_api* out);
#define HF_PLUGIN_ENTRY_SYMBOL "hf_plugin_entry"

/* HF_PLUGIN_ENTRY names the entry function: hf_plugin_entry, or
 * hf_plugin_entry_<prefix> when the plugin is compiled into the host as a
 * built-in with -DHF_BUILTIN_PREFIX=<prefix> (Q-PLUGIN-26). A C plugin writes
 *   HF_EXTERN_C HF_EXPORT hf_status HF_PLUGIN_ENTRY(const hf_host_api* host, hf_plugin_api* out) { ... } */
#define HF_PLUGIN_ENTRY_CAT2(a, b) a##b
#define HF_PLUGIN_ENTRY_CAT(a, b) HF_PLUGIN_ENTRY_CAT2(a, b)
#if defined(HF_BUILTIN_PREFIX)
#define HF_PLUGIN_ENTRY HF_PLUGIN_ENTRY_CAT(hf_plugin_entry_, HF_BUILTIN_PREFIX)
#else
#define HF_PLUGIN_ENTRY hf_plugin_entry
#endif

/* ------------------------------------------------- layout checks (LP64) */

#if defined(__cplusplus)
#define HF_STATIC_ASSERT(cond, msg) static_assert(cond, msg)
#define HF_ALIGNOF(type) alignof(type)
#else
#define HF_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)
#define HF_ALIGNOF(type) _Alignof(type)
#endif

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
HF_STATIC_ASSERT(sizeof(hf_str) == 16 && HF_ALIGNOF(hf_str) == 8, "hf_str layout");
HF_STATIC_ASSERT(sizeof(hf_rect) == 40 && HF_ALIGNOF(hf_rect) == 8, "hf_rect layout");
HF_STATIC_ASSERT(sizeof(hf_point) == 24 && HF_ALIGNOF(hf_point) == 8, "hf_point layout");
HF_STATIC_ASSERT(sizeof(hf_transform) == 56 && HF_ALIGNOF(hf_transform) == 8, "hf_transform layout");
HF_STATIC_ASSERT(sizeof(hf_diagnostic) == 80 && HF_ALIGNOF(hf_diagnostic) == 8, "hf_diagnostic layout");
HF_STATIC_ASSERT(sizeof(hf_value) == 64 && HF_ALIGNOF(hf_value) == 8, "hf_value layout");
HF_STATIC_ASSERT(sizeof(hf_arg_desc) == 120 && HF_ALIGNOF(hf_arg_desc) == 8, "hf_arg_desc layout");
HF_STATIC_ASSERT(offsetof(hf_arg_desc, default_value) == 56, "hf_arg_desc.default_value offset");
HF_STATIC_ASSERT(sizeof(hf_command_call) == 32 && HF_ALIGNOF(hf_command_call) == 8, "hf_command_call layout");
HF_STATIC_ASSERT(sizeof(hf_command_desc) == 72 && HF_ALIGNOF(hf_command_desc) == 8, "hf_command_desc layout");
HF_STATIC_ASSERT(sizeof(hf_format_desc) == 56 && HF_ALIGNOF(hf_format_desc) == 8, "hf_format_desc layout");
HF_STATIC_ASSERT(sizeof(hf_importer_desc) == 80 && HF_ALIGNOF(hf_importer_desc) == 8, "hf_importer_desc layout");
HF_STATIC_ASSERT(sizeof(hf_exporter_desc) == 80 && HF_ALIGNOF(hf_exporter_desc) == 8, "hf_exporter_desc layout");
HF_STATIC_ASSERT(offsetof(hf_host_api, release) == 40, "hf_host_api header size");
HF_STATIC_ASSERT(sizeof(hf_host_api) == 40 + 8 * HF_FN_COUNT_1_0, "hf_host_api 1.0 size");
HF_STATIC_ASSERT(offsetof(hf_host_api, ostream_write) == 40 + 8 * HF_FN_OSTREAM_WRITE, "HF_FN_* order");
HF_STATIC_ASSERT(offsetof(hf_host_api, post_command) == 40 + 8 * HF_FN_POST_COMMAND, "HF_FN_* order");
HF_STATIC_ASSERT(offsetof(hf_host_api, overlay_clear) == 40 + 8 * HF_FN_OVERLAY_CLEAR, "HF_FN_* order");
HF_STATIC_ASSERT(sizeof(hf_plugin_api) == HF_PLUGIN_API_SIZE_1_0 && HF_ALIGNOF(hf_plugin_api) == 8,
                 "hf_plugin_api layout");
#endif

#endif /* HEFESTO_PLUGIN_H */
