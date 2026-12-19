// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fuzz target of the sky130 seal ring templates (tapeout-seal-ring "sky130
// seal ring assembly", "Seal ring input limits"; openspec/changes/
// m13-tapeout-sealring design D15): a mutated template `.mag` text (or the
// seal ring technology) goes through reading with the 4 MiB cap, token
// substitution, slot-array rewriting and the private session's `.mag`
// reader and `gds write`. The first byte picks the file replaced (one of the
// 26 templates or sky130seal_ring.tech) and the ring size; the rest is the
// file's text. A failure is a coded diagnostic; when it fails, nothing may be
// written to the output folder.
//
// Owner: FUZZ.

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

#include "fuzz_common.hpp"
#include "fuzz_sealring_common.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"

namespace sr = hefesto::tapeout::sealring;
namespace fz = hefesto::fuzz::sealring;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto split = hefesto::fuzz::split_mode(hefesto::fuzz::as_text(data, size));
  fz::Session session{"sky130A"};
  const hefesto::platform::Path dir = fz::Session::magic_dir("sky130A") / "seal_ring_generator";
  fz::require(session.fs().create_directories(dir).ok());
  auto files = fz::synthetic_templates();
  auto target = files.begin();
  std::advance(target, static_cast<std::ptrdiff_t>((split.mode & 0x1fU) % files.size()));
  target->second.assign(split.rest);
  for (const auto& [name, text] : files) {
    fz::require(session.fs().write_atomic(dir / name, text).ok());
  }
  sr::sky130::GenerationHost host{session.registry, session.services.view(), (split.mode & 0x20U) != 0};
  sr::RingRequest request;
  request.recipe = "sky130A";
  // 50 um (the smallest ring) or a 1 mm chip.
  request.width = sr::Decimal::microns((split.mode & 0x40U) != 0 ? 1000 : 38);
  request.height = request.width;
  request.dir = "/out";
  const auto ring = sr::sky130::generate_sky130(request, sr::sky130::pdk_paths_for(*session.editor.technology),
                                                host, sr::CancelToken{});
  if (!ring.ok()) {
    fz::require(session.files_under("/out").empty());
  }
  return 0;
}
