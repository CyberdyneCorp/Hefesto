// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub (openspec/changes/m13-tapeout-shuttle tasks.md 2.2): answers
// CORE-NOTIMPL-011 until PACKAGE lands it.
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/fs/atomic_writer.hpp"

#include <utility>

#include "hefesto/tapeout/shuttle/not_implemented.hpp"

namespace hefesto::tapeout::shuttle {

AtomicPackageWriter::AtomicPackageWriter(std::filesystem::path folder, ManifestHeader header)
    : folder_(std::move(folder)), header_(std::move(header)) {}

AtomicPackageWriter::~AtomicPackageWriter() = default;

diag::Outcome<diag::Done> AtomicPackageWriter::write(std::string_view /*relative_path*/, std::string_view /*bytes*/) {
  return not_implemented("shuttle::AtomicPackageWriter::write");
}

diag::Outcome<std::string> AtomicPackageWriter::commit_manifest() {
  return not_implemented("shuttle::AtomicPackageWriter::commit_manifest");
}

}  // namespace hefesto::tapeout::shuttle
