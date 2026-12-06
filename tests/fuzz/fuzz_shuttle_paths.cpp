// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for package path templates (capability
// tapeout-shuttle-packages, "Package layout templates" and "Package input
// limits"; openspec/changes/m13-tapeout-shuttle design.md D9, D12, D14,
// tasks.md 9.3). The input is a template on its first line, then
// `name=value` placeholder lines (`format=` sets the layout format). Every
// path and copy source that expands must pass the Q-TAPEOUT-24 path rules.
// Seeds: the built-in profiles' package paths with their placeholders.
//
// Owner: PACKAGE.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

#include "fuzz_common.hpp"
#include "hefesto/tapeout/shuttle/package/fs/paths.hpp"
#include "hefesto/tapeout/shuttle/profile/validate.hpp"

namespace {

namespace shuttle = hefesto::tapeout::shuttle;

void check(bool condition) {
  if (!condition) {
    std::abort();
  }
}

void assign(shuttle::Placeholders& p, std::string_view line) {
  const std::size_t eq = line.find('=');
  if (eq == std::string_view::npos) {
    return;
  }
  const std::string name{line.substr(0, eq)};
  const std::string value{line.substr(eq + 1)};
  if (name == "top") {
    p.top = value;
  } else if (name == "pdk") {
    p.pdk = value;
  } else if (name == "slot") {
    p.slot = value;
  } else if (name == "format") {
    p.layout_format = value;
  } else {
    p.extra[name] = value;
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto text = hefesto::fuzz::as_text(data, size);
  const std::size_t first_end = std::min(text.find('\n'), text.size());
  const std::string templ{text.substr(0, first_end)};
  shuttle::Placeholders values;
  for (std::size_t at = first_end + 1; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    assign(values, text.substr(at, end - at));
    at = end + 1;
  }
  shuttle::ProgramProfile profile;
  profile.package = {shuttle::PackageEntry{templ, shuttle::Generator::gds, true, std::nullopt},
                     shuttle::PackageEntry{"doc/{top}.txt", shuttle::Generator::copy, false, templ}};
  const auto files = shuttle::expand_paths(profile, values);
  if (files.ok()) {
    for (const auto& file : files.value()) {
      check(shuttle::check_package_path(file.path).ok());
      if (file.source) {
        check(shuttle::check_package_path(*file.source).ok());
      }
    }
  }
  (void)shuttle::expand_template(templ, values);
  return 0;
}
