// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// KLayout deck items (capability tapeout-signoff-checklist "Position on
// KLayout DRC decks", "KLayout deck invocation and report import";
// openspec/changes/m13-tapeout-signoff/design.md D8, Q-TAPEOUT-61, -62).
// The ExternalToolRunner interface is implemented by the hosts (HOSTS,
// round 3); the core never spawns processes. Area contract published by
// the round-1 scaffold; the functions answer CORE-NOTIMPL-011 until
// KLAYOUT (round 2).
//
// Owner: KLAYOUT (scaffold stubs: SCAFFOLD).

#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/model/types.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"

namespace hefesto::tapeout::signoff {

struct ToolRequest {
  std::string program;
  std::vector<std::string> args;  // an argument vector, never a shell line
  platform::Path working_directory;
  std::vector<std::pair<std::string, std::string>> environment;  // additions
  platform::Path stdout_path;
  platform::Path stderr_path;
};

struct ToolOutcome {
  int exit_code = 0;
  bool timed_out = false;
  bool cancelled = false;
  std::string stdout_tail;  // last 1 MiB
  std::string stderr_tail;  // last 1 MiB
};

class ExternalToolRunner {
 public:
  ExternalToolRunner() = default;
  ExternalToolRunner(const ExternalToolRunner&) = delete;
  ExternalToolRunner& operator=(const ExternalToolRunner&) = delete;
  virtual ~ExternalToolRunner() = default;

  [[nodiscard]] virtual bool supported() const noexcept = 0;
  [[nodiscard]] virtual diag::Outcome<ToolOutcome> run(const ToolRequest& request, const std::atomic<bool>& cancel,
                                                       std::chrono::seconds timeout) = 0;
};

/// The paths of one deck run.
struct RunPaths {
  platform::Path pdk_root;           // the private per-run PDK root
  platform::Path input;
  platform::Path report;             // the `.lyrdb` to write
  platform::Path working_directory;  // signoff/<run-id>/klayout/<item>/
};

[[nodiscard]] diag::Outcome<ToolRequest> build_deck_invocation(const DeckSpec& deck, const RunPaths& paths,
                                                               std::string_view top);

struct LyrdbLimits {
  std::size_t max_bytes = std::size_t{512} << 20U;
  std::size_t max_items = 2'000'000;
  std::size_t max_categories = 100'000;
  std::size_t max_depth = 64;
};

/// An imported `.lyrdb`.
struct ReportDb {
  std::string top_cell;
  std::string original_file;
  std::vector<std::string> categories;  // nested names joined with '.'
  std::vector<Marker> markers;
};

[[nodiscard]] diag::Outcome<ReportDb> read_lyrdb(gds::ByteSource& source, const LyrdbLimits& limits = {});

/// The item result of an imported report: informational categories do not fail.
[[nodiscard]] Result classify(const ReportDb& report, const std::vector<std::string>& informational);

/// `<report>.meta.json`.
struct Sidecar {
  std::string input_sha256;
  std::uint64_t input_size = 0;
};

[[nodiscard]] diag::Status write_sidecar(platform::FileSystem& files, const platform::Path& path,
                                         const Sidecar& sidecar);
[[nodiscard]] diag::Outcome<Sidecar> read_sidecar(gds::ByteSource& source);

enum class AttachMatch : std::uint8_t { by_hash, by_top_and_size, refused };

struct AttachDecision {
  AttachMatch match = AttachMatch::refused;
  std::string reason;  // set when refused
};

[[nodiscard]] AttachDecision match_attached(const ReportDb& report, const std::optional<Sidecar>& sidecar,
                                            std::optional<std::uint64_t> original_file_size, const RunResult& input);

}  // namespace hefesto::tapeout::signoff
