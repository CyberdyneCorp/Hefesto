// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Lanczos kernel table of the PNM writer (Q-MISC-54): the values a
// glibc build of Magic computes, committed in lanczos_table.inc, so the
// antialiased pixels do not depend on the platform's math library.
//
// Ported from Magic VLSI 8.3.694 plot/plotPNM.c (lanczos_kernel), Copyright
// (C) 2000 Cornell University and (C) 2004 MultiGiG, Inc. (see
// THIRD_PARTY_NOTICES.md).
//
// Owner: PNM.

#include <cmath>

#include "plot/pnm/raster.hpp"

namespace hefesto::plot::pnm_detail {

namespace {

constexpr std::array<float, kKernelSize + 1> kTable = {
#include "plot/pnm/lanczos_table.inc"
};

}  // namespace

std::span<const float, kKernelSize + 1> lanczos_table() noexcept {
  return kTable;
}

float lanczos_kernel_platform(int i, int n) noexcept {
  constexpr double kPi = 3.14159265;  // Magic's PI
  if (i == 0) {
    return 1.0F;
  }
  const double x = static_cast<double>(i) / static_cast<double>(n);
  // (float)(sin(PI * x) / (PI * x)) * (sin(PI * 0.5 * x) / (PI * 0.5 * x)):
  // the first factor is rounded to float, the product is a double.
  const auto first = static_cast<float>(std::sin(kPi * x) / (kPi * x));
  return static_cast<float>(static_cast<double>(first) * (std::sin(kPi * 0.5 * x) / (kPi * 0.5 * x)));
}

}  // namespace hefesto::plot::pnm_detail
