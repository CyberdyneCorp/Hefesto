// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// export_package (capability tapeout-shuttle-packages "Package layout
// templates", "Final layout assembly", "Generated companion views",
// "Submission readiness summary"; design D4, D7-D10): assemble, write the
// views and metadata through AtomicPackageWriter, run sign-off on the
// written GDS through the ports, write the manifest last, optionally the
// `.zip`, then build the readiness summary.
//
// Owner: PACKAGE (scaffold stub by SCAFFOLD).

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/package/validate/readiness.hpp"
#include "hefesto/tapeout/shuttle/ports/cancel.hpp"
#include "hefesto/tapeout/shuttle/ports/shuttle_ports.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tapeout::shuttle {

struct ExportRequest {
  ProgramProfile profile;
  std::string top;   // empty = the profile's top rule decides
  std::string slot;  // slot or tiles name; empty = the profile's default
  /// Metadata fields to set before writing (key path, value).
  std::vector<std::pair<std::string, std::string>> metadata;
  std::filesystem::path folder;
  std::optional<std::filesystem::path> zip;
  bool draft = false;
  ShuttlePorts ports;
  CancelToken cancel;
};

struct ExportResult {
  std::filesystem::path folder;
  std::vector<std::string> files;  // relative paths written, sorted
  std::string manifest_sha256;
  std::vector<diag::Diagnostic> validation;
  SignoffSummary signoff;
  Readiness readiness;
};

[[nodiscard]] diag::Outcome<ExportResult> export_package(const ExportRequest& request, editor::EditorState& editor);

}  // namespace hefesto::tapeout::shuttle
