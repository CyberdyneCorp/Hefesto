// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the info.yaml YAML subset (capability
// tapeout-shuttle-packages, "Tiny Tapeout metadata" and "Package input
// limits"; openspec/changes/m13-tapeout-shuttle design.md D14, tasks.md
// 9.3). Every input is read under the Q-TAPEOUT-24 limits; when it reads,
// the unedited document must write back byte-identical, the Tiny Tapeout
// view and its validation must run, and an edit of `project.tiles` and
// `project.top_module` must write a document that reads again with the new
// values. Seed: the ttsky-verilog-template info.yaml (a42e6662).
//
// Owner: META.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/tapeout/shuttle/meta/tinytapeout/info_yaml.hpp"
#include "hefesto/tapeout/shuttle/meta/yaml/yaml.hpp"

namespace {

namespace shuttle = hefesto::tapeout::shuttle;

void check(bool condition) {
  if (!condition) {
    std::abort();
  }
}

void edit_and_reread(shuttle::yaml::Document document) {
  const bool tiles = document.set({"project", "tiles"}, "2x2").ok();
  const bool top = document.set({"project", "top_module"}, "tt_um_fuzz").ok();
  const auto again = shuttle::yaml::parse(shuttle::yaml::write(document), shuttle::yaml::Limits{
                                                                              .max_bytes = 1U << 20U,
                                                                              .max_lines = 8192,
                                                                              .max_line_bytes = 8192,
                                                                          });
  check(again.ok());
  if (tiles) {
    check(again.value().get({"project", "tiles"})->value == "2x2");
  }
  if (top) {
    check(again.value().get({"project", "top_module"})->value == "tt_um_fuzz");
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto text = hefesto::fuzz::as_text(data, size);
  const auto document = shuttle::yaml::parse(text);
  if (!document.ok()) {
    return 0;
  }
  check(shuttle::yaml::write(document.value()) == text);
  const auto info = shuttle::tt::InfoYaml::from(document.value());
  shuttle::ProgramProfile profile;
  (void)shuttle::tt::validate(info, profile, {.gds_file = "gds/tt_um_fuzz.gds"});
  (void)info.template_query();
  edit_and_reread(document.value());
  return 0;
}
