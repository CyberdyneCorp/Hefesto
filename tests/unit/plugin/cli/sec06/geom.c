/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 The Hefesto Authors
 *
 * libgeom of PLUGIN-SEC-06: a dependency a plugin library needs. */

int geom_area(int w, int h);

int geom_area(int w, int h) {
  return w * h;
}
