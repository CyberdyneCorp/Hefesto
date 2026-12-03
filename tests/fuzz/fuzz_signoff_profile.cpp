// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the checklist profile reader (capability
// tapeout-signoff-checklist "Checklist profiles", "Sign-off input safety and
// limits"; hefesto-testing-strategy "Parser fuzzing"; m13-tapeout-signoff
// design D13). The input is a profile JSON file, read through load_profile
// under the 4 MiB cap; an accepted profile is validated again and its run
// order built.
//
// Owner: MODEL.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "fuzz_common.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "hefesto/tapeout/signoff/run/order.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace so = hefesto::tapeout::signoff;
  std::vector<std::byte> bytes(size);
  for (std::size_t i = 0; i < size; ++i) {
    bytes[i] = static_cast<std::byte>(data[i]);
  }
  hefesto::gds::MemorySource source{std::move(bytes)};
  const auto profile = so::load_profile(source);
  if (profile.ok()) {
    (void)so::validate(profile.value());
    (void)so::run_order(profile.value());
  }
  (void)so::parse_profile(hefesto::fuzz::as_text(data, size));
  return 0;
}
