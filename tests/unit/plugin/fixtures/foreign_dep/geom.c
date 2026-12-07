/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 *
 * libgeom: the non-system dependency of the foreign_dep fixture (planted, never staged with the plugin).
 */
#include <stdint.h>

#if defined(__GNUC__) || defined(__clang__)
#define GEOM_EXPORT __attribute__((visibility("default")))
#else
#define GEOM_EXPORT
#endif

GEOM_EXPORT int64_t geom_area(int64_t w, int64_t h);

GEOM_EXPORT int64_t geom_area(int64_t w, int64_t h) { return w * h; }
