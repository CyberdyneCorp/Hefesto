// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the IHP doc/info.json reader and merge (capability
// tapeout-shuttle-packages, "IHP Open-Silicon-MPW metadata" and "Package
// input limits"; openspec/changes/m13-tapeout-shuttle design.md D14, tasks.md
// 9.3). Every input is read under the Q-TAPEOUT-24 limits (256 KiB, depth
// 32); when it reads, the merge with the generator's defaults must succeed,
// its text must read again, a set of `trl` must round-trip and validation
// must run. Seed: the gen_structure.py info.json of TAPEOUT-SHUTTLE-13.
//
// Owner: META.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/tapeout/shuttle/meta/ihp/info_json.hpp"
#include "hefesto/tapeout/shuttle/profile/reader.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/source.hpp"

namespace {

namespace shuttle = hefesto::tapeout::shuttle;
namespace ihp = hefesto::tapeout::shuttle::ihp;

void check(bool condition) {
  if (!condition) {
    std::abort();
  }
}

const shuttle::ProgramProfile& profile() {
  static const shuttle::ProgramProfile loaded = [] {
    for (const auto& asset : shuttle::embedded_profiles()) {
      if (asset.name == "ihp-openmpw.json") {
        auto p = shuttle::read_profile(asset.json);
        check(p.ok());
        return p.value();
      }
    }
    std::abort();
  }();
  return loaded;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto text = hefesto::fuzz::as_text(data, size);
  const auto read = ihp::read(text);
  if (!read.ok()) {
    return 0;
  }
  const auto merged = ihp::merge(text, ihp::MergeInput{"OPA", "1234", "A", "0123", ""}, profile());
  check(merged.ok());
  if (merged.value().text.size() <= ihp::Limits{}.max_bytes) {  // the defaults may push it over
    check(ihp::read(merged.value().text).ok());
  }
  (void)ihp::validate(merged.value(), "IHP__OPA1234", "OPA1234", profile());
  const auto set = ihp::set(merged.value().text, "trl", "3");
  if (set.ok()) {
    check(ihp::get(set.value(), "trl") == "3");
  }
  return 0;
}
