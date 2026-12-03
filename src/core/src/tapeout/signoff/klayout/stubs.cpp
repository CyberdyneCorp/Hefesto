// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of klayout/ (openspec/changes/m13-tapeout-signoff tasks.md
// 2.1): CORE-NOTIMPL-011, `not-run` or `refused` until KLAYOUT (tasks
// 13.1-13.4) replaces this file.
//
// Owner: KLAYOUT (scaffold stubs: SCAFFOLD).

#include "hefesto/tapeout/signoff/not_implemented.hpp"
#include "hefesto/tapeout/signoff/klayout/klayout.hpp"

namespace hefesto::tapeout::signoff {

diag::Outcome<ToolRequest> build_deck_invocation(const DeckSpec& /*deck*/, const RunPaths& /*paths*/,
                                                 std::string_view /*top*/) {
  return signoff::not_implemented("signoff build_deck_invocation");
}

diag::Outcome<ReportDb> read_lyrdb(gds::ByteSource& /*source*/, const LyrdbLimits& /*limits*/) {
  return signoff::not_implemented("signoff read_lyrdb");
}

Result classify(const ReportDb& /*report*/, const std::vector<std::string>& /*informational*/) {
  return Result::not_run;
}

diag::Status write_sidecar(platform::FileSystem& /*files*/, const platform::Path& /*path*/,
                           const Sidecar& /*sidecar*/) {
  return signoff::not_implemented("signoff write_sidecar");
}

diag::Outcome<Sidecar> read_sidecar(gds::ByteSource& /*source*/) {
  return signoff::not_implemented("signoff read_sidecar");
}

AttachDecision match_attached(const ReportDb& /*report*/, const std::optional<Sidecar>& /*sidecar*/,
                              std::optional<std::uint64_t> /*original_file_size*/, const RunResult& /*input*/) {
  return AttachDecision{AttachMatch::refused, signoff::not_implemented("signoff match_attached").text};
}

}  // namespace hefesto::tapeout::signoff
