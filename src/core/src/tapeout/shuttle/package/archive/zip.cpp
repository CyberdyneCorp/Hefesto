// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub (openspec/changes/m13-tapeout-shuttle tasks.md 2.2): answers
// CORE-NOTIMPL-011 until PACKAGE lands it.
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/archive/zip.hpp"

#include "hefesto/tapeout/shuttle/not_implemented.hpp"

namespace hefesto::tapeout::shuttle {

diag::Outcome<diag::Done> write_zip(const std::filesystem::path& /*folder*/, std::span<const std::string> /*paths*/,
                                    const std::filesystem::path& /*zip_path*/) {
  return not_implemented("shuttle::write_zip");
}

}  // namespace hefesto::tapeout::shuttle
