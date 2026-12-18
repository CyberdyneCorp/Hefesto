// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The LVS netlist readers (openspec/changes/m9-lvs-simulation design.md D6,
// D18, "Area contracts" LVSREAD; capability lvs-netlist-input). SPICE and
// CDL, structural Verilog, `.sim` and legacy `.ext` are read into a
// NetlistDb; includes resolve through the platform file service.
//
// M9 round 1 implements SPICE and CDL (tasks.md 6.1, 6.2); round 6 adds
// structural Verilog, `.sim` and legacy `.ext` (task 6.3).
//
// Owner: LVSREAD.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/lvs/net/netlist_db.hpp"
#include "hefesto/lvs/read/source.hpp"

namespace hefesto::diag {
class DiagnosticSink;
}

namespace hefesto::platform {
class FileSystem;
}

namespace hefesto::lvs {

/// The reader caps of design D18 (Q-LVS-36, decision LVS-READ-025): each a
/// setting that may be lowered, never raised past twice the default. They
/// apply in both netgen-compat modes. The include depth counts the top file
/// (64: the top file and 63 nested includes); the device limit counts the
/// instances of the whole netlist database, over every read into it. A read
/// also stops with LVS-READ-025 after 65536 .INCLUDE reads or after 64 x
/// `logical_line` bytes of included files.
struct ReadLimits {
  std::size_t include_depth = 64;                    // files open at once, the top file included
  std::size_t logical_line = std::size_t{16} << 20;  // 16 MiB
  std::size_t name_length = 4096;                    // 4 KiB
  std::uint64_t devices = kMaxDevicesPerRun;         // instances in the netlist database
  // Added in M9 R6 (task 6.3, Verilog; standing rule of 2026-11-25, both
  // modes, LVS-READ-028): the bits of one range, replication or literal;
  // the bits of nets and connections one read elaborates; the
  // generate-loop iterations of one read; the nesting of expressions,
  // blocks, generate constructs and macro expansions.
  std::size_t bus_width = std::size_t{1} << 20;                 // 1048576 bits
  std::uint64_t elaborated_bits = std::uint64_t{1} << 24;      // 16777216 per read
  // R8-14 (standing rule, both modes): 65536 generate-loop iterations per
  // read (was 16777216). An iteration elaborates its body (about 70 us per
  // instance in a Debug build), so a 354-byte loop ran for minutes.
  std::uint64_t generate_iterations = std::uint64_t{1} << 16;  // 65536 per read
  std::size_t nesting = 64;
  // M9 R6 integration (standing rule, both modes, LVS-READ-028): the
  // tokens the generate-loop iterations of one read visit (condition, step
  // and body), less 64 per bit or instance each iteration elaborates (R6-9,
  // fix pass), so a loop that elaborates nothing cannot run millions of
  // iterations while an ordinary netlist loop is not limited by it.
  std::uint64_t generate_tokens = std::uint64_t{1} << 20;  // 1048576 per read
  // LVS-F1 (Q-LVS-36 amendment, standing rule, both modes, LVS-READ-028):
  // the tokens one read takes while it expands generate loops, every
  // nested loop and generate `if` included and each token counted once,
  // with no credit for what they elaborate. It bounds the work of a loop
  // whatever its trip count, nesting and body: a 354-byte loop with an
  // always-true condition (`!i < 3`) ran for 15 s in an ASan build at
  // the iteration limit.
  std::uint64_t generate_work = std::uint64_t{1} << 16;  // 65536 tokens per read
};

/// LVS-READ-022 when a limit is zero or above twice its default.
[[nodiscard]] diag::Status validate_limits(const ReadLimits& limits);

/// An `ignore` entry of the setup file (lvs-setup-file): calls of `name`
/// are dropped (`class`), or dropped when all their connections are one net
/// (`shorted`).
struct IgnoredClass {
  enum class Kind : std::uint8_t { class_, shorted };
  std::string name;
  Kind kind = Kind::class_;
};

struct ReadOptions {
  bool netgen_compat = true;  // project setting netgen-compat (design D5)
  ReadLimits limits;
  platform::FileSystem* files = nullptr;  // paths and includes; required for a path Source
  /// Warnings and notes of the read (the messages netgen prints); nullptr
  /// drops them. The error that stops a read is the returned Outcome's.
  diag::DiagnosticSink* sink = nullptr;
  /// readnet's explicit file number; nullopt takes the next one.
  std::optional<FileNumber> file_number;
  /// readlib: every .SUBCKT defines a module, its body is skipped and
  /// element cards outside definitions are ignored.
  bool library = false;
  /// `model blackbox on` / `lvs -blackbox`: a subcircuit closed with no
  /// instances becomes a module.
  bool auto_blackbox = false;
  /// Skip C and R cards.
  bool ignore_rc = false;
  std::vector<IgnoredClass> ignore;
  /// Expands a leading `~` (empty user) or `~user` of an .INCLUDE path
  /// (Q-LVS-14): desktop hosts return the home directory, iPadOS the
  /// Hefesto documents root for `~` and nullopt for `~user`. Unset or
  /// nullopt: LVS-READ-024.
  std::function<std::optional<std::string>(std::string_view user)> home_directory;
};

/// Reads `source` as `format` into `db`. Returns the file's top cell: the
/// cell named after the file when the file has elements outside
/// definitions, else the last top-level .SUBCKT, else the (empty) cell
/// named after the file. A file whose cell already exists is not read
/// again; its cell is returned. The cell's `file` is the file number.
[[nodiscard]] diag::Outcome<CellId> read_netlist(NetlistDb& db, const Source& source, Format format,
                                                 const ReadOptions& options);

/// The format of `source` ("Format selection") from its name's suffix, or
/// from the first character of its in-memory bytes (`*` SPICE, `|` .sim):
/// an error when it is unknown.
[[nodiscard]] diag::Outcome<Format> detect_format(const Source& source);

/// A path Source and the format of its file after automatic detection.
struct DetectedSource {
  Source source;
  Format format = Format::spice;
  /// The format came from the file's first character (no known suffix).
  /// Added in M9 R8 for R6-14.
  bool from_content = false;
};

/// The number a read of `detected` takes when no number is given: `next`,
/// or with netgen-compat ON `next + 1` when the format came from the file's
/// first character (R6-14, approved 2026-12-01 for netgen-compat ON only:
/// netgen skips one file number there; NG-READ-01 numbers `star` 5 and
/// `bar` 7 after `x.sim` took 3).
[[nodiscard]] FileNumber automatic_file_number(FileNumber next, const DetectedSource& detected,
                                               bool netgen_compat) noexcept;

/// The whole "Automatic detection" of a path: known suffix, then each
/// suffix appended (the first existing file is used), then the file's first
/// character. In-memory sources go through detect_format().
[[nodiscard]] diag::Outcome<DetectedSource> resolve_source(const Source& source, platform::FileSystem& files);

/// readnet's format keyword by unique prefix of `automatic ext extflat sim
/// prm ntk spice verilog netgen actel xilinx` (an exact keyword wins):
/// nullopt for `automatic`, LVS-READ-003 for an unknown or ambiguous word
/// and for the netgen formats Hefesto does not read.
[[nodiscard]] diag::Outcome<std::optional<Format>> parse_format_keyword(std::string_view word);

}  // namespace hefesto::lvs
