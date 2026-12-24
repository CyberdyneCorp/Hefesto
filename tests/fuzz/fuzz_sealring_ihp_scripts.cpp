// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fuzz target of the IHP seal ring scripts (tapeout-seal-ring "IHP seal ring
// cells", "Seal ring input limits"; openspec/changes/m13-tapeout-sealring
// design D15, Q-TAPEOUT-36): mutated `sealring_side.tcl` and
// `sealring_corner.tcl` in the PDK folder go through the version key (the
// digests checked with the 4 MiB cap) and, as their digests miss, the
// no-interpreter path, which must fail with a coded diagnostic and write
// nothing. The input is split at the first NUL: side script, then corner
// script; the first byte picks the frame and the magic-compat mode.
//
// Owner: FUZZ.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "fuzz_common.hpp"
#include "fuzz_sealring_common.hpp"
#include "hefesto/tapeout/sealring/ihp/ihp.hpp"

namespace sr = hefesto::tapeout::sealring;
namespace fz = hefesto::fuzz::sealring;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto split = hefesto::fuzz::split_mode(hefesto::fuzz::as_text(data, size));
  const std::size_t nul = split.rest.find('\0');
  const std::string_view side = split.rest.substr(0, nul);
  const std::string_view corner = nul == std::string_view::npos ? std::string_view{} : split.rest.substr(nul + 1);
  fz::Session session{"ihp-sg13g2"};
  const hefesto::platform::Path magic = fz::Session::magic_dir("ihp-sg13g2");
  fz::require(session.fs().write_atomic(magic / "sealring_side.tcl", side).ok());
  if ((split.mode & 1U) != 0) {  // otherwise the corner script is missing
    fz::require(session.fs().write_atomic(magic / "sealring_corner.tcl", corner).ok());
  }
  const sr::sky130::PdkPaths pdk = sr::sky130::pdk_paths_for(*session.editor.technology);
  const bool matches = sr::ihp::native_matches(session.fs(), pdk);
  sr::sky130::GenerationHost host{session.registry, session.services.view(), (split.mode & 2U) != 0};
  sr::RingRequest request;
  request.recipe = "ihp-sg13g2";
  request.width = sr::Decimal::microns((split.mode & 4U) != 0 ? 1000 : 300);
  request.height = sr::Decimal::microns(400);
  request.dir = "/out";
  const auto ring = sr::ihp::generate_ihp(request, pdk, host, nullptr, sr::CancelToken{});
  // Scripts whose digests miss give a coded failure without an interpreter,
  // and nothing is written.
  if (!matches) {
    fz::require(!ring.ok() && !ring.error().code.empty());
    fz::require(session.files_under("/out").empty());
  }
  return 0;
}
