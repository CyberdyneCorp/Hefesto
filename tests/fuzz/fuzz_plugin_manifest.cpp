// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for plugin.json (capability plugin-packaging-and-
// distribution "Manifest format", plugin-api "Plugin input limits";
// m13-plugins design D14, task 5.4): every input is either refused with a
// PLUGIN-MAN code or accepted with values inside the caps of Q-PLUGIN-16.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "fuzz_common.hpp"
#include "hefesto/plugin/manifest/manifest.hpp"

namespace {

void require(bool condition) {
  if (!condition) {
    std::abort();
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  using namespace hefesto::plugin::manifest;
  const std::string_view text = hefesto::fuzz::as_text(data, size);
  const ParseContext context{[](std::string_view name) { return name == "box" || name == "paint"; }};
  const auto parsed = parse_manifest(text, Limits{}, context);
  if (!parsed.ok()) {
    require(parsed.error().code.starts_with("PLUGIN-MAN-"));
    return 0;
  }
  const Manifest& m = parsed.value().manifest;
  const Limits limits;
  require(m.schema == kManifestSchema);
  require(valid_id(m.id) && valid_prefix(m.prefix));
  require(m.provides.size() <= limits.max_provides && m.permissions.size() <= limits.max_permissions);
  require(m.dependencies.size() <= limits.max_dependencies && m.authors.size() <= limits.max_authors);
  require(m.kind == Kind::script || !m.platforms.empty());
  require(m.kind == Kind::script || m.native_entry.size() == m.platforms.size());
  require(SemVer::parse(m.version.to_string()).has_value());
  return 0;
}
