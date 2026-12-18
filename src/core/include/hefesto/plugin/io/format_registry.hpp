// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Plugin importers and exporters by format id (capability plugin-api,
// requirements "Importers and exporters", "Import and export commands",
// "Plugin input limits"; Q-PLUGIN-14, Q-PLUGIN-16).
//
// A format id is `<prefix>.<name>`; each format declares a display name,
// its extensions and its data kind. for_extension() is the query the
// desktop's open, import and export dialogs use: the built-in formats come
// first, so a built-in stays the default for its extension. Registrations
// are capped per plugin (64 importers, 64 exporters; descriptor strings
// 4 KiB) with PLUGIN-REG-004, identically in both magic-compat modes.
//
// Owner: IO (openspec/changes/m13-plugins design D3, D11).

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/context.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin/bridge/handler.hpp"

namespace hefesto::plugin::snapshot {
class Snapshot;
}

namespace hefesto::plugin::io {

class HostIStream;
class HostOStream;

/// "Plugin input limits".
inline constexpr std::size_t kMaxImportersPerPlugin = 64;
inline constexpr std::size_t kMaxExportersPerPlugin = 64;
inline constexpr std::size_t kMaxDescriptorStringBytes = 4096;
/// Extensions per format (Q-PLUGIN-36): more is PLUGIN-IO-050.
inline constexpr std::size_t kMaxExtensionsPerFormat = 32;

enum class DataKind : std::uint8_t { layout, schematic, netlist, other };
[[nodiscard]] std::string_view data_kind_name(DataKind kind) noexcept;

enum class Direction : std::uint8_t { import, export_ };

struct FormatInfo {
  std::string id;            // `<prefix>.<name>`, e.g. "example.rect-csv"
  std::string display_name;  // e.g. "Rectangle CSV"
  std::vector<std::string> extensions;  // lower case, with the dot: ".csv"
  DataKind kind = DataKind::layout;
};

/// Runs an importer: its input stream; it creates data only by running
/// commands (the bridge's run_command).
using ImportFn = std::function<bridge::PluginReply(HostIStream& input, hefesto::cmd::CommandContext& context)>;
/// Runs an exporter: the snapshot of the exported cell and the output.
using ExportFn = std::function<bridge::PluginReply(const snapshot::Snapshot& snapshot, std::uint32_t cell,
                                                   HostOStream& output)>;

/// One entry of the desktop's format list.
struct FormatChoice {
  std::string id;
  std::string display_name;
  bool builtin = false;
  /// For a built-in format: the command that reads or writes it, e.g.
  /// "gds read" (the plugin commands `import`/`export` refuse built-in ids).
  std::string command;
};

/// The built-in formats of the open, import and export dialogs.
struct BuiltinFormat {
  std::string_view id;
  std::string_view display_name;
  std::string_view extensions;  // space-separated, with the dot
  std::string_view read_command;
  std::string_view write_command;
};
[[nodiscard]] std::span<const BuiltinFormat> builtin_formats() noexcept;
[[nodiscard]] const BuiltinFormat* find_builtin_format(std::string_view id) noexcept;

class FormatRegistry {
 public:
  /// Registers an importer of plugin `prefix` (its manifest prefix).
  /// Refusals: PLUGIN-IO-050 (bad descriptor), PLUGIN-IO-051 (duplicate
  /// id), PLUGIN-REG-004 (cap; the status is HF_E_LIMIT).
  [[nodiscard]] hefesto::diag::Status add_importer(std::string_view prefix, FormatInfo info, ImportFn run);
  /// `command_thread`: the exporter must run on the command thread (a script
  /// plugin's), never on a worker.
  [[nodiscard]] hefesto::diag::Status add_exporter(std::string_view prefix, FormatInfo info, ExportFn run,
                                                   bool command_thread = false);
  /// Removes every format of plugin `prefix` (disable).
  void remove(std::string_view prefix);

  struct Importer {
    std::string prefix;
    FormatInfo info;
    ImportFn run;
  };
  struct Exporter {
    std::string prefix;
    FormatInfo info;
    ExportFn run;
    bool command_thread = false;
  };
  [[nodiscard]] const Importer* find_importer(std::string_view id) const;
  [[nodiscard]] const Exporter* find_exporter(std::string_view id) const;

  /// The formats of one direction sorted by id.
  [[nodiscard]] std::vector<FormatInfo> list(Direction direction) const;
  /// The desktop query: built-in formats claiming `extension` first (in
  /// their table order), then plugin formats by id.
  [[nodiscard]] std::vector<FormatChoice> for_extension(std::string_view extension, Direction direction) const;

  /// Checks a descriptor of plugin `prefix` (id, strings, extensions).
  [[nodiscard]] static hefesto::diag::Status validate(std::string_view prefix, const FormatInfo& info);

 private:
  [[nodiscard]] std::size_t count_of(std::string_view prefix, Direction direction) const;

  std::map<std::string, Importer, std::less<>> importers_;
  std::map<std::string, Exporter, std::less<>> exporters_;
};

}  // namespace hefesto::plugin::io
