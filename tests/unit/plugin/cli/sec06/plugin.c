/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 *
 * The plugin library of PLUGIN-SEC-06: it needs libgeom (DT_NEEDED /
 * LC_LOAD_DYLIB), which the test either plants on the library search path
 * (refused) or puts in the plugin's own bin/<platform>/ (mapped first). */

int geom_area(int w, int h);
int sec06_area(void);

int sec06_area(void) {
  return geom_area(6, 7);
}
