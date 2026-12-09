// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fuzz target of the `.lyp` reader and the layer-list resolution
// (tapeout-signoff-checklist "Layer-map sanity", "Sign-off input safety and
// limits"; m13-tapeout-signoff design D13).
//
// Owner: LAYERS.

#include <cstddef>
#include <cstdint>

#include "fuzz_common.hpp"
#include "hefesto/tapeout/signoff/layers/layers.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace so = hefesto::tapeout::signoff;
  auto entries = so::parse_lyp(hefesto::fuzz::as_text(data, size));
  if (entries.ok()) {
    so::LayerRules rules;
    rules.valid = {"1/0"};
    rules.forbidden = {"met5.*", "MetalTop"};
    (void)so::resolve_layer_lists(entries.value(), rules);
  }
  return 0;
}
