// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `readnet` and `readlib` during setup evaluation (lvs-setup-file "Query
// and output commands available to setup files"; R4-2 (B), approved
// 2026-12-01, both netgen-compat modes). A read goes through the platform
// file service behind the X-3 sandbox of the evaluation
// (script::SandboxedFileSystem over SetupContext::sandbox) with the reader
// limits of every other read (ReadLimits: LVS-READ-025, the include depth).
// A read into the number of a compared netlist adds to that circuit's
// database; any other read goes into a database of the evaluation that no
// comparison sees. The read becomes `-current` (R4-1 (A)). With
// netgen-compat ON a read whose format came from the file's first
// character skips one file number (R6-14). One evaluation makes at most
// SetupContext::read_limit reads (standing rule of 2026-11-25).
//
// Owner: LVSSETUP.

#include <algorithm>
#include <array>
#include <optional>
#include <limits>
#include <utility>

#include "hefesto/diag/sink.hpp"
#include "hefesto/lvs/read/codes.hpp"
#include "hefesto/lvs/read/reader.hpp"
#include "hefesto/lvs/setup/codes.hpp"
#include "hefesto/script/tcl/sandbox.hpp"
#include "runtime.hpp"

namespace hefesto::lvs::setup {

namespace {

constexpr std::string_view kUsageNet = "readnet [<format>] <file> [<filenum>]";
constexpr std::string_view kUsageLib = "readlib [<format>] <file> [<filenum>]";

/// The reader's messages, as the setup prints them: warnings and errors on
/// stderr, notes on stdout (their text is informative).
class LogSink final : public diag::DiagnosticSink {
 public:
  explicit LogSink(Runtime& runtime) : runtime_(runtime) {}

  void emit(const diag::Diagnostic& diagnostic) override {
    if (diagnostic.severity == diag::Severity::info || diagnostic.severity == diag::Severity::debug) {
      runtime_.print(diagnostic.text);
    } else {
      runtime_.print_error(diagnostic.text);
    }
  }

 private:
  Runtime& runtime_;
};

/// The format and file number words around the file name.
diag::Outcome<ReadRequest> parse_request(const Words& words, bool library) {
  ReadRequest request;
  request.library = library;
  std::size_t file = 0;
  if (words.size() == 3 || (words.size() == 2 && !parse_integer(words[1]))) {
    auto format = parse_format_keyword(words[0]);
    if (!format) {
      return format.error();
    }
    request.format = format.value();
    file = 1;
  }
  request.file = words.at(file);
  if (file + 1 < words.size()) {
    const auto number = parse_integer(words[file + 1]);
    if (!number || *number < 0 || *number > std::numeric_limits<FileNumber>::max()) {
      return diag::make(setup_codes::kCommandError, "File number must be zero or positive.");
    }
    request.number = static_cast<FileNumber>(*number);
  }
  return request;
}

/// The ignore entries of `side` (none for a netlist no comparison sees).
std::vector<IgnoredClass> ignored_for(const SetupState& state, int side) {
  std::vector<IgnoredClass> out;
  for (const auto& [circuit, entry] : state.ignored) {
    if (circuit == side) {
      out.push_back(entry);
    }
  }
  return out;
}

bool spice_suffix(std::string_view file) {
  constexpr std::array<std::string_view, 7> kSpice{".spice", ".spc", ".sp", ".spi", ".fspc", ".cir", ".ckt"};
  return std::any_of(kSpice.begin(), kSpice.end(), [file](std::string_view suffix) { return file.ends_with(suffix); });
}

/// M9 R11: a read at the console's top level that fails to detect or find
/// its file prints the message and returns -1 as its Tcl error (lvs-netlist-
/// input "Format selection": the read returns -1; NG-READ-01). The detection
/// failure prints on stdout, a missing file on stderr; netgen-compat ON
/// names a missing SPICE file as netgen's SPICE reader does (proposed row
/// R11-LVS-4).
std::optional<cmd::CommandResult> console_read_failure(Runtime& runtime, const diag::Diagnostic& error,
                                                       const std::string& file) {
  if (!runtime.context().console_command) {
    return std::nullopt;
  }
  if (error.code == read_codes::kUnknownType) {
    runtime.print(error.text);
  } else if (error.code == read_codes::kFileNotFound) {
    const bool netgen_text = runtime.context().netgen_compat && spice_suffix(file);
    runtime.print_error(netgen_text ? "Error in SPICE file read: No file " + file : error.text);
  } else {
    return std::nullopt;
  }
  return command_error("-1");
}

}  // namespace

diag::Outcome<Netlist> Runtime::read_destination(const ReadRequest& request, const Source& source,
                                                 bool from_content) {
  if (request.number) {
    if (const Netlist* existing = netlist_by_number(*request.number)) {
      return *existing;
    }
  }
  FileNumber next = 0;
  for (const auto& netlist : netlists_) {
    next = std::max(next, netlist.number + 1);
  }
  if (context_.session_next_file != nullptr) {
    next = std::max(next, *context_.session_next_file);
  }
  const FileNumber number =
      request.number.value_or(automatic_file_number(next, DetectedSource{source, Format::spice, from_content},
                                                    context_.netgen_compat));
  if (context_.session_files != nullptr) {
    // M9 R11: the console's session database keeps the file; its numbers
    // continue the session's (Session::next_file).
    return Netlist{session_circuit(source.name), 0, number, number, source.name, 0};
  }
  if (!loaded_) {
    loaded_ = std::make_unique<Circuit>();
  }
  return Netlist{loaded_.get(), 0, number, number, source.name, 0};
}

void Runtime::drop_session_read(const std::string& name) {
  if (context_.session_files != nullptr) {
    context_.session_files->erase(name);
  }
}

void Runtime::keep_session_read(const Netlist& destination, Format format, CellId top) {
  if (context_.session_files == nullptr) {
    return;
  }
  destination.circuit->format = format;
  destination.circuit->top = top;
  if (context_.session_next_file != nullptr) {
    *context_.session_next_file = std::max(*context_.session_next_file, destination.number + 1);
  }
}

Circuit* Runtime::session_circuit(const std::string& name) {
  // The new file's database follows the case sensitivity of the files the
  // session read before it (netgen keeps one database; NG-READ-01).
  Circuit fresh;
  for (const auto& [loaded_name, circuit] : *context_.session_files) {
    fresh.db.case_sensitive_read = fresh.db.case_sensitive_read || circuit.db.case_sensitive_read;
    fresh.db.case_insensitive_read = fresh.db.case_insensitive_read || circuit.db.case_insensitive_read;
  }
  fresh.source = Source{name, std::nullopt};
  return &context_.session_files->insert_or_assign(name, std::move(fresh)).first->second;
}

void Runtime::add_read(const Netlist& destination, const LoadedFile& file) {
  Netlist added = destination;
  added.name = file.name;
  added.top = file.top;
  netlists_.push_back(added);
  current_ = Target{added.circuit, added.side, file.top, added.number};
}

diag::Outcome<FileNumber> Runtime::read(const ReadRequest& request) {
  if (context_.files == nullptr) {
    return diag::make(setup_codes::kCommandError, "no file service to read '" + request.file + "'");
  }
  if (const Netlist* existing = netlist_by_file_name(request.file)) {  // netgen: a file is read once
    if (request.number && *request.number != existing->number) {
      return diag::make(setup_codes::kCommandError, "File is already loaded as a different file number.");
    }
    current_ = Target{existing->circuit, existing->side, existing->top, existing->number};
    return existing->number;
  }
  if (reads_ >= context_.read_limit) {
    return diag::make(setup_codes::kCommandError, "the limit of " + std::to_string(context_.read_limit) +
                                                      " netlist reads per setup evaluation is reached");
  }
  ++reads_;
  script::SandboxedFileSystem sandboxed(*context_.files, context_.sandbox);
  platform::FileSystem& files = context_.console_command ? *context_.files : sandboxed;
  DetectedSource detected{Source{request.file, std::nullopt}, request.format.value_or(Format::spice), false};
  if (!request.format) {
    auto resolved = resolve_source(detected.source, files);
    if (!resolved) {
      return resolved.error();
    }
    detected = std::move(resolved).value();
  }
  auto destination = read_destination(request, detected.source, detected.from_content);
  if (!destination) {
    return destination.error();
  }
  LogSink sink(*this);
  ReadOptions options;
  options.netgen_compat = context_.netgen_compat;
  options.files = &files;
  options.sink = context_.reader_sink != nullptr ? context_.reader_sink : &sink;
  options.file_number = destination.value().local;
  options.library = request.library;
  options.auto_blackbox = state_.auto_blackbox;
  options.ignore = ignored_for(state_, destination.value().side);
  NetlistDb& db = destination.value().circuit->db;
  auto top = read_netlist(db, detected.source, detected.format, options);
  if (!top) {
    drop_session_read(detected.source.name);
    return top.error();
  }
  add_read(destination.value(), LoadedFile{detected.source.name, destination.value().local, top.value()});
  keep_session_read(destination.value(), detected.format, top.value());
  return destination.value().number;
}

cmd::CommandResult read_command(Runtime& runtime, bool library, const Words& words) {
  if (words.empty() || words.size() > 3) {
    return wrong_args(library ? kUsageLib : kUsageNet);
  }
  auto request = parse_request(words, library);
  if (!request) {
    return command_error(request.error().text);
  }
  auto number = runtime.read(request.value());
  if (!number) {
    if (auto failure = console_read_failure(runtime, number.error(), request.value().file)) {
      return std::move(*failure);
    }
    return command_error(number.error().text);
  }
  return cmd::CommandResult::success(static_cast<std::int64_t>(number.value()));
}

}  // namespace hefesto::lvs::setup
