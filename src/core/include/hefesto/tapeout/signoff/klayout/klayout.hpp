// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// KLayout deck items (capability tapeout-signoff-checklist "Position on
// KLayout DRC decks", "KLayout deck invocation and report import";
// openspec/changes/m13-tapeout-signoff/design.md D8, Q-TAPEOUT-61, -62).
// The ExternalToolRunner interface is implemented by the hosts (HOSTS:
// src/cli/external_tool_runner_posix.cpp, the desktop's
// signoff_tool_runner); the core never spawns processes, and KLayout is
// never linked or bundled (P-18).
//
// - build_deck_invocation: `-b -r <deck> -rd input=<file> -rd report=<lyrdb>
//   -rd topcell=<top>` then the profile's `-rd` variables, as an argument
//   vector; the deck under `<pdk_root>/<variant>/`, `PDK_ROOT` and `PDK` in
//   the environment additions. A deck path that is absolute or has a `..`
//   part is refused (TAPEOUT-SIGNOFF-303), and so are the `-rd` rules of
//   Q-TAPEOUT-61 (TAPEOUT-SIGNOFF-005/-006, the profile codes).
// - read_lyrdb: categories (nested names joined with '.'), the top cell,
//   the original file, and one marker per `<item>` value with geometry
//   (`box`, `polygon`, `edge`, `edge-pair`, `path`, `text`), µm converted
//   to database units rounded half away from zero; other value kinds are
//   ignored. Caps of Q-TAPEOUT-63 (TAPEOUT-SIGNOFF-311..313).
// - classify: `fail` when a marker's rule is not informational, else `pass`.
// - sidecars `<report>.meta.json` {"schema": 1, "input_sha256", "input_size"}.
// - match_attached: the accept rule of Q-TAPEOUT-62.
//
// Owner: KLAYOUT.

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
  friend bool operator==(const ToolRequest&, const ToolRequest&) = default;
};

/// The most of each log a ToolOutcome keeps (Q-TAPEOUT-63).
inline constexpr std::size_t kToolLogTail = std::size_t{1} << 20U;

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
  /// Runs `request` and waits; fails only when the program cannot be started.
  [[nodiscard]] virtual diag::Outcome<ToolOutcome> run(const ToolRequest& request, const std::atomic<bool>& cancel,
                                                       std::chrono::seconds timeout) = 0;
};

/// The runner of a platform that cannot start processes (iPadOS, the core default).
class UnsupportedToolRunner final : public ExternalToolRunner {
 public:
  [[nodiscard]] bool supported() const noexcept override { return false; }
  [[nodiscard]] diag::Outcome<ToolOutcome> run(const ToolRequest& request, const std::atomic<bool>& cancel,
                                               std::chrono::seconds timeout) override;
};

/// The paths of one deck run.
struct RunPaths {
  platform::Path pdk_root;           // the PDK root (`PDK_ROOT`), holding `<variant>/`
  std::string variant;               // `PDK`
  platform::Path input;
  platform::Path report;             // the `.lyrdb` to write
  platform::Path working_directory;  // signoff/<run-id>/klayout/<deck>/
};

[[nodiscard]] diag::Outcome<ToolRequest> build_deck_invocation(const DeckSpec& deck, const RunPaths& paths,
                                                               std::string_view top);

/// The `klayout -v` request of a run.
[[nodiscard]] ToolRequest version_invocation(std::string_view executable, const platform::Path& working_directory);

struct LyrdbLimits {
  std::size_t max_bytes = std::size_t{512} << 20U;
  std::size_t max_items = 2'000'000;
  std::size_t max_categories = 100'000;
  std::size_t max_depth = 64;
  /// Not a limit: the input's database unit in µm for the conversion.
  double database_unit_um = 0.001;
};

/// An imported `.lyrdb`.
struct ReportDb {
  std::string top_cell;
  std::string original_file;
  std::vector<std::string> categories;  // nested names joined with '.'
  std::vector<Marker> markers;
};

[[nodiscard]] diag::Outcome<ReportDb> read_lyrdb(gds::ByteSource& source, const LyrdbLimits& limits = {});
/// read_lyrdb over text in memory.
[[nodiscard]] diag::Outcome<ReportDb> parse_lyrdb(std::string_view text, const LyrdbLimits& limits = {});

/// The item result of an imported report: informational categories (and
/// their subcategories) do not fail.
[[nodiscard]] Result classify(const ReportDb& report, const std::vector<std::string>& informational);

/// `<report>.meta.json`.
struct Sidecar {
  std::string input_sha256;
  std::uint64_t input_size = 0;
  friend bool operator==(const Sidecar&, const Sidecar&) = default;
};

/// The sidecar path of a report: `<report>.meta.json`.
[[nodiscard]] platform::Path sidecar_path(const platform::Path& report);

[[nodiscard]] diag::Status write_sidecar(platform::FileSystem& files, const platform::Path& path,
                                         const Sidecar& sidecar);
[[nodiscard]] diag::Outcome<Sidecar> read_sidecar(gds::ByteSource& source);
[[nodiscard]] diag::Outcome<Sidecar> parse_sidecar(std::string_view json);

enum class AttachMatch : std::uint8_t { by_hash, by_top_and_size, refused };

struct AttachDecision {
  AttachMatch match = AttachMatch::refused;
  std::string reason;  // set when refused
};

/// The accept rule of Q-TAPEOUT-62 against `input` (its key, top and size).
[[nodiscard]] AttachDecision match_attached(const ReportDb& report, const std::optional<Sidecar>& sidecar,
                                            std::optional<std::uint64_t> original_file_size, const RunResult& input);

/// The text of an accepted match ("matched by input hash", "matched by top
/// cell and size").
[[nodiscard]] std::string_view to_string(AttachMatch match) noexcept;

/// The markers, messages and result `report` gives the deck item `item`
/// (informational categories reported without failing); `unlisted_markers`
/// counts markers past `max_listed`.
void apply_report(ItemResult& item, const ReportDb& report, const std::vector<std::string>& informational,
                  std::size_t max_listed = 100'000);

}  // namespace hefesto::tapeout::signoff
