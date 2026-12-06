// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PDK store read through the PDK manager (run/launch.hpp
// read_pdk_inventory; capability hefesto-pdk-manager, decision P-14).
//
// Owner: RUN.

#include <filesystem>
#include <system_error>

#include "hefesto/digital/run/launch.hpp"
#include "hefesto/pdk/manager.hpp"

namespace hefesto::digital::run {

PdkInventory read_pdk_inventory(platform::FileSystem& fs, const std::optional<platform::Path>& root) {
  auto host = pdk::make_local_install_host();
  auto fetcher = pdk::make_unsupported_fetcher();
  pdk::PdkManager manager{fs, *host, *fetcher, pdk::Catalog::builtin()};
  std::error_code ec;
  const platform::Path resolved = manager.resolve_root(root);
  const platform::Path absolute = std::filesystem::absolute(resolved, ec);
  manager.set_root(ec ? resolved : absolute.lexically_normal());  // LibreLane runs in the design directory
  PdkInventory inventory;
  inventory.root = manager.root();
  const auto installed = manager.installed();
  if (!installed) {
    return inventory;
  }
  for (const pdk::InstalledVersion& v : installed.value()) {
    inventory.entries.push_back(PdkVariantEntry{v.family, v.variant, v.version.hash, v.enabled, v.libraries});
  }
  return inventory;
}

}  // namespace hefesto::digital::run
