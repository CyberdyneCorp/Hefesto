// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub (openspec/changes/m13-tapeout-shuttle tasks.md 2.2): answers
// CORE-NOTIMPL-011 until PACKAGE lands it.
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/archive/manifest.hpp"

#include "hefesto/tapeout/shuttle/not_implemented.hpp"

namespace hefesto::tapeout::shuttle {

diag::Outcome<std::string> write_manifest(const ManifestHeader& /*header*/, std::span<const WrittenFile> /*files*/) {
  return not_implemented("shuttle::write_manifest");
}

}  // namespace hefesto::tapeout::shuttle
