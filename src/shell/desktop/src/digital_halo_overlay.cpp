// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The halo overlay's provider and switch (digital_halo_overlay.hpp). The
// canvas draws on the UI thread only, so the registry is not locked.
// Owner: SHELL.

#include "hefesto/shell/digital_halo_overlay.hpp"

#include <utility>

namespace hefesto::shell::digital {

namespace {

struct HaloRegistry {
  HaloProvider provider;
  bool shown = false;
};

HaloRegistry& registry() {
  static HaloRegistry r;
  return r;
}

}  // namespace

void set_halo_provider(HaloProvider provider) { registry().provider = std::move(provider); }

void set_halo_shown(bool shown) { registry().shown = shown; }

bool halo_shown() { return registry().shown; }

std::vector<HaloOutline> visible_halos() {
  const HaloRegistry& r = registry();
  if (!r.shown || !r.provider) return {};
  std::vector<HaloOutline> out = r.provider();
  std::erase_if(out, [](const HaloOutline& h) { return h.halo == h.bbox; });
  return out;
}

}  // namespace hefesto::shell::digital
