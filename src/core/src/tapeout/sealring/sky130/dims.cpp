// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "sky130 seal ring dimensions" (Q-TAPEOUT-12: replicated in both modes):
// the reference's arithmetic in IEEE double, with Python's round() (half to
// even) and int() (truncation). hefesto_core is compiled with
// -ffp-contract=off, so every product is rounded on its own, as Python's.
// (open_pdks ref: sky130/custom/scripts/seal_ring_generator/
// sky130_gen_sealring.py:125-145, 176-188, 360-380)
// Owner: SKY.

#include <cmath>
#include <cstdint>

#include "hefesto/tapeout/sealring/sky130/sky130.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::tapeout::sealring::sky130 {

namespace {

std::int64_t py_round(double x) {
  return static_cast<std::int64_t>(round_half_even(x));
}

std::int64_t py_int(double x) {
  return static_cast<std::int64_t>(std::trunc(x));
}

}  // namespace

double round_half_even(double x) noexcept {
  // floor(x) and x - floor(x) are exact for every finite double, so the
  // comparison with 0.5 sees the exact fraction (Python's float round()).
  const double floor = std::floor(x);
  const double fraction = x - floor;
  if (fraction > 0.5) {
    return floor + 1.0;
  }
  if (fraction < 0.5) {
    return floor;
  }
  return std::fmod(floor, 2.0) == 0.0 ? floor : floor + 1.0;
}

Sky130Dims sky130_dims(double w, double h, bool outer) {
  if (outer) {
    // `width = str(float(width) - 12.0)`: str() of a float round-trips.
    w = w - 12.0;
    h = h - 12.0;
  }
  Sky130Dims d;
  d.fwidth = w + 12;
  d.fheight = h + 12;
  d.swidth = py_round(d.fwidth * 100);
  d.sheight = py_round(d.fheight * 100);
  d.swidthx5 = d.swidth * 5;
  d.dwidth = py_int(d.fwidth * 200);
  d.dheight = py_int(d.fheight * 200);
  d.qwidth = py_round(d.fwidth * 50);
  d.qheight = py_round(d.fheight * 50);
  d.nslots_x = py_int((d.fwidth - 25.0) / 25.0) - 1;
  d.nslots_y = py_int((d.fheight - 25.0) / 25.0) - 1;
  return d;
}

PdkPaths pdk_paths_for(const tech::Technology& technology) {
  const platform::Path file{technology.file_name()};
  return PdkPaths{file.empty() ? platform::Path{} : file.parent_path(), technology.name()};
}

platform::Path template_dir(const PdkPaths& pdk) {
  return pdk.magic_dir / "seal_ring_generator";
}

}  // namespace hefesto::tapeout::sealring::sky130
