// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `lvs` command and cross-probing (lvs-command "lvs command syntax",
// "Setup file and input resolution", "Execution model", "Headless LVS",
// "Cross-probing"; lvs-reports "Log and console routing", "JSON file").
// The netgen form compares two netlist files; `lvs -layout <cell>
// <schematic>` reads the layout side through ensure_extracted and
// render_with_map with the `lvs` preset (sources.cpp, M9 R5), and a `.sch`
// file on either side is netlisted in memory through schem::netlist. The
// layout side's name map attaches layout references to the result.
//
// Owner: LVSCMD.

#include "hefesto/lvs/cmd/commands.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/lvs/cmd/codes.hpp"
#include "hefesto/lvs/cmd/probe.hpp"
#include "hefesto/lvs/cmd/lvs_command.hpp"
#include "hefesto/lvs/cmd/run_host.hpp"
#include "hefesto/lvs/hier/codes.hpp"
#include "hefesto/cell/timestamps.hpp"
#include "hefesto/gds/write/subtree.hpp"
#include "hefesto/lvs/read/reader.hpp"
#include "hefesto/lvs/report/report.hpp"
#include "hefesto/lvs/setup/codes.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/schem/cmd/session_environment.hpp"
#include "hefesto/schem/session.hpp"
#include "hefesto/script/interp.hpp"

namespace hefesto::lvs {

namespace {

/// Grants a setup file's reads the folder of `file` (R4-2). The sandbox
/// drops relative roots and resolves relative requests against the working
/// directory, so the folder is made absolute the same way.
void add_read_root(std::vector<platform::Path>& roots, const platform::Path& file) {
  if (!file.has_parent_path()) {
    return;
  }
  std::error_code error;
  const platform::Path folder = std::filesystem::absolute(file.parent_path(), error);
  if (!error) {
    roots.push_back(folder);
  }
}

// ---- `lvs probe` (M9 R9; lvs-command "Cross-probing") ----------------------

constexpr std::string_view kProbeUsage =
    "lvs probe net|device|pin <circuit> <name> [<cell>] [-document <document>] | lvs probe clear";

std::string_view schematic_kind_name(schem::ObjectKind kind) {
  switch (kind) {
    case schem::ObjectKind::wire:
      return "wire";
    case schem::ObjectKind::instance:
      return "instance";
    case schem::ObjectKind::text:
      return "text";
    default:
      return "object";
  }
}

/// `{layout <cell> {<use path>} <x> <y> <type>}` and
/// `{schematic <file> <kind> <index>}`, layout places first.
cmd::Value probe_value(const ProbeResult& probe) {
  cmd::Value::List places;
  for (const auto& ref : probe.layout) {
    cmd::Value::List path(ref.use_path.begin(), ref.use_path.end());
    places.emplace_back(cmd::Value::List{"layout", ref.cell, std::move(path), static_cast<std::int64_t>(ref.point.x),
                                         static_cast<std::int64_t>(ref.point.y), ref.type});
  }
  for (const auto& ref : probe.schematic) {
    places.emplace_back(cmd::Value::List{"schematic", ref.schematic,
                                         std::string{schematic_kind_name(ref.object.kind)},
                                         static_cast<std::int64_t>(ref.object.index)});
  }
  return places;
}

std::optional<ObjectRef::Kind> probe_kind(std::string_view word) {
  if (word == "net") {
    return ObjectRef::Kind::net;
  }
  if (word == "device") {
    return ObjectRef::Kind::device;
  }
  if (word == "pin") {
    return ObjectRef::Kind::pin;
  }
  return std::nullopt;
}

diag::Outcome<ProbeRequest> parse_probe(const std::vector<std::string>& args) {
  const auto kind = args.size() >= 4 && args.size() <= 5 ? probe_kind(args[1]) : std::nullopt;
  if (!kind || (args[2] != "1" && args[2] != "2")) {
    return diag::make(cmd_codes::kUsage, "Usage: " + std::string{kProbeUsage});
  }
  ProbeRequest request;
  request.kind = *kind;
  request.circuit = args[2] == "1" ? 1 : 2;
  request.name = args[3];
  request.cell = args.size() == 5 ? args[4] : std::string{};
  return request;
}

/// Removes `-document <document>` from `args` (M9 R10): the run of that
/// document is probed instead of the session's last one, so the browser
/// probes the document its chip shows. nullopt when the option has no
/// value (a usage error).
std::optional<std::optional<std::string>> take_document(std::vector<std::string>& args) {
  const auto at = std::find(args.begin(), args.end(), "-document");
  if (at == args.end()) {
    return std::optional<std::string>{};
  }
  if (std::next(at) == args.end()) {
    return std::nullopt;
  }
  std::string document = *std::next(at);
  args.erase(at, std::next(at, 2));
  return std::optional<std::string>{std::move(document)};
}

/// `lvs probe ...` on the session's last completed run, or on the run of
/// `-document <document>`. A new probe replaces the highlights; `lvs probe
/// clear` removes them.
cmd::CommandResult run_probe(Session& session, std::vector<std::string> args, cmd::CommandContext& ctx) {
  const auto chosen = take_document(args);
  if (!chosen) {
    return cmd::CommandResult::raised(diag::make(cmd_codes::kUsage, "Usage: " + std::string{kProbeUsage}));
  }
  if (args.size() == 2 && args[1] == "clear") {
    session.probe.reset();
    ++session.probe_generation;
    return cmd::CommandResult::success();
  }
  auto request = parse_probe(args);
  if (!request) {
    return cmd::CommandResult::raised(request.error());
  }
  const auto document = *chosen ? *chosen : session.last_document;
  const auto found = document ? session.last_results.find(*document) : session.last_results.end();
  if (found == session.last_results.end()) {
    return cmd::CommandResult::failure(diag::make(cmd_codes::kNoCounterpart, "no layout counterpart: LVS not run"));
  }
  const auto maps = session.name_maps.find(*document);
  const ProbeMaps probe_maps = maps != session.name_maps.end()
                                   ? ProbeMaps{maps->second.first.get(), maps->second.second.get()}
                                   : ProbeMaps{session.names1.get(), session.names2.get()};
  auto places = probe(found->second, probe_maps, request.value());
  session.probe.reset();
  ++session.probe_generation;
  if (!places) {
    return cmd::CommandResult::failure(places.error());
  }
  if (!places.value().note.empty()) {
    ctx.emit(diag::make(cmd_codes::kOutput, places.value().note));
  }
  session.probe = places.value();
  return cmd::CommandResult::success(probe_value(places.value()));
}

class LvsCommand {
 public:
  explicit LvsCommand(cmd::CommandContext& context) : ctx_(context), files_(context.services().files) {}

  cmd::CommandResult run(const cmd::Invocation& invocation);

 private:
  cmd::CommandResult start(const cmd::Invocation& invocation);
  void say(const std::string& line) { ctx_.emit(diag::make(cmd_codes::kOutput, line)); }
  void say_text(const std::string& text);
  [[nodiscard]] Session& session() { return ctx_.editor() != nullptr ? ctx_.editor()->lvs : local_session_; }
  [[nodiscard]] std::string active_pdk() const;

  diag::Outcome<Circuit> read_circuit(const NetlistName& name, const ReadOptions& options);
  diag::Outcome<Circuit> read_source(Circuit circuit, const NetlistName& name, const ReadOptions& options);
  std::optional<diag::Outcome<Circuit>> reuse_loaded(const NetlistName& name);
  diag::Outcome<Circuit> read_schematic(const NetlistName& name, const ReadOptions& options);
  diag::Outcome<Circuit> read_layout(const std::string& cell, const ReadOptions& options);
  diag::Status read_circuits(const LvsArguments& args, LvsJob& job);
  void announce_options(const std::vector<std::string>& words, const RunOptions& options);
  diag::Status evaluate(const LvsArguments& args, LvsJob& job);
  diag::Status check_noflatten(const LvsJob& job);
  diag::Status write_outputs(const LvsArguments& args, const LvsResult& result);
  cmd::CommandResult finish(const LvsArguments& args, const LvsResult& result);

  cmd::CommandContext& ctx_;
  platform::FileSystem& files_;
  Session local_session_;
  std::vector<Session::InputStamp> stamps_;
  /// A case-sensitive format (Verilog, `.sim`, `.ext`) was read for an
  /// earlier side of this run: the next SPICE side keeps case-sensitive
  /// matching and says so (lvs-netlist-input "Name matching and case
  /// sensitivity"; NG-NAME-02, NG-PIN-04; M9 R10).
  bool case_sensitive_ = false;
};

/// The name argument as the user wrote it (`<file>` or `<file> <cell>`),
/// which `Reading netlist file <file> for <name>` prints (M9 R9: it printed
/// the cell alone).
std::string name_word(const NetlistName& name) {
  return name.cell.empty() ? name.file : name.file + " " + name.cell;
}

/// With netgen-compat ON and a log, netgen's log-close text `Logging to file
/// "<log>" disabled` comes before the run's last line `LVS Done.` (golden
/// captures of tests/golden/LVS; decision row R9-CMD-4).
std::string with_log_close(std::string text, const std::string& log, bool netgen_log) {
  constexpr std::string_view kDone = "LVS Done.\n";
  if (netgen_log && text.ends_with(kDone)) {
    text.insert(text.size() - kDone.size(), "Logging to file \"" + log + "\" disabled\n");
  }
  return text;
}

cmd::CommandResult fail(diag::Diagnostic error) {
  return cmd::CommandResult::failure(std::move(error));
}

void LvsCommand::say_text(const std::string& text) {
  std::size_t start = 0;
  while (start < text.size()) {
    const auto end = text.find('\n', start);
    say(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
    if (end == std::string::npos) {
      break;
    }
    start = end + 1;
  }
}

std::string LvsCommand::active_pdk() const {
  const auto* editor = ctx_.editor();
  return editor != nullptr && editor->technology ? editor->technology->name() : std::string{};
}

diag::Outcome<Circuit> LvsCommand::read_circuit(const NetlistName& name, const ReadOptions& options) {
  if (name.file.ends_with(".sch")) {
    return read_schematic(name, options);
  }
  if (auto loaded = reuse_loaded(name)) {
    return std::move(*loaded);
  }
  auto detected = resolve_source(Source{name.file, std::nullopt}, files_);
  if (!detected) {
    return detected.error();
  }
  say("Reading netlist file " + name.file + " for " + name_word(name));
  Circuit circuit;
  circuit.source = detected.value().source;
  circuit.format = detected.value().format;
  // R10-LVS-5: the console's session database numbers its files across the
  // session with netgen-compat ON (the first run's files stay 0 and 1).
  Session& state = session();
  const bool numbered = state.console && options.netgen_compat;
  ReadOptions numbered_options = options;
  const FileNumber number = std::max(state.next_file, options.file_number.value_or(0));
  if (numbered) {
    numbered_options.file_number = number;
  }
  auto read = read_source(std::move(circuit), name, numbered_options);
  if (read) {
    stamps_.push_back(stamp_input(files_, name.file));
    state.next_file = numbered ? number + 1 : state.next_file;
  }
  return read;
}

// The console's loaded copy of `name.file` (Session::loaded), read by an
// earlier `lvs` of this session: netgen-compat ON reuses it as netgen's
// session database does, without reading the file or saying so (NG-HIER-04).
std::optional<diag::Outcome<Circuit>> LvsCommand::reuse_loaded(const NetlistName& name) {
  Session& state = session();
  const auto found = state.loaded.find(name.file);
  if (!state.console || !ctx_.project().compat.netgen_compat || found == state.loaded.end()) {
    return std::nullopt;
  }
  Circuit circuit = found->second;
  circuit.cell = name.cell;
  if (!name.cell.empty()) {
    const auto file = circuit.top ? circuit.db.cells[*circuit.top].file : FileNumber{0};
    circuit.top = circuit.db.find_cell(name.cell, file);
    if (!circuit.top) {
      return diag::Outcome<Circuit>{diag::make(cmd_codes::kNoCell, "Cannot find cell " + name.cell + " in file " +
                                                                       name.file)};
    }
  }
  case_sensitive_ = case_sensitive_ || circuit.db.case_sensitive_read;
  return diag::Outcome<Circuit>{std::move(circuit)};
}

// The netlist database of a circuit whose source is set; `name.cell` picks
// the cell to compare.
diag::Outcome<Circuit> LvsCommand::read_source(Circuit circuit, const NetlistName& name, const ReadOptions& options) {
  circuit.cell = name.cell;
  circuit.db.case_sensitive_read = circuit.db.case_sensitive_read || case_sensitive_;
  const auto top = read_netlist(circuit.db, circuit.source, circuit.format, options);
  if (!top) {
    return top.error();
  }
  circuit.top = top.value();
  case_sensitive_ = case_sensitive_ || circuit.db.case_sensitive_read;
  if (!name.cell.empty()) {
    circuit.top = circuit.db.find_cell(name.cell, circuit.db.cells[top.value()].file);
    if (!circuit.top) {
      return diag::make(cmd_codes::kNoCell, "Cannot find cell " + name.cell + " in file " + name.file);
    }
  }
  return circuit;
}

// A `.sch` side: netlisted in memory in LVS mode (M8 G4; design D16).
diag::Outcome<Circuit> LvsCommand::read_schematic(const NetlistName& name, const ReadOptions& options) {
  editor::EditorState* editor = ctx_.editor();
  if (editor == nullptr) {
    return diag::make(cmd_codes::kNetlist, "Cannot netlist schematic " + name.file + ": no editor session");
  }
  say("Reading schematic " + name.file + " for " + name_word(name));
  auto circuit = schematic_circuit(*editor, files_, platform::Path{name.file}, ctx_.project().compat,
                                   schem::session_environment(ctx_, editor->schem));
  if (!circuit) {
    return circuit.error();
  }
  for (const auto& warning : circuit.value().warnings) {
    ctx_.emit(warning);
  }
  auto read = read_source(std::move(circuit).value(), name, options);
  if (read) {
    stamps_.push_back(stamp_input(files_, name.file));
  }
  return read;
}

// The layout side of `lvs -layout`: ensure_extracted, then render_with_map
// with the `lvs` preset over a copy of the session's settings (Q-LVS-32).
diag::Outcome<Circuit> LvsCommand::read_layout(const std::string& cell, const ReadOptions& options) {
  editor::EditorState* editor = ctx_.editor();
  if (editor == nullptr) {
    return diag::make(cmd_codes::kNetlist, "Cannot find layout cell " + cell + ": no editor session");
  }
  say("Reading layout cell " + cell);
  extract::RunRequest base;
  base.loader = gds::command_subtree_loader(ctx_, *editor);
  base.now = cell::stamp_from_time(ctx_.services().clock.wall_now());
  // The `$NAME` substrate variables, as the `extract` command resolves them
  // (fix pass, review of PR #155).
  base.variable = [editor](std::string_view name) -> std::optional<std::string> {
    if (editor->script.interp == nullptr) {
      return std::nullopt;
    }
    const std::optional<cmd::Value> v = editor->script.interp->get_var(name);
    return v ? std::optional<std::string>{v->to_string()} : std::nullopt;
  };
  auto circuit = layout_circuit(*editor, files_, cell, editor->netlist.spice, std::move(base));
  if (!circuit) {
    return circuit.error();
  }
  return read_source(std::move(circuit).value(), NetlistName{cell, {}}, options);
}

diag::Status LvsCommand::read_circuits(const LvsArguments& args, LvsJob& job) {
  const auto name1 = parse_netlist_name(args.name1);
  const auto name2 = parse_netlist_name(args.name2);
  if (!name1 || !name2) {
    return !name1 ? name1.error() : name2.error();
  }
  if (name1.value().file == name2.value().file) {
    return diag::make(cmd_codes::kSameNetlist, "Both cells are in the same netlist:  Cannot compare!");
  }
  ReadOptions options;
  options.netgen_compat = ctx_.project().compat.netgen_compat;
  options.files = &files_;
  options.sink = &ctx_.sink();
  options.auto_blackbox = args.blackbox;
  // Each circuit has its own database; the files keep netgen's numbers
  // (0 and 1), which the report messages print.
  options.file_number = 0;
  auto first = args.layout ? read_layout(args.name1, options) : read_circuit(name1.value(), options);
  if (!first) {
    return first.error();
  }
  options.file_number = 1;
  auto second = read_circuit(name2.value(), options);
  if (!second) {
    return second.error();
  }
  job.document = name1.value().file;
  job.first = std::move(first).value();
  job.second = std::move(second).value();
  if (args.layout && ctx_.editor() != nullptr) {
    job.layout_cells = layout_tree_cells(*ctx_.editor(), args.name1);
  }
  // The name maps of a layout or schematic side stay in the session for
  // cross-probing (design D4); a netlist file has none.
  session().names1 = job.first.names;
  session().names2 = job.second.names;
  if (job.first.names || job.second.names) {
    job.options.references = layout_references(job.first.names, job.second.names);
  }
  return diag::Done{};
}

diag::Status LvsCommand::evaluate(const LvsArguments& args, LvsJob& job) {
  // A name that resolves nowhere goes to evaluate_setup as given: it ends the
  // run with LVS-SETUP-002, or continues without a setup when the name
  // contains `nosetup` (lvs-setup-file "Setup file evaluation").
  const auto path = resolve_setup(files_, args.setup, active_pdk(), ctx_.services().pdks.roots());
  const std::string name = path ? path->string() : args.setup;
  SetupContext context;
  context.first = &job.first;
  context.second = &job.second;
  context.files = &files_;
  context.netgen_compat = job.options.netgen_compat;
  context.seed = job.options.seed;
  context.sandbox.read_only_roots = ctx_.services().pdks.roots();
  add_read_root(context.sandbox.read_only_roots, platform::Path{job.document});
  if (path) {
    add_read_root(context.sandbox.read_only_roots, *path);
  }
  context.cancel.flag = session().cancel.get();
  if (session().console && job.options.netgen_compat) {
    // M9 R11: the setup sees every file of netgen's session database
    // (NG-RED-03, NG-PROP-01: `property default` names each loaded file's
    // classes), and its reads add to it.
    context.session_files = &session().loaded;
    context.session_next_file = &session().next_file;
  }
  auto setup = evaluate_setup(Source{name, std::nullopt}, context);
  if (!setup) {
    return setup.error();
  }
  job.setup = std::move(setup).value();
  for (const auto& message : job.setup.log) {
    // M9 R9: netgen's stderr lines of the setup (SetupMessage::Stream::err)
    // are warnings, so a console prints them on stderr; they were output.
    auto line = diag::make(cmd_codes::kOutput, message.text);
    if (message.stream == SetupMessage::Stream::err) {
      line.severity = diag::Severity::warning;
    }
    ctx_.emit(line);
  }
  apply_setup(job.setup, job.options);
  if (path) {
    stamps_.push_back(stamp_input(files_, *path));
  }
  return diag::Done{};
}

// `-noflatten` right after the reads (NG-HIER-10, NG-PIN-07; M9 R10): with
// netgen-compat ON an entry that matches a cell only as a pattern ends the
// command (LVS-HIER-007); otherwise each prohibited cell is announced as
// `Will not flatten instances of <cell> in file <file>`, in both modes
// (proposed row R10-LVS-3: OFF prints the cells its every-match rule
// prohibits).
diag::Status LvsCommand::check_noflatten(const LvsJob& job) {
  if (job.options.noflatten.empty()) {
    return diag::Done{};
  }
  if (auto error = noflatten_lookup_error(job.first.db, job.second.db, job.options)) {
    return std::move(*error);
  }
  for (const auto& hit : noflatten_hits(job.first.db, job.second.db, job.options)) {
    say("Will not flatten instances of " + hit.cell + " in file " + hit.file);
  }
  return diag::Done{};
}

// The options' messages, in argument order, when the options are processed
// before the netlists are read ("lvs command syntax"; M9 R9: `-json` and
// `-list` printed theirs after the run). With netgen-compat ON a
// `-noflatten` value is announced as netgen's console does (`Will not
// flatten these subcells: <entries>`; decision row R9-CMD-2); OFF
// prints nothing for it, as the spec states no message.
void LvsCommand::announce_options(const std::vector<std::string>& words, const RunOptions& options) {
  for (const auto& word : words) {
    if (word == "-blackbox") {
      say("Treating empty subcircuits as black-box cells");
    } else if (word == "-json") {
      say("Generating JSON file result");
    } else if (word == "-list") {
      say("Generating list result");
    } else if (word.starts_with("-noflatten=") && options.netgen_compat) {
      std::string text = "Will not flatten these subcells:";
      for (const auto& entry : options.noflatten) {
        text += " " + entry;
      }
      say(text);
    }
  }
}

diag::Status LvsCommand::write_outputs(const LvsArguments& args, const LvsResult& result) {
  if (!logging_off(args.log)) {
    if (auto status = files_.write_atomic(args.log, write_comp_out(result).value()); !status) {
      return diag::make(cmd_codes::kWrite, "Could not open log file " + args.log + ": " + status.error().text);
    }
  }
  if (args.json) {
    const auto name = json_file_name(args.log);
    if (auto status = files_.write_atomic(name, write_json(result).value()); !status) {
      return diag::make(cmd_codes::kWrite, "Could not write " + name + ": " + status.error().text);
    }
  }
  return diag::Done{};
}

cmd::CommandResult LvsCommand::finish(const LvsArguments& args, const LvsResult& result) {
  say_text(with_log_close(console_text(result, !logging_off(args.log)), args.log,
                          result.netgen_compat && !logging_off(args.log)));
  for (const auto& d : result.diagnostics) {
    if (!result.input_error) {
      ctx_.emit(d);
    }
  }
  if (result.input_error) {
    return fail(result.diagnostics.empty() ? diag::make(cmd_codes::kNetlist, "LVS input error.")
                                           : result.diagnostics.front());
  }
  if (auto status = write_outputs(args, result); !status) {
    return fail(status.error());
  }
  if (result.cancelled) {
    return cmd::CommandResult::success();
  }
  if (args.list) {
    return cmd::CommandResult::success(to_list(result).value());
  }
  return cmd::CommandResult::success();
}

cmd::CommandResult LvsCommand::run(const cmd::Invocation& invocation) {
  // Each `lvs` starts from a clear state: the status of an earlier run does
  // not outlive a later one, and the cancel flag of a cancelled run does not
  // stop the next setup evaluation (the flag is the session's).
  Session& state = session();
  // M9 R13: a run may change the databases of the console's `compare`.
  state.console_comparison.reset();
  // M9 R9: `lvs probe` reads the last result and leaves any run alone.
  if (!invocation.args.empty() && invocation.args.front() == "probe") {
    return run_probe(state, invocation.args, ctx_);
  }
  // R3-11: a second run while one is in progress is refused here, before
  // anything is read or reset (the running run keeps its cancel flag and
  // its status); the desktop GUI asks to replace it before the line runs.
  if (second_run(state, FrontEnd::headless) == SecondRun::refuse) {
    return fail(busy_error(state));
  }
  state.headless_status.reset();
  state.cancel->store(false);
  auto result = start(invocation);
  if (!result.ok() && !state.headless_status) {
    state.headless_status = 2;  // a usage or input error ("Headless LVS")
  }
  return result;
}

cmd::CommandResult LvsCommand::start(const cmd::Invocation& invocation) {
  auto parsed = parse_lvs_arguments(invocation.args);
  if (!parsed) {
    return cmd::CommandResult::raised(parsed.error());
  }
  const LvsArguments& args = parsed.value();
  LvsJob job;
  job.options.netgen_compat = ctx_.project().compat.netgen_compat;
  job.options.blackbox = args.blackbox;
  job.options.log_name = args.log;
  if (args.noflatten) {
    auto entries = parse_noflatten(*args.noflatten, files_);
    if (!entries) {
      return fail(entries.error());
    }
    job.options.noflatten = std::move(entries).value();
  }
  announce_options(invocation.args, job.options);
  const auto input = [&] {
    auto status = read_circuits(args, job);
    status = status ? check_noflatten(job) : status;
    return status ? evaluate(args, job) : status;
  }();
  if (!input && input.error().code == hier_codes::kNoSuchCell) {
    // netgen's `lvs` ends with the lookup error as its Tcl result, which
    // ends in a line end, and prints nothing (NG-HIER-10).
    session().headless_status = 2;
    auto error = input.error();
    error.text += "\n";
    return cmd::CommandResult::raised(std::move(error));
  }
  if (!input) {
    // A cancelled setup evaluation is a cancelled run, not an input error.
    session().headless_status = input.error().code == setup_codes::kCancelled ? 1 : 2;
    return fail(input.error());
  }
  if (!logging_off(args.log)) {
    say("Comparison output logged to file " + args.log);
    if (job.options.netgen_compat) {  // netgen's log-open text (decision row R9-CMD-4)
      say("Logging to file \"" + args.log + "\" enabled");
    }
  }
  const std::string document = job.document;
  Session::NameMaps maps{job.first.names, job.second.names};
  auto result = run_job(ctx_.services().tasks, session(), std::move(job), std::move(stamps_));
  if (!result) {
    return fail(result.error());
  }
  session().name_maps[document] = std::move(maps);
  return finish(args, result.value());
}

}  // namespace

bool register_lvs_commands(cmd::CommandRegistry& registry) {
  cmd::CommandSpec spec{
      "lvs",
      "lvs <name1> <name2> [<setup> [<log>]] [-list] [-json] [-blackbox] [-noflatten=<file-or-list>]"
      " | lvs -layout <cell> <schematic> [<setup> [<log>]] [option ...]"
      " | lvs probe net|device|pin <circuit> <name> [<cell>] | lvs probe clear",
      "Compares two netlists (layout versus schematic) as netgen's lvs does (capability lvs-command).",
      [](cmd::CommandContext& context, const cmd::Invocation& invocation) {
        return LvsCommand{context}.run(invocation);
      }};
  return !registry.add(std::move(spec)).has_value();
}

namespace {

ObjectReference::Kind reference_kind(ObjectRef::Kind kind) {
  switch (kind) {
    case ObjectRef::Kind::net:
      return ObjectReference::Kind::net;
    case ObjectRef::Kind::device:
      return ObjectReference::Kind::device;
    case ObjectRef::Kind::pin:
      return ObjectReference::Kind::pin;
  }
  return ObjectReference::Kind::net;
}

}  // namespace

diag::Outcome<std::vector<LayoutRef>> cross_probe(const LvsResult& result, const ObjectRef& object) {
  std::vector<LayoutRef> places;
  if (object.pair < result.reports.size()) {
    for (const auto& ref : result.reports[object.pair].references) {
      if (ref.source == ObjectReference::Source::layout && ref.kind == reference_kind(object.kind) &&
          ref.circuit == object.circuit && ref.name == object.name) {
        places.push_back(LayoutRef{ref.use_path, ref.point, {}, {}});
      }
    }
  }
  if (places.empty()) {
    return diag::make(cmd_codes::kNoCounterpart, "no layout counterpart");
  }
  return places;
}

}  // namespace hefesto::lvs
